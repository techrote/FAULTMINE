#!/usr/bin/env python3
"""Read-only independent verification of FAULTMINE temporal campaign editions 1/2.

Reuses the adjacent research verifier for canonical BMP, score, receipt and
ordered-parent bindings. Replays procedural source recipes and recomputes every
temporal measurement from every full-resolution exported frame. NumPy, when
installed, accelerates the same integer reference calculation; --backend python
selects the standard-library implementation. Neither backend renders faults.
Optional --native adds a separate fresh CPU replay. Reports must be outside the
immutable bundle.
"""
from __future__ import annotations

import argparse
from collections import deque
import copy
import importlib.util
import json
from pathlib import Path
import re
import subprocess
import sys
import time

_RESEARCH = Path(__file__).with_name("verify-research-review.py")
_SPEC = importlib.util.spec_from_file_location("faultmine_research_verifier", _RESEARCH)
if _SPEC is None or _SPEC.loader is None:
    raise RuntimeError("Adjacent verify-research-review.py is required")
research = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(research)
ReviewError, require, integer = research.ReviewError, research.require, research.integer
SCALE, MIB = 65535, 1024 * 1024
IDENTITY = research.IDENTITY
HEX_SEED = re.compile(r"^[0-9a-f]{16}$")
HEX_INSTANCE = re.compile(r"^[0-9a-f]{32}$")
METRICS = ("motion-energy", "changed-occupancy", "damage-occupancy", "persistence",
           "propagation", "recovery", "recurrence", "colour-drift",
           "structural-survival", "instability", "reference-similarity",
           "alpha-motion", "phase-delta")
CATALOGUE = (
    ("vault-ignition", "vault", "excitable-glass"),
    ("tidal-fracture", "tidal-contours", "excitable-glass"),
    ("terrace-fever", "terraced-city", "excitable-glass"),
    ("woven-refractory", "woven-garden", "refractory-orchard"),
    ("orchard-afterimage", "vault", "refractory-orchard"),
    ("spectral-lesion", "spectral-ramp", "refractory-orchard"),
    ("vault-attrition", "vault", "memory-erosion"),
    ("tidal-reconstruction", "tidal-contours", "reconstruction-front"),
    ("terrace-relapse", "terraced-city", "raster-relapse"),
    ("woven-bitplanes", "woven-garden", "bitplane-tide"),
    ("spectral-memory-cut", "spectral-ramp", "memory-erosion"),
    ("spectral-memory-reset", "spectral-ramp", "memory-erosion"),
    ("vault-fracture-morph", "vault", "excitable-glass"),
    ("city-repair-morph", "terraced-city", "reconstruction-front"),
    ("woven-bitplane-morph", "woven-garden", "bitplane-tide"),
    ("contour-relapse-morph", "tidal-contours", "raster-relapse"),
    ("vault-excavation", "vault", "excitable-glass"),
    ("city-excavation", "terraced-city", "memory-erosion"),
    ("woven-excavation", "woven-garden", "refractory-orchard"),
    ("contour-excavation", "tidal-contours", "reconstruction-front"),
)
KNOWN_TYPES = {
    "fault.address-fracture", "fault.bitplane-coupling", "fault.erasure-reconstruction",
    "temporal.excitable-fracture", "temporal.memory-reconstruction",
    "temporal.channel-time", "temporal.raster-sync",
}
PLAN_FIELDS = ("temporal_campaign_version", "source_contract_version",
               "macro_contract_version", "descriptor_version", "canonical_authority",
               "width", "height", "frames", "seed", "count", "works")
WORK_FIELDS = ("directory", "family", "macro", "score_identity",
               "ordered_source_identities", "trajectory_identity")
ROW_FIELDS = ("directory", "score_identity", "distinct_pixel_identities", "frames",
              "phase_events", "source_bytes", "retained_bytes", "private_field_bytes",
              "working_bytes", "cursor_peak_bytes")
ROW_V2_EXTRA = ("analysis_peak_bytes", "contact_payload_peak_bytes",
                "export_peak_bytes", "postprocess_peak_bytes", "owned_peak_bytes")
REPORT_FIELDS = ("temporal_campaign_version", "complete", "pixel_operator_visit_bound",
                 "output_byte_bound", "works")
REPORT_V2_EXTRA = ("edition", "source_bank_bytes", "peak_working_set_bound",
                   "metadata_reserve_bytes")


def fields(value, keys, context):
    require(type(value) is dict and set(value) == set(keys), "Unknown/missing " + context + " fields")


def sequence(value, low, high, context):
    require(type(value) is list and low <= len(value) <= high, "Invalid bounded " + context)
    return value


def identity(value):
    require(type(value) is str and IDENTITY.fullmatch(value) is not None, "Invalid lowercase SHA-256 identity")
    return value


def boolean(value):
    require(type(value) is bool, "Expected exact JSON Boolean")
    return value


