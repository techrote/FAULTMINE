#!/usr/bin/env python3
"""Reproduce the bounded NASA temporal search and two explicitly selected morphs.

Uses shipped FAULTMINE-explore/score executables; changes no engine semantics.
The intentionally retained archive-range negative and counter-directional
artistic choices are part of the receipt. Exact CPU exports remain authoritative.
"""
from __future__ import annotations
import argparse
import copy
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import time

# Verification must not create adjacent bytecode caches when installed inside
# a package tree that the caller asks us to inspect read-only.
sys.dont_write_bytecode = True
READ_ONLY_REQUESTED = False

SPEC = importlib.util.spec_from_file_location("temporal_reference", Path(__file__).with_name("verify-temporal-review.py"))
temporal = importlib.util.module_from_spec(SPEC); SPEC.loader.exec_module(temporal)
research = temporal.research
MIB = 1024 * 1024
SOURCE_ID = "0dfddb8f2ad35e5a0d8b5983363fa21e939a8730663b1209e4388a27e4f971a0"
SOURCE_FILE = "30ccd41fb61d2244c2a4c62559bcfcda8dc526ac0ab958c23b8649feab291356"
ANCHOR = "dbaeb0bf65b9a56b3bd3549c10c9879074de9d6973a3ca2cb08124540465b932"
ORIGIN_SCORE = "c22c3607d3b9ea636481b95d1bc231be67eade1a20e05eeace97406c148efb9b"
CAMPAIGN = "d4a11e3945033f39358eaf0b65dcefcdce7c918406779a88ebb99067098a9be6"
CORRECTED = "d57d45e21158c8126c251616475aa7e1881a2a2983d3cd59f1c41624f288bb2e"
STRUCTURAL = "d1f9dfa2aeaecf95d9cdc9689769fab6"
TEMPORAL = "493c5921ea89d0763e88de7c897a9ca9"
LOCKS = ("clock_frames", "seed_mode", "seed_radius", "seed_threshold", "seed_x_256", "seed_y_256")
PARENTS = {8203: "405a4e6273db298a90849796f425718fcf552beced716937b623c1d685315109",
           8212: "d7530f7ca9cb0efb8324221fa0bb4908d4e375aa8d433673fc698387bdb05613",
           8213: "33f380aa590539fd1d08d92ac75665ca438c6b19e1095ffcfda59ec721dbab1e"}
SELECTION = (
    ("01-bitplane-threshold-morph", 8203, 8212, "xor_mask64->63", "A one-step mask boundary changes texture and the Earth echo while preserving seed, active duration and structure. Counter-directional artistic retention."),
    ("02-boundary-clamp-morph", 8203, 8213, "boundary wrap->clamp", "The bounded triangular footprint and striped Earth echo survive at tick95. Counter-directional artistic retention."),
)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def encoded(value):
    return research.compact(value) + b"\n"


def fixed(path, data):
    if path.exists():
        research.require(path.is_file() and not path.is_symlink() and path.read_bytes() == data, "Immutable reproduction input/output differs: " + str(path))
    else:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def size(root):
    total = 0
    for path in root.rglob("*"):
        research.require(not path.is_symlink(), "Reproduction contains a symlink")
        if path.is_file():
            total += path.stat().st_size
    research.require(total <= 150 * MIB, "Reproduction exceeds its 150 MiB total stored-output ceiling")
    return total


def run(root, label, command):
    attempts = root / "attempts"; attempts.mkdir(exist_ok=True)
    path = attempts / f"{len(list(attempts.glob('*.json'))):03d}-{label}.json"
    record = {"format": "faultmine-temporal-exploration-attempt", "version": 1, "label": label,
              "started_utc": datetime.now(timezone.utc).isoformat(), "command": [str(item) for item in command], "status": "running"}
    path.write_bytes(encoded(record))
    started = time.monotonic()
    result = subprocess.run([str(item) for item in command], capture_output=True, text=True, encoding="utf-8", timeout=1800)
    record.update(status="finished", returncode=result.returncode, elapsed_seconds=time.monotonic() - started,
                  stdout=result.stdout, stderr=result.stderr)
    path.write_bytes(encoded(record))
    print(label + ": " + str(result.returncode) + " / " + f"{record['elapsed_seconds']:.6f}s", flush=True)
    if result.stdout:
        print(result.stdout.strip(), flush=True)
    research.require(result.returncode == 0, label + " failed: " + result.stderr)
    size(root)
    return record


def executable(tools, name):
    path = tools / name
    if not path.exists():
        path = tools / (name + ".exe")
    research.require(path.is_file(), "Missing shipped executable: " + str(path))
    return path.resolve()


