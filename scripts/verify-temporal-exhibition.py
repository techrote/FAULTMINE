#!/usr/bin/env python3
"""Read-only independent verification of the ten-work temporal exhibition.

Checks exact manual transformations, retained ordered parent scores and typed
proofs, procedural source recipes, all canonical frames/receipts, all thirteen
full-frame integer metrics and resource accounting. This Python verifier does
not render operators. Optional --native adds a separate fresh CPU replay.
"""
from __future__ import annotations

import argparse
import copy
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import time

_SPEC = importlib.util.spec_from_file_location("faultmine_temporal_verifier", Path(__file__).with_name("verify-temporal-review.py"))
if _SPEC is None or _SPEC.loader is None:
    raise RuntimeError("Adjacent verify-temporal-review.py is required")
temporal = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(temporal)
research = temporal.research
require, integer, fields, sequence, identity = temporal.require, temporal.integer, temporal.fields, temporal.sequence, temporal.identity
MIB = 1024 * 1024
CATALOGUE = (
    ("01-vault-ignition-extended", "01-vault-ignition", 192, "timeline-rescale"),
    ("02-vault-attrition-extended", "07-vault-attrition", 192, "timeline-rescale"),
    ("03-terrace-relapse-extended", "09-terrace-relapse", 192, "timeline-rescale"),
    ("04-city-excavation-extended", "18-city-excavation", 192, "timeline-rescale"),
    ("05-photograph-ignition", "01-vault-ignition", 160, "photograph-restaging"),
    ("06-photograph-attrition", "07-vault-attrition", 160, "photograph-restaging"),
    ("07-photograph-reconstruction", "08-ramp-reconstruction", 160, "photograph-restaging"),
    ("08-photograph-bitplane-morph", "15-spectral-bitplane-morph", 160, "photograph-restaging"),
    ("09-terrace-raster-control", "09-terrace-relapse", 96, "disable-memory-control"),
    ("10-vault-neutral-control", "07-vault-attrition", 96, "disable-memory-control"),
)


def canonical_json(package, name, limit=8 * MIB):
    data = package.read(name, limit)
    value = research.parse_json(data)
    require(data == research.compact(value) + b"\n", "Noncanonical JSON: " + name)
    return value, data


def validate_score(package, name, width, height, seed, key_assets=False):
    score, raw = canonical_json(package, name)
    fields(score, ("format", "schema_version", "policy_version", "engine_contract_version", "frame_count", "sources", "keyframes", "locks", "source_cues", "reset_cues"), "score")
    require(score["format"] == "faultmine-score", "Unsupported score format")
    for field in ("schema_version", "policy_version", "engine_contract_version"):
        integer(score[field], 1, 1)
    count = integer(score["frame_count"], 1, 4096)
    sources = sequence(score["sources"], 1, 64, "score sources")
    for source in sources:
        fields(source, ("identity", "width", "height"), "score source")
        identity(source["identity"])
        integer(source["width"], width, width)
        integer(source["height"], height, height)
    require(len({source["identity"] for source in sources}) == len(sources), "Repeated source-bank identity")
    keys = sequence(score["keyframes"], 1, 64, "score keys")
    topology, previous = None, -1
    for index, key in enumerate(keys):
        fields(key, ("frame", "transition", "genome_identity", "genome"), "score key")
        frame = integer(key["frame"], 0, count - 1)
        require(frame > previous and (index != 0 or frame == 0), "Key order must increase from zero")
        previous = frame
        require(key["transition"] in ("hold", "morph") and (index + 1 != len(keys) or key["transition"] == "hold"), "Invalid score transition")
        temporal.validate_genome(key["genome"])
        require(key["genome"]["root_seed"] == seed, "Score root seed differs from retained campaign")
        shape = [(op["instance_id"], op["type_id"], op["type_version"], tuple((n, v["kind"]) for n, v in op["parameters"].items())) for op in key["genome"]["operators"]]
        if topology is None:
            topology = shape
        require(topology == shape, "Score changes ordered typed topology")
        genome = research.canonical_genome(key["genome"])
        require(identity(key["genome_identity"]) == research.sha(genome), "Key genome identity differs")
        if key_assets:
            require(package.read(f"key-{index:02d}.fmgenome") == genome, "Editable key genome differs")
    temporal.validate_locks(score["locks"], keys[0]["genome"])
    valid_ids = {op["instance_id"] for op in keys[0]["genome"]["operators"]}
    for kind, cues in (("source", score["source_cues"]), ("reset", score["reset_cues"])):
        sequence(cues, 1 if kind == "source" else 0, 256, kind + " cues")
        previous = -1
        for cue in cues:
            fields(cue, ("frame", "source_indices", "frames_per_source", "mode", "reset_history") if kind == "source" else ("frame", "operators"), kind + " cue")
            frame = integer(cue["frame"], 0, count - 1)
            require(frame > previous, "Cue frames are not strictly increasing")
            if kind == "source":
                require(previous != -1 or frame == 0, "Source cues must begin at zero")
                for index in sequence(cue["source_indices"], 1, 64, "source cue bank"):
                    integer(index, 0, len(sources) - 1)
                integer(cue["frames_per_source"], 1, 4096)
                require(cue["mode"] in ("hold", "loop", "ping-pong"), "Invalid source clock mode")
                temporal.boolean(cue["reset_history"])
            else:
                ids = sequence(cue["operators"], 0, 64, "reset operators")
                require(ids == sorted(set(ids)) and set(ids) <= valid_ids, "Reset addresses invalid instances")
            previous = frame
    return score, raw, research.sha(b"FAULTMINE-SCORE-v1\n" + raw)


