#!/usr/bin/env python3
"""Small-canvas temporal exhibition, custody, continuation and corruption gates."""
from __future__ import annotations

import argparse
import contextlib
import copy
import importlib.util
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import time

checks = 0
commands = []


def expect(condition, message):
    global checks
    checks += 1
    if not condition:
        raise AssertionError(message)


def run(command, ok=True):
    response = subprocess.run([str(item) for item in command], capture_output=True, text=True, encoding="utf-8", timeout=180)
    commands.append({"command": [str(item) for item in command], "returncode": response.returncode,
                     "stdout": response.stdout[-1200:], "stderr": response.stderr[-1200:]})
    expect((response.returncode == 0) == ok, "unexpected command status: " + " ".join(map(str, command)) + "\n" + response.stderr)
    return response


@contextlib.contextmanager
def changed(path, data):
    old = path.read_bytes()
    path.write_bytes(data)
    try:
        yield
    finally:
        path.write_bytes(old)


def write_json(path, value, module):
    path.write_bytes(module.research.compact(value) + b"\n")


def rejected(module, action, label):
    try:
        action()
    except (module.research.ReviewError, OSError, KeyError, TypeError, ValueError, IndexError):
        expect(True, label)
        return
    expect(False, label)


def tests(args, module):
    temporal, research = module.temporal, module.research
    with tempfile.TemporaryDirectory(prefix="faultmine-exhibition-雪-") as temporary:
        root = Path(temporary)
        base, parents, output = root / "base", root / "parents-only-λ", root / "exhibition-雪"
        photo = root / "photo-海.bmp"
        run([args.temporal, "--out", base, "--edition", "2", "--width", "40", "--height", "32", "--frames", "12", "--seed", str((1 << 64) - 1)])
        parents.mkdir()
        shutil.copyfile(base / "campaign.plan.json", parents / "campaign.plan.json")
        for name in sorted({item[1] for item in module.CATALOGUE}):
            directory = parents / name
            directory.mkdir()
            for file in (base / name).glob("piece.*"):
                shutil.copyfile(file, directory / file.name)
            shutil.copytree(base / name / "sources", directory / "sources")
        shutil.copyfile(next((base / "02-tidal-fracture" / "sources").glob("*.bmp")), photo)
        expect(not any(parents.rglob("frames.json")) and not any(parents.rglob("frame-*.bmp")), "authoritative parent intake has no exported frame dependency")
        def command(destination=output, extra=(), parent=parents, photograph=photo):
            return [args.exhibition, "--campaign", parent, "--photo", photograph, "--out", destination, *extra]
        first = run(command(extra=("--stop-after", "3")))
        expect("partial" in first.stdout and not (output / "exhibition.json").exists(), "interruption publishes no false completion")
        expect(len(list(output.rglob("frame-*.bmp"))) == 3, "exact stop-after delivery")
        expect(not any(output.rglob(".faultmine-writing")), "interruption releases both writer leases")
        incomplete = temporal.file_evidence(output)
        altered = bytearray(photo.read_bytes()); altered[-4] ^= 1
        with changed(photo, altered):
            run(command(extra=("--resume",)), False)
            expect(temporal.file_evidence(output) == incomplete, "changed photograph rejected before any resume output")
        source = next((parents / "01-vault-ignition" / "sources").glob("*.bmp"))
        altered = bytearray(source.read_bytes()); altered[-3] ^= 1
        with changed(source, altered):
            run(command(extra=("--resume",)), False)
            expect(temporal.file_evidence(output) == incomplete, "changed immutable parent source rejected before output")
        exported_source = next((output / module.CATALOGUE[0][0] / "sources").glob("*.bmp"))
        altered = bytearray(exported_source.read_bytes()); altered[-2] ^= 1
        with changed(exported_source, altered):
            before = temporal.file_evidence(output)
            run(command(extra=("--resume",)), False)
            expect(temporal.file_evidence(output) == before, "changed existing child source not silently repaired")
        held = source.with_suffix(".held")
        source.rename(held)
        try:
            run(command(extra=("--resume",)), False)
            expect(not (output / "exhibition.json").exists(), "missing parent source cannot resume")
        finally:
            held.rename(source)
        lease = output / ".faultmine-writing"
        lease.mkdir()
        try:
            run(command(extra=("--resume",)), False)
            run(command(extra=("--verify",)), False)
        finally:
            lease.rmdir()
        relocated = root / "relocated-親"
        parents.rename(relocated)
        parents = relocated
        run(command(parent=parents, extra=("--resume",)))
        expect(len(list(output.rglob("frame-*.bmp"))) == 1600, "complete ten-study exact frame inventory")
        expect(not any(output.rglob(".faultmine-writing")) and not any(output.rglob("*.part")), "completion releases leases and temporary output reservations")
        run(command(parent=parents), False)
        checked = module.verify_exhibition(output, parents, native=args.exhibition, photo=photo)
        expect(checked["passed"] and checked["frames"] == 1600 and checked["all_metrics_recomputed"], "all thirteen full-frame metrics and manual operations independently verified")
        expect(checked["native_fresh_replay"]["read_only_bytes_and_mtime"], "separate fresh replay preserves byte identities and mtimes")
        neutral = research.parse_json((output / "10-vault-neutral-control" / "frames.json").read_bytes())
        expect(len({entry["receipt"]["output_identity"] for entry in neutral["frames"]}) == 1 and
               all(entry["receipt"]["output_identity"] == entry["receipt"]["source_identity"] for entry in neutral["frames"]), "disabled-memory neutral control is exact identity at all 96 ticks")
        for name in ("04-city-excavation-extended", "08-photograph-bitplane-morph"):
            parent_name = next(item[1] for item in module.CATALOGUE if item[0] == name)
            expect((output / name / "piece.manual-parent-0.trajectory.json").read_bytes() ==
                   (parents / parent_name / "piece.trajectory.json").read_bytes(), "typed parent proof retained byte-exact after manual continuation")
        if args.score:
            for name, _, _, _ in module.CATALOGUE:
                run([args.score, "inspect", "--score", output / name / "piece.fmscore"])
            single = root / "last-frame-reopened"
            child = output / "09-terrace-raster-control"
            run([args.score, "render", "--score", child / "piece.fmscore", "--out", single, "--begin", "95", "--end", "96"])
            expect((single / "frames" / "frame-000095.bmp").read_bytes() == (child / "frames" / "frame-000095.bmp").read_bytes(), "ordinary reopened score replays exact seek frame")
            expect((single / "frames" / "frame-000095.receipt.json").read_bytes() == (child / "frames" / "frame-000095.receipt.json").read_bytes(), "ordinary reopened score emits identical receipt")
        reuse = root / "reused-photo"
        vault_photo = next((parents / "01-vault-ignition" / "sources").glob("*.bmp"))
        run(command(destination=reuse, parent=parents, photograph=vault_photo, extra=("--stop-after", "1")))
        reuse_plan = research.parse_json((reuse / "exhibition.plan.json").read_bytes())
        expect(len(reuse_plan["works"][4]["ordered_source_identities"]) == 1 and
               reuse_plan["works"][4]["ordered_source_identities"] == reuse_plan["works"][0]["ordered_source_identities"], "photo already in parent prefix reuses its index")
        # Valid large canonical parent bundles preserve all exact genomes and
        # typed recipes; only source identities/canvases and their score binding
        # change. The global exhibition work/output bound rejects before writes.
        big = root / "big-parents"
        big.mkdir()
        image = (1024, 1024, bytes((1, 2, 3, 255)) * (1024 * 1024))
        source_id = research.normalized_identity(image)
        bmp = research.bmp_header(1024, 1024) + bytes((3, 2, 1, 255)) * (1024 * 1024)
        shared_bitmap = big / "bounded-source.bmp"
        shared_bitmap.write_bytes(bmp)
        big_plan = copy.deepcopy(research.parse_json((parents / "campaign.plan.json").read_bytes()))
        big_plan["width"] = big_plan["height"] = 1024
        for name in sorted({item[1] for item in module.CATALOGUE}):
            directory = big / name
            (directory / "sources").mkdir(parents=True)
            destination = directory / "sources" / (source_id + ".bmp")
            try:
                os.link(shared_bitmap, destination)
            except OSError:
                shutil.copyfile(shared_bitmap, destination)
            score = research.parse_json((parents / name / "piece.fmscore").read_bytes())
            score["sources"] = [{"identity": source_id, "width": 1024, "height": 1024}]
            raw = research.compact(score) + b"\n"
            (directory / "piece.fmscore").write_bytes(raw)
            sid = research.sha(b"FAULTMINE-SCORE-v1\n" + raw)
            declaration = next(item for item in big_plan["works"] if item["directory"] == name)
            declaration["score_identity"], declaration["ordered_source_identities"] = sid, [source_id]
            proof_path = parents / name / "piece.trajectory.json"
            if proof_path.exists():
                proof = research.parse_json(proof_path.read_bytes()); proof["score_identity"] = sid
                proof_bytes = research.compact(proof) + b"\n"
                (directory / "piece.trajectory.json").write_bytes(proof_bytes)
                declaration["trajectory_identity"] = research.sha(b"FAULTMINE-SCORE-TRAJECTORY-v1\n" + proof_bytes)
        write_json(big / "campaign.plan.json", big_plan, module)
        large_photo = big / "01-vault-ignition" / "sources" / (source_id + ".bmp")
        bounded_out = root / "must-not-exist"
        failure = run(command(destination=bounded_out, parent=big, photograph=large_photo), False)
        expect("exceeds" in failure.stderr and not bounded_out.exists(), "global admission fails before creating output")
        del image, bmp
        shutil.rmtree(big)
        first_work = output / module.CATALOGUE[0][0]
        for relative, mutator in (
            ("piece.manual-origin.json", lambda value: value.__setitem__("child_score_identity", "0" * 64)),
            ("exhibition-operation.json", lambda value: value.__setitem__("operator_clocks_rescaled", True)),
            ("frames.json", lambda value: value["frames"].reverse()),
            ("temporal-analysis.json", lambda value: value["analysis"]["frames"][0]["metrics"].__setitem__("motion-energy", 0)),
            ("temporal-analysis.json", lambda value: value["analysis"]["frames"][1]["metrics"].__setitem__("reference-similarity", 123)),
            ("stack.fmproj", lambda value: value["source"].__setitem__("identity", "0" * 64)),
        ):
            path = first_work / relative
            value = research.parse_json(path.read_bytes()); mutator(value)
            with changed(path, research.compact(value) + b"\n"):
                rejected(module, lambda: module.verify_exhibition(output), "independent rejection of altered " + relative)
        path = first_work / "piece.manual-parent-0.fmscore"
        value = research.parse_json(path.read_bytes())
        value["keyframes"][0]["genome"]["operators"][0]["enabled"] = False
        with changed(path, research.compact(value) + b"\n"):
            before = temporal.file_evidence(output)
            run(command(parent=parents, extra=("--verify",)), False)
            expect(temporal.file_evidence(output) == before, "native tampered ancestor rejection is read-only")
        orphan = first_work / "piece.manual-parent-7.fmscore"
        orphan.write_bytes(path.read_bytes())
        try:
            rejected(module, lambda: module.verify_exhibition(output), "orphan ancestor rejected")
        finally:
            orphan.unlink()
        wrong = first_work / "frames" / "frame-999999.bmp"
        wrong.write_bytes(b"extra")
        try:
            rejected(module, lambda: module.verify_exhibition(output), "unlisted frame rejected")
        finally:
            wrong.unlink()
        contact = first_work / "contact-sheet.bmp"
        corrupted = bytearray(contact.read_bytes()); corrupted[-1] ^= 1
        with changed(contact, corrupted):
            rejected(module, lambda: module.verify_exhibition(output), "contact tile must equal its canonical frame")
        missing = first_work / "frames" / "frame-000000.bmp"
        held = root / "missing-frame.bmp"
        missing.rename(held)
        try:
            rejected(module, lambda: module.verify_exhibition(output), "missing exact frame rejected")
        finally:
            held.rename(missing)
        if os.name != "nt":
            link = first_work / "surprise-link"
            link.symlink_to(photo)
            try:
                rejected(module, lambda: module.verify_exhibition(output), "symlink artifact rejected")
            finally:
                link.unlink()
            cancellation = root / "cancelled"
            process = subprocess.Popen([str(item) for item in command(destination=cancellation, parent=parents)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            deadline = time.monotonic() + 10
            while not (cancellation / "exhibition.plan.json").exists() and process.poll() is None and time.monotonic() < deadline:
                time.sleep(0.002)
            process.send_signal(signal.SIGINT)
            stdout, stderr = process.communicate(timeout=30)
            expect(process.returncode == 130 and not (cancellation / "exhibition.json").exists(), "SIGINT stops actual rendering without false completion: " + stdout + stderr)
            expect(not any(cancellation.rglob(".faultmine-writing")) and not any(cancellation.rglob("*.part")), "SIGINT cleans owned output resources")
            run(command(destination=cancellation, parent=parents, extra=("--resume",)))
            expect((cancellation / "exhibition.json").exists(), "SIGINT campaign resumes completely")
        forbidden = output / "forbidden-report.json"
        run([sys.executable, args.verifier, output, "--report", forbidden], False)
        expect(not forbidden.exists(), "report cannot enter immutable exhibition")
        for extra in (("--stop-after", "0"), ("--verify", "--stop-after", "1"), ("--resume", "--verify"), ("--photo", str(photo))):
            run(command(parent=parents, extra=extra), False)
        return checked


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exhibition", required=True, type=Path)
    parser.add_argument("--temporal", required=True, type=Path)
    parser.add_argument("--score", type=Path)
    parser.add_argument("--verifier", type=Path, default=Path(__file__).resolve().parents[1] / "scripts" / "verify-temporal-exhibition.py")
    parser.add_argument("--report", type=Path)
    args = parser.parse_args(argv)
    for name in ("exhibition", "temporal", "score", "verifier"):
        value = getattr(args, name)
        if value is not None:
            setattr(args, name, value.resolve(strict=True))
    spec = importlib.util.spec_from_file_location("faultmine_exhibition_tested", args.verifier)
    module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
    started = time.monotonic()
    result = tests(args, module)
    report = {"format": "faultmine-temporal-exhibition-tests", "version": 1, "passed": True,
              "checks": checks, "commands": commands, "frames_independently_checked": result["frames"],
              "metrics_per_frame": result["metrics_per_frame"], "native_read_only_replay": result["native_fresh_replay"]["performed"],
              "elapsed_seconds": round(time.monotonic() - started, 6)}
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"PASS: {checks} checks / {len(commands)} commands / {report['elapsed_seconds']:.6f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