def lock_arguments():
    result = ["--lock-operator", STRUCTURAL]
    for name in LOCKS:
        result += ["--lock-parameter", TEMPORAL + ":" + name]
    return result


def resource_arguments():
    return ["--workers", "1", "--memory-mib", "128", "--max-output-mib", "48", "--max-work-mpix", "512"]


def search_command(explore, root, directory, x_max):
    return [explore, "start", "--out", directory, "--source", root / "inputs" / "source.bmp", "--genome", root / "inputs" / "anchor.fmgenome",
            "--count", "24", "--epoch", "8", "--family", "temporal", "--radius", "low", "--fixed-radius", "--seed", "2026120902",
            "--first-ordinal", "8192", "--anchor-refresh", "8", "--frame", "95", "--reference-frame", "63", "--intent", "directional",
            "--direction-axis", "temporal-change", "--direction", "up", "--minimum-progress", "64", "--constraint", "brightness:2000:30000",
            "--x-axis", "temporal-change", "--y-axis", "edge-energy", "--x-min", "0", "--x-max", str(x_max), "--y-min", "0", "--y-max", "16384",
            "--bins", "8", *resource_arguments(), *lock_arguments()]


def attempted_cost(root):
    counts = {"search_sweeps": 0, "search_verification_sweeps": 0, "morph_exports": 0, "morph_verifications": 0}
    seconds, rejected = 0.0, []
    for path in sorted((root / "attempts").glob("*.json")):
        record = research.parse_json(path.read_bytes())
        seconds += record.get("elapsed_seconds", 0.0)
        command = record.get("command", [])
        if record.get("returncode", 0) != 0 or record.get("status") == "failed":
            rejected.append(path.name)
        if record.get("returncode") != 0 or len(command) < 2:
            continue
        executable_name = Path(command[0]).stem
        if executable_name == "FAULTMINE-explore":
            counts["search_verification_sweeps" if command[1] == "verify" else "search_sweeps"] += 1
        elif executable_name == "FAULTMINE-score" and command[1] == "render":
            counts["morph_verifications" if "--verify" in command else "morph_exports"] += 1
    historical = root / "previous-search-observed.json"
    if historical.exists():
        previous = research.parse_json(historical.read_bytes())
        research.require(previous["campaign_identity"] == CAMPAIGN and previous["returncode"] == 0,
                         "Historical observed attempt is not the retained initial search")
        counts["search_sweeps"] += 1
        seconds += previous["elapsed_seconds"]
    return {**counts, "two_distinct_campaign_planned_visits": 2 * 471859200,
            "all_completed_search_and_replay_visit_bound": (counts["search_sweeps"] + counts["search_verification_sweeps"]) * 471859200,
            "all_completed_morph_render_visit_bound": (counts["morph_exports"] + counts["morph_verifications"]) * 18874368,
            "measured_external_command_seconds_including_historical_search": seconds,
            "rejected_or_failed_attempt_records": rejected,
            "scope": "Counts completed bounded sweeps, including lost-host search/recovery and repeated verification; descriptor/contact processing and host reconnect time are separate."}


def encode_bmp(image):
    width, height, rgba = image
    bgra = bytearray(rgba)
    bgra[0::4], bgra[2::4] = rgba[2::4], rgba[0::4]
    stride = width * 4
    # Canonical BITMAPV4 uses positive height: file rows are bottom-up.
    return research.bmp_header(width, height) + b"".join(
        bgra[row * stride:(row + 1) * stride] for row in reversed(range(height)))


def check_bitmap_encoder():
    image = (2, 2, bytes(range(1, 17)))
    encoded_image = encode_bmp(image)
    research.require(encoded_image[122:] == bytes((11, 10, 9, 12, 15, 14, 13, 16,
                                                  3, 2, 1, 4, 7, 6, 5, 8)),
                     "Canonical bottom-up BGRA encoder analytical vector failed")
    research.require(research.decode_bmp(encoded_image) == image,
                     "Canonical bitmap encoder disagrees with independent decoder")