class ProofView:
    def __init__(self, package, filename):
        self.package, self.filename, self.root = package, filename, package.root

    def read(self, relative, limit=8 * MIB):
        require(relative == "piece.trajectory.json", "Unexpected proof adapter request")
        return self.package.read(self.filename, limit)

    def json(self, relative):
        return research.parse_json(self.read(relative))


def verify_origin(package, child, child_id, work, width, height, seed, declaration, external=None):
    origin, origin_bytes = canonical_json(package, "piece.manual-origin.json")
    fields(origin, ("format", "version", "child_score_identity", "ordered_ancestors"), "manual origin")
    require(origin["format"] == "faultmine-manual-score-origin" and integer(origin["version"], 1, 1) == 1 and origin["child_score_identity"] == child_id, "Manual child binding differs")
    require(research.sha(origin_bytes) == work["manual_origin_identity"], "Manual origin receipt identity differs")
    ancestors = sequence(origin["ordered_ancestors"], 1, 8, "manual ancestors")
    seen, previous, files, records, proofs = {child_id}, None, {"piece.manual-origin.json"}, [], []
    payload = len(origin_bytes)
    for index, ancestor in enumerate(ancestors):
        fields(ancestor, ("index", "score_identity", "trajectory_identity"), "manual ancestor")
        integer(ancestor["index"], index, index)
        filename = f"piece.manual-parent-{index}.fmscore"
        score, raw, sid = validate_score(package, filename, width, height, seed)
        require(identity(ancestor["score_identity"]) == sid and sid not in seen, "Ancestor identity differs, repeats or cycles")
        seen.add(sid)
        if previous is not None:
            require(score["sources"][:len(previous["sources"])] == previous["sources"], "Ancestor source prefix lost/reordered")
        previous = score
        files.add(filename)
        payload += len(raw)
        trajectory = ancestor["trajectory_identity"]
        proof_bytes = b""
        proof_result = {"present": False}
        if trajectory is not None:
            identity(trajectory)
            filename = f"piece.manual-parent-{index}.trajectory.json"
            _, proof_bytes = canonical_json(package, filename)
            files.add(filename)
            view = ProofView(package, filename)
            research.verify_score_trajectory(view, score, sid, {"trajectory_identity": trajectory}, {"trajectory": {"identity": trajectory, "file": "piece.trajectory.json"}})
            proof_result = temporal.verify_trajectory_semantics(view, score, {"trajectory_identity": trajectory})
            payload += len(proof_bytes)
        records.append((score, raw, proof_bytes))
        proofs.append(proof_result)
    require(payload - len(origin_bytes) <= 16 * MIB, "Manual history exceeds document/proof bound")
    require(child["sources"][:len(previous["sources"])] == previous["sources"], "Child loses/reorders immediate parent source prefix")
    require(ancestors[-1]["score_identity"] == declaration["score_identity"] and ancestors[-1]["trajectory_identity"] == declaration["trajectory_identity"], "Immediate parent differs from campaign plan")
    require([source["identity"] for source in previous["sources"]] == declaration["ordered_source_identities"], "Immediate parent bank differs from campaign plan")
    if external is not None:
        source = research.Package(external / work["parent_directory"])
        require(source.read("piece.fmscore") == records[-1][1], "External exact parent score differs")
        if records[-1][2]:
            require(source.read("piece.trajectory.json") == records[-1][2], "External exact parent typed proof differs")
        for item in previous["sources"]:
            name = "sources/" + item["identity"] + ".bmp"
            require(source.read(name, 64 * MIB + 122) == package.read(name, 64 * MIB + 122), "External parent source bytes differ")
    # Reconstruct the immediate parent's existing manual companion payload,
    # if any, for independently audited import/metadata accounting.
    parent_payload = len(records[-1][1]) + len(records[-1][2])
    if len(records) > 1:
        prior = {"format": "faultmine-manual-score-origin", "version": 1, "child_score_identity": ancestors[-1]["score_identity"], "ordered_ancestors": ancestors[:-1]}
        parent_payload += len(research.compact(prior)) + 1 + sum(len(raw) + len(proof) for _, raw, proof in records[:-1])
    return previous, payload, parent_payload, files, proofs