def fraction(numerator, denominator):
    return (int(numerator) * SCALE + int(denominator) // 2) // int(denominator) if denominator else 0


def strict_entries(directory, files, directories=()):
    expected = set(files) | set(directories)
    actual = set()
    for path in directory.iterdir():
        require(len(actual) < 10000, "Directory item ceiling exceeded")
        require(not path.is_symlink(), "Symlink is not a portable temporal artifact")
        require(path.name in expected, "Unlisted temporal artifact: " + str(path))
        require(path.is_dir() if path.name in directories else path.is_file(),
                "Temporal artifact has the wrong filesystem type: " + str(path))
        actual.add(path.name)
    require(actual == expected, "Missing temporal artifact in " + str(directory))


def mix64(value):
    mask = (1 << 64) - 1
    value &= mask
    value = ((value ^ (value >> 30)) * 0xBF58476D1CE4E5B9) & mask
    value = ((value ^ (value >> 27)) * 0x94D049BB133111EB) & mask
    return value ^ (value >> 31)


def generated_temporal_source(recipe):
    fields(recipe, ("format", "version", "family", "width", "height", "seed"), "temporal source recipe")
    require(recipe["format"] == "faultmine-temporal-study-source", "Unsupported temporal source format")
    integer(recipe["version"], 1, 1)
    width, height = integer(recipe["width"], 1, 1024), integer(recipe["height"], 1, 1024)
    require(type(recipe["seed"]) is str and HEX_SEED.fullmatch(recipe["seed"]), "Invalid source seed")
    seed = int(recipe["seed"], 16)
    family = recipe["family"]
    require(family in {item[1] for item in CATALOGUE}, "Unsupported temporal source family")
    ink, teal, bone = (9, 17, 29), (39, 149, 148), (230, 218, 173)
    rust, violet, pale = (189, 86, 53), (103, 73, 123), (167, 209, 190)
    phase = mix64(seed) % 256

    def blend(a, b, weight):
        return tuple((left * (256 - weight) + right * weight + 128) // 256
                     for left, right in zip(a, b))

    def triangle(value, period):
        p = value % period
        return min(p, period - p) * 512 // period

    pixels = bytearray()
    for y in range(height):
        v = y * 1024 // height
        for x in range(width):
            u = x * 1024 // width
            if family == "vault":
                dx, dy = abs(u - 512), abs(v - 496)
                radius = dx * dx + dy * dy
                colour = blend(ink, violet, 48 + v // 12)
                if v < 496 and 36000 < radius < 228000:
                    colour = blend(teal, bone, 32 + (radius // 12000) % 7 * 24)
                    if radius % 12000 < 1400:
                        colour = bone
                if v >= 496 and 176 < dx < 472:
                    rib = (dx - 176) % 56
                    colour = pale if rib < 5 else blend(teal, bone, 28 + rib * 3)
                if dx < 112 and 280 < v < 864:
                    colour = blend(rust, bone, (v - 280) * 256 // 584)
                    if abs(u % 64 - 32) > 28 or v % 80 < 6:
                        colour = ink
                if v > 896:
                    colour = blend(ink, teal, 80 if (u // 48 + v // 32) % 2 else 24)
            elif family == "terraced-city":
                column = u // 64
                roof = 144 + mix64(seed + column * 71) % 8 * 64
                colour = blend(ink, violet, v // 5)
                if v >= roof:
                    colour = blend(blend(teal, rust, column % 5 * 48), ink, u % 64 * 2)
                    if u % 64 < 4 or (v - roof) % 64 < 4:
                        colour = bone
                    if 10 < u % 32 < 22 and 16 < v % 48 < 28:
                        colour = pale
                if v > 864 and (u + v // 2) % 160 < 9:
                    colour = rust
            elif family == "tidal-contours":
                a = triangle(u + phase + triangle(v, 512), 384)
                b = triangle(v + triangle(u + phase, 640), 448)
                field = (a * 3 + b * 2 + u // 8 + v // 16) % 768
                colour = blend(ink, teal, min(256, field // 2))
                if field > 384:
                    colour = blend(teal, rust, min(256, field - 384))
                if field % 48 < 5:
                    colour = bone
                elif field % 48 < 9:
                    colour = ink
            elif family == "woven-garden":
                dx, dy = abs(u % 128 - 64), abs(v % 128 - 64)
                ring = dx * dx + dy * dy
                tone = mix64(seed + u // 128 + v // 128 * 31) % 192
                colour = blend(ink, violet, 40)
                if ring < 3400:
                    colour = blend(teal, rust, tone)
                if 2000 < ring < 2600:
                    colour = bone
                if (dx < 8 and dy < 52) or (dy < 8 and dx < 52):
                    colour = pale
                if (u + v + phase) % 256 < 5:
                    colour = rust
            else:
                colour = blend(blend(ink, teal, u // 4), bone, v // 5)
                dx, dy = abs(u - 512), abs(v - 512)
                radius = dx * dx + dy * dy
                if 70000 < radius < 100000:
                    colour = rust
                if dx < 8 or dy < 8:
                    colour = pale
                if 80 < u < 272 and 688 < v < 880:
                    colour = violet
            pixels.extend((*colour, 255))
    return width, height, bytes(pixels)


def validate_genome(genome):
    research.canonical_genome(genome)
    integer(genome["schema_version"], 1, 1)
    integer(genome["engine_contract_version"], 1, 1)
    require(type(genome["root_seed"]) is str and HEX_SEED.fullmatch(genome["root_seed"]), "Invalid genome seed")
    ids = set()
    for op in sequence(genome["operators"], 1, 64, "operators"):
        require(type(op["instance_id"]) is str and HEX_INSTANCE.fullmatch(op["instance_id"]), "Invalid instance ID")
        require(op["instance_id"] not in ids, "Duplicate operator instance ID")
        ids.add(op["instance_id"])
        require(op["type_id"] in KNOWN_TYPES, "Independent temporal verifier does not admit this operator type")
        integer(op["type_version"], 1, 1)
        boolean(op["enabled"])
        require(type(op["parameters"]) is dict and len(op["parameters"]) <= 128, "Invalid parameter count")
        for name, parameter in op["parameters"].items():
            require(type(name) is str and re.fullmatch(r"[a-z][a-z0-9_]{0,63}", name), "Invalid parameter name")
            fields(parameter, ("kind", "value"), "typed parameter")
            kind, value = parameter["kind"], parameter["value"]
            if kind == "u64":
                integer(value)
            elif kind == "i64":
                integer(value, -(1 << 63), (1 << 63) - 1)
            elif kind == "bool":
                boolean(value)
            else:
                require(kind == "string" and type(value) is str and len(value) <= 4096, "Invalid typed string gene")


def validate_locks(locks, genome):
    fields(locks, ("operators", "parameters"), "locks")
    ops = {op["instance_id"]: op for op in genome["operators"]}
    ids = sequence(locks["operators"], 0, 64, "operator locks")
    require(ids == sorted(set(ids)) and all(item in ops for item in ids), "Invalid/unsorted operator locks")
    seen = []
    for item in sequence(locks["parameters"], 0, 4096, "parameter locks"):
        fields(item, ("instance_id", "parameter"), "parameter lock")
        key = (item["instance_id"], item["parameter"])
        require(key[0] in ops and key[1] in ops[key[0]]["parameters"], "Lock addresses an absent parameter")
        seen.append(key)
    require(seen == sorted(set(seen)), "Invalid/unsorted parameter locks")


def morph(first, second, numerator, denominator, locks):
    # All numeric descriptors of the seven admitted campaign types are ranged
    # integers. Other typed genes and enabled flags switch at exact halfway.
    require(0 <= numerator <= denominator and denominator > 0, "Invalid morph fraction")
    require(len(first["operators"]) == len(second["operators"]), "Morph topology differs")
    child = copy.deepcopy(first)
    locked = {(item["instance_id"], item["parameter"]) for item in locks["parameters"]}
    use_second = numerator * 2 >= denominator
    for op, target in zip(child["operators"], second["operators"]):
        require(all(op[key] == target[key] for key in ("instance_id", "type_id", "type_version")) and
                op["parameters"].keys() == target["parameters"].keys(), "Morph ordered topology differs")
        if op["instance_id"] in locks["operators"]:
            continue
        if use_second:
            op["enabled"] = target["enabled"]
        for name, parameter in op["parameters"].items():
            if (op["instance_id"], name) in locked:
                continue
            other = target["parameters"][name]
            require(parameter["kind"] == other["kind"], "Morph parameter type differs")
            if parameter["kind"] in ("i64", "u64"):
                a, b = parameter["value"], other["value"]
                step = abs(b - a) * numerator // denominator
                parameter["value"] = a + step if b >= a else a - step
            elif use_second:
                parameter["value"] = other["value"]
    return child


def evaluated_genomes(score):
    keys = score["keyframes"]
    index = 0
    for frame in range(score["frame_count"]):
        while index + 1 < len(keys) and keys[index + 1]["frame"] <= frame:
            index += 1
        key = keys[index]
        if key["transition"] == "morph" and index + 1 < len(keys) and frame != key["frame"]:
            yield morph(key["genome"], keys[index + 1]["genome"], frame - key["frame"],
                        keys[index + 1]["frame"] - key["frame"], score["locks"])
        else:
            yield key["genome"]


class MetricReplay:
    """Streaming integer reference: two RGBA frames, bounded luma ring/masks."""
    def __init__(self, width, height, spec, backend="auto"):
        self.width, self.height, self.pixels = width, height, width * height
        self.change, self.edge = spec["change_threshold"], spec["edge_threshold"]
        self.lag, self.phase = spec["recurrence_lag"], spec["phase_threshold"]
        self.frames = 0
        self.reference = self.previous = self.reference_luma = None
        self.previous_damage = None
        self.reference_channels = None
        self.previous_count = self.previous_motion = self.previous_occupancy = 0
        self.ring = deque(maxlen=self.lag)
        self.np = None
        if backend != "python":
            try:
                import numpy as np
                self.np = np
            except ImportError:
                require(backend != "numpy", "--backend numpy requires NumPy")
        self.backend = "numpy" if self.np is not None else "python"

    def observe(self, image):
        require(image[:2] == (self.width, self.height), "Metric replay canvas changed")
        stats = self._numpy(image[2]) if self.np is not None else self._python(image[2])
        first = self.frames == 0
        denominator = self.pixels * 3 * 255
        motion = fraction(stats["motion"], denominator)
        occupancy = fraction(stats["damage_count"], self.pixels)
        values = dict.fromkeys(METRICS)
        values["motion-energy"] = None if first else motion
        values["changed-occupancy"] = None if first else fraction(stats["changed"], self.pixels)
        values["damage-occupancy"] = occupancy
        if self.previous_count:
            values["persistence"] = fraction(stats["persistent"], self.previous_count)
            values["recovery"] = fraction(self.previous_count - stats["persistent"], self.previous_count)
            if stats["new_count"]:
                values["propagation"] = fraction(stats["propagated"], stats["new_count"])
        if self.frames >= self.lag:
            values["recurrence"] = SCALE - fraction(stats["recurrence"], self.pixels * 255)
        drift = sum(abs(int(a) - int(b)) for a, b in zip(stats["channels"], self.reference_channels))
        values["colour-drift"] = fraction(drift, denominator)
        if stats["reference_edges"]:
            values["structural-survival"] = fraction(stats["surviving"], stats["reference_edges"])
        if self.frames >= 2:
            values["instability"] = abs(motion - self.previous_motion)
        values["reference-similarity"] = SCALE - fraction(stats["reference_difference"], denominator)
        values["alpha-motion"] = None if first else fraction(stats["alpha"], self.pixels * 255)
        if not first:
            values["phase-delta"] = abs(occupancy - self.previous_occupancy)
        phase_event = not first and values["phase-delta"] >= self.phase
        self.previous_count = stats["damage_count"]
        self.previous_motion, self.previous_occupancy = motion, occupancy
        self.frames += 1
        return values, phase_event

    def _python(self, rgba):
        first = self.frames == 0
        if first:
            self.reference = rgba
            self.reference_luma = bytearray(self.pixels)
            self.previous_damage = bytearray(self.pixels)
        reference, previous = self.reference, self.previous
        luma, damage = bytearray(self.pixels), bytearray(self.pixels)
        channels = [0, 0, 0]
        motion = alpha = reference_difference = changed = damage_count = persistent = new_count = recurrence = 0
        lagged = self.ring[0] if self.frames >= self.lag else None
        for pixel in range(self.pixels):
            at = pixel * 4
            maximum_motion = maximum_damage = 0
            for channel in range(3):
                value = rgba[at + channel]
                channels[channel] += value
                difference = abs(value - reference[at + channel])
                reference_difference += difference
                maximum_damage = max(maximum_damage, difference)
                if not first:
                    difference = abs(value - previous[at + channel])
                    motion += difference
                    maximum_motion = max(maximum_motion, difference)
            if not first:
                alpha += abs(rgba[at + 3] - previous[at + 3])
                changed += maximum_motion >= self.change
            luma[pixel] = (54 * rgba[at] + 183 * rgba[at + 1] + 19 * rgba[at + 2] + 128) // 256
            if first:
                self.reference_luma[pixel] = luma[pixel]
            if lagged is not None:
                recurrence += abs(luma[pixel] - lagged[pixel])
            damage[pixel] = maximum_damage >= self.change
            if damage[pixel]:
                damage_count += 1
                if self.previous_damage[pixel]:
                    persistent += 1
                else:
                    new_count += 1
        if first:
            self.reference_channels = channels[:]
        reference_edges = surviving = propagated = 0
        width, height = self.width, self.height
        for y in range(height):
            for x in range(width):
                p = y * width + x
                for q in ((p + 1 if x + 1 < width else None),
                          (p + width if y + 1 < height else None)):
                    if q is None:
                        continue
                    initial = self.reference_luma[q] - self.reference_luma[p]
                    if abs(initial) < self.edge:
                        continue
                    reference_edges += abs(initial)
                    current = luma[q] - luma[p]
                    if (initial > 0 and current > 0) or (initial < 0 and current < 0):
                        surviving += min(abs(initial), abs(current))
                if damage[p] and not self.previous_damage[p]:
                    adjacent = ((x > 0 and self.previous_damage[p - 1]) or
                                (x + 1 < width and self.previous_damage[p + 1]) or
                                (y > 0 and self.previous_damage[p - width]) or
                                (y + 1 < height and self.previous_damage[p + width]))
                    propagated += bool(adjacent)
        self.previous, self.previous_damage = rgba, damage
        self.ring.append(luma)
        return locals()

    def _numpy(self, pixels):
        np = self.np
        rgba = np.frombuffer(pixels, dtype=np.uint8).reshape(self.height, self.width, 4)
        first = self.frames == 0
        luma = ((rgba[:, :, 0].astype(np.uint32) * 54 +
                 rgba[:, :, 1].astype(np.uint32) * 183 +
                 rgba[:, :, 2].astype(np.uint32) * 19 + 128) // 256).astype(np.uint8)
        if first:
            self.reference = rgba
            self.reference_luma = luma
            self.previous_damage = np.zeros((self.height, self.width), dtype=np.bool_)
        channels = rgba[:, :, :3].sum(axis=(0, 1), dtype=np.int64)
        if first:
            self.reference_channels = channels.copy()
        delta = np.abs(rgba[:, :, :3].astype(np.int16) - self.reference[:, :, :3])
        reference_difference = int(delta.sum(dtype=np.int64))
        damage = delta.max(axis=2) >= self.change
        del delta
        motion = alpha = changed = 0
        if not first:
            delta = np.abs(rgba[:, :, :3].astype(np.int16) - self.previous[:, :, :3])
            motion = int(delta.sum(dtype=np.int64))
            changed = int(np.count_nonzero(delta.max(axis=2) >= self.change))
            del delta
            alpha = int(np.abs(rgba[:, :, 3].astype(np.int16) -
                               self.previous[:, :, 3]).sum(dtype=np.int64))
        damage_count = int(np.count_nonzero(damage))
        persistent = int(np.count_nonzero(damage & self.previous_damage))
        new_damage = damage & ~self.previous_damage
        new_count = int(np.count_nonzero(new_damage))
        adjacent = np.zeros_like(damage)
        adjacent[:, 1:] |= self.previous_damage[:, :-1]
        adjacent[:, :-1] |= self.previous_damage[:, 1:]
        adjacent[1:, :] |= self.previous_damage[:-1, :]
        adjacent[:-1, :] |= self.previous_damage[1:, :]
        propagated = int(np.count_nonzero(new_damage & adjacent))
        recurrence = 0
        if self.frames >= self.lag:
            recurrence = int(np.abs(luma.astype(np.int16) - self.ring[0]).sum(dtype=np.int64))
        reference_edges = surviving = 0
        for axis in (0, 1):
            initial = np.diff(self.reference_luma.astype(np.int16), axis=axis)
            current = np.diff(luma.astype(np.int16), axis=axis)
            edge = np.abs(initial) >= self.edge
            reference_edges += int(np.abs(initial)[edge].sum(dtype=np.int64))
            same = ((initial > 0) & (current > 0)) | ((initial < 0) & (current < 0))
            surviving += int(np.minimum(np.abs(initial), np.abs(current))[edge & same].sum(dtype=np.int64))
        self.previous, self.previous_damage = rgba, damage
        self.ring.append(luma)
        return locals()


def analysis_memory(width, height, count, lag, limit):
    pixels = width * height
    memory = {
        "retained_image_bytes": pixels * (10 + lag),
        "working_image_bytes": pixels * 2,
        "frame_record_bytes": count * 160,
        "fixed_workspace_bytes": 8192,
        "serialization_bytes": 4 * MIB + 1,
        "caller_input_bytes": pixels * 4,
    }
    memory["peak_bytes"] = sum(memory.values())
    memory["limit_bytes"] = integer(limit, 1, 64 * MIB)
    require(memory["peak_bytes"] <= limit, "Analysis memory exceeds its own ceiling")
    return memory


def verify_analysis(package, score_id, width, height, count, output_ids, backend):
    wrapper = package.json("temporal-analysis.json")
    fields(wrapper, ("format", "version", "score_identity", "analysis"), "score analysis")
    require(wrapper["format"] == "faultmine-score-temporal-analysis" and
            integer(wrapper["version"], 1, 1) == 1 and wrapper["score_identity"] == score_id,
            "Temporal analysis is bound to a different score")
    analysis = wrapper["analysis"]
    fields(analysis, ("format", "version", "width", "height", "frame_begin",
                     "frame_end_exclusive", "reference_frame", "observed_frames",
                     "complete", "recurrence_lag", "change_threshold", "edge_threshold",
                     "phase_threshold", "phase_events", "memory", "summary", "frames"), "analysis")
    require(analysis["format"] == "faultmine-temporal-analysis", "Unsupported analysis format")
    integer(analysis["version"], 1, 1)
    require((analysis["width"], analysis["height"]) == (width, height), "Analysis canvas differs")
    require(integer(analysis["frame_begin"], 0, 0) == 0 and
            integer(analysis["reference_frame"], 0, 0) == 0 and
            integer(analysis["frame_end_exclusive"], count, count) == count and
            integer(analysis["observed_frames"], count, count) == count and
            boolean(analysis["complete"]), "Incomplete or shifted campaign analysis")
    lag = integer(analysis["recurrence_lag"], 1, 8)
    integer(analysis["change_threshold"], 1, 255)
    integer(analysis["edge_threshold"], 1, 255)
    integer(analysis["phase_threshold"], 1, SCALE)
    integer(analysis["phase_events"], 0, count - 1)
    require(analysis["memory"] == analysis_memory(width, height, count, lag, analysis["memory"]["limit_bytes"]),
            "Analysis memory accounting differs from independent admission")
    fields(analysis["summary"], METRICS, "analysis summary")
    records = sequence(analysis["frames"], count, count, "analysis frames")
    calculator = MetricReplay(width, height, analysis, backend)
    observed = {metric: [] for metric in METRICS}
    phase_events = 0
    for frame, record in enumerate(records):
        fields(record, ("frame", "output_identity", "metrics", "phase_event"), "frame observation")
        require(integer(record["frame"], frame, frame) == frame and
                identity(record["output_identity"]) == output_ids[frame], "Analysis frame order or normalized pixel binding differs")
        fields(record["metrics"], METRICS, "frame metrics")
        for value in record["metrics"].values():
            if value is not None:
                integer(value, 0, SCALE)
        boolean(record["phase_event"])
        image = package.image(f"frames/frame-{frame:06d}.bmp")
        calculated, event = calculator.observe(image)
        require(record["metrics"] == calculated,
                f"Independent full-frame temporal metrics/availability differ at frame {frame}")
        require(record["phase_event"] == event, f"Phase event differs at frame {frame}")
        phase_events += event
        for metric, value in calculated.items():
            if value is not None:
                observed[metric].append(value)
    for metric, values in observed.items():
        summary = analysis["summary"][metric]
        fields(summary, ("samples", "mean", "minimum", "maximum"), "metric summary")
        expected = {"samples": len(values),
                    "mean": (sum(values) + len(values) // 2) // len(values) if values else None,
                    "minimum": min(values) if values else None,
                    "maximum": max(values) if values else None}
        require(summary == expected, "Independent metric summary differs: " + metric)
        integer(summary["samples"], 0, count)
        for value in (summary["mean"], summary["minimum"], summary["maximum"]):
            if value is not None:
                integer(value, 0, SCALE)
    require(analysis["phase_events"] == phase_events, "Analysis phase-event total differs")
    return {"frames_recomputed": count, "metrics_per_frame": len(METRICS),
            "full_resolution_pixel_frames": width * height * count,
            "phase_events": phase_events, "backend": calculator.backend,
            "memory": analysis["memory"], "summary": analysis["summary"]}


def validate_score_shape(package, plan, work):
    score = package.json("piece.fmscore")
    score_fields = ("format", "schema_version", "policy_version", "engine_contract_version",
                    "frame_count", "sources", "keyframes", "locks", "source_cues", "reset_cues")
    fields(score, score_fields, "score")
    require(score["format"] == "faultmine-score", "Unsupported score format")
    for version in ("schema_version", "policy_version", "engine_contract_version"):
        integer(score[version], 1, 1)
    count = integer(score["frame_count"], plan["frames"], plan["frames"])
    sources = sequence(score["sources"], 1, 2, "campaign source bank")
    for source in sources:
        fields(source, ("identity", "width", "height"), "source bank")
        identity(source["identity"])
        require(integer(source["width"], plan["width"], plan["width"]) == plan["width"] and
                integer(source["height"], plan["height"], plan["height"]) == plan["height"], "Source canvas differs")
    require([source["identity"] for source in sources] == work["ordered_source_identities"], "Ordered source bank differs from campaign plan")
    keys = sequence(score["keyframes"], 1, 64, "keyframes")
    before = -1
    topology = None
    for index, key in enumerate(keys):
        fields(key, ("frame", "transition", "genome_identity", "genome"), "keyframe")
        frame = integer(key["frame"], 0, count - 1)
        require(frame > before and (index != 0 or frame == 0), "Keyframes must increase from frame zero")
        before = frame
        require(key["transition"] in ("hold", "morph") and (index + 1 != len(keys) or key["transition"] == "hold"),
                "Invalid keyframe transition")
        validate_genome(key["genome"])
        require(key["genome"]["root_seed"] == plan["seed"], "Keyframe root seed differs from campaign seed")
        shape = [(op["instance_id"], op["type_id"], op["type_version"],
                  tuple((name, value["kind"]) for name, value in op["parameters"].items()))
                 for op in key["genome"]["operators"]]
        if topology is None:
            topology = shape
        require(shape == topology, "Authored score ordered typed topology changed")
        require(identity(key["genome_identity"]) == research.sha(research.canonical_genome(key["genome"])), "Keyframe genome binding differs")
        require(package.read(f"key-{index:02d}.fmgenome") == research.canonical_genome(key["genome"]), "Editable key genome differs from score")
    validate_locks(score["locks"], keys[0]["genome"])
    for kind, cues in (("source", score["source_cues"]), ("reset", score["reset_cues"])):
        sequence(cues, 1 if kind == "source" else 0, 256, kind + " cues")
        previous = -1
        for cue in cues:
            expected = (("frame", "source_indices", "frames_per_source", "mode", "reset_history")
                        if kind == "source" else ("frame", "operators"))
            fields(cue, expected, kind + " cue")
            frame = integer(cue["frame"], 0, count - 1)
            require(frame > previous, "Cue order is not strictly increasing")
            if kind == "source":
                require(previous != -1 or frame == 0, "Source schedule must begin at zero")
                for value in sequence(cue["source_indices"], 1, 64, "source cue indices"):
                    integer(value, 0, len(sources) - 1)
                integer(cue["frames_per_source"], 1, 4096)
                require(cue["mode"] in ("hold", "loop", "ping-pong"), "Unsupported source sampling mode")
                boolean(cue["reset_history"])
            else:
                valid_ids = {op["instance_id"] for op in keys[0]["genome"]["operators"]}
                ids = sequence(cue["operators"], 0, 64, "reset operators")
                require(ids == sorted(set(ids)) and set(ids) <= valid_ids, "Reset addresses an absent/duplicate instance")
            previous = frame
    require(package.read("piece.fmscore") == research.compact(score) + b"\n", "Score is not canonical compact JSON")
    render = package.json("render.plan.json")
    fields(render, ("score_export_version", "score_identity", "begin", "end", "format",
                    "canonical_authority", "source_provenance_identity", "trajectory_identity"), "score render plan")
    integer(render["score_export_version"], 1, 1)
    require(integer(render["begin"], 0, 0) == 0 and integer(render["end"], count, count) == count and
            render["source_provenance_identity"] is None and
            render["trajectory_identity"] == work["trajectory_identity"], "Score range or provenance plan differs")
    manifest = package.json("frames.json")
    fields(manifest, ("score_export_version", "score_identity", "begin", "end",
                      "source_provenance", "trajectory", "frames"), "score frame manifest")
    integer(manifest["score_export_version"], 1, 1)
    integer(manifest["begin"], 0, 0)
    integer(manifest["end"], count, count)
    require(manifest["source_provenance"] is None, "Unexpected source-laboratory ledger")
    for frame, entry in enumerate(sequence(manifest["frames"], count, count, "manifest frames")):
        fields(entry, ("file", "receipt"), "frame manifest entry")
        require(entry["file"] == f"frames/frame-{frame:06d}.bmp", "Frame filename/order differs")
        receipt = entry["receipt"]
        receipt_keys = ("format", "policy_version", "score_identity", "frame_index",
                        "source_index", "source_cue_frame", "source_identity",
                        "genome_identity", "output_identity", "frame_identity")
        fields(receipt, receipt_keys, "frame receipt")
        integer(receipt["policy_version"], 1, 1)
        integer(receipt["frame_index"], frame, frame)
        integer(receipt["source_index"], 0, len(sources) - 1)
        integer(receipt["source_cue_frame"], 0, frame)
        require(package.read(f"frames/frame-{frame:06d}.receipt.json") ==
                research.compact({key: receipt[key] for key in receipt_keys}) + b"\n",
                "Standalone receipt is not its exact canonical byte representation")

        for name in ("score_identity", "source_identity", "genome_identity", "output_identity", "frame_identity"):
            identity(entry["receipt"][name])
    return score, manifest, render


def verify_trajectory_semantics(package, score, work):
    if work["trajectory_identity"] is None:
        return {"present": False}
    record = package.json("piece.trajectory.json")
    parents = record["ordered_parents"]
    for parent in parents:
        validate_genome(parent["genome"])
    morph_replayed = record["operation"] == "morph"
    recipe = record["excavation"]
    if recipe is not None:
        fields(recipe, ("seed", "first_ordinal", "radius", "family", "direction", "expanding", "locks"), "excavation recipe")
        require(type(recipe["seed"]) is str and HEX_SEED.fullmatch(recipe["seed"]), "Invalid excavation seed")
        integer(recipe["first_ordinal"], 0, (1 << 64) - len(record["keys"]))
        require(recipe["radius"] in ("low", "medium", "high") and
                recipe["family"] in ("all", "address", "representation", "colour", "structure", "temporal"), "Invalid excavation radius/family")
        integer(recipe["direction"], -1, 1)
        boolean(recipe["expanding"])
        validate_locks(recipe["locks"], parents[0]["genome"])
    for index, key in enumerate(record["keys"]):
        derivation = key["derivation"]
        if derivation is None:
            require(not morph_replayed and index == 0, "Missing trajectory derivation")
            continue
        fields(derivation, ("exploration_policy_version", "operation", "ordered_parent_identities",
                            "result_genome_identity", "seed", "ordinal", "radius", "family",
                            "direction", "numerator", "denominator", "locks"), "trajectory derivation")
        integer(derivation["exploration_policy_version"], 1, 1)
        require(derivation["operation"] == record["operation"], "Trajectory operation differs")
        validate_locks(derivation["locks"], parents[0]["genome"])
        if morph_replayed:
            require(derivation["seed"] == "0000000000000000" and
                    integer(derivation["ordinal"], 0, 0) == 0 and
                    derivation["radius"] == "low" and derivation["family"] == "all" and
                    integer(derivation["direction"], 0, 0) == 0, "Morph record contains irrelevant mutation state")
            n = integer(derivation["numerator"], index, index)
            d = integer(derivation["denominator"], len(record["keys"]) - 1, len(record["keys"]) - 1)
            child = morph(parents[0]["genome"], parents[1]["genome"], n, d, derivation["locks"])
            require(child == score["keyframes"][index]["genome"], "Independent ordered-parent morph derivation differs")
        else:
            require(all(derivation[key] == recipe[key] for key in ("seed", "radius", "family", "direction", "locks")),
                    "Excavation key disagrees with retained recipe")
            require(integer(derivation["ordinal"], 0) == recipe["first_ordinal"] + index - 1 and
                    integer(derivation["numerator"], 0, 0) == 0 and integer(derivation["denominator"], 1, 1) == 1,
                    "Excavation address or irrelevant morph state differs")
    return {"present": True, "operation": record["operation"], "ordered_parent_count": len(parents),
            "morph_algorithm_replayed": morph_replayed, "excavation_algorithm_replayed": False}


def verify_project(package, score):
    project = package.json("stack.fmproj")
    fields(project, ("project_version", "source", "genome", "locks", "lineage", "session", "ui"), "project")
    integer(project["project_version"], 2, 2)
    first = score["keyframes"][0]
    validate_genome(project["genome"])
    source_id = score["sources"][0]["identity"]
    require(project["source"] == {"path": f"sources/{source_id}.bmp", "identity": source_id} and
            project["genome"] == first["genome"] and project["locks"] == [], "Editable stack project source/genome differs")
    lineage = project["lineage"]
    fields(lineage, ("active_genome_identity", "specimens"), "project lineage")
    specimens = sequence(lineage["specimens"], 1, 1, "initial project specimens")
    specimen = specimens[0]
    fields(specimen, ("genome_identity", "source_identity", "genome", "favourite", "creation_ordinal", "derivation"), "specimen")
    validate_genome(specimen["genome"])
    require(lineage["active_genome_identity"] == first["genome_identity"] == specimen["genome_identity"] and
            specimen["source_identity"] == source_id and specimen["genome"] == first["genome"] and
            specimen["favourite"] is False and integer(specimen["creation_ordinal"], 0, 0) == 0,
            "Initial project specimen binding differs")
    require(specimen["derivation"] == {"kind": "imported-genome", "parents": [], "policy_version": 0,
                                      "seed": None, "descendant_index": None, "radius": None}, "Initial stack invents lineage")
    integer(specimen["derivation"]["policy_version"], 0, 0)
    boolean(project["session"]["proxy_enabled"])
    for key in ("proxy_max_width", "proxy_max_height", "proxy_method_version"):
        integer(project["session"][key])
    boolean(project["ui"]["show_before"])
    for key in ("zoom_milli", "pan_x_milli", "pan_y_milli"):
        integer(project["ui"][key], -(1 << 63), (1 << 63) - 1)
    require(project["session"] == {"proxy_enabled": False, "proxy_max_width": 1280, "proxy_max_height": 960,
                                   "proxy_method_version": 1, "selected_instance_id": ""}, "Initial project session differs")
    require(project["ui"] == {"view_mode": "fit", "zoom_milli": 1000, "pan_x_milli": 0,
                              "pan_y_milli": 0, "show_before": False}, "Initial project view differs")


def cursor_memory(score, manifest):
    width, height = score["sources"][0]["width"], score["sources"][0]["height"]
    frame_bytes = width * height * 4
    history = [0] * len(score["keyframes"][0]["genome"]["operators"])
    private = history[:]
    workspace = 0
    for frame, genes in enumerate(evaluated_genomes(score)):
        require(research.sha(research.canonical_genome(genes)) == manifest["frames"][frame]["receipt"]["genome_identity"],
                f"Independent evaluated-genome receipt differs at frame {frame}")
        for index, op in enumerate(genes["operators"]):
            if not op["enabled"]:
                continue
            p = {key: value["value"] for key, value in op["parameters"].items()}
            kind, retained, field, scratch, transition = op["type_id"], 0, 0, 0, 0
            if kind in ("temporal.excitable-fracture", "temporal.memory-reconstruction"):
                retained, field, transition = 2 * frame_bytes, frame_bytes, 2 * frame_bytes
            elif kind == "temporal.channel-time":
                depth = max(integer(p[key], 0, 8) for key in ("r_delay", "g_delay", "b_delay", "a_delay"))
                retained, transition = depth * frame_bytes, frame_bytes
            elif kind == "temporal.raster-sync":
                require(p["field_mode"] in ("progressive", "weave", "bob"), "Invalid raster field mode")
                retained, transition = (frame_bytes if p["field_mode"] == "weave" else 0), frame_bytes
            elif kind == "fault.address-fracture":
                power, levels = integer(p["page_log2"], 1, 8), integer(p["levels"], 1, 6)
                if integer(p["fracture_256"], 0, 256):
                    for level in range(levels):
                        side = 1 << (power + level)
                        scratch += ((width + side - 1) // side) * ((height + side - 1) // side)
            elif kind == "fault.erasure-reconstruction":
                tw, th = integer(p["tile_width"], 1, 256), integer(p["tile_height"], 1, 256)
                if integer(p["loss_256"], 0, 256) and integer(p["retained_bits"], 0, 255) != 255:
                    scratch = ((width + tw - 1) // tw) * ((height + th - 1) // th)
            require(retained <= 64 * MIB and retained // frame_bytes <= 8, "Operator history admission exceeded")
            history[index] = max(history[index], retained)
            private[index] = max(private[index], field)
            workspace = max(workspace, scratch + transition)
    sources = len(score["sources"]) * frame_bytes
    retained, fields_bytes = sum(history), sum(private)
    working = frame_bytes * 4 + workspace
    require(sources <= 256 * MIB and retained <= 256 * MIB and sources + retained + working <= 512 * MIB,
            "Cursor memory admission exceeded")
    return {"source_bytes": sources, "retained_bytes": retained, "private_field_bytes": fields_bytes,
            "working_bytes": working, "cursor_peak_bytes": sources + retained + working}


def verify_contact_assets(package, width, height, count):
    indices = [index * (count - 1) // 11 for index in range(12)]
    require(package.json("contact-sheet.json") ==
            {"contact_sheet_version": 1, "columns": 3, "rows": 4, "frames": indices},
            "Canonical contact-sheet frame schedule differs")
    sheet = package.image("contact-sheet.bmp")
    require(sheet[:2] == (width * 3, height * 4), "Contact-sheet canvas differs")
    for index, frame in enumerate(indices):
        image = package.image(f"frames/frame-{frame:06d}.bmp")
        x, y = index % 3 * width, index // 3 * height
        for row in range(height):
            src = row * width * 4
            dest = ((y + row) * width * 3 + x) * 4
            require(sheet[2][dest:dest + width * 4] == image[2][src:src + width * 4],
                    "Contact-sheet tile does not contain its exact canonical frame")
    require(package.image("cover.bmp") == package.image(f"frames/frame-{count * 5 // 8:06d}.bmp"),
            "Cover is not its declared canonical frame")


def evidence_path_key(root, path):
    # Path comparison is platform dependent: Windows case-folds components.
    # Preserve historical POSIX component ordering (frames/ children before
    # frames.json), with explicit case-sensitive UTF-8 bytes on every platform.
    return tuple(part.encode("utf-8") for part in path.relative_to(root).parts)


def file_evidence(root):
    import hashlib
    digest = hashlib.sha256(b"FAULTMINE-TEMPORAL-EVIDENCE-v1\n")
    total = 0
    snapshots = {}
    files = sorted((path for path in root.rglob("*") if path.is_file()),
                   key=lambda path: evidence_path_key(root, path))
    require(len(files) <= 10000, "Campaign exceeds 10000-file ceiling")
    for path in files:
        require(not path.is_symlink(), "Evidence file is a symlink")
        stat = path.stat()
        total += stat.st_size
        require(total <= 1024 * MIB, "Campaign exceeds 1 GiB stored-artifact ceiling")
        name = path.relative_to(root).as_posix()
        item = hashlib.sha256()
        with path.open("rb") as handle:
            while chunk := handle.read(MIB):
                item.update(chunk)
        digest.update(name.encode("utf-8") + b"\0" + str(stat.st_size).encode("ascii") +
                      b"\0" + item.hexdigest().encode("ascii") + b"\n")
        snapshots[name] = (stat.st_size, stat.st_mtime_ns, stat.st_dev, stat.st_ino)
    return {"sha256": digest.hexdigest(), "file_count": len(files), "stored_bytes": total}, snapshots


def verify_temporal(directory, backend="auto", max_pixels=512 * MIB, native=None, timeout=1800):
    started = time.monotonic()
    root = Path(directory).resolve(strict=True)
    package = research.Package(root, max_pixels)
    plan = package.json("campaign.plan.json")
    edition = integer(plan.get("temporal_campaign_version"), 1, 2)
    fields(plan, PLAN_FIELDS + (("edition",) if edition == 2 else ()), "campaign plan")
    if edition == 2:
        integer(plan["edition"], 2, 2)
    for key in ("source_contract_version", "macro_contract_version", "descriptor_version"):
        integer(plan[key], 1, 1)
    require(plan["canonical_authority"] == "CPU", "Campaign is not CPU canonical")
    width, height = integer(plan["width"], 16, 1024), integer(plan["height"], 16, 1024)
    count, frame_count = integer(plan["count"], 1, 20), integer(plan["frames"], 12, 192)
    require(type(plan["seed"]) is str and HEX_SEED.fullmatch(plan["seed"]), "Campaign seed is not canonical")
    works = sequence(plan["works"], count, count, "campaign works")
    directories = []
    for ordinal, work in enumerate(works):
        fields(work, WORK_FIELDS, "campaign work")
        name, family, macro = CATALOGUE[ordinal]
        if edition == 2 and ordinal in (7, 14, 18):
            name = {7: "ramp-reconstruction", 14: "spectral-bitplane-morph", 18: "spectral-front-excavation"}[ordinal]
            family = "spectral-ramp"
        require(work["directory"] == f"{ordinal + 1:02d}-{name}" and
                work["family"] == family and work["macro"] == macro, "Campaign catalogue order/family differs")
        identity(work["score_identity"])
        for source in sequence(work["ordered_source_identities"], 1, 2, "ordered sources"):
            identity(source)
        require(len(set(work["ordered_source_identities"])) == len(work["ordered_source_identities"]), "Duplicate source-bank identity")
        require((work["trajectory_identity"] is None) == (ordinal < 12), "Campaign trajectory presence differs")
        if work["trajectory_identity"] is not None:
            identity(work["trajectory_identity"])
        directories.append(work["directory"])
    strict_entries(root, ("campaign.plan.json", "campaign.json", "OPEN-TEMPORAL-STUDIES.html"), directories)
    require(package.read("campaign.plan.json") == research.compact(plan) + b"\n", "Campaign plan is not canonical compact JSON")
    package.path("OPEN-TEMPORAL-STUDIES.html")
    report = package.json("campaign.json")
    fields(report, REPORT_FIELDS + (REPORT_V2_EXTRA if edition == 2 else ()), "campaign report")
    require(integer(report["temporal_campaign_version"], edition, edition) == edition and
            boolean(report["complete"]), "Campaign is incomplete or has a conflicting edition")
    if edition == 2:
        integer(report["edition"], 2, 2)
    rows = sequence(report["works"], count, count, "campaign summary works")
    results, source_cache = [], {}
    total_pixels = total_metric_pixels = source_pixels = pixel_visits = output_bound = source_banks = max_owned = 0
    for ordinal, (work, row) in enumerate(zip(works, rows)):
        fields(row, ROW_FIELDS + (ROW_V2_EXTRA if edition == 2 else ()), "work summary")
        require(row["directory"] == work["directory"] and row["score_identity"] == work["score_identity"],
                "Campaign summary work order/binding differs")
        integer(row["frames"], frame_count, frame_count)
        remaining = integer(max_pixels - total_pixels, 1, 512 * MIB)
        local = research.Package(root / work["directory"], remaining)
        score, manifest, render = validate_score_shape(local, plan, work)
        expected_files = {"piece.fmscore", "frames.json", "render.plan.json", "OPEN-SCORE.html",
                          "stack.fmproj", "study-source-recipes.json", "temporal-analysis.json",
                          "cover.bmp", "contact-sheet.bmp", "contact-sheet.json"}
        expected_files.update(f"key-{index:02d}.fmgenome" for index in range(len(score["keyframes"])))
        if work["trajectory_identity"] is not None:
            expected_files.add("piece.trajectory.json")
        strict_entries(local.root, expected_files, ("sources", "frames"))
        strict_entries(local.root / "sources", {item["identity"] + ".bmp" for item in score["sources"]})
        strict_entries(local.root / "frames",
                       {f"frame-{frame:06d}{suffix}" for frame in range(frame_count)
                        for suffix in (".bmp", ".receipt.json")})
        base = research.verify_score(local)
        require(base["identity"] == work["score_identity"] and base["first_frame"] == 0 and
                base["frames"] == frame_count, "Score identity/duration differs from root plan")
        lineage = verify_trajectory_semantics(local, score, work)
        if ordinal >= 12:
            require(lineage["operation"] == ("morph" if ordinal < 16 else "excavation"), "Wrong campaign trajectory operation")
        origins = local.json("study-source-recipes.json")
        fields(origins, ("source_recipe_version", "origins"), "study source ledger")
        integer(origins["source_recipe_version"], 1, 1)
        expected_families = [work["family"]] + (["vault"] if ordinal in (10, 11) else [])
        sequence(origins["origins"], len(expected_families), len(expected_families), "source origins")
        require(len(score["sources"]) == len(expected_families), "Source count differs from declared study recipe")
        for index, (entry, family) in enumerate(zip(origins["origins"], expected_families)):
            fields(entry, ("identity", "recipe"), "source origin")
            recipe = {"format": "faultmine-temporal-study-source", "version": 1, "family": family,
                      "width": width, "height": height, "seed": plan["seed"]}
            require(research.compact(entry["recipe"]) == research.compact(recipe) and identity(entry["identity"]) == score["sources"][index]["identity"],
                    "Source recipe/order differs from campaign declaration")
            key = (family, width, height, plan["seed"])
            if key not in source_cache:
                source_cache[key] = generated_temporal_source(recipe)
                source_pixels += width * height
            generated = source_cache[key]
            require(research.normalized_identity(generated) == entry["identity"] and
                    local.image("sources/" + entry["identity"] + ".bmp") == generated,
                    "Independent temporal source recipe replay differs from immutable normalized pixels")
        verify_project(local, score)
        memory = cursor_memory(score, manifest)
        for key, value in memory.items():
            require(integer(row[key], 0, 512 * MIB) == value, "Independent cursor memory report differs: " + key)
        analysis = verify_analysis(local, base["identity"], width, height, frame_count,
                                   base["output_identities"], backend)
        require(integer(row["distinct_pixel_identities"], 1, frame_count) == len(set(base["output_identities"])) and
                integer(row["phase_events"], 0, frame_count - 1) == analysis["phase_events"],
                "Campaign diversity or phase-event summary differs")
        verify_contact_assets(local, width, height, frame_count)
        if edition == 2:
            pixels_bytes = width * height * 4
            expected = {"analysis_peak_bytes": analysis["memory"]["peak_bytes"],
                        "contact_payload_peak_bytes": pixels_bytes * 36}
            expected["export_peak_bytes"] = memory["cursor_peak_bytes"] + pixels_bytes * 2 + 16 * MIB
            expected["postprocess_peak_bytes"] = expected["analysis_peak_bytes"] + pixels_bytes * 36 + 16 * MIB
            expected["owned_peak_bytes"] = max(expected["export_peak_bytes"], expected["postprocess_peak_bytes"])
            for key, value in expected.items():
                require(integer(row[key], 0, 512 * MIB) == value, "Edition 2 working-memory report differs: " + key)
            max_owned = max(max_owned, expected["owned_peak_bytes"])
        maximum_operators = max(1, *(len(key["genome"]["operators"]) for key in score["keyframes"]))
        pixel_visits += width * height * frame_count * maximum_operators
        output_bound += (frame_count + 18) * (width * height * 4 + 4096) + MIB
        source_banks += memory["source_bytes"]
        total_pixels += local.pixel_visits
        total_metric_pixels += analysis["full_resolution_pixel_frames"]
        results.append({"directory": work["directory"], "score_identity": base["identity"],
                        "frames": frame_count, "distinct_pixel_identities": row["distinct_pixel_identities"],
                        "source_identities": work["ordered_source_identities"], "trajectory": lineage,
                        "analysis": analysis, "cursor_memory": memory,
                        "files_checked": len(local.files_seen), "images_checked": len(local.images_seen)})
    require(integer(report["pixel_operator_visit_bound"], 0, 512 * MIB) == pixel_visits and
            integer(report["output_byte_bound"], 0, 1024 * MIB) == output_bound,
            "Campaign work/output bounds differ from independently evaluated workload")
    if edition == 2:
        require(integer(report["source_bank_bytes"], 0, 512 * MIB) == source_banks and
                integer(report["metadata_reserve_bytes"], 16 * MIB, 16 * MIB) == 16 * MIB and
                integer(report["peak_working_set_bound"], 0, 512 * MIB) == source_banks + max_owned,
                "Edition 2 whole-campaign simultaneous ownership differs")
    evidence, snapshots = file_evidence(root)
    require(evidence["stored_bytes"] <= output_bound, "Stored package exceeds its declared output bound")
    result = {"temporal_verifier_version": 1, "status": "PASS", "campaign_edition": edition,
              "campaign_plan_sha256": research.sha(package.read("campaign.plan.json")),
              "campaign_report_sha256": research.sha(package.read("campaign.json")),
              "evidence": evidence, "work_count": count, "frames_verified": count * frame_count,
              "normalized_image_pixel_visits": total_pixels,
              "source_recipe_pixels_generated": source_pixels,
              "temporal_metric_pixel_frames": total_metric_pixels,
              "temporal_metric_values_checked": count * frame_count * len(METRICS),
              "all_frames_all_metrics": True, "fresh_cpu_replay": False,
              "fault_operator_algorithm_replayed_in_python": False,
              "excavation_algorithm_replayed_in_python": False,
              "works": results}
    if native is not None:
        command = [str(Path(native).resolve(strict=True)), "--out", str(root), "--verify",
                   "--count", str(count), "--frames", str(frame_count), "--width", str(width),
                   "--height", str(height), "--seed", str(int(plan["seed"], 16))]
        if edition == 2:
            command.extend(("--edition", "2"))
        process = subprocess.run(command, capture_output=True, text=True, timeout=timeout)
        require(process.returncode == 0, "Fresh native CPU replay failed: " + process.stderr.strip())
        after, after_snapshots = file_evidence(root)
        require(after == evidence and after_snapshots == snapshots, "Native verification changed immutable evidence")
        result["fresh_cpu_replay"] = True
        result["native_bundle_unchanged"] = True
        result["native_command"] = command
        result["native_stdout"] = process.stdout.strip()
    result["verification_seconds"] = round(time.monotonic() - started, 6)
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--backend", choices=("auto", "python", "numpy"), default="auto")
    parser.add_argument("--max-pixels", type=int, default=512 * MIB)
    parser.add_argument("--native", type=Path, help="Optional FAULTMINE-temporal executable for fresh read-only replay")
    parser.add_argument("--timeout", type=int, default=1800)
    parser.add_argument("--report", type=Path, help="JSON evidence report outside the immutable campaign directory")
    options = parser.parse_args(argv)
    try:
        root = options.directory.resolve(strict=True)
        if options.report is not None:
            require(not options.report.resolve().is_relative_to(root),
                    "Write the temporal verification report outside the immutable package")
        integer(options.timeout, 1, 3600)
        result = verify_temporal(root, options.backend, options.max_pixels, options.native, options.timeout)
        text = json.dumps(result, indent=2, ensure_ascii=False) + "\n"
        if options.report is not None:
            options.report.parent.mkdir(parents=True, exist_ok=True)
            options.report.write_text(text, encoding="utf-8")
        print(text, end="")
        return 0
    except (ValueError, OSError, KeyError, TypeError, IndexError, OverflowError, subprocess.SubprocessError) as error:
        print("Temporal review verification failed: " + str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
