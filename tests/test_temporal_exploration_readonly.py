#!/usr/bin/env python3
"""Exercise the real exploration verification CLI against a complete campaign.

The complete success case performs fresh native replay and independent pixel
checks. Failure fixtures are isolated copies; this test never repairs a bundle.
"""
from __future__ import annotations

import argparse
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--script", type=Path, default=Path(__file__).resolve().parents[1] / "scripts" / "run-temporal-exploration.py")
    parser.add_argument("--tools", type=Path, required=True)
    parser.add_argument("--campaign", "--root", dest="campaign", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True, help="Regression report outside the supplied campaign")
    args = parser.parse_args(argv)
    script, root = args.script.resolve(strict=True), args.campaign.resolve(strict=True)
    report_path = args.report.resolve()
    if report_path.is_relative_to(root):
        raise ValueError("Regression report must be outside the campaign")
    spec = importlib.util.spec_from_file_location("exploration_readonly_under_test", script)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    checks, commands = 0, []
    started = time.monotonic()
    result = {"format": "faultmine-temporal-exploration-read-only-regression", "version": 1,
              "passed": False, "script_sha256": module.sha(script.read_bytes()),
              "campaign": str(root), "commands": commands}

    def check(condition, description):
        nonlocal checks
        checks += 1
        if not condition:
            raise AssertionError(description)

    def invoke(label, directory, report):
        command = [sys.executable, "-B", str(script), "--tools", str(args.tools.resolve(strict=True)),
                   "--out", str(directory), "--phase", "verify", "--report", str(report)]
        began = time.monotonic()
        process = subprocess.run(command, capture_output=True, text=True, encoding="utf-8", timeout=2400)
        record = {"label": label, "command": command, "returncode": process.returncode,
                  "elapsed_seconds": time.monotonic() - began, "stdout": process.stdout, "stderr": process.stderr}
        commands.append(record)
        try:
            payload = json.loads(process.stdout)
        except (ValueError, TypeError) as error:
            raise AssertionError(label + " did not emit its structured report: " + process.stderr) from error
        if report.exists():
            check(json.loads(report.read_text(encoding="utf-8")) == payload, label + " stdout/external reports disagree")
        return process.returncode, payload

    original = module.snapshot_tree(root)
    try:
        with tempfile.TemporaryDirectory(prefix="faultmine-exploration-readonly-") as temporary:
            scratch = Path(temporary).resolve()
            check(not scratch.is_relative_to(root), "Regression fixture scratch is inside the campaign")
            complete_report = scratch / "complete-verification.json"
            code, complete = invoke("complete-real-campaign", root, complete_report)
            check(code == 0 and complete.get("passed") is True, "Complete real campaign verification failed: " + str(complete.get("error")))
            check(complete.get("root_unchanged") is True, "Verifier's complete-root snapshot changed")
            check(complete.get("before_snapshot_sha256") == complete.get("after_snapshot_sha256"), "Verifier snapshot digests differ")
            check(module.snapshot_tree(root) == original, "Independent complete-root snapshot changed")
            check(complete_report.is_file(), "Complete verification did not produce its external report")
            check(len(complete.get("native_commands", [])) == 4, "Complete verification did not run both searches and both morphs")
            check(all(item.get("returncode") == 0 for item in complete["native_commands"]), "A native replay did not pass")
            check([item["identity"] for item in complete["campaigns"]] == [module.CAMPAIGN, module.CORRECTED], "Campaign identities/order changed")
            check([item["occupied_cells"] for item in complete["campaigns"]] == [0, 1], "Negative/corrected archive coverage changed")
            check([item["directory"] for item in complete["trajectories"]] == [item[0] for item in module.SELECTION], "Morph selection order changed")
            check([item["score"]["frames"] for item in complete["trajectories"]] == [96, 96], "Complete morph frame checks are missing")
            check(complete["verification_pixel_operator_visit_bound"] == 981467136, "Combined replay cost differs")
            check(complete["origin"]["score_identity"] == module.ORIGIN_SCORE and complete["origin"]["anchor_key_indices"] == [2], "Retained procedural origin was not validated")
            check(complete["origin"]["manual_origin"] is False and complete["origin"]["typed_trajectory"] is False, "Base origin was relabelled as manual/typed ancestry")
            result["complete_verification"] = complete

            # The second work is intentional: all authored assets must be
            # preflighted before even the first campaign or first morph replay.
            missing = scratch / "missing-key-campaign"
            shutil.copytree(root, missing, copy_function=shutil.copy2)
            key = missing / "02-boundary-clamp-morph" / "key-03.fmgenome"
            check(key.is_file(), "Real fixture did not contain the selected editable key")
            key.unlink()
            incomplete_before = module.snapshot_tree(missing)
            missing_report = scratch / "missing-key-verification.json"
            code, incomplete = invoke("missing-editable-key", missing, missing_report)
            check(code != 0 and incomplete.get("passed") is False, "Missing key incorrectly passed")
            check("key-03.fmgenome" in incomplete.get("error", ""), "Missing-key fixture failed for an unrelated reason")
            check(not key.exists(), "Verification recreated the missing key")
            check(incomplete.get("native_commands") == [], "Missing assets were not rejected before native work")
            check(incomplete.get("root_unchanged") is True, "Missing-key verifier snapshot changed")
            check(module.snapshot_tree(missing) == incomplete_before, "Missing-key verification modified bytes/names/mtimes")
            result["missing_key_verification"] = incomplete

            # Restore the isolated fixture ourselves, then tamper two different
            # provenance documents. The verifier must diagnose each before CPU
            # work, leave the corruption intact, and preserve all timestamps.
            shutil.copy2(root / key.relative_to(missing), key)
            origin_score = missing / "origin" / "piece.fmscore"
            original_score = origin_score.read_bytes()
            origin_score.write_bytes(original_score[:-1] + b" \n")
            tampered_before = module.snapshot_tree(missing)
            code, malformed = invoke("altered-origin-score", missing, scratch / "origin-verification.json")
            check(code != 0 and malformed.get("passed") is False, "Altered origin score incorrectly passed")
            check("origin score" in malformed.get("error", ""), "Altered origin failed for an unrelated reason")
            check(malformed.get("native_commands") == [], "Altered origin was not rejected before native work")
            check(malformed.get("root_unchanged") is True and module.snapshot_tree(missing) == tampered_before, "Altered-origin verification modified the fixture")
            shutil.copy2(root / "origin" / "piece.fmscore", origin_score)

            selection = missing / "origin" / "anchor-selection.json"
            changed = json.loads(selection.read_text(encoding="utf-8"))
            changed["key_frames"][0] += 1
            selection.write_bytes(module.encoded(changed))
            tampered_before = module.snapshot_tree(missing)
            code, altered_selection = invoke("altered-anchor-selection", missing, scratch / "selection-verification.json")
            check(code != 0 and altered_selection.get("passed") is False, "Altered anchor selection incorrectly passed")
            check("anchor-selection" in altered_selection.get("error", ""), "Altered selection failed for an unrelated reason")
            check(altered_selection.get("native_commands") == [], "Altered selection was not rejected before native work")
            check(altered_selection.get("root_unchanged") is True and module.snapshot_tree(missing) == tampered_before, "Altered-selection verification modified the fixture")

            forbidden = root / "forbidden-readonly-report.json"
            check(not forbidden.exists(), "Actual campaign already uses the reserved regression report filename")
            code, inside = invoke("report-inside-root", root, forbidden)
            check(code != 0 and inside.get("passed") is False, "Inside-root report was accepted")
            check("outside" in inside.get("error", ""), "Inside-root report failed for an unrelated reason")
            check(not forbidden.exists(), "Rejected report was created inside the campaign")
            check(inside.get("native_commands") == [], "Inside-root report was not rejected before native work")
            check(module.snapshot_tree(root) == original, "Inside-root report rejection modified the campaign")

            absent = scratch / "absent-campaign"
            code, missing_root = invoke("nonexistent-root", absent, scratch / "absent-verification.json")
            check(code != 0 and missing_root.get("passed") is False, "Nonexistent root incorrectly passed")
            check(not absent.exists(), "Read-only verify created a nonexistent campaign root")
            check(missing_root.get("native_commands") == [], "Nonexistent root was not rejected before native work")
            check(module.snapshot_tree(root) == original, "Failure fixtures changed the original campaign")
            result["passed"] = True
    except Exception as error:
        result.update(passed=False, error_type=type(error).__name__, error=str(error))
    finally:
        try:
            after = module.snapshot_tree(root)
            result["original_root_unchanged"] = after == original
            result["before_snapshot_sha256"] = module.sha(module.encoded(original))
            result["after_snapshot_sha256"] = module.sha(module.encoded(after))
            result["snapshot_entry_count"] = len(original)
            if after != original:
                result.update(passed=False, error="Regression changed the supplied original campaign")
        except Exception as error:
            result.update(passed=False, original_root_unchanged=False, snapshot_error=str(error))
    result.update(checks=checks, elapsed_seconds=time.monotonic() - started,
                  scope="Six real CLI invocations: full native/independent success, missing editable key, altered origin score, altered anchor-selection, forbidden inside-root report, nonexistent root. All file/directory names, bytes, mtimes, modes and identities observed; atimes excluded.")
    module.external_report(report_path, json.dumps(result, indent=2, ensure_ascii=False).encode("utf-8") + b"\n", root)
    print(json.dumps({key: result.get(key) for key in ("passed", "checks", "elapsed_seconds", "original_root_unchanged", "error")}, indent=2))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