def manual_child(parent, name, kind, count, photo_id, width, height):
    child = copy.deepcopy(parent)
    old_count = child["frame_count"]
    require(old_count >= 2, "Timeline scaling requires at least two original ticks")
    child["frame_count"] = count
    for entries in (child["keyframes"], child["source_cues"], child["reset_cues"]):
        for entry in entries:
            entry["frame"] = entry["frame"] * (count - 1) // (old_count - 1)
    photo_index = None
    disabled = set()
    if kind == "photograph-restaging":
        photo_index = next((i for i, item in enumerate(child["sources"]) if item["identity"] == photo_id), None)
        if photo_index is None:
            photo_index = len(child["sources"])
            child["sources"].append({"identity": photo_id, "width": width, "height": height})
        child["source_cues"] = [{"frame": 0, "source_indices": [photo_index], "frames_per_source": 1, "mode": "hold", "reset_history": True}]
    if kind == "disable-memory-control":
        for key in child["keyframes"]:
            for op in key["genome"]["operators"]:
                if op["type_id"] == "temporal.memory-reconstruction":
                    op["enabled"] = False
                    disabled.add(op["instance_id"])
            key["genome_identity"] = research.sha(research.canonical_genome(key["genome"]))
        require(disabled, "Control has no disabled memory operator")
    operation = {"format": "faultmine-temporal-manual-operation", "version": 1, "kind": kind,
                 "parent_directory": name,
                 "parent_score_identity": research.sha(b"FAULTMINE-SCORE-v1\n" + research.compact(parent) + b"\n"),
                 "child_score_identity": research.sha(b"FAULTMINE-SCORE-v1\n" + research.compact(child) + b"\n"),
                 "old_frames": old_count, "new_frames": count,
                 "frame_map": "floor(frame*(new_frames-1)/(old_frames-1))", "operator_clocks_rescaled": False,
                 "parent_source_prefix_count": len(parent["sources"]), "photo_source_index": photo_index,
                 "photo_identity": photo_id if photo_index is not None else None,
                 "source_cues_replaced": photo_index is not None, "disabled_memory_instances": sorted(disabled)}
    return child, operation


