#!/usr/bin/env python3
"""Bounded end-to-end qualification for FAULTMINE-score and FAULTMINE-explore.

Only task-owned temporary fixtures are written. The standard-library verifier
independently reconstructs pixels, descriptors and identity bindings. Native
verify commands perform fresh CPU replay and must leave all package files intact.
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zlib

REPOSITORY = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "faultmine_review", REPOSITORY / "scripts" / "verify-research-review.py")
REVIEW = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(REVIEW)


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def snapshot(directory):
    return {
        str(path.relative_to(directory)).replace("\\", "/"): {
            "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
            "bytes": path.stat().st_size,
            "mtime_ns": path.stat().st_mtime_ns,
        }
        for path in sorted(directory.rglob("*")) if path.is_file()
    }


def contents(directory):
    return {name: (item["sha256"], item["bytes"])
            for name, item in snapshot(directory).items()}


def input_bmp(path, variant):
    width, height = 32, 24
    rgba = bytearray()
    for y in range(height):
        for x in range(width):
            rgba.extend(((x * 9 + y * 3 + variant * 83) % 256,
                         (x * 2 + y * 7 + variant * 47) % 256,
                         (x * y + variant * 109) % 256, 255))
    return write_bmp(path, (width, height, bytes(rgba)))


def write_bmp(path, image):
    width, height, rgba = image
    output = bytearray(REVIEW.bmp_header(width, height))
    for y in range(height - 1, -1, -1):
        for x in range(width):
            at = (y * width + x) * 4
            output.extend((rgba[at + 2], rgba[at + 1], rgba[at], rgba[at + 3]))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(output)
    check(REVIEW.decode_bmp(bytes(output)) == (width, height, bytes(rgba)),
          "Independent input bitmap roundtrip failed")
    return REVIEW.normalized_identity((width, height, bytes(rgba)))


def equivalent_png(path, bmp):
    """Encode the same opaque RGBA pixels in a different WIC input container."""
    width, height, rgba = REVIEW.decode_bmp(bmp.read_bytes())
    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff))
    rows = b"".join(b"\x00" + rgba[y * width * 4:(y + 1) * width * 4]
                    for y in range(height))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" +
                     chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) +
                     chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


class Harness:
    def __init__(self, score, explore, work):
        self.score = score.resolve()
        self.explore = explore.resolve()
        self.work = work
        self.checks = []
        self.commands = []
        self.failures = []
        self.binary_hashes = {
            name: REVIEW.sha(path.read_bytes())
            for name, path in (("score", self.score), ("explore", self.explore))
        }

    def run(self, name, binary, arguments, success=True):
        command = [str(binary), *map(str, arguments)]
        started = time.monotonic()
        process = subprocess.run(command, capture_output=True, text=True, timeout=120)
        self.commands.append({
            "name": name, "command": command, "exit_code": process.returncode,
            "stdout": process.stdout, "stderr": process.stderr,
            "elapsed_seconds": round(time.monotonic() - started, 4),
        })
        check((process.returncode == 0) == success,
              name + ": unexpected exit " + str(process.returncode) + "\n" + process.stderr)
        return process

    def case(self, name, function):
        try:
            details = function()
            self.checks.append({"name": name, "status": "PASS", "details": details})
        except (AssertionError, OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
            self.checks.append({"name": name, "status": "FAIL", "error": str(error)})
            self.failures.append(name + ": " + str(error))

    def reject_unchanged(self, name, directory, binary, arguments, expected=""):
        before = snapshot(directory)
        process = self.run(name, binary, arguments, success=False)
        check(snapshot(directory) == before, name + ": rejection modified package files")
        if binary == self.explore:
            check(not (directory / ".faultmine-writing").exists(), name + ": rejection leaked writer lease")
        if expected:
            check(expected in process.stderr, name + ": wrong rejection boundary")
        return {"unchanged": True, "diagnostic": process.stderr.strip()}

    def corrupt_case(self, name, original, relative, transform, binary, arguments,
                     expected=""):
        directory = self.work / name
        shutil.copytree(original, directory)
        target = directory / relative
        target.write_bytes(transform(target.read_bytes()))
        args = [str(directory) if argument == "{out}" else argument for argument in arguments]
        return self.reject_unchanged(name, directory, binary, args, expected)

    def verify(self, name, directory, kind, binary):
        before = snapshot(directory)
        independent = REVIEW.verify_review(directory, kind)
        native = (["verify", "--out", directory] if kind == "campaign" else
                  ["render", "--score", directory / "piece.fmscore",
                   "--out", directory, "--verify",
                   "--begin", str(independent["first_frame"]),
                   "--end", str(independent["end_exclusive"])])
        self.run(name, binary, native)
        check(snapshot(directory) == before, "Read-only verification rewrote files")
        independent.pop("output_identities", None)
        independent["fresh_cpu_replay"] = True
        independent["native_read_only"] = True
        return independent


def alter_checkpoint(data, field):
    outer = REVIEW.raw_object_fields(data.decode("utf-8"))
    payload = outer["payload"]
    array_at = payload.index('"evaluations":[') + len('"evaluations":[')
    decoder = json.JSONDecoder()
    observation, end = decoder.raw_decode(payload, array_at)
    if field == "pixel":
        observation["pixel_identity"] = REVIEW.sha(b"altered recorded observation")
    else:
        observation["descriptor"]["values"][0] ^= 1
    replacement = REVIEW.compact(observation).decode("utf-8")
    payload = payload[:array_at] + replacement + payload[end:]
    identity = REVIEW.sha(b"FAULTMINE-EXPLORATION-CHECKPOINT-v1\n" + payload.encode("utf-8"))
    return ('{"checkpoint_identity":"' + identity + '","payload":' + payload + "}\n").encode("utf-8")


def campaign_cases(harness, source):
    h = harness
    base = ["--source", source, "--macro", "wavelet-tide",
            "--count", "12", "--epoch", "4", "--family", "all",
            "--frame", "2", "--reference-frame", "1",
            "--first-ordinal", "9007199254740990", "--seed", "12345678",
            "--max-output-mib", "64"]
    serial, parallel, partial = (h.work / name for name in
                                  ("campaign-serial", "campaign-parallel", "campaign-partial"))
    h.run("campaign_serial", h.explore, ["start", "--out", serial, "--workers", "1", *base])
    h.run("campaign_parallel", h.explore, ["start", "--out", parallel, "--workers", "4", *base])
    h.case("campaign_serial_parallel_directory_equality", lambda:
           check(contents(serial) == contents(parallel),
                 "Serial and four-worker campaign directories differ") or
           {"files": len(contents(serial)), "workers": [1, 4]})
    h.case("campaign_independent_and_readonly_verify",
           lambda: h.verify("campaign_verify", serial, "campaign", h.explore))
    h.run("campaign_partial", h.explore,
          ["start", "--out", partial, "--workers", "3", "--stop-after", "3", *base])
    checkpoint = REVIEW.checkpoint_document((partial / "campaign.checkpoint.json").read_bytes())
    check(len(checkpoint["evaluations"]) == 3, "Stop-after did not preserve exact three receipts")
    check(not json.loads((partial / "campaign.json").read_text())["complete"],
          "Partial campaign was mislabeled complete")
    h.case("campaign_partial_independent_verify",
           lambda: h.verify("campaign_partial_verify", partial, "campaign", h.explore))
    def changed_partial_recovery():
        destination = h.work / "campaign-partial-source-recovery"
        shutil.copytree(partial, destination)
        retained = destination / "source.bmp"
        original = retained.read_bytes()
        retained.write_bytes(original[:122] + bytes((original[122] ^ 1,)) + original[123:])
        h.reject_unchanged("campaign_partial_changed_source", destination, h.explore,
                           ["resume", "--out", destination], "retained source identity changed")
        retained.write_bytes(original)
        h.run("campaign_partial_source_restored", h.explore,
              ["resume", "--out", destination, "--workers", "2"])
        check(contents(destination) == contents(serial),
              "Restoring the exact retained source did not recover the original campaign")
        return {"rejected_without_writes": True, "restored_exact_campaign": True}
    h.case("campaign_partial_changed_source_then_recovery", changed_partial_recovery)
    for field in ("pixel", "descriptor"):
        name = "campaign_resealed_" + field
        h.case(name, lambda name=name, field=field: h.corrupt_case(
            name, partial, "campaign.checkpoint.json",
            lambda data: alter_checkpoint(data, field), h.explore,
            ["resume", "--out", "{out}"], "fresh CPU receipt disagrees"))
    staged = h.work / "campaign-staged-before-checkpoint"
    shutil.copytree(partial, staged)
    next_stem = json.loads((serial / "campaign.json").read_text())["items"][4]["stem"]
    for suffix in (".bmp", ".reference.bmp", ".genome.json"):
        shutil.copyfile(serial / (next_stem + suffix), staged / (next_stem + suffix))
    h.run("campaign_resume_staged_files", h.explore,
          ["resume", "--out", staged, "--workers", "3"])
    h.case("campaign_crash_before_checkpoint_directory_equality", lambda:
           check(contents(staged) == contents(serial),
                 "Uncommitted but exact staged files did not recover serial bytes") or
           {"simulated_boundary": "three candidate files written before checkpoint receipt"})
    h.run("campaign_resume", h.explore, ["resume", "--out", partial, "--workers", "2"])
    h.case("campaign_partial_resume_directory_equality", lambda:
           check(contents(partial) == contents(serial),
                 "Interrupted campaign did not recover exact serial bytes") or
           {"checkpoint_and_all_outputs_equal": True})
    h.run("campaign_full_resume", h.explore, ["resume", "--out", partial, "--workers", "4"])
    h.case("campaign_full_resume_idempotent", lambda:
           check(contents(partial) == contents(serial), "Complete resume changed bytes"))
    manifest = json.loads((serial / "campaign.json").read_text())
    last = manifest["items"][-1]
    h.case("campaign_large_ordinals", lambda:
           check(last["ordinal"] == "9007199254741001" and
                 isinstance(last["parent_ordinal"], (str, type(None))),
                 "Presentation lost full unsigned ordinal precision") or
           {"last_ordinal": last["ordinal"]})
    stem = manifest["items"][1]["stem"]
    flip_pixel = lambda data: data[:122] + bytes((data[122] ^ 1,)) + data[123:]
    h.case("campaign_changed_bitmap", lambda: h.corrupt_case(
        "campaign_changed_bitmap", serial, stem + ".bmp", flip_pixel, h.explore,
        ["verify", "--out", "{out}"]))
    h.case("campaign_changed_source", lambda: h.corrupt_case(
        "campaign_changed_source", serial, "source.bmp", flip_pixel, h.explore,
        ["resume", "--out", "{out}"], "retained source identity changed"))
    h.case("campaign_changed_source_verify", lambda: h.corrupt_case(
        "campaign_changed_source_verify", serial, "source.bmp", flip_pixel, h.explore,
        ["verify", "--out", "{out}"], "retained source identity changed"))
    def missing_or_relocated_source():
        directory = h.work / "campaign-source-relocation"
        shutil.copytree(serial, directory)
        retained = directory / "source.bmp"
        moved = directory / "moved-source.bmp"
        retained.rename(moved)
        h.reject_unchanged("campaign_missing_source_resume", directory, h.explore,
                           ["resume", "--out", directory], "retained campaign source.bmp is missing")
        h.reject_unchanged("campaign_missing_source_verify", directory, h.explore,
                           ["verify", "--out", directory], "retained campaign source.bmp is missing")
        moved.rename(retained)
        h.verify("campaign_relocated_bundle_verify", directory, "campaign", h.explore)
        h.run("campaign_relocated_bundle_resume", h.explore, ["resume", "--out", directory])
        check(contents(directory) == contents(serial), "Relocated complete campaign changed bytes")
        return {"missing_source_rejected": True, "relocated_bundle_exact": True}
    h.case("campaign_missing_source_and_relocated_bundle", missing_or_relocated_source)
    def changed_provenance(data):
        provenance = json.loads(data)
        provenance["source_identity"] = REVIEW.sha(b"different normalized source")
        return REVIEW.compact(provenance) + b"\n"
    h.case("campaign_changed_provenance_identity", lambda: h.corrupt_case(
        "campaign_changed_provenance_identity", serial, "source.provenance.json",
        changed_provenance, h.explore, ["resume", "--out", "{out}"],
        "research output differs"))
    def same_normalized_source():
        equivalent = h.work / ("equivalent-source.png" if sys.platform == "win32"
                               else "equivalent-source.bmp")
        if sys.platform == "win32":
            equivalent_png(equivalent, source)
            check(source.read_bytes() != equivalent.read_bytes(), "PNG fixture is not distinct")
        else:
            shutil.copyfile(source, equivalent)
        directory = h.work / "campaign-equivalent-normalized-source"
        h.run("campaign_equivalent_source_start", h.explore,
              ["start", "--out", directory, "--workers", "1", "--source", equivalent, *base[2:]])
        check(contents(directory) == contents(serial),
              "Equivalent normalized source did not preserve the campaign")
        h.verify("campaign_equivalent_source_verify", directory, "campaign", h.explore)
        return {"container": equivalent.suffix, "exact_campaign_bytes": True}
    h.case("campaign_equivalent_normalized_source", same_normalized_source)
    h.case("campaign_changed_evaluation", lambda: h.corrupt_case(
        "campaign_changed_evaluation", serial, stem + ".evaluation.json",
        lambda data: data + b" ", h.explore, ["verify", "--out", "{out}"]))
    h.case("campaign_request_override_rejected", lambda: h.reject_unchanged(
        "campaign_request_override_rejected", serial, h.explore,
        ["resume", "--out", serial, "--count", "5"]))
    h.case("campaign_second_start_refuses_collision", lambda: h.reject_unchanged(
        "campaign_second_start_refuses_collision", serial, h.explore,
        ["start", "--out", serial, *base]))
    return serial


def score_cases(harness, source_a, source_b, campaign):
    h = harness
    authored, serial, partial = (h.work / name for name in
                                 ("score-authored", "score-serial", "score-partial"))
    h.run("score_demo", h.score,
          ["demo", "--out", authored, "--recipe", "wavelet-tide", "--frames", "8",
           "--width", "32", "--height", "24", "--seed", "3456789"])
    score_file = authored / "piece.fmscore"
    h.run("score_serial", h.score, ["render", "--score", score_file, "--out", serial])
    h.run("score_partial", h.score,
          ["render", "--score", score_file, "--out", partial, "--stop-after", "3"])
    h.case("score_partial_has_exact_receipts", lambda:
           check(len(list((partial / "frames").glob("*.receipt.json"))) == 3 and
                 not (partial / "frames.json").exists() and
                 not (partial / "OPEN-SCORE.html").exists(),
                 "Partial score output advertised completion or wrong receipt count"))
    h.run("score_resume", h.score,
          ["render", "--score", score_file, "--out", partial, "--resume"])
    h.case("score_partial_resume_directory_equality", lambda:
           check(contents(partial) == contents(serial),
                 "Interrupted score replay did not recover exact serial bytes") or
           {"frames": 8, "files": len(contents(serial))})
    h.run("score_complete_resume", h.score,
          ["render", "--score", score_file, "--out", partial, "--resume"])
    h.case("score_complete_resume_idempotent", lambda:
           check(contents(partial) == contents(serial), "Complete score resume changed bytes"))
    h.case("score_independent_and_readonly_verify",
           lambda: h.verify("score_verify", serial, "score", h.score))
    staged = h.work / "score-interrupted-frame"
    shutil.copytree(serial, staged)
    (staged / "frames.json").unlink()
    (staged / "OPEN-SCORE.html").unlink()
    for frame in range(5, 8):
        if frame > 5:
            (staged / "frames" / ("frame-" + str(frame).zfill(6) + ".bmp")).unlink()
        (staged / "frames" / ("frame-" + str(frame).zfill(6) + ".receipt.json")).unlink()
    h.run("score_resume_interrupted_frame", h.score,
          ["render", "--score", score_file, "--out", staged, "--resume"])
    h.case("score_interrupted_frame_directory_equality", lambda:
           check(contents(staged) == contents(serial),
                 "Interruption between frame bitmap and receipt did not recover exact bytes"))
    subrange = h.work / "score-subrange"
    h.run("score_subrange_export", h.score,
          ["render", "--score", score_file, "--out", subrange, "--begin", "3", "--end", "7"])
    h.case("score_subrange_independent_readonly_verify", lambda:
           h.verify("score_subrange_verify", subrange, "score", h.score))
    h.case("score_subrange_replays_complete_prior_history", lambda:
           check(all((subrange / "frames" / ("frame-" + str(frame).zfill(6) + suffix)).read_bytes() ==
                     (serial / "frames" / ("frame-" + str(frame).zfill(6) + suffix)).read_bytes()
                     for frame in range(3, 7) for suffix in (".bmp", ".receipt.json")),
                 "Subrange output did not carry the same exact prior score history"))
    manifest = json.loads((serial / "frames.json").read_text())
    frame_file = manifest["frames"][2]["file"]
    source_id = json.loads(score_file.read_text())["sources"][0]["identity"]
    flip_pixel = lambda data: data[:122] + bytes((data[122] ^ 1,)) + data[123:]
    verify_args = ["render", "--score", "{score}", "--out", "{out}", "--verify"]

    def corrupt_score(name, relative, transform):
        target = h.work / name
        args = [str(target / "piece.fmscore") if argument == "{score}" else argument
                for argument in verify_args]
        return h.corrupt_case(name, serial, relative, transform, h.score, args)

    h.case("score_changed_bitmap", lambda: corrupt_score(
        "score_changed_bitmap", frame_file, flip_pixel))
    receipt_file = str(Path(frame_file).with_suffix(".receipt.json"))
    h.case("score_changed_receipt", lambda: corrupt_score(
        "score_changed_receipt", receipt_file, lambda data: data + b" "))
    h.case("score_changed_source", lambda: corrupt_score(
        "score_changed_source", "sources/" + source_id + ".bmp", flip_pixel))

    def resealed_score():
        target = h.work / "score-resealed-observation"
        shutil.copytree(serial, target)
        altered_manifest = json.loads((target / "frames.json").read_text())
        entry = altered_manifest["frames"][0]
        image_path = target / entry["file"]
        image_path.write_bytes(flip_pixel(image_path.read_bytes()))
        receipt = entry["receipt"]
        receipt["output_identity"] = REVIEW.normalized_identity(
            REVIEW.decode_bmp(image_path.read_bytes()))
        fields = ("format", "policy_version", "score_identity", "frame_index",
                  "source_index", "source_cue_frame", "source_identity",
                  "genome_identity", "output_identity")
        receipt["frame_identity"] = REVIEW.sha(b"FAULTMINE-SCORE-FRAME-v1\n" +
            REVIEW.compact({key: receipt[key] for key in fields}) + b"\n")
        (target / (entry["file"][:-4] + ".receipt.json")).write_bytes(REVIEW.compact(receipt) + b"\n")
        (target / "frames.json").write_bytes(REVIEW.compact(altered_manifest) + b"\n")
        report = REVIEW.verify_review(target, "score")
        check(report["status"] == "PASS" and not report["fresh_cpu_replay"],
              "Independent consistency inspection incorrectly claimed canonical replay")
        result = h.reject_unchanged("score_resealed_observation", target, h.score,
            ["render", "--score", target / "piece.fmscore", "--out", target, "--verify"])
        result["consistent_hashes_do_not_replace_fresh_cpu_replay"] = True
        return result

    h.case("score_resealed_observation", resealed_score)

    ordered = h.work / "score-ordered"
    ordered_score = ordered / "piece.fmscore"
    h.run("score_ordered_create", h.score,
          ["create", "--out", ordered_score, "--source", source_a,
           "--source", source_b, "--source", source_a,
           "--genome", campaign / "specimens" / "anchor.genome.json",
           "--frames", "6", "--source-every", "1", "--source-mode", "loop"])
    ordered_spec = json.loads(ordered_score.read_text())
    h.case("score_ordered_duplicate_sources", lambda:
           check(len(ordered_spec["sources"]) == 2 and
                 ordered_spec["source_cues"][0]["source_indices"] == [0, 1, 0],
                 "Source deduplication lost ordered repeated A/B/A cues") or
           {"unique_sources": 2, "ordered_indices": [0, 1, 0]})
    ordered_render = h.work / "score-ordered-render"
    h.run("score_ordered_render", h.score,
          ["render", "--score", ordered_score, "--out", ordered_render])
    ordered_manifest = json.loads((ordered_render / "frames.json").read_text())
    observed = [entry["receipt"]["source_index"] for entry in ordered_manifest["frames"]]
    h.case("score_ordered_source_replay", lambda:
           check(observed == [0, 1, 0, 0, 1, 0], "Rendered source schedule changed input order"))
    h.case("score_ordered_independent_verify", lambda:
           h.verify("score_ordered_verify", ordered_render, "score", h.score))

    ghost = {}
    for recipe in ("ghost-cut", "ghost-reset"):
        definition, rendered = h.work / recipe, h.work / (recipe + "-render")
        h.run(recipe + "_demo", h.score,
              ["demo", "--out", definition, "--recipe", recipe, "--frames", "8",
               "--width", "32", "--height", "24", "--seed", "987654321"])
        h.run(recipe + "_render", h.score,
              ["render", "--score", definition / "piece.fmscore", "--out", rendered])
        ghost[recipe] = (json.loads((definition / "piece.fmscore").read_text()),
                         REVIEW.verify_review(rendered, "score"))
    cut_score, cut_report = ghost["ghost-cut"]
    reset_score, reset_report = ghost["ghost-reset"]
    reset_normalized = json.loads(json.dumps(reset_score))
    reset_normalized["source_cues"][1]["reset_history"] = False
    differences = [index for index, pair in enumerate(zip(
        cut_report["output_identities"], reset_report["output_identities"])) if pair[0] != pair[1]]
    h.case("score_source_cut_reset_pair", lambda:
           check(cut_score == reset_normalized and differences and differences[0] == 4,
                 "History carry/reset pair does not first diverge at source cut frame four") or
           {"first_pixel_difference": differences[0], "different_frames": differences,
            "only_definition_difference": "source_cues[1].reset_history"})
    source_provenance_cases(h, authored, serial, ordered_score, ordered_render,
                            campaign / "specimens" / "anchor.genome.json")
    return score_file, serial


def source_provenance_cases(h, authored, rendered, plain_score, plain_rendered, genome):
    ledger_path = rendered / "source-provenance.json"
    h.case("source_provenance_copied_exactly", lambda:
           check(ledger_path.read_bytes() == (authored / "source-provenance.json").read_bytes() and
                 contents(rendered / "origins") == contents(authored / "origins"),
                 "Generated source ledger/origins were omitted or rewritten"))
    if not ledger_path.exists():
        return
    ledger = json.loads(ledger_path.read_text())
    first_origin = ledger["origins"][0]["identity"]
    flip = lambda data: data[:122] + bytes((data[122] ^ 1,)) + data[123:]

    def altered_ledger(data, kind):
        document = json.loads(data)
        if kind == "recipe":
            document["origins"][0]["recipe"]["pattern"] = "noise"
        else:
            document["origins"][0]["transforms"][0]["crop_x"] += 1
        return REVIEW.compact(document) + b"\n"

    for name, relative, transform in (
        ("source_changed_original", "origins/" + first_origin + ".bmp", flip),
        ("source_changed_recipe", "source-provenance.json", lambda data: altered_ledger(data, "recipe")),
        ("source_changed_transform", "source-provenance.json", lambda data: altered_ledger(data, "transform")),
        ("source_changed_ledger_bytes", "source-provenance.json", lambda data: data + b" "),
    ):
        destination = h.work / name
        h.case(name, lambda name=name, relative=relative, transform=transform, destination=destination:
               h.corrupt_case(name, rendered, relative, transform, h.score,
                   ["render", "--score", destination / "piece.fmscore", "--out", "{out}", "--verify"]))
    for kind in ("ledger", "origin", "extra-origin"):
        name = "source_reject_" + kind
        destination = h.work / name
        shutil.copytree(rendered, destination)
        if kind == "ledger":
            (destination / "source-provenance.json").unlink()
        elif kind == "origin":
            (destination / "origins" / (first_origin + ".bmp")).unlink()
        else:
            (destination / "origins" / "unlisted.txt").write_text("unlisted", encoding="utf-8")
        h.case(name, lambda name=name, destination=destination: h.reject_unchanged(
            name, destination, h.score,
            ["render", "--score", destination / "piece.fmscore", "--out", destination, "--resume"]))
    destination = h.work / "source_unrelated_destination_ledger"
    shutil.copytree(plain_rendered, destination)
    shutil.copyfile(ledger_path, destination / "source-provenance.json")
    shutil.copytree(rendered / "origins", destination / "origins")
    h.case("source_unrelated_destination_ledger", lambda: h.reject_unchanged(
        "source_unrelated_destination_ledger", destination, h.score,
        ["render", "--score", plain_score, "--out", destination, "--resume"]))

    for pattern in ("relay-garden", "test-chart", "contour-field", "glyph-grid", "noise"):
        definition = h.work / ("source-pattern-" + pattern)
        output = h.work / ("source-pattern-render-" + pattern)
        h.run("source_pattern_demo_" + pattern, h.score,
              ["demo", "--out", definition, "--recipe", "wavelet-tide", "--frames", "8",
               "--width", "17", "--height", "13", "--pattern", pattern, "--seed", "18446744073709551615"])
        h.run("source_pattern_render_" + pattern, h.score,
              ["render", "--score", definition / "piece.fmscore", "--out", output, "--end", "2"])
        h.case("source_pattern_independent_" + pattern, lambda pattern=pattern, output=output:
               h.verify("source_pattern_verify_" + pattern, output, "score", h.score))

    definition = h.work / "source-transform-reference"
    recipe = {"source_lab_version": 1, "pattern": "noise", "width": 13, "height": 11,
              "seed": "FFFFFFFFFFFFFFFF"}
    origin = REVIEW.generated_source(recipe)
    origin_id = REVIEW.normalized_identity(origin)
    original_path = definition / "origins" / (origin_id + ".bmp")
    write_bmp(original_path, origin)
    transformations, sources = [], []
    for channel in ("rgba", "r", "g", "b", "luminance"):
        spec = {"source_transform_version": 1, "original_identity": origin_id,
                "transformed_identity": "0" * 64, "crop_x": 3, "crop_y": 2,
                "crop_width": 0, "crop_height": 0, "output_width": 17, "output_height": 13,
                "tiles_x": 3, "tiles_y": 2, "mirror_alternate": True, "channels": channel}
        image = REVIEW.transformed_source(origin, spec)
        source = h.work / ("transformed-" + channel + ".bmp")
        spec["transformed_identity"] = write_bmp(source, image)
        transformations.append(spec)
        sources.extend(("--source", source))
    score = definition / "piece.fmscore"
    h.run("source_transform_reference_create", h.score,
          ["create", "--out", score, "--genome", genome, "--frames", "8", *sources])
    record = {"source_provenance_version": 1,
              "origins": [{"identity": origin_id, "recipe": recipe, "transforms": transformations}]}
    (definition / "source-provenance.json").write_bytes(REVIEW.compact(record) + b"\n")
    output = h.work / "source-transform-reference-render"
    h.run("source_transform_reference_render", h.score,
          ["render", "--score", score, "--out", output])
    h.case("source_transform_independent_cross_language", lambda:
           h.verify("source_transform_reference_verify", output, "score", h.score))
    definition = h.work / "source-provenance-budget-definition"
    h.run("source_provenance_budget_demo", h.score,
          ["demo", "--out", definition, "--recipe", "wavelet-tide", "--frames", "8",
           "--width", "128", "--height", "96"])
    score_bytes = (definition / "piece.fmscore").read_bytes()
    spec = json.loads(score_bytes)
    without_ledger = (spec["sources"][0]["width"] * spec["sources"][0]["height"] * 4 + 122 + 4096 +
                      2 * len(score_bytes) + 65536 +
                      sum(item["width"] * item["height"] * 4 + 122 for item in spec["sources"]))
    provenance_bytes = (definition / "source-provenance.json").stat().st_size + sum(
        path.stat().st_size for path in (definition / "origins").glob("*.bmp"))
    check(without_ledger <= 1024 * 1024 < without_ledger + provenance_bytes,
          "Fixture no longer isolates provenance payload admission")
    output = h.work / "source-provenance-budget-rejected"

    def provenance_budget():
        h.run("source_provenance_output_preflight", h.score,
              ["render", "--score", definition / "piece.fmscore", "--out", output,
               "--end", "1", "--max-output-mib", "1"], success=False)
        check(not output.exists(), "Provenance output admission wrote a destination")
        return {"bytes_without_provenance": without_ledger,
                "provenance_bytes": provenance_bytes, "ceiling_bytes": 1024 * 1024}

    h.case("source_provenance_output_budget_included", provenance_budget)


def trajectory_cases(h, source, campaign):
    anchor = campaign / "specimens" / "anchor.genome.json"
    manifest = json.loads((campaign / "campaign.json").read_bytes())
    target = campaign / (manifest["items"][1]["stem"] + ".genome.json")
    for operation, tail in (("excavation", ["--family", "structure", "--seed", "20261201"]),
                            ("morph", ["--toward", target])):
        definition = h.work / ("trajectory-definition-" + operation) / "piece.fmscore"
        output = h.work / ("trajectory-review-" + operation)
        h.run("trajectory_create_" + operation, h.score,
              ["trajectory", "--out", definition, "--source", source, "--genome", anchor,
               "--frames", "8", "--keys", "4", *tail])
        h.run("trajectory_partial_" + operation, h.score,
              ["render", "--score", definition, "--out", output, "--stop-after", "3"])
        h.run("trajectory_resume_" + operation, h.score,
              ["render", "--score", definition, "--out", output, "--resume"])
        def inspect(operation=operation, output=output):
            report = h.verify("trajectory_verify_" + operation, output, "score", h.score)
            check(report["trajectory"]["present"] and
                  report["trajectory"]["operation"] == operation and
                  report["trajectory"]["keys"] == 4, "Trajectory report lost its authored binding")
            return report
        h.case("trajectory_independent_and_native_" + operation, inspect)
        def reject(operation=operation, output=output):
            tampered = h.work / ("trajectory-tampered-" + operation)
            shutil.copytree(output, tampered)
            sidecar = tampered / "piece.trajectory.json"
            sidecar.write_bytes(sidecar.read_bytes() + b" ")
            try:
                REVIEW.verify_review(tampered, "score")
            except REVIEW.ReviewError as error:
                check("Trajectory sidecar byte identity differs" in str(error),
                      "Independent verifier rejected at an unrelated boundary")
            else:
                raise AssertionError("Independent verifier admitted changed trajectory bytes")
            return h.reject_unchanged("trajectory_tamper_" + operation, tampered, h.score,
                ["render", "--score", tampered / "piece.fmscore", "--out", tampered, "--verify"])
        h.case("trajectory_changed_sidecar_" + operation, reject)


def negative_cases(h, source, genome, score_file, campaign, score_render):
    def fresh_rejection(name, binary, arguments):
        output = h.work / name
        args = [str(output) if argument == "{out}" else argument for argument in arguments]
        process = h.run(name, binary, args, success=False)
        check(not output.exists(), name + ": preflight created an output directory")
        return {"output_untouched": True, "diagnostic": process.stderr.strip()}

    campaign_bad = {
        "count_zero": ["--count", "0"],
        "count_over": ["--count", "1025"],
        "epoch_zero": ["--epoch", "0"],
        "epoch_over": ["--epoch", "65"],
        "workers_zero": ["--workers", "0"],
        "workers_over": ["--workers", "5"],
        "frame_over": ["--frame", "4096"],
        "negative_number": ["--count", "-1"],
        "fractional_number": ["--count", "1.5"],
        "ordinal_overflow": ["--first-ordinal", "18446744073709551615"],
        "ordinal_out_of_u64": ["--first-ordinal", "18446744073709551616"],
        "bins_zero": ["--bins", "0"],
        "bins_one": ["--bins", "1"],
        "bins_over": ["--bins", "33"],
        "identical_axes": ["--x-axis", "brightness", "--y-axis", "brightness"],
        "temporal_without_reference": ["--x-axis", "temporal-change"],
        "inverted_interval": ["--x-min", "60000", "--x-max", "100"],
        "duplicate_constraint": ["--constraint", "brightness:0:65535",
                                 "--constraint", "brightness:1:65535"],
        "zero_weights": ["--weights", "0,0,0,0,0,0,0,0"],
        "short_weights": ["--weights", "1,2"],
        "unknown_family": ["--family", "aesthetic"],
        "unknown_axis": ["--x-axis", "quality"],
        "unknown_direction": ["--direction", "left"],
        "unknown_option": ["--mystery", "1"],
        "duplicate_option": ["--workers", "1", "--workers", "2"],
        "missing_value": ["--epoch"],
        "output_resource_preflight": ["--max-output-mib", "1"],
        "memory_resource_preflight": ["--memory-mib", "1"],
        "work_resource_preflight": ["--frame", "4095", "--max-work-mpix", "1"],
    }
    for suffix, tail in campaign_bad.items():
        name = "campaign_reject_" + suffix
        args = ["start", "--out", "{out}", "--source", source,
                "--macro", "wavelet-tide", *tail]
        h.case(name, lambda name=name, args=args: fresh_rejection(name, h.explore, args))
    for name, args in (
        ("campaign_verify_stop_after", ["verify", "--out", campaign, "--stop-after", "1"]),
        ("campaign_resume_fixed_policy", ["resume", "--out", campaign, "--fixed-radius"]),
    ):
        h.case(name, lambda name=name, args=args:
               h.reject_unchanged(name, campaign, h.explore, args))

    score_bad = {
        "demo_duration_zero": ["demo", "--frames", "0"],
        "demo_duration_too_short": ["demo", "--frames", "7"],
        "demo_duration_over": ["demo", "--frames", "257"],
        "demo_width_zero": ["demo", "--width", "0"],
        "demo_width_over": ["demo", "--width", "1025"],
        "demo_unknown_recipe": ["demo", "--recipe", "missing"],
        "demo_wrong_command_flag": ["demo", "--source-every", "2"],
        "demo_source_forbidden": ["demo", "--source", source],
        "demo_unknown_option": ["demo", "--mystery", "2"],
        "demo_duplicate_option": ["demo", "--frames", "8", "--frames", "9"],
        "demo_negative_number": ["demo", "--frames", "-8"],
        "demo_fractional_number": ["demo", "--width", "1.5"],
        "render_empty_range": ["render", "--score", score_file, "--begin", "4", "--end", "4"],
        "render_outside_score": ["render", "--score", score_file, "--end", "9"],
        "render_stop_zero": ["render", "--score", score_file, "--stop-after", "0"],
        "render_resource_zero": ["render", "--score", score_file, "--max-output-mib", "0"],
        "render_resume_and_verify": ["render", "--score", score_file, "--resume", "--verify"],
        "render_wrong_command_flag": ["render", "--score", score_file, "--frames", "8"],
        "render_missing_value": ["render", "--score", score_file, "--end"],
        "create_unknown_mode": ["create", "--source", source, "--genome", genome,
                                "--source-mode", "shuffle"],
        "create_zero_source_period": ["create", "--source", source, "--genome", genome,
                                      "--source-every", "0"],
    }
    for suffix, args in score_bad.items():
        name = "score_reject_" + suffix
        args = [args[0], "--out", "{out}", *args[1:]]
        h.case(name, lambda name=name, args=args: fresh_rejection(name, h.score, args))
    resource_score = h.work / "score-resource-definition" / "piece.fmscore"
    h.run("score_resource_definition", h.score,
          ["create", "--out", resource_score, "--source", source, "--genome", genome,
           "--frames", "256"])
    h.case("score_output_resource_preflight", lambda: fresh_rejection(
        "score_output_resource_preflight", h.score,
        ["render", "--score", resource_score, "--out", "{out}", "--max-output-mib", "1"]))
    h.case("score_verify_stop_after", lambda: h.reject_unchanged(
        "score_verify_stop_after", score_render, h.score,
        ["render", "--score", score_file, "--out", score_render,
         "--verify", "--stop-after", "1"]))
    h.case("score_resume_changed_range", lambda: h.reject_unchanged(
        "score_resume_changed_range", score_render, h.score,
        ["render", "--score", score_file, "--out", score_render,
         "--resume", "--begin", "1", "--end", "8"]))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--score", type=Path, required=True)
    parser.add_argument("--explore", type=Path, required=True)
    parser.add_argument("--work", type=Path, help="Parent directory for uniquely named owned fixtures")
    parser.add_argument("--report", type=Path, help="JSON evidence outside the fixture directory")
    parser.add_argument("--keep", action="store_true", help="Retain bounded fixtures for diagnosis")
    options = parser.parse_args(argv)
    if options.work:
        options.work.mkdir(parents=True, exist_ok=True)
    fixture = Path(tempfile.mkdtemp(prefix="faultmine-research-tests-", dir=options.work))
    harness = None
    fatal = None
    started = time.monotonic()
    try:
        harness = Harness(options.score, options.explore, fixture)
        source_a, source_b = fixture / "source-a.bmp", fixture / "source-b.bmp"
        input_bmp(source_a, 0)
        input_bmp(source_b, 1)
        campaign = campaign_cases(harness, source_a)
        score_file, score_render = score_cases(harness, source_a, source_b, campaign)
        trajectory_cases(harness, source_a, campaign)
        negative_cases(harness, source_a, campaign / "specimens" / "anchor.genome.json",
                       score_file, campaign, score_render)
        for name, binary in (("score", harness.score), ("explore", harness.explore)):
            harness.case(name + "_binary_stable_during_qualification", lambda name=name, binary=binary:
                         check(REVIEW.sha(binary.read_bytes()) == harness.binary_hashes[name],
                               "Binary changed during qualification; rerun against one exact build"))
    except (AssertionError, OSError, ValueError, KeyError, TypeError,
            IndexError, subprocess.SubprocessError) as error:
        fatal = str(error)
    success = harness is not None and not fatal and not harness.failures
    result = {
        "research_tools_qualification_version": 1,
        "status": "PASS" if success else "FAIL",
        "elapsed_seconds": round(time.monotonic() - started, 3),
        "binary_sha256": harness.binary_hashes if harness else {},
        "checks": harness.checks if harness else [],
        "commands": harness.commands if harness else [],
        "fatal_error": fatal,
        "fixtures_retained": str(fixture) if options.keep else None,
        "authority": "Independent Python pixel/descriptor/identity validation plus fresh native CPU replay",
        "owner_visual_acceptance": False,
    }
    if options.report:
        check(not options.report.resolve().is_relative_to(fixture.resolve()),
              "Evidence report must live outside disposable fixture directory")
        options.report.parent.mkdir(parents=True, exist_ok=True)
        options.report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(result["status"] + ": " + str(len(result["checks"])) +
          " research tool checks; " + str(len(result["commands"])) +
          " commands; " + str(result["elapsed_seconds"]) + " seconds")
    if fatal:
        print("Fatal: " + fatal, file=sys.stderr)
    if harness:
        for failure in harness.failures:
            print(failure, file=sys.stderr)
    if options.keep:
        print("Owned fixtures: " + str(fixture))
    else:
        shutil.rmtree(fixture)
    return 0 if success else 1


if __name__ == "__main__":
    raise SystemExit(main())
