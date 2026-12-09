#!/usr/bin/env python3
"""Analytical and corruption tests for verify-temporal-review.py."""
from __future__ import annotations
import argparse
import importlib.util
import json
from pathlib import Path, PurePosixPath, PureWindowsPath
import subprocess
import sys
import tempfile
import time

checks = 0


def expect(condition, message):
    global checks
    checks += 1
    if not condition:
        raise AssertionError(message)


def load_verifier(path):
    spec = importlib.util.spec_from_file_location("faultmine_temporal_verifier_tested", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def rejected(module, action, message):
    try:
        action()
    except (module.ReviewError, KeyError, TypeError, ValueError, OSError, IndexError):
        expect(True, message)
        return
    expect(False, message)


def grey(values, alpha):
    return len(values), 1, bytes(channel for value in values for channel in (value, value, value, alpha))


def analytic_tests(module):
    # The same path set must hash in UTF-8 byte order on Windows and POSIX.
    # OPEN-SCORE.html versus campaign.json reproduces the actual case-fold bug;
    # no case-colliding filenames are needed on case-insensitive filesystems.
    names = ["OPEN-SCORE.html", "Z.txt", "a.txt", "frames/frame.bmp", "frames.json",
             "nested/OPEN-SCORE.html", "nested/b.txt", "Å.txt"]
    for pure_root in (PurePosixPath("/gallery"), PureWindowsPath("C:/gallery")):
        paths = [pure_root / name for name in reversed(names)]
        ordered = sorted(paths, key=lambda path: module.evidence_path_key(pure_root, path))
        expect([path.relative_to(pure_root).as_posix() for path in ordered] == names,
               "evidence path ordering is explicit relative UTF-8 components on either platform")
    posix_root = PurePosixPath("/gallery")
    expect([path.relative_to(posix_root).as_posix() for path in
            sorted(posix_root / name for name in names)] == names,
           "portable component ordering preserves historical POSIX evidence hashes")
    windows_root = PureWindowsPath("C:/gallery")
    expect([path.relative_to(windows_root).as_posix() for path in
            sorted(windows_root / name for name in names)] != names,
           "regression fixture distinguishes Windows native case-fold ordering")
    import hashlib
    with tempfile.TemporaryDirectory(prefix="faultmine-evidence-order-") as temporary:
        root = Path(temporary)
        expected = hashlib.sha256(b"FAULTMINE-TEMPORAL-EVIDENCE-v1\n")
        total = 0
        for name in names:
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            data = ("body/" + name).encode("utf-8")
            path.write_bytes(data)
            total += len(data)
            expected.update(name.encode("utf-8") + b"\0" + str(len(data)).encode("ascii") +
                            b"\0" + hashlib.sha256(data).hexdigest().encode("ascii") + b"\n")
        evidence, _ = module.file_evidence(root)
        expect(evidence == {"sha256": expected.hexdigest(), "file_count": len(names), "stored_bytes": total},
               "real file evidence matches independently ordered byte manifest")
    spec = {"change_threshold": 8, "edge_threshold": 16, "recurrence_lag": 2, "phase_threshold": 8192}
    images = [grey([0, 0, 0], 10), grey([100, 0, 0], 20),
              grey([100, 100, 0], 20), grey([0, 0, 0], 10)]
    # In metric order: motion, changed, damage, persistence, propagation,
    # recovery, recurrence, drift, edge survival, instability, similarity,
    # alpha motion, phase delta. These fractions are hand-calculated.
    expected = [
        [None, None, 0, None, None, None, None, 0, None, None, 65535, None, None],
        [8567, 21845, 21845, None, None, None, None, 8567, None, None, 56968, 2570, 21845],
        [8567, 21845, 43690, 65535, 65535, 0, 48402, 17133, None, 0, 48402, 0, 21845],
        [17133, 43690, 0, 0, None, 65535, 56968, 0, None, 8566, 65535, 2570, 43690],
    ]
    backends = ["python"]
    if importlib.util.find_spec("numpy") is not None:
        backends.append("numpy")
    for backend in backends:
        replay = module.MetricReplay(3, 1, spec, backend)
        for frame, image in enumerate(images):
            values, event = replay.observe(image)
            expect(list(values.values()) == expected[frame], f"{backend} analytical metrics at frame {frame}")
            expect(event == (frame != 0), f"{backend} exact phase event threshold")
        edge_replay = module.MetricReplay(3, 1, spec, backend)
        values, _ = edge_replay.observe(grey([0, 255, 0], 255))
        expect(values["structural-survival"] == 65535, "initial edges fully survive")
        values, _ = edge_replay.observe(grey([0, 128, 0], 255))
        expect(values["structural-survival"] == 32896, "edge energy uses signed contrast and exact scaling")
        values, _ = edge_replay.observe(grey([255, 0, 255], 255))
        expect(values["structural-survival"] == 0, "reversed edge polarity does not survive")
    if len(backends) == 2:
        import random
        rng = random.Random(1729)
        first = module.MetricReplay(17, 9, spec, "python")
        second = module.MetricReplay(17, 9, spec, "numpy")
        for _ in range(11):
            image = (17, 9, bytes(rng.randrange(256) for _ in range(17 * 9 * 4)))
            expect(first.observe(image) == second.observe(image), "NumPy and scalar reference agree on arbitrary RGBA/alpha")
        # Damage occupancy rounds to zero at this extent, while one actual
        # damaged pixel still makes persistence/recovery available.
        replay = module.MetricReplay(384, 384, spec, "numpy")
        empty = bytes(384 * 384 * 4)
        changed = bytearray(empty)
        changed[0] = 8
        replay.observe((384, 384, empty))
        values, _ = replay.observe((384, 384, bytes(changed)))
        expect(values["damage-occupancy"] == 0, "tiny occupied fraction can round to zero")
        values, _ = replay.observe((384, 384, bytes(changed)))
        expect(values["persistence"] == 65535 and values["recovery"] == 0,
               "availability comes from real pixel counts, not rounded descriptors")
    source_answers = {"vault": (27, 28, 47, 255), "terraced-city": (9, 17, 29, 255),
                      "tidal-contours": (230, 218, 173, 255), "woven-garden": (189, 86, 53, 255),
                      "spectral-ramp": (9, 17, 29, 255)}
    for family, answer in source_answers.items():
        recipe = {"format": "faultmine-temporal-study-source", "version": 1, "family": family,
                  "width": 1, "height": 1, "seed": "0000000000000000"}
        expect(module.generated_temporal_source(recipe) == (1, 1, bytes(answer)), "analytical source pixel " + family)
    rejected(module, lambda: module.research.parse_json(b'{"width":1,"width":2}'), "duplicate JSON key rejected")
    rejected(module, lambda: module.research.parse_json(b'{"value":NaN}'), "nonfinite JSON rejected")
    rejected(module, lambda: module.integer(True, 0, 1), "Boolean cannot masquerade as integer")
    return backends


def fixture_tests(module, native, verifier_path):
    with tempfile.TemporaryDirectory(prefix="faultmine-temporal-verifier-雪-") as temporary:
        root = Path(temporary)
        campaign = root / "original"
        command = [str(native.resolve()), "--out", str(campaign), "--count", "20", "--frames", "12",
                   "--width", "40", "--height", "32", "--seed", str((1 << 64) - 1)]
        created = subprocess.run(command, capture_output=True, text=True, timeout=180)
        expect(created.returncode == 0, "fresh small full-catalogue fixture renders: " + created.stderr)
        report = module.verify_temporal(campaign)
        expect(report["frames_verified"] == 240 and report["temporal_metric_values_checked"] == 3120,
               "all five source families and all 20 trajectories verify independently")
        before, stamps = module.file_evidence(campaign)
        module.verify_temporal(campaign)
        after, after_stamps = module.file_evidence(campaign)
        expect(before == after and stamps == after_stamps, "Python verification is byte/mtime read-only")
        plan = json.loads((campaign / "campaign.plan.json").read_text())
        first = campaign / plan["works"][0]["directory"]

        def corrupt(relative, mutation, message):
            path = campaign / relative
            original = path.read_bytes()
            try:
                path.write_bytes(mutation(original))
                rejected(module, lambda: module.verify_temporal(campaign), message)
            finally:
                path.write_bytes(original)

        def json_change(function):
            def change(data):
                value = json.loads(data)
                function(value)
                return module.research.compact(value) + b"\n"
            return change

        corrupt("campaign.plan.json", json_change(lambda value: value.update(extra=True)), "unknown root plan field rejected")
        corrupt("campaign.plan.json", json_change(lambda value: value.update(count=True)), "Boolean campaign count rejected")
        corrupt("campaign.plan.json", lambda data: data.replace(b'"count":20', b'"count":20,"count":20'), "duplicate root field rejected")
        source_id = plan["works"][0]["ordered_source_identities"][0]
        corrupt(first.name + f"/sources/{source_id}.bmp",
                lambda data: data[:122] + bytes((data[122] ^ 1,)) + data[123:], "changed source pixels rejected")
        corrupt(first.name + "/study-source-recipes.json",
                json_change(lambda value: value["origins"][0]["recipe"].update(seed="0000000000000000")),
                "altered source recipe rejected")
        corrupt(first.name + "/frames.json",
                json_change(lambda value: value["frames"].reverse()), "frame ordering tamper rejected")
        corrupt(first.name + "/frames/frame-000001.receipt.json",
                json_change(lambda value: value.update(genome_identity="0" * 64)), "standalone receipt tamper rejected")
        corrupt(first.name + "/frames/frame-000001.receipt.json",
                json_change(lambda value: value.update(policy_version=True)), "Boolean receipt policy cannot masquerade as one")
        corrupt(first.name + "/study-source-recipes.json",
                json_change(lambda value: value["origins"][0]["recipe"].update(version=True)),
                "Boolean recipe version cannot masquerade as one")
        corrupt(first.name + "/stack.fmproj",
                json_change(lambda value: value["session"].update(proxy_method_version=True)),
                "Boolean project method cannot masquerade as one")
        corrupt(first.name + "/stack.fmproj",
                json_change(lambda value: value["genome"]["operators"][0]["parameters"]["field_phase"].update(value=False)),
                "Boolean project gene cannot masquerade as unsigned zero")

        corrupt(first.name + "/contact-sheet.bmp",
                lambda data: data[:-1] + bytes((data[-1] ^ 1,)), "contact-sheet pixel tamper rejected")
        corrupt(first.name + "/stack.fmproj",
                json_change(lambda value: value["lineage"]["specimens"][0]["derivation"].update(parents=["0" * 64])),
                "invented project parent rejected")

        def coherent_metric_forgery(value):
            analysis = value["analysis"]
            record = analysis["frames"][1]["metrics"]
            record["motion-energy"] = (record["motion-energy"] + 1) % 65536
            values = [frame["metrics"]["motion-energy"] for frame in analysis["frames"]
                      if frame["metrics"]["motion-energy"] is not None]
            analysis["summary"]["motion-energy"] = {
                "samples": len(values), "mean": (sum(values) + len(values) // 2) // len(values),
                "minimum": min(values), "maximum": max(values)}
        corrupt(first.name + "/temporal-analysis.json", json_change(coherent_metric_forgery),
                "self-consistent forged metric and summary rejected by full-frame recomputation")
        corrupt(first.name + "/temporal-analysis.json",
                json_change(lambda value: value["analysis"]["frames"][0]["metrics"].update({"motion-energy": 0})),
                "unavailable initial motion cannot be changed to zero")
        corrupt(first.name + "/temporal-analysis.json",
                json_change(lambda value: value["analysis"]["memory"].update(peak_bytes=1)),
                "underreported analysis memory rejected")
        corrupt(first.name + "/temporal-analysis.json",
                json_change(lambda value: value.update(score_identity="f" * 64)), "analysis bound to another score rejected")
        missing = first / "frames/frame-000000.bmp"
        saved = missing.read_bytes()
        try:
            missing.unlink()
            rejected(module, lambda: module.verify_temporal(campaign), "missing canonical frame rejected")
        finally:
            missing.write_bytes(saved)
        surprise = first / "unlisted.json"
        try:
            surprise.write_text("{}")
            rejected(module, lambda: module.verify_temporal(campaign), "unlisted evidence file rejected")
        finally:
            surprise.unlink()

        # Rebind every trajectory container hash after changing ordered parents:
        # the semantic order check, rather than only a byte checksum, must fail.
        morph_dir = campaign / plan["works"][12]["directory"]
        paths = [morph_dir / "piece.trajectory.json", campaign / "campaign.plan.json",
                 morph_dir / "render.plan.json", morph_dir / "frames.json"]
        originals = [path.read_bytes() for path in paths]
        try:
            trajectory = json.loads(originals[0])
            trajectory["ordered_parents"].reverse()
            data = module.research.compact(trajectory) + b"\n"
            changed_id = module.research.sha(b"FAULTMINE-SCORE-TRAJECTORY-v1\n" + data)
            paths[0].write_bytes(data)
            changed_plan = json.loads(originals[1])
            changed_plan["works"][12]["trajectory_identity"] = changed_id
            paths[1].write_bytes(module.research.compact(changed_plan) + b"\n")
            render = json.loads(originals[2]); render["trajectory_identity"] = changed_id
            paths[2].write_bytes(module.research.compact(render) + b"\n")
            manifest = json.loads(originals[3]); manifest["trajectory"]["identity"] = changed_id
            paths[3].write_bytes(module.research.compact(manifest) + b"\n")
            rejected(module, lambda: module.verify_temporal(campaign), "coherently rehashed reordered parents rejected")
        finally:
            for path, data in zip(paths, originals):
                path.write_bytes(data)
        forbidden_report = campaign / "report.json"
        response = subprocess.run([sys.executable, str(verifier_path), str(campaign), "--report", str(forbidden_report)],
                                  capture_output=True, text=True, timeout=30)
        expect(response.returncode != 0 and not forbidden_report.exists(), "report cannot mutate its own evidence bundle")
        relocated = root / "relocated-再検証"
        campaign.rename(relocated)
        relocated_report = module.verify_temporal(relocated, native=native, timeout=180)
        expect(relocated_report["fresh_cpu_replay"] and relocated_report["native_bundle_unchanged"],
               "Unicode relocation verifies and optional native route remains read-only")
        return {"frames": 240, "works": 20, "relocated_native_replay": True}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verifier", type=Path, default=Path(__file__).resolve().parents[1] / "scripts/verify-temporal-review.py")
    parser.add_argument("--temporal", type=Path)
    parser.add_argument("--report", type=Path)
    options = parser.parse_args(argv)
    start = time.monotonic()
    module = load_verifier(options.verifier.resolve())
    backends = analytic_tests(module)
    fixture = fixture_tests(module, options.temporal, options.verifier.resolve()) if options.temporal else None
    result = {"status": "PASS", "checks": checks, "metric_backends": backends,
              "native_fixture": fixture, "seconds": round(time.monotonic() - start, 6)}
    text = json.dumps(result, indent=2) + "\n"
    if options.report:
        options.report.parent.mkdir(parents=True, exist_ok=True)
        options.report.write_text(text, encoding="utf-8")
    print(text, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