def verify_exhibition(directory, campaign=None, backend="auto", max_pixels=512 * MIB, native=None, photo=None, timeout=1800):
    started = time.monotonic()
    root = Path(directory).resolve(strict=True)
    external = Path(campaign).resolve(strict=True) if campaign else None
    package = research.Package(root, max_pixels)
    plan, plan_bytes = canonical_json(package, "exhibition.plan.json")
    fields(plan, ("format", "version", "canonical_authority", "parent_campaign_plan_sha256", "photo_identity", "photo_file_sha256", "width", "height", "count", "frames", "works"), "exhibition plan")
    require(plan["format"] == "faultmine-temporal-exhibition-plan" and integer(plan["version"], 1, 1) == 1 and plan["canonical_authority"] == "CPU", "Unsupported exhibition plan")
    integer(plan["count"], 10, 10); integer(plan["frames"], 1600, 1600)
    width, height = integer(plan["width"], 16, 1024), integer(plan["height"], 16, 1024)
    photo_id = identity(plan["photo_identity"]); identity(plan["photo_file_sha256"])
    parent_plan, parent_bytes = canonical_json(package, "parent-campaign.plan.json", 256 * 1024)
    fields(parent_plan, temporal.PLAN_FIELDS + ("edition",), "parent campaign plan")
    require(research.sha(parent_bytes) == plan["parent_campaign_plan_sha256"], "Retained parent plan bytes differ")
    for key in ("temporal_campaign_version", "edition"):
        integer(parent_plan[key], 2, 2)
    for key in ("source_contract_version", "macro_contract_version", "descriptor_version"):
        integer(parent_plan[key], 1, 1)
    require(parent_plan["canonical_authority"] == "CPU" and (parent_plan["width"], parent_plan["height"]) == (width, height), "Parent authority/canvas differs")
    integer(parent_plan["frames"], 12, 192)
    require(type(parent_plan["seed"]) is str and temporal.HEX_SEED.fullmatch(parent_plan["seed"]), "Invalid original seed")
    declared = {}
    for index, item in enumerate(sequence(parent_plan["works"], integer(parent_plan["count"], 18, 20), parent_plan["count"], "parent works")):
        fields(item, temporal.WORK_FIELDS, "parent work")
        name, family, macro = temporal.CATALOGUE[index]
        if index in (7, 14, 18):
            name = {7: "ramp-reconstruction", 14: "spectral-bitplane-morph", 18: "spectral-front-excavation"}[index]
            family = "spectral-ramp"
        require(item["directory"] == f"{index + 1:02d}-{name}" and item["family"] == family and item["macro"] == macro, "Parent catalogue order differs")
        identity(item["score_identity"])
        for sid in sequence(item["ordered_source_identities"], 1, 2, "parent source identities"):
            identity(sid)
        require((item["trajectory_identity"] is None) == (index < 12), "Parent trajectory presence differs")
        if item["trajectory_identity"] is not None:
            identity(item["trajectory_identity"])
        declared[item["directory"]] = item
    if external is not None:
        require(research.Package(external).read("campaign.plan.json") == parent_bytes, "External parent plan differs")
    report, _ = canonical_json(package, "exhibition.json")
    fields(report, ("format", "version", "complete", "count", "frames", "source_pool_bytes", "import_peak_bytes", "peak_working_set_bound", "metadata_reserve_bytes", "authored_metadata_bytes", "pixel_operator_visit_bound", "output_byte_bound", "works"), "exhibition report")
    require(report["format"] == "faultmine-temporal-exhibition" and integer(report["version"], 1, 1) == 1 and temporal.boolean(report["complete"]), "Incomplete exhibition")
    integer(report["count"], 10, 10); integer(report["frames"], 1600, 1600)
    works = sequence(plan["works"], 10, 10, "exhibition works")
    rows = sequence(report["works"], 10, 10, "exhibition report works")
    temporal.strict_entries(root, ("exhibition.plan.json", "parent-campaign.plan.json", "exhibition.json", "OPEN-TEMPORAL-EXHIBITION.html"), [item[0] for item in CATALOGUE])
    pool, source_cache, parent_metadata, results = {}, {}, {}, []
    total_pixels = metric_pixels = visits = output_bound = metadata = maximum_owned = largest_parent_bank = 0
    pixel_bytes = width * height * 4
    for spec, work, row in zip(CATALOGUE, works, rows):
        name, parent_name, count, kind = spec
        fields(work, ("directory", "parent_directory", "score_identity", "frames", "ordered_source_identities", "manual_origin_identity", "operation_identity"), "exhibition work")
        require(work["directory"] == name and work["parent_directory"] == parent_name and integer(work["frames"], count, count) == count, "Exhibition catalogue order differs")
        for key in ("score_identity", "manual_origin_identity", "operation_identity"):
            identity(work[key])
        local = research.Package(root / name, integer(max_pixels - total_pixels, 1, 512 * MIB))
        score, raw, sid = validate_score(local, "piece.fmscore", width, height, parent_plan["seed"], True)
        require(sid == work["score_identity"] and score["frame_count"] == count and [item["identity"] for item in score["sources"]] == work["ordered_source_identities"], "Child score/ordered bank differs from plan")
        parent, origin_size, parent_size, origin_files, proofs = verify_origin(local, score, sid, work, width, height, parent_plan["seed"], declared[parent_name], external)
        require(parent["frame_count"] == parent_plan["frames"], "Retained parent duration differs")
        expected_child, operation = manual_child(parent, parent_name, kind, count, photo_id, width, height)
        require(score == expected_child, "Independent manual timeline/source/control reconstruction differs")
        operation_bytes = research.compact(operation) + b"\n"
        require(local.read("exhibition-operation.json") == operation_bytes and research.sha(operation_bytes) == work["operation_identity"], "Explicit manual operation record differs")
        parent_metadata[parent_name] = parent_size
        largest_parent_bank = max(largest_parent_bank, len(parent["sources"]) * pixel_bytes)
        own_metadata = len(raw) + origin_size + len(operation_bytes)
        metadata += own_metadata
        expected_files = {"piece.fmscore", "frames.json", "render.plan.json", "OPEN-SCORE.html", "stack.fmproj", "temporal-analysis.json", "cover.bmp", "contact-sheet.bmp", "contact-sheet.json", "exhibition-operation.json"} | origin_files | {f"key-{i:02d}.fmgenome" for i in range(len(score["keyframes"]))}
        temporal.strict_entries(local.root, expected_files, ("sources", "frames"))
        temporal.strict_entries(local.root / "sources", {item["identity"] + ".bmp" for item in score["sources"]})
        temporal.strict_entries(local.root / "frames", {f"frame-{i:06d}{suffix}" for i in range(count) for suffix in (".bmp", ".receipt.json")})
        render = local.json("render.plan.json")
        fields(render, ("score_export_version", "score_identity", "begin", "end", "format", "canonical_authority", "source_provenance_identity", "trajectory_identity", "manual_origin_identity"), "render plan")
        require(render["manual_origin_identity"] == work["manual_origin_identity"] and render["trajectory_identity"] is None and render["source_provenance_identity"] is None, "Child relabels manual origin as a typed/laboratory derivation")
        manifest = local.json("frames.json")
        fields(manifest, ("score_export_version", "score_identity", "begin", "end", "source_provenance", "trajectory", "manual_origin", "frames"), "frame manifest")
        require(manifest["manual_origin"] == {"identity": work["manual_origin_identity"], "file": "piece.manual-origin.json"}, "Frame manifest origin binding differs")
        for frame, entry in enumerate(sequence(manifest["frames"], count, count, "manifest frames")):
            fields(entry, ("file", "receipt"), "frame entry")
            require(entry["file"] == f"frames/frame-{frame:06d}.bmp", "Frame file order differs")
            receipt = entry["receipt"]
            for key in ("policy_version", "frame_index", "source_index", "source_cue_frame"):
                integer(receipt[key], 0, 4096)
            require(local.read(f"frames/frame-{frame:06d}.receipt.json") == research.compact(receipt) + b"\n", "Standalone receipt is not byte-exact canonical JSON")
        base = research.verify_score(local)
        require(base["identity"] == sid and base["first_frame"] == 0 and base["frames"] == count, "Export range/identity differs")
        for item in score["sources"]:
            image = local.image("sources/" + item["identity"] + ".bmp")
            if item["identity"] in pool:
                require(image == pool[item["identity"]], "Normalized source bytes differ between children")
            pool[item["identity"]] = image
        family = declared[parent_name]["family"]
        if family not in source_cache:
            recipe = {"format": "faultmine-temporal-study-source", "version": 1, "family": family, "width": width, "height": height, "seed": parent_plan["seed"]}
            source_cache[family] = temporal.generated_temporal_source(recipe)
        generated = source_cache[family]
        require(len(parent["sources"]) == 1 and research.normalized_identity(generated) == parent["sources"][0]["identity"] and pool[parent["sources"][0]["identity"]] == generated, "Independent original source recipe differs")
        if kind == "photograph-restaging":
            require(research.sha(local.read("sources/" + photo_id + ".bmp", 64 * MIB + 122)) == plan["photo_file_sha256"], "Pinned photograph file bytes differ")
        # An initial stack project opens the explicitly selected source. The
        # full ordered bank remains authoritative in the independently checked score.
        project_score = dict(score)
        project_score["sources"] = [score["sources"][score["source_cues"][0]["source_indices"][0]]]
        temporal.verify_project(local, project_score)
        fields(row, temporal.ROW_FIELDS + temporal.ROW_V2_EXTRA + ("pixel_operator_visit_bound", "output_byte_bound"), "exhibition row")
        require(row["directory"] == name and row["score_identity"] == sid and integer(row["frames"], count, count) == count, "Report order/identity differs")
        memory = temporal.cursor_memory(score, manifest)
        for key, value in memory.items():
            require(integer(row[key], 0, 512 * MIB) == value, "Independent memory estimate differs: " + key)
        analysis = temporal.verify_analysis(local, sid, width, height, count, base["output_identities"], backend)
        require(integer(row["distinct_pixel_identities"], 1, count) == len(set(base["output_identities"])) and integer(row["phase_events"], 0, count) == analysis["phase_events"], "Diversity/phase summary differs")
        temporal.verify_contact_assets(local, width, height, count)
        expected = {"analysis_peak_bytes": analysis["memory"]["peak_bytes"], "contact_payload_peak_bytes": 36 * pixel_bytes}
        expected["export_peak_bytes"] = memory["source_bytes"] + memory["cursor_peak_bytes"] + 2 * pixel_bytes + 16 * MIB
        expected["postprocess_peak_bytes"] = expected["analysis_peak_bytes"] + expected["contact_payload_peak_bytes"] + 16 * MIB
        expected["owned_peak_bytes"] = max(expected["export_peak_bytes"], expected["postprocess_peak_bytes"])
        maximum_ops = max(1, *(len(key["genome"]["operators"]) for key in score["keyframes"]))
        expected["pixel_operator_visit_bound"] = width * height * count * maximum_ops
        expected["output_byte_bound"] = (count + 16 + len(score["sources"])) * (pixel_bytes + 4096) + 4 * own_metadata + MIB
        for key, value in expected.items():
            require(integer(row[key], 0, 1024 * MIB) == value, "Independent work resource accounting differs: " + key)
        visits += expected["pixel_operator_visit_bound"]
        output_bound += expected["output_byte_bound"]
        maximum_owned = max(maximum_owned, expected["owned_peak_bytes"])
        total_pixels += local.pixel_visits
        metric_pixels += analysis["full_resolution_pixel_frames"]
        results.append({"directory": name, "score_identity": sid, "frames": count, "parent": parent_name, "manual_operation": kind, "ordered_parent_proofs": proofs, "distinct_pixel_identities": row["distinct_pixel_identities"], "analysis": analysis, "cursor_memory": memory})
    source_bytes = len(pool) * pixel_bytes
    import_peak = largest_parent_bank + 3 * pixel_bytes + 16 * MIB
    peak = source_bytes + max(maximum_owned, import_peak)
    expected_root = {"source_pool_bytes": source_bytes, "import_peak_bytes": import_peak, "peak_working_set_bound": peak, "metadata_reserve_bytes": 16 * MIB, "authored_metadata_bytes": metadata + sum(parent_metadata.values()), "pixel_operator_visit_bound": visits, "output_byte_bound": output_bound}
    for key, value in expected_root.items():
        require(integer(report[key], 0, 1024 * MIB) == value, "Independent exhibition admission differs: " + key)
    require(visits <= 512 * MIB and output_bound <= 1024 * MIB and peak <= 512 * MIB and report["authored_metadata_bytes"] <= 16 * MIB, "Exhibition exceeds bounded contract")
    require(research.normalized_identity(pool[photo_id]) == photo_id, "Missing pinned photograph")
    evidence, before = temporal.file_evidence(root)
    require(evidence["stored_bytes"] <= output_bound, "Actual output exceeds declared output bound")
    native_report = {"performed": False}
    if native is not None:
        require(external is not None and photo is not None, "Native replay requires --campaign and --photo")
        command = [str(Path(native).resolve(strict=True)), "--campaign", str(external), "--photo", str(Path(photo).resolve(strict=True)), "--out", str(root), "--verify"]
        completed = subprocess.run(command, capture_output=True, text=True, timeout=timeout, encoding="utf-8")
        require(completed.returncode == 0, "Fresh native exhibition replay failed: " + completed.stderr[-4000:])
        after_evidence, after = temporal.file_evidence(root)
        require(after_evidence == evidence and after == before, "Read-only native verification changed artifact bytes or metadata")
        native_report = {"performed": True, "exit_code": completed.returncode, "frames": 1600, "read_only_bytes_and_mtime": True, "stdout": completed.stdout}
    return {"format": "faultmine-independent-temporal-exhibition-verification", "version": 1, "passed": True, "works": 10, "frames": 1600, "all_metrics_recomputed": True, "metrics_per_frame": 13, "full_resolution_metric_pixel_frames": metric_pixels, "normalized_image_pixel_visits": total_pixels, "procedural_source_pixel_visits": len(source_cache) * width * height, "parent_campaign_plan_sha256": plan["parent_campaign_plan_sha256"], "exhibition_plan_sha256": research.sha(plan_bytes), "photo_identity": photo_id, "evidence": evidence, "resources": expected_root, "native_fresh_replay": native_report, "results": results, "elapsed_seconds": round(time.monotonic() - started, 6)}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--campaign", type=Path)
    parser.add_argument("--backend", choices=("auto", "numpy", "python"), default="auto")
    parser.add_argument("--max-pixels", type=int, default=512 * MIB)
    parser.add_argument("--native", type=Path)
    parser.add_argument("--photo", type=Path)
    parser.add_argument("--timeout", type=int, default=1800)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args(argv)
    try:
        if args.report:
            require(not args.report.resolve().is_relative_to(args.directory.resolve()), "Verification report must be outside the immutable exhibition")
        report = verify_exhibition(args.directory, args.campaign, args.backend, args.max_pixels, args.native, args.photo, args.timeout)
        text = json.dumps(report, indent=2, ensure_ascii=False) + "\n"
        if args.report:
            args.report.parent.mkdir(parents=True, exist_ok=True)
            args.report.write_text(text, encoding="utf-8")
        print(f"PASS: 10 works / 1600 frames / all 13 full-frame metrics / {report['elapsed_seconds']:.6f}s")
        return 0
    except (research.ReviewError, OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
        print("FAIL: " + str(error), file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