def postprocess(root, directory):
    started = time.monotonic()
    package = research.Package(directory)
    score = package.json("piece.fmscore")
    manifest = package.json("frames.json")
    count, width, height = 96, 384, 256
    spec = {"change_threshold": 8, "edge_threshold": 16, "recurrence_lag": 4, "phase_threshold": 8192}
    replay = temporal.MetricReplay(width, height, spec, "auto")
    records, samples = [], {name: [] for name in temporal.METRICS}
    contact = bytearray(width * 3 * height * 4 * 4)
    keys = [i * (count - 1) // 11 for i in range(12)]
    events = 0
    for frame in range(count):
        image = package.image(f"frames/frame-{frame:06d}.bmp")
        metrics, event = replay.observe(image)
        identity = research.normalized_identity(image)
        research.require(identity == manifest["frames"][frame]["receipt"]["output_identity"], "Analysis frame differs from canonical receipt")
        records.append({"frame": frame, "output_identity": identity, "metrics": metrics, "phase_event": event})
        events += event
        for name, value in metrics.items():
            if value is not None:
                samples[name].append(value)
        for key, selected in enumerate(keys):
            if frame == selected:
                x, y = key % 3 * width, key // 3 * height
                for row in range(height):
                    source = row * width * 4; target = ((y + row) * width * 3 + x) * 4
                    contact[target:target + width * 4] = image[2][source:source + width * 4]
        if frame == count * 5 // 8:
            fixed(directory / "cover.bmp", encode_bmp(image))
    summary = {name: {"samples": len(values), "mean": (sum(values) + len(values) // 2) // len(values) if values else None,
                      "minimum": min(values) if values else None, "maximum": max(values) if values else None}
               for name, values in samples.items()}
    memory = temporal.analysis_memory(width, height, count, 4, 64 * MIB)
    analysis = {"format": "faultmine-temporal-analysis", "version": 1, "width": width, "height": height,
                "frame_begin": 0, "frame_end_exclusive": count, "reference_frame": 0, "observed_frames": count,
                "complete": True, **spec, "phase_events": events, "memory": memory, "summary": summary, "frames": records}
    fixed(directory / "temporal-analysis.json", encoded({"format": "faultmine-score-temporal-analysis", "version": 1,
          "score_identity": manifest["score_identity"], "analysis": analysis}))
    fixed(directory / "analysis-provenance.json", encoded({"format": "faultmine-analysis-implementation", "version": 1,
          "implementation": "independent Python integer reference", "canonical_pixel_authority": "CPU score exporter",
          "memory_report": "TemporalAnalysis v1 C++ admission-model estimate; not measured Python process RSS",
          "python_postprocess_reserve_bytes": 256 * MIB}))
    fixed(directory / "contact-sheet.bmp", encode_bmp((width * 3, height * 4, bytes(contact))))
    fixed(directory / "contact-sheet.json", encoded({"contact_sheet_version": 1, "columns": 3, "rows": 4, "frames": keys}))
    for index, key in enumerate(score["keyframes"]):
        fixed(directory / f"key-{index:02d}.fmgenome", research.canonical_genome(key["genome"]))
    selected = next(item for item in SELECTION if item[0] == directory.name)
    project = research.parse_json((root / "campaign" / "specimens" / f"{selected[1]:08d}.fmproj").read_bytes())
    project["source"]["path"] = "sources/" + SOURCE_ID + ".bmp"
    fixed(directory / "stack.fmproj", encoded(project))
    temporal.verify_project(package, score)
    temporal.verify_contact_assets(package, width, height, count)
    check = temporal.verify_analysis(package, manifest["score_identity"], width, height, count,
                                    [entry["receipt"]["output_identity"] for entry in manifest["frames"]], "auto")
    return {"seconds": time.monotonic() - started, "backend": replay.backend, "frames": count, "analysis": check}


def snapshot_tree(root):
    """Run-local witness of every entry, byte, file/directory mtime and identity."""
    research.require(root.is_dir() and not root.is_symlink(), "Verification root must be a real directory")
    paths = [root, *root.rglob("*")]
    research.require(len(paths) <= 8192, "Verification root exceeds 8192 entries")
    result, total = {}, 0
    for path in sorted(paths, key=lambda item: temporal.evidence_path_key(root, item)):
        research.require(not path.is_symlink(), "Verification root contains a symlink")
        before = path.stat()
        directory = stat.S_ISDIR(before.st_mode)
        research.require(directory or stat.S_ISREG(before.st_mode), "Verification root contains a special file")
        record = {"kind": "directory" if directory else "file", "mtime_ns": before.st_mtime_ns,
                  "size": before.st_size, "device": before.st_dev, "inode": before.st_ino,
                  "mode": stat.S_IMODE(before.st_mode)}
        if not directory:
            total += before.st_size
            research.require(total <= 150 * MIB, "Verification root exceeds 150 MiB")
            with path.open("rb") as handle:
                digest = hashlib.sha256()
                for chunk in iter(lambda: handle.read(MIB), b""):
                    digest.update(chunk)
                record["sha256"] = digest.hexdigest()
            after = path.stat()
            research.require((before.st_size, before.st_mtime_ns, before.st_dev, before.st_ino) ==
                             (after.st_size, after.st_mtime_ns, after.st_dev, after.st_ino),
                             "Input changed while taking read-only snapshot")
        result[path.relative_to(root).as_posix()] = record
    return result


def read_only_command(label, command, records):
    record = {"label": label, "command": [str(item) for item in command],
              "started_utc": datetime.now(timezone.utc).isoformat(), "status": "running"}
    records.append(record)
    started = time.monotonic()
    try:
        process = subprocess.run(record["command"], capture_output=True, text=True, encoding="utf-8", timeout=1800)
        record.update(status="finished", returncode=process.returncode,
                      stdout=process.stdout, stderr=process.stderr)
    except Exception as error:
        record.update(status="failed", error_type=type(error).__name__, error=str(error))
        raise
    finally:
        record["elapsed_seconds"] = time.monotonic() - started
    research.require(process.returncode == 0, label + " failed: " + process.stderr)


def external_report(path, data, root):
    """Publish outside root atomically, without following an existing hardlink."""
    destination = path.resolve()
    research.require(not destination.is_relative_to(root), "Verification report must be outside the supplied root")
    destination.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary = tempfile.mkstemp(prefix=".faultmine-report-", dir=destination.parent)
    try:
        with os.fdopen(descriptor, "wb") as handle:
            handle.write(data)
        os.replace(temporary, destination)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)


def reproduction_plan():
    return {"format": "faultmine-temporal-exploration-reproduction", "version": 1,
            "source_identity": SOURCE_ID, "source_file_sha256": SOURCE_FILE, "anchor_genome_identity": ANCHOR,
            "expected_campaign_identity": CAMPAIGN, "candidate_count": 24, "seed": 2026120902, "first_ordinal": 8192,
            "frame": 95, "reference_frame": 63, "pixel_operator_visit_bound": 471859200,
            "search_worker_admission_bytes": 32899072, "search_memory_limit_bytes": 128 * MIB,
            "python_postprocess_reserve_bytes": 256 * MIB, "total_stored_output_limit_bytes": 150 * MIB,
            "selection": [{"directory": name, "ordered_parent_ordinals": [first, second],
                           "ordered_parent_genome_identities": [PARENTS[first], PARENTS[second]], "changed_gene": gene, "reason": reason}
                          for name, first, second, gene, reason in SELECTION],
            "negative_evidence": "Archive temporal-change range0..8192 is narrower than observed values around28000; preserve0/64 occupancy. Selected endpoints are counter-directional artistic choices."}


def verify_retained_origin(root):
    """Bind the actual base-score provenance without requiring old export frames."""
    package = research.Package(root / "origin")
    temporal.strict_entries(package.root, ("piece.fmscore", "anchor-selection.json"), ("sources",))
    raw = package.read("piece.fmscore")
    score = research.parse_json(raw)
    identity = sha(b"FAULTMINE-SCORE-v1\n" + raw)
    research.require(identity == ORIGIN_SCORE, "Pinned procedural origin score differs")
    research.require(raw == encoded(score), "Origin score is not canonical")
    source_ids = []
    for source in score["sources"]:
        image = package.image("sources/" + source["identity"] + ".bmp")
        research.require(image[:2] == (source["width"], source["height"]) and
                         research.normalized_identity(image) == source["identity"], "Origin source normalized identity differs")
        source_ids.append(source["identity"])
    temporal.strict_entries(package.root / "sources", [identity + ".bmp" for identity in source_ids])
    matches = []
    for index, key in enumerate(score["keyframes"]):
        research.require(sha(research.canonical_genome(key["genome"])) == key["genome_identity"], "Origin key genome identity differs")
        if key["genome_identity"] == ANCHOR:
            matches.append(index)
    research.require(matches == [2], "Pinned origin anchor placement differs")
    expected = {"score_identity": identity, "key_indices": matches,
                "key_frames": [score["keyframes"][index]["frame"] for index in matches],
                "genome_identity": ANCHOR,
                "history": "fresh constant-stack replay from tick0, not the original score state"}
    research.require(package.read("anchor-selection.json") == encoded(expected), "Origin anchor-selection binding differs")
    return {"score_identity": identity, "ordered_source_identities": source_ids,
            "anchor_key_indices": matches, "anchor_key_frames": expected["key_frames"],
            "manual_origin": False, "typed_trajectory": False,
            "scope": "Exact retained edition-2 procedural base score and normalized source bank; no original frame-cache replay. The NASA source is a separate fresh-history restaging."}


def verify_read_only(args):
    started = time.monotonic()
    root = args.out.resolve()
    report = {"format": "faultmine-temporal-exploration-read-only-verification", "version": 1,
              "passed": False, "root": str(root), "native_commands": [], "root_unchanged": None}
    before = None
    try:
        research.require(not args.out.is_symlink(), "Verification root must not be a symlink")
        research.require(not any((args.source, args.anchor, args.origin_score, args.observed_attempt)),
                         "Read-only verify uses retained inputs; authoring input options are not accepted")
        if args.report:
            research.require(not args.report.resolve().is_relative_to(root), "Verification report must be outside the supplied root")
        before = snapshot_tree(root)
        # Admit all editable/measurement files before any native replay. Missing
        # assets are failures, never requests to reconstruct or write them.
        package = research.Package(root)
        research.require(package.read("reproduction.plan.json") == encoded(reproduction_plan()), "Immutable reproduction plan differs")
        research.require(sha(package.read("inputs/source.bmp")) == SOURCE_FILE and
                         research.normalized_identity(package.image("inputs/source.bmp")) == SOURCE_ID, "Pinned source differs")
        research.require(sha(package.read("inputs/anchor.fmgenome")) == ANCHOR, "Retained anchor differs")
        package.path("exploration.receipt.json")
        report["origin"] = verify_retained_origin(root)
        source_scores = {}
        for name, first, second, _, _ in SELECTION:
            local = research.Package(root / name)
            score = local.json("piece.fmscore")
            research.require(score["frame_count"] == 96 and [key["frame"] for key in score["keyframes"]] == [0, 12, 24, 48, 72, 95], "Retained morph duration/key placement differs")
            research.require(score["sources"] == [{"identity": SOURCE_ID, "width": 384, "height": 256}], "Retained morph source differs")
            for index, key in enumerate(score["keyframes"]):
                research.require(local.read(f"key-{index:02d}.fmgenome") == research.canonical_genome(key["genome"]), "Missing or changed editable key genome")
            for filename in ("cover.bmp", "contact-sheet.bmp", "contact-sheet.json", "temporal-analysis.json", "analysis-provenance.json", "stack.fmproj", "frames.json", "render.plan.json", "OPEN-SCORE.html"):
                local.path(filename)
            proof = local.json("piece.trajectory.json")
            research.require([parent["genome_identity"] for parent in proof["ordered_parents"]] == [PARENTS[first], PARENTS[second]], "Ordered morph parents differ")
            source_scores[name] = score
        explore = executable(args.tools.resolve(strict=True), "FAULTMINE-explore")
        score_tool = executable(args.tools.resolve(strict=True), "FAULTMINE-score")
        report["executables"] = {"FAULTMINE-explore": sha(explore.read_bytes()), "FAULTMINE-score": sha(score_tool.read_bytes())}
        campaigns = []
        for name, expected_identity, cells in (("campaign", CAMPAIGN, 0), ("campaign-corrected-map", CORRECTED, 1)):
            directory = root / name
            manifest = research.parse_json((directory / "campaign.json").read_bytes())
            research.require(manifest["campaign_identity"] == expected_identity and manifest["complete"], "Campaign identity/completion differs")
            for ordinal, expected in PARENTS.items():
                research.require(sha((directory / "specimens" / f"{ordinal:08d}.genome.json").read_bytes()) == expected, "Retained parent genome differs")
            read_only_command(name + "-fresh-replay", [explore, "verify", "--out", directory, *resource_arguments()], report["native_commands"])
            inspected = research.verify_review(directory, "campaign")
            research.require(inspected["occupied_cells"] == cells, "Recorded archive occupancy differs")
            inspected.update(fresh_cpu_replay=True, evidence=temporal.file_evidence(directory)[0])
            campaigns.append(inspected)
        request = copy.deepcopy(research.parse_json((root / "campaign" / "campaign.plan.json").read_bytes())["payload"]["request"])
        request["grid"]["x_max"] = 65535
        research.require(request == research.parse_json((root / "campaign-corrected-map" / "campaign.plan.json").read_bytes())["payload"]["request"], "Correction changed additional request fields")
        same = all((root / "campaign" / "specimens" / f"{n:08d}.genome.json").read_bytes() ==
                   (root / "campaign-corrected-map" / "specimens" / f"{n:08d}.genome.json").read_bytes() for n in range(8192, 8216))
        correction = {"original_campaign_identity": CAMPAIGN, "corrected_campaign_identity": CORRECTED,
                      "changed_field": "grid.x_max", "old_value": 8192, "new_value": 65535,
                      "candidate_genomes_equal": same, "morph_parent_authority": "original campaign retained unchanged",
                      "two_distinct_campaign_pixel_operator_visit_bound": 943718400}
        research.require(package.read("correction.plan.json") == encoded(correction), "Correction receipt differs")
        trajectories = []
        for name, _, _, _, _ in SELECTION:
            directory = root / name
            read_only_command(name + "-fresh-replay", [score_tool, "render", "--score", directory / "piece.fmscore", "--out", directory,
                "--begin", "0", "--end", "96", "--max-output-mib", "64", "--verify"], report["native_commands"])
            inspected = research.verify_review(directory, "score")
            local = research.Package(directory)
            score = source_scores[name]
            derivation = temporal.verify_trajectory_semantics(local, score, {"trajectory_identity": inspected["trajectory"]["identity"]})
            temporal.verify_project(local, score)
            temporal.verify_contact_assets(local, 384, 256, 96)
            measurement = temporal.verify_analysis(local, inspected["identity"], 384, 256, 96, inspected["output_identities"], "auto")
            research.require(local.json("analysis-provenance.json") == {"format": "faultmine-analysis-implementation", "version": 1,
                "implementation": "independent Python integer reference", "canonical_pixel_authority": "CPU score exporter",
                "memory_report": "TemporalAnalysis v1 C++ admission-model estimate; not measured Python process RSS",
                "python_postprocess_reserve_bytes": 256 * MIB}, "Measurement implementation provenance differs")
            trajectories.append({"directory": name, "score": inspected, "ordered_derivation": derivation,
                                 "analysis": measurement, "fresh_cpu_replay": True, "evidence": temporal.file_evidence(directory)[0]})
        report.update(passed=True, campaigns=campaigns, trajectories=trajectories,
                      verification_pixel_operator_visit_bound=2 * 471859200 + 2 * 18874368)
    except Exception as error:
        report.update(passed=False, error_type=type(error).__name__, error=str(error))
    finally:
        if before is not None:
            try:
                after = snapshot_tree(root)
                report["root_unchanged"] = after == before
                report["snapshot_entry_count"] = len(before)
                report["before_snapshot_sha256"] = sha(encoded(before))
                report["after_snapshot_sha256"] = sha(encoded(after))
                report["snapshot_scope"] = "All files and directories: bytes, names, mtimes, modes and file identities; atimes intentionally excluded. Run-local witness, not a cross-platform evidence identity."
                if after != before:
                    report.update(passed=False, error="Read-only verification changed the supplied root")
            except Exception as error:
                report.update(passed=False, root_unchanged=False, snapshot_error=str(error))
    report["elapsed_seconds"] = time.monotonic() - started
    data = json.dumps(report, indent=2, ensure_ascii=False).encode("utf-8") + b"\n"
    if args.report and not args.report.resolve().is_relative_to(root):
        external_report(args.report, data, root)
    print(data.decode("utf-8"), end="", flush=True)
    return 0 if report["passed"] else 2


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tools", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--source", type=Path)
    parser.add_argument("--anchor", type=Path)
    parser.add_argument("--origin-score", type=Path)
    parser.add_argument("--phase", choices=("all", "search", "corrected-map", "promote", "verify"), default="all")
    parser.add_argument("--observed-attempt", type=Path, help="Previously observed lost-host search receipt; retained separately from current executable output")
    parser.add_argument("--source-revision", default="not supplied; exact executable hashes retained")
    parser.add_argument("--report", type=Path, help="Read-only verification report outside --out; otherwise emitted only to stdout")
    args = parser.parse_args(argv)
    global READ_ONLY_REQUESTED
    READ_ONLY_REQUESTED = args.phase == "verify"
    if READ_ONLY_REQUESTED:
        return verify_read_only(args)
    research.require(args.report is None, "--report applies only to read-only --phase verify")
    check_bitmap_encoder()
    root = args.out.resolve(); root.mkdir(parents=True, exist_ok=True)
    if args.observed_attempt:
        fixed(root / "previous-search-observed.json", args.observed_attempt.read_bytes())
    tools = args.tools.resolve(strict=True)
    explore, score_tool = executable(tools, "FAULTMINE-explore"), executable(tools, "FAULTMINE-score")
    if args.source:
        fixed(root / "inputs" / "source.bmp", args.source.read_bytes())
    if args.anchor:
        fixed(root / "inputs" / "anchor.fmgenome", args.anchor.read_bytes())
    source = (root / "inputs" / "source.bmp").read_bytes()
    anchor = (root / "inputs" / "anchor.fmgenome").read_bytes()
    research.require(sha(source) == SOURCE_FILE and research.normalized_identity(research.decode_bmp(source)) == SOURCE_ID, "Pinned canonical NASA source differs")
    research.require(sha(anchor) == ANCHOR, "Retained exhibition/base key02 genome differs")
    if args.origin_score:
        origin = args.origin_score.resolve(strict=True)
        original = research.parse_json(origin.read_bytes())
        matches = [i for i, key in enumerate(original["keyframes"]) if key["genome_identity"] == ANCHOR]
        research.require(matches, "Anchor is absent from supplied original score")
        for path in origin.parent.glob(origin.stem + ".*"):
            if path.is_file():
                fixed(root / "origin" / path.name, path.read_bytes())
        for item in original["sources"]:
            name = item["identity"] + ".bmp"
            fixed(root / "origin" / "sources" / name, (origin.parent / "sources" / name).read_bytes())
        fixed(root / "origin" / "anchor-selection.json", encoded({"score_identity": sha(b"FAULTMINE-SCORE-v1\n" + origin.read_bytes()),
              "key_indices": matches, "key_frames": [original["keyframes"][i]["frame"] for i in matches],
              "genome_identity": ANCHOR, "history": "fresh constant-stack replay from tick0, not the original score state"}))
    verify_retained_origin(root)
    plan = reproduction_plan()
    fixed(root / "reproduction.plan.json", encoded(plan))
    campaign = root / "campaign"
    if args.phase in ("all", "search"):
        if (campaign / "campaign.checkpoint.json").exists():
            command = [explore, "resume", "--out", campaign, *resource_arguments()]
        else:
            command = search_command(explore, root, campaign, 8192)
        run(root, "search", command)
    manifest = research.parse_json((campaign / "campaign.json").read_bytes())
    research.require(manifest["campaign_identity"] == CAMPAIGN and manifest["complete"], "Campaign reproduction identity/completion differs")
    for ordinal, expected in PARENTS.items():
        research.require(sha((campaign / "specimens" / f"{ordinal:08d}.genome.json").read_bytes()) == expected, "Retained ordered parent differs")
    before, snapshot = temporal.file_evidence(campaign)
    run(root, "search-fresh-replay", [explore, "verify", "--out", campaign, *resource_arguments()])
    research.require(temporal.file_evidence(campaign) == (before, snapshot), "Fresh campaign verification changed bytes or mtimes")
    started = time.monotonic()
    independent = research.verify_review(campaign, "campaign")
    independent["elapsed_seconds"] = time.monotonic() - started
    independent.update(fresh_cpu_replay=True, read_only_byte_mtime_check=True)
    (root / "campaign-independent-verification.json").write_bytes(encoded(independent))
    corrected = root / "campaign-corrected-map"
    correction = None
    if args.phase in ("all", "corrected-map"):
        command = ([explore, "resume", "--out", corrected, *resource_arguments()]
                   if (corrected / "campaign.checkpoint.json").exists() else search_command(explore, root, corrected, 65535))
        run(root, "corrected-map-search", command)
    if (corrected / "campaign.json").exists():
        correction_manifest = research.parse_json((corrected / "campaign.json").read_bytes())
        research.require(correction_manifest["campaign_identity"] == CORRECTED and correction_manifest["complete"], "Corrected campaign identity/completion differs")
        original_request = copy.deepcopy(research.parse_json((campaign / "campaign.plan.json").read_bytes())["payload"]["request"])
        corrected_request = research.parse_json((corrected / "campaign.plan.json").read_bytes())["payload"]["request"]
        original_request["grid"]["x_max"] = 65535
        research.require(original_request == corrected_request, "Correction changes more than the declared archive x-range")
        same_genomes = all((campaign / "specimens" / f"{n:08d}.genome.json").read_bytes() ==
                           (corrected / "specimens" / f"{n:08d}.genome.json").read_bytes() for n in range(8192, 8216))
        correction = {"original_campaign_identity": CAMPAIGN, "corrected_campaign_identity": CORRECTED,
                      "changed_field": "grid.x_max", "old_value": 8192, "new_value": 65535,
                      "candidate_genomes_equal": same_genomes, "morph_parent_authority": "original campaign retained unchanged",
                      "two_distinct_campaign_pixel_operator_visit_bound": 943718400}
        fixed(root / "correction.plan.json", encoded(correction))
        correction_before = temporal.file_evidence(corrected)
        run(root, "corrected-map-fresh-replay", [explore, "verify", "--out", corrected, *resource_arguments()])
        research.require(temporal.file_evidence(corrected) == correction_before, "Corrected campaign replay changed bytes/metadata")
        started = time.monotonic()
        corrected_report = research.verify_review(corrected, "campaign")
        corrected_report.update(elapsed_seconds=time.monotonic() - started, fresh_cpu_replay=True, read_only_byte_mtime_check=True,
                                evidence=correction_before[0])
        (root / "corrected-map-independent-verification.json").write_bytes(encoded(corrected_report))
        correction["verification"] = corrected_report
    elif args.phase != "search":
        raise research.ReviewError("Run --phase corrected-map before promoting or verifying the complete delivery")
    trajectories = []
    if args.phase in ("all", "promote"):
        for name, first, second, gene, reason in SELECTION:
            directory = root / name
            piece = directory / "piece.fmscore"
            if not piece.exists():
                run(root, "create-" + name, [score_tool, "trajectory", "--out", piece, "--source", campaign / "source.bmp",
                    "--genome", campaign / "specimens" / f"{first:08d}.genome.json", "--toward", campaign / "specimens" / f"{second:08d}.genome.json",
                    "--frames", "96", "--key-frames", "0,12,24,48,72,95", "--source-mode", "hold", "--transition", "morph", *lock_arguments()])
            mode = ["--resume"] if (directory / "render.plan.json").exists() else []
            run(root, "export-" + name, [score_tool, "render", "--score", piece, "--out", directory, "--begin", "0", "--end", "96", "--max-output-mib", "64", *mode])
            fresh_before = temporal.file_evidence(directory)
            run(root, "replay-" + name, [score_tool, "render", "--score", piece, "--out", directory, "--begin", "0", "--end", "96", "--max-output-mib", "64", "--verify"])
            research.require(temporal.file_evidence(directory) == fresh_before, "Fresh trajectory replay changed bytes/metadata")
            independent_score = research.verify_review(directory, "score")
            package = research.Package(directory)
            score = package.json("piece.fmscore")
            proof = package.json("piece.trajectory.json")
            research.require([item["genome_identity"] for item in proof["ordered_parents"]] == [PARENTS[first], PARENTS[second]], "Ordered morph parents changed")
            derivation = temporal.verify_trajectory_semantics(package, score, {"trajectory_identity": independent_score["trajectory"]["identity"]})
            measurement = postprocess(root, directory)
            receipt = {"directory": name, "changed_gene": gene, "reason": reason, "independent_score": independent_score,
                       "ordered_derivation": derivation, "measurement": measurement, "fresh_cpu_replay": True,
                       "evidence": temporal.file_evidence(directory)[0]}
            (root / (name + "-verification.json")).write_bytes(encoded(receipt))
            trajectories.append(receipt)
    receipt = {"format": "faultmine-temporal-exploration-delivery", "version": 1, "phase": args.phase, "source_revision": args.source_revision,
               "executables": {name: sha(path.read_bytes()) for name, path in (("FAULTMINE-explore", explore), ("FAULTMINE-score", score_tool))},
               "campaign_identity": CAMPAIGN, "campaign_evidence": before, "candidate_count": 24, "occupied_cells": 0,
               "admissible_records": sum(item["admissible"] for item in manifest["items"] if item["ordinal"] is not None),
               "distinct_target_pixel_identities": len({item["pixel_identity"] for item in manifest["items"]}),
               "attempts": [str(path.relative_to(root)) for path in sorted((root / "attempts").glob("*.json"))],
               "independent_campaign": independent, "corrected_map": correction, "trajectories": trajectories,
               "attempted_cost": attempted_cost(root), "stored_bytes_before_receipt": size(root),
               "admission_failures": "All attempted commands retain their actual return codes; no engine assertions or resource ceilings were weakened.",
               "selection_scope": "Endpoints inspected at ticks63/95; generated morphs require their own subsequent artistic review."}
    (root / "exploration.receipt.json").write_bytes(encoded(receipt))
    print("Completed phase " + args.phase + " / " + str(size(root)) + " stored bytes", flush=True)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as error:
        # Keep failed orchestration conditions too; these reports are outside
        # the immutable campaign/score bundles and never substitute for them.
        if not READ_ONLY_REQUESTED and "--out" in sys.argv:
            position = sys.argv.index("--out") + 1
            if position < len(sys.argv):
                attempts = Path(sys.argv[position]) / "attempts"
                if attempts.is_dir():
                    path = attempts / f"{len(list(attempts.glob('*.json'))):03d}-orchestration-failure.json"
                    path.write_bytes(encoded({"format": "faultmine-temporal-exploration-attempt", "version": 1,
                        "label": "orchestration-failure", "recorded_utc": datetime.now(timezone.utc).isoformat(),
                        "status": "failed", "exception_type": type(error).__name__, "message": str(error), "arguments": sys.argv[1:]}))
        raise
