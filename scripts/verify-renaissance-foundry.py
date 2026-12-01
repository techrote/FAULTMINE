#!/usr/bin/env python3
"""Read-only independent FAULTMINE foundry-v1 package verification (stdlib).

Checks source recipe reconstruction, strict metadata/genome/project/sidecar
schemas, exact BMP V4 headers/RGBA identities, receipt/frame bindings, inventory,
static descriptors, available temporal descriptor pairs and novelty selection.
With --native-renderer, every item additionally undergoes WIC/CPU --verify.
Without it, this is an independent provenance/container audit, not CPU replay.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import struct
import subprocess
import sys
from typing import Any

MAX_IMAGE_BYTES = 16 * 1024 * 1024
MAX_JSON_BYTES = 32 * 1024 * 1024
MACROS = ("v1-reference", "broken-decoder", "raster-collapse", "memory-ghost", "chroma-drift", "block-fever", "morton-orchard")
STILL_MACROS = {"v1-reference", "block-fever", "morton-orchard"}
SEQUENCES = ("broken-decoder", "raster-collapse", "memory-ghost", "chroma-drift")
PLATES = ("fault.morton-tiles", "fault.tile-geometry", "fault.window-alias", "fault.pixel-width", "fault.fixed-point-lanes",
          "fault.hadamard-blocks", "fault.predictive-residual", "temporal.channel-time", "temporal.history-combine",
          "temporal.codec-prediction", "temporal.raster-sync", "temporal.motion-lattice")
FAMILIES = {"all", "structure", "representation", "colour", "temporal", "mask"}
PATTERNS = {"relay-garden", "test-chart", "contour-field", "glyph-grid", "noise"}
MASKS = {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}
BOUNDARIES = {"wrap", "clamp", "fill"}


class VerificationError(ValueError):
    """A foundry file violates its explicit package contract."""


def require(condition: bool, message: str) -> None:
    if not condition:
        raise VerificationError(message)


def exact(value: Any, names: tuple[str, ...] | set[str], where: str) -> dict:
    require(type(value) is dict, f"{where}: expected object")
    require(set(value) == set(names), f"{where}: missing/unknown fields: {sorted(set(value) ^ set(names))}")
    return value


def integer(value: Any, low: int, high: int, where: str) -> int:
    require(type(value) is int and low <= value <= high, f"{where}: expected integer in {low}..{high}")
    return value


def boolean(value: Any, where: str) -> bool:
    require(type(value) is bool, f"{where}: expected boolean")
    return value


def text(value: Any, where: str, maximum: int = 256) -> str:
    require(type(value) is str and 0 < len(value) <= maximum, f"{where}: invalid text")
    try:
        value.encode("utf-8", "strict")
    except UnicodeError as error:
        raise VerificationError(f"{where}: invalid Unicode") from error
    return value


def hex_value(value: Any, length: int, where: str) -> str:
    require(type(value) is str and re.fullmatch(r"[0-9a-f]{" + str(length) + r"}", value) is not None,
            f"{where}: expected {length} lower-case hex digits")
    return value


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _object_pairs(pairs: list[tuple[str, Any]]) -> dict:
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate JSON key: {key}")
        result[key] = value
    return result


def strict_json(data: bytes, where: str = "JSON") -> Any:
    require(len(data) <= MAX_JSON_BYTES, f"{where}: JSON byte ceiling exceeded")
    def reject_number(value: str) -> None:
        raise VerificationError(f"{where}: noninteger/nonfinite number {value}")
    def parse_integer(value: str) -> int:
        require(len(value) <= 21, f"{where}: integer exceeds 64-bit contract")
        return integer(int(value), -(1 << 63), (1 << 64) - 1, where + " number")
    try:
        result = json.loads(data.decode("utf-8", "strict"), object_pairs_hook=_object_pairs,
                            parse_float=reject_number, parse_constant=reject_number, parse_int=parse_integer)
    except (UnicodeError, json.JSONDecodeError, RecursionError) as error:
        raise VerificationError(f"{where}: invalid UTF-8 JSON: {error}") from error
    def visit(value: Any, depth: int) -> None:
        require(depth <= 64, f"{where}: nesting ceiling exceeded")
        if type(value) is dict:
            for key, child in value.items():
                text(key, where + " key", 4096)
                visit(child, depth + 1)
        elif type(value) is list:
            for child in value:
                visit(child, depth + 1)
        elif type(value) is str:
            try:
                value.encode("utf-8", "strict")
            except UnicodeError as error:
                raise VerificationError(f"{where}: unpaired Unicode surrogate") from error
    visit(result, 0)
    return result


def compact(value: Any) -> bytes:
    return (json.dumps(value, ensure_ascii=False, separators=(",", ":"), allow_nan=False) + "\n").encode("utf-8")


def image_identity(width: int, height: int, rgba: bytes) -> str:
    require(len(rgba) == width * height * 4, "RGBA identity byte count mismatch")
    return digest(b"FAULTMINE-SOURCE-RGBA8-v1" + struct.pack("<II", width, height) + rgba)


def bmp_header(width: int, height: int) -> bytes:
    size = width * height * 4
    header = bytearray(122)
    struct.pack_into("<2sIII", header, 0, b"BM", size + 122, 0, 122)
    struct.pack_into("<IIIHHIIIIII", header, 14, 108, width, height, 1, 32, 3, size, 2835, 2835, 0, 0)
    struct.pack_into("<IIIII", header, 54, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000, 0x73524742)
    return bytes(header)


def decode_bmp(data: bytes, where: str = "BMP") -> tuple[int, int, bytes]:
    require(122 <= len(data) <= MAX_IMAGE_BYTES + 122, f"{where}: BMP byte ceiling/length")
    width, height = struct.unpack_from("<II", data, 18)
    require(0 < width <= 4096 and 0 < height <= 4096 and width * height * 4 <= MAX_IMAGE_BYTES,
            f"{where}: invalid foundry dimensions")
    require(len(data) == 122 + width * height * 4, f"{where}: exact BMP length mismatch")
    require(data[:122] == bmp_header(width, height), f"{where}: noncanonical BMP V4 header")
    rgba = bytearray(width * height * 4)
    stride = width * 4
    for y in range(height):
        row = data[122 + (height - 1 - y) * stride:122 + (height - y) * stride]
        target = y * stride
        rgba[target:target + stride:4] = row[2::4]
        rgba[target + 1:target + stride:4] = row[1::4]
        rgba[target + 2:target + stride:4] = row[0::4]
        rgba[target + 3:target + stride:4] = row[3::4]
    return width, height, bytes(rgba)


def mix64(value: int) -> int:
    mask = (1 << 64) - 1
    value = ((value ^ (value >> 30)) * 0xbf58476d1ce4e5b9) & mask
    value = ((value ^ (value >> 27)) * 0x94d049bb133111eb) & mask
    return (value ^ (value >> 31)) & mask


def trunc_div(value: int, denominator: int) -> int:
    return value // denominator if value >= 0 else -((-value) // denominator)


def validate_source_recipe(recipe: Any) -> dict:
    exact(recipe, ("source_lab_version", "pattern", "width", "height", "seed"), "source recipe")
    integer(recipe["source_lab_version"], 1, 1, "source recipe version")
    require(text(recipe["pattern"], "source pattern") in PATTERNS, "unknown source pattern")
    integer(recipe["width"], 1, 4096, "source width")
    integer(recipe["height"], 1, 4096, "source height")
    require(recipe["width"] * recipe["height"] * 4 <= MAX_IMAGE_BYTES, "source exceeds review ceiling")
    hex_value(recipe["seed"], 16, "source seed")
    return recipe


def generated_source(recipe: dict) -> bytes:
    """Independent integer reconstruction of source-lab v1's five patterns."""
    validate_source_recipe(recipe)
    width, height, seed, pattern = recipe["width"], recipe["height"], int(recipe["seed"], 16), recipe["pattern"]
    out = bytearray(width * height * 4)
    bars = ((235,235,235,255),(230,210,40,255),(40,210,215,255),(40,195,80,255),
            (220,55,180,255),(215,55,40,255),(45,65,210,255),(16,20,27,255))
    for y in range(height):
        v = y * 768 // height
        for x in range(width):
            u = x * 1024 // width
            dx, dy = u - 512, v - 384
            r2 = dx * dx + dy * dy
            if pattern == "noise":
                key = mix64(seed ^ (x << 32) ^ y)
                pixel = (key & 255, (key >> 8) & 255, (key >> 16) & 255, 255)
            elif pattern == "test-chart":
                if v < 384:
                    pixel = bars[min(7, u // 128)]
                elif v < 576:
                    c = u * 255 // 1023
                    pixel = (c, c, c, 255)
                else:
                    frequency = 2 + u // 128
                    c = 224 if (u // frequency + v // frequency) & 1 else 24
                    pixel = (c, c, c, 255)
            elif pattern == "contour-field":
                band = (trunc_div(dx * dx - dy * dy, 700) + trunc_div(dx * dy, 310) + u * 3 + v * 2 + 16384) % 256
                pixel = (32 + band * 3 // 4, 25 + (255 - band) // 2, 65 + band // 2, 255)
                if band < 7:
                    pixel = (236, 209, 138, 255)
                if u % 128 < 2 or v % 128 < 2:
                    pixel = (44, 182, 176, 255)
            elif pattern == "glyph-grid":
                cx, cy, lx, ly = u // 128, v // 128, u % 128, v % 128
                glyph = mix64(seed ^ cx ^ (cy << 24))
                bit = (lx // 22 + (ly // 22) * 5) % 32
                if 16 < lx < 112 and 16 < ly < 112 and ((glyph >> bit) & 1):
                    pixel = (240 if cx & 1 else 57, 132 + cy * 15, 102 if cx & 1 else 204, 255)
                else:
                    pixel = (52, 64, 79, 255) if lx < 2 or ly < 2 else (12, 18, 29, 255)
            else:
                pixel = (12, 18, 28, 255)
                if u % 64 < 2 or v % 64 < 2: pixel = (25, 38, 49, 255)
                if 174**2 < r2 < 185**2: pixel = (55, 210, 198, 255)
                if 232**2 < r2 < 238**2: pixel = (219, 160, 71, 255)
                if 271**2 < r2 < 275**2 and (u + v) % 51 < 34: pixel = (112, 136, 170, 255)
                if 344 < v < 355 and 72 < u < 420: pixel = (232, 174, 72, 255)
                if 604 < u < 614 and 80 < v < 330: pixel = (208, 93, 137, 255)
                if 620 < u < 950 and 465 < v < 474: pixel = (56, 211, 194, 255)
                cx, cy, lx, ly = u // 128, v // 128, u % 128, v % 128
                if r2 > 300**2 and 20 < lx < 102 and 26 < ly < 96:
                    if lx < 27 or lx > 95 or ly < 33 or ly > 89:
                        pixel = (48, 181, 180, 255) if (cx + cy) % 2 == 0 else (221, 153, 76, 255)
                    if 35 < lx < 87 and 45 < ly < 76 and (cx + cy) % 3 == 0: pixel = (137, 78, 125, 255)
                if r2 < 155**2: pixel = (8, 13, 21, 255)
                if -38 < dx < 38 and -84 < dy < 84 and abs(dx) + abs(dy) < 87: pixel = (226, 217, 176, 255)
                if v < 30 and 30 < u < 985 and (u // 11) % 3 != 0: pixel = (103, 142, 157, 255)
            start = (y * width + x) * 4
            out[start:start + 4] = bytes(pixel)
    return bytes(out)


# The foundry's explicit expanded recipes use these version-1 types. This is
# intentionally a package-v1 allowlist, not an alternative general registry.
U = lambda low, high: ("u64", low, high)
I = lambda low, high: ("i64", low, high)
S = lambda *choices: ("string", set(choices))
B = ("bool",)
COMMON_MASK = {"mask_mode": S(*MASKS), "mask_threshold": U(0,255), "mask_scale": U(1,256), "mask_invert": B}
PARAMETERS = {
    "fault.row-offset": {"amount": I(-(1 << 63),(1 << 63)-1), "boundary": S(*BOUNDARIES)},
    "fault.scanline-jitter": {"max_shift": U(0,((1 << 63)-1)//2), "boundary": S(*BOUNDARIES)},
    "fault.morton-tiles": {"tile_log2": U(1,8), "direction": S("row-as-morton","morton-as-row"), "address_xor": U(0,65535), "boundary": S(*BOUNDARIES)},
    "fault.tile-geometry": {"tile_size": U(1,256), "mode": S("rotate90","rotate180","transpose","shear","fold"), "shear": I(-256,256), "stagger": B, "boundary": S(*BOUNDARIES)},
    "fault.window-alias": {"window_width": U(1,4096), "window_height": U(1,4096), "origin_x": I(-8192,8192), "origin_y": I(-8192,8192), "row_step": I(-256,256), "mirror_x": B, "mirror_y": B, "boundary": S(*BOUNDARIES)},
    "fault.pixel-width": {"pixel_bytes": U(1,8), "channel_phase": I(-32,32), "source_layout": S("rgb","rgba"), "reset_rows": B, "preserve_alpha": B, "boundary": S(*BOUNDARIES)},
    "fault.fixed-point-lanes": {"fraction_bits": U(0,15), "endian": S("little","big"), "signed_word": B, "gain": I(-8,8), "bias": I(-255,255), "overflow": S("wrap","clamp")},
    "fault.hadamard-blocks": {"block_log2": U(1,4), "mode": S("retain","rotate-ac","swap-dc","transpose","reverse"), "coefficient_shift": U(0,255), "keep_percent": U(0,100), "quant_step": U(1,4096), "gain_256": I(-1024,1024), "preserve_dc": B},
    "fault.predictive-residual": {"block_size": U(1,256), "reference_dx": I(-64,64), "reference_dy": I(-64,64), "residual_gain_256": I(-512,768), "residual_quant": U(1,128), "prediction_channel_shift": U(0,2), "boundary": S(*BOUNDARIES)},
    "temporal.channel-time": {name: U(0,8) for name in ("r_delay","g_delay","b_delay","a_delay")},
    "temporal.history-combine": {"taps": U(1,8), "mode": S("min","max","median","xor","bitplanes"), "channels": S("r","g","b","a","rgb","rgba"), "mix_256": U(0,256)},
    "temporal.codec-prediction": {"block_size": U(1,128), "delay": U(1,8), "vector_radius": U(0,64), "refresh_period": U(1,256), "failure_256": U(0,256), "residual_256": U(0,512), "quantizer": U(1,128), "mode": S("residual","hold","luma-only"), "boundary": S(*BOUNDARIES)},
    "temporal.raster-sync": {"period_frames": U(1,256), "hsync_pixels": U(0,4096), "line_pitch_delta": I(-4096,4096), "roll_pixels": I(-256,256), "field_offset": I(-4096,4096), "field_mode": S("progressive","weave","bob"), "boundary": S(*BOUNDARIES)},
    "temporal.motion-lattice": {"cell_size": U(4,256), "amplitude_pixels": U(0,128), "period_frames": U(1,256), "history_delay": U(0,8), "mix_256": U(0,256), "decay_256": U(0,256), "boundary": S(*BOUNDARIES)},
}
for _type in PLATES[:7]:
    PARAMETERS[_type].update(COMMON_MASK)


def canonical_genome(genome: Any, where: str = "genome") -> bytes:
    exact(genome, ("schema_version", "engine_contract_version", "root_seed", "operators"), where)
    integer(genome["schema_version"], 1, 1, where + " schema version")
    integer(genome["engine_contract_version"], 1, 1, where + " engine version")
    seed = hex_value(genome["root_seed"], 16, where + " root seed")
    require(type(genome["operators"]) is list and len(genome["operators"]) <= 64, where + ": operator list limit")
    operators, seen = [], set()
    for item in genome["operators"]:
        exact(item, ("instance_id", "type_id", "type_version", "enabled", "parameters"), where + " operator")
        instance = hex_value(item["instance_id"], 32, where + " instance")
        require(instance not in seen, where + ": duplicate instance ID")
        seen.add(instance)
        type_id = text(item["type_id"], where + " type")
        require(type_id in PARAMETERS, where + ": unsupported foundry-v1 operator " + type_id)
        integer(item["type_version"], 1, 1, where + " operator version")
        enabled = boolean(item["enabled"], where + " enabled")
        parameters = exact(item["parameters"], set(PARAMETERS[type_id]), where + " parameters")
        normalized = {}
        for name in sorted(parameters):
            parameter = exact(parameters[name], ("kind", "value"), where + "." + name)
            specification = PARAMETERS[type_id][name]
            require(parameter["kind"] == specification[0], where + ": wrong parameter kind " + name)
            value = parameter["value"]
            if specification[0] in ("u64", "i64"):
                integer(value, specification[1], specification[2], where + "." + name)
            elif specification[0] == "bool":
                boolean(value, where + "." + name)
            else:
                text(value, where + "." + name)
                require(value in specification[1], where + ": unknown enum " + name)
            normalized[name] = {"kind": parameter["kind"], "value": value}
        operators.append({"instance_id": instance, "type_id": type_id, "type_version": 1, "enabled": enabled, "parameters": normalized})
    return compact({"schema_version": 1, "engine_contract_version": 1, "root_seed": seed, "operators": operators})


def frame_identity(source: str, genome: str, frame: int, pixels: str) -> str:
    return digest(f"FAULTMINE-TEMPORAL-FRAME-v1\nsource={source}\ngenome={genome}\nframe={frame}\nimage={pixels}\n".encode("ascii"))


def receipt_bytes(source: str, genome: str, frame: int, pixels: str) -> bytes:
    key = digest(f"FAULTMINE-FOUNDRY-RENDER-v1:{source}:{genome}:{frame}".encode("ascii"))
    return f"{key}\n{pixels}\n".encode("ascii")


def expected_project(genome: dict, genome_id: str, source_id: str) -> dict:
    return {
        "project_version": 2, "source": {"path": "../source.bmp", "identity": source_id}, "genome": genome,
        "locks": [], "lineage": {"active_genome_identity": genome_id, "specimens": [{
            "genome_identity": genome_id, "source_identity": source_id, "genome": genome, "favourite": False,
            "creation_ordinal": 0, "derivation": {"kind": "imported-genome", "parents": [], "policy_version": 0,
                                                    "seed": None, "descendant_index": None, "radius": None}}]},
        "session": {"proxy_enabled": False, "proxy_max_width": 1280, "proxy_max_height": 960,
                    "proxy_method_version": 1, "selected_instance_id": ""},
        "ui": {"view_mode": "fit", "zoom_milli": 1000, "pan_x_milli": 0, "pan_y_milli": 0, "show_before": False}}


def validate_project(data: bytes, genome: dict, genome_id: str, source_id: str, where: str) -> None:
    project = strict_json(data, where)
    exact(project, ("project_version", "source", "genome", "locks", "lineage", "session", "ui"), where)
    require(data == compact(expected_project(genome, genome_id, source_id)),
            where + ": project must be the exact imported root, source and canonical genome")


def expected_record(operation: str, parents: list[str], result: str, *, seed: str = "0000000000000000",
                    ordinal: int = 0, radius: str = "low", family: str = "all", direction: int = 0,
                    numerator: int = 0, denominator: int = 1) -> dict:
    return {"exploration_policy_version": 1, "operation": operation, "ordered_parent_identities": parents,
            "result_genome_identity": result, "seed": seed, "ordinal": ordinal, "radius": radius, "family": family,
            "direction": direction, "numerator": numerator, "denominator": denominator,
            "locks": {"operators": [], "parameters": []}}


def validate_record(data: bytes, expected: dict, where: str) -> None:
    record = strict_json(data, where)
    exact(record, set(expected), where)
    integer(record["exploration_policy_version"], 1, 1, where + " version")
    integer(record["ordinal"], 0, (1 << 64) - 1, where + " ordinal")
    numerator = integer(record["numerator"], 0, (1 << 32) - 1, where + " numerator")
    denominator = integer(record["denominator"], 1, (1 << 32) - 1, where + " denominator")
    require(numerator <= denominator, where + ": numerator exceeds denominator")
    integer(record["direction"], -1, 1, where + " direction")
    hex_value(record["seed"], 16, where + " seed")
    hex_value(record["result_genome_identity"], 64, where + " result identity")
    require(type(record["ordered_parent_identities"]) is list, where + ": parent list expected")
    for parent in record["ordered_parent_identities"]:
        hex_value(parent, 64, where + " parent identity")
    exact(record["locks"], ("operators", "parameters"), where + " locks")
    require(data == compact(expected), where + ": exploration fields/ordered parents differ from the retained plan")


def fraction(value: int, denominator: int) -> int:
    return (value * 65535 + denominator // 2) // denominator if denominator else 0


def static_descriptor(width: int, height: int, rgba: bytes) -> list[int]:
    """Independently calculate the 46 non-temporal phenotype components."""
    count = width * height
    luma = bytearray((54 * rgba[p] + 183 * rgba[p + 1] + 19 * rgba[p + 2] + 128) >> 8
                     for p in range(0, len(rgba), 4))
    histogram, cells, cell_counts = [0] * 20, [0] * 16, [0] * 16
    sums, samples = [0] * 9, [0] * 9
    for y in range(height):
        for x in range(width):
            i = y * width + x
            value, p = luma[i], i * 4
            histogram[value // 32] += 1
            for channel in range(3):
                histogram[8 + channel * 4 + rgba[p + channel] // 64] += 1
            cell = (y * 4 // height) * 4 + x * 4 // width
            cells[cell] += value
            cell_counts[cell] += 1
            if x:
                difference = abs(value - luma[i - 1])
                sums[0] += difference; samples[0] += 1
                if x % 8 == 0: sums[7] += difference; samples[7] += 1
            if y:
                difference = abs(value - luma[i - width])
                sums[1] += difference; samples[1] += 1
                if y % 8 == 0: sums[7] += difference; samples[7] += 1
            sums[2] += abs(rgba[p] - rgba[p + 1])
            sums[3] += abs(rgba[p + 1] - rgba[p + 2])
            sums[4] += abs(rgba[p + 2] - rgba[p])
            sums[5] += abs(value - luma[y * width + width - 1 - x])
            sums[6] += abs(value - luma[(height - 1 - y) * width + x])
            if 0 < x < width - 1:
                sums[8] += abs(2 * value - luma[i - 1] - luma[i + 1]); samples[8] += 1
            if 0 < y < height - 1:
                sums[8] += abs(2 * value - luma[i - width] - luma[i + width]); samples[8] += 1
    values = [fraction(n, count) for n in histogram]
    values += [fraction(value, n * 255) for value, n in zip(cells, cell_counts)]
    samples[2:7] = [count] * 5
    values += [fraction(sums[i], samples[i] * (510 if i == 8 else 255)) for i in range(9)]
    values += [65535 - min(65535, (sum(n * n for n in values[:8]) + 32767) // 65535)]
    return values


def temporal_descriptor(rgba: bytes, previous: bytes) -> list[int]:
    require(len(rgba) == len(previous), "temporal descriptor source dimensions differ")
    total, changed = 0, 0
    for p in range(0, len(rgba), 4):
        differences = [abs(rgba[p + c] - previous[p + c]) for c in range(3)]
        total += sum(differences)
        changed += any(differences)
    count = len(rgba) // 4
    return [fraction(total, count * 3 * 255), fraction(changed, count)]


def descriptor_axes(values: list[int], temporal: bool) -> list[int | None]:
    return [min(65535, (sum(values[i] * (2 * i + 1) for i in range(8)) + 8) // 16),
            (values[36] + values[37] + 1) // 2, (values[38] + values[39] + values[40] + 1) // 3,
            max(values[20:36]) - min(values[20:36]), (values[41] + values[42] + 1) // 2,
            values[43], (values[46] + values[47] + 1) // 2 if temporal else None]


def novelty_indices(items: list[dict], requested: int) -> set[int]:
    representatives, seen = [], set()
    for i, item in enumerate(items):
        if item["pixel_identity"] not in seen:
            representatives.append(i); seen.add(item["pixel_identity"])
    groups = (0, 8, 20, 36, 38, 41, 43, 46, 48)
    def distance(a: dict, b: dict) -> int:
        total = 0
        for lo, hi in zip(groups, groups[1:]):
            n = hi - lo
            total += (sum(abs(a["descriptor"][j] - b["descriptor"][j]) for j in range(lo, hi)) + n // 2) // n
        return total
    nearest = {i: (1 << 64) - 1 for i in representatives}
    selected = set()
    for _ in range(min(requested, len(representatives))):
        candidate = max((i for i in representatives if i not in selected), key=lambda i: (nearest[i], -i))
        selected.add(candidate)
        for i in representatives:
            if i not in selected: nearest[i] = min(nearest[i], distance(items[i], items[candidate]))
    return selected


def item_plan(plan: dict) -> list[tuple[str, str, int]]:
    count, frames = plan["count"], plan["frames"]
    result = [("macros/" + name, "macro", 0 if name in STILL_MACROS else frames - 1) for name in MACROS]
    result += [("plates/" + name, "plate", frames - 1 if name.startswith("temporal.") else 0) for name in PLATES]
    result += [(f"mine/{i:04d}", "mine", frames - 1) for i in range(count)]
    result += [(f"morph/{i:04d}", "morph", i) for i in range(frames)]
    result += [("breeding/structure", "breeding", frames - 1)]
    result += [(f"sequence-{name}/{i:04d}", "sequence:" + name, i) for name in SEQUENCES for i in range(frames)]
    return result


class PackageFiles:
    """Bounded reads from one retained directory; no writes or symlink following."""

    def __init__(self, directory: Path):
        self.root = directory.resolve(strict=True)
        require(self.root.is_dir(), "foundry path must be a directory")
        self.files: set[str] = set()
        self.snapshots: dict[str, str] = {}
        folded: set[str] = set()
        for path in self.root.rglob("*"):
            require(not path.is_symlink(), f"foundry symlink is not permitted: {path.relative_to(self.root)}")
            name = path.relative_to(self.root).as_posix()
            require(name.casefold() not in folded, "case-insensitive filename collision: " + name)
            folded.add(name.casefold())
            require(len(folded) <= 4096, "foundry inventory ceiling exceeded")
            if path.is_file():
                self.files.add(name)
            else:
                require(path.is_dir(), "unexpected filesystem entry: " + name)

    def read(self, name: str, ceiling: int = MAX_JSON_BYTES) -> bytes:
        path = PurePosixPath(name)
        require(not path.is_absolute() and ".." not in path.parts and "\\" not in name,
                "invalid package-relative path: " + name)
        require(name in self.files, "missing package file: " + name)
        target = self.root.joinpath(*path.parts)
        for ancestor in (target, *target.parents):
            if ancestor == self.root:
                break
            require(not ancestor.is_symlink(), "symlink changed during verification: " + name)
        with target.open("rb") as stream:
            data = stream.read(ceiling + 1)
        require(len(data) <= ceiling, "file exceeds byte ceiling: " + name)
        current = digest(data)
        if name in self.snapshots:
            require(self.snapshots[name] == current, "file changed during verification: " + name)
        self.snapshots[name] = current
        return data

    def check_unchanged(self) -> None:
        for name in list(self.snapshots):
            self.read(name)
        current = PackageFiles(self.root)
        require(current.files == self.files, "package inventory changed during verification")


def native_output(stdout: str, source_id: str, pixel_id: str, frame: int) -> None:
    expected = {"source_identity": source_id, "output_identity": pixel_id,
                "frame": str(frame), "verification": "passed"}
    fields = {}
    for line in stdout.splitlines():
        if not line:
            continue
        require("=" in line, "native renderer emitted an unexpected result line")
        key, value = line.split("=", 1)
        require(key not in fields, "native renderer emitted duplicate result field: " + key)
        fields[key] = value
    require(fields == expected, "native renderer result identities/frame do not match the package")


def verify_foundry(directory: Path, native_renderer: Path | None = None, native_timeout: int = 120) -> dict:
    files = PackageFiles(directory)
    integer(native_timeout, 1, 3600, "native renderer timeout")
    plan = strict_json(files.read("plan.json"), "plan.json")
    exact(plan, ("foundry_version", "source_recipe", "source_identity", "macro", "count", "frames", "family"), "plan")
    integer(plan["foundry_version"], 1, 1, "plan version")
    recipe = validate_source_recipe(plan["source_recipe"])
    source_id = hex_value(plan["source_identity"], 64, "plan source identity")
    require(text(plan["macro"], "plan macro") in MACROS, "unknown foundry macro")
    require(text(plan["family"], "plan family") in FAMILIES, "unknown foundry excavation family")
    integer(plan["count"], 1, 256, "plan count")
    integer(plan["frames"], 2, 32, "plan frames")
    recipe_bytes = files.read("source-recipe.json")
    saved_recipe = validate_source_recipe(strict_json(recipe_bytes, "source-recipe.json"))
    ordered_recipe = {key: recipe[key] for key in ("source_lab_version", "pattern", "width", "height", "seed")}
    require(saved_recipe == recipe and recipe_bytes == compact(ordered_recipe), "source recipe file differs from plan/canonical recipe")
    width, height, source_rgba = decode_bmp(files.read("source.bmp", MAX_IMAGE_BYTES + 122), "source.bmp")
    require((width, height) == (recipe["width"], recipe["height"]), "source dimensions differ from recipe")
    require(image_identity(width, height, source_rgba) == source_id, "source BMP identity differs from plan")
    require(source_rgba == generated_source(recipe), "source pixels do not reconstruct from retained recipe")

    manifest = strict_json(files.read("foundry.json"), "foundry.json")
    exact(manifest, ("foundry_version", "complete", "canonical_cpu", "source_identity", "items"), "manifest")
    integer(manifest["foundry_version"], 1, 1, "manifest version")
    require(manifest["complete"] is True and manifest["canonical_cpu"] is True, "manifest must be complete and canonical CPU")
    require(manifest["source_identity"] == source_id, "manifest source identity differs from plan")
    expected_items = item_plan(plan)
    require(type(manifest["items"]) is list and len(manifest["items"]) == len(expected_items), "manifest item count differs from plan")
    items = manifest["items"]
    semantic = {"plan.json", "source.bmp", "source-recipe.json", "foundry.json", "parents/excavation.genome.json",
                "parents/morph-target.genome.json", "parents/morph-target.exploration.json"}
    for stem, group, _ in expected_items:
        semantic.update(stem + extension for extension in (".genome.json", ".fmproj", ".bmp", ".receipt"))
        if group in ("mine", "morph", "breeding"):
            semantic.add(stem + ".exploration.json")
    require(semantic <= files.files, "missing package files: " + ", ".join(sorted(semantic - files.files)[:8]))
    unknown = {name for name in files.files - semantic if name.casefold().endswith((".json", ".fmproj", ".bmp", ".receipt", ".tmp"))}
    require(not unknown, "orphan/unknown semantic files: " + ", ".join(sorted(unknown)[:8]))
    for presentation in ("OPEN-REVIEW.html", "OWNER-REVIEW.txt"):
        require(bool(files.read(presentation)), "missing/empty review presentation: " + presentation)

    def genome_file(name: str) -> tuple[dict, str]:
        data = files.read(name)
        genome = strict_json(data, name)
        canonical = canonical_genome(genome, name)
        require(data == canonical, name + ": noncanonical genome serialization")
        require(genome["root_seed"] == recipe["seed"], name + ": root seed differs from source/plan seed")
        return genome, digest(canonical)

    parent_a, parent_a_id = genome_file("parents/excavation.genome.json")
    parent_b, parent_b_id = genome_file("parents/morph-target.genome.json")
    excavation_seed = f"{mix64(int(recipe['seed'], 16)):016x}"
    validate_record(files.read("parents/morph-target.exploration.json"), expected_record(
        "excavation", [parent_a_id], parent_b_id, seed=excavation_seed, ordinal=701, radius="high", direction=1),
        "parents/morph-target.exploration.json")
    by_address: dict[tuple[str, int], dict] = {}
    by_stem: dict[str, dict] = {}
    static_cache: dict[str, list[int]] = {}
    mine_items = []
    for item, (stem, group, frame) in zip(items, expected_items):
        exact(item, ("stem", "title", "group", "genome_identity", "pixel_identity", "frame_identity", "frame",
                     "selected_for_diversity", "descriptor", "axes"), "manifest item")
        require(item["stem"] == stem and item["group"] == group, "manifest item order/stem/group differs from plan")
        text(item["title"], stem + " title", 1024)
        require(integer(item["frame"], 0, 31, stem + " frame") == frame, stem + ": semantic frame differs from plan")
        for name in ("genome_identity", "pixel_identity", "frame_identity"):
            hex_value(item[name], 64, stem + " " + name)
        selected = boolean(item["selected_for_diversity"], stem + " selection")
        require(group == "mine" or not selected, stem + ": only the mine population has novelty selection")
        descriptor, axes = item["descriptor"], item["axes"]
        require(type(descriptor) is list and len(descriptor) == 48, stem + ": descriptor must contain 48 values")
        for value in descriptor:
            integer(value, 0, 65535, stem + " descriptor")
        require(type(axes) is list and len(axes) == 7, stem + ": projection must contain seven axes")
        for n, value in enumerate(axes):
            if n == 6 and frame == 0:
                require(value is None, stem + ": temporal axis unavailable at frame zero")
            else:
                integer(value, 0, 65535, stem + " axis")
        require(axes == descriptor_axes(descriptor, frame > 0), stem + ": axes differ from descriptor projection")
        genome, genome_id = genome_file(stem + ".genome.json")
        require(genome_id == item["genome_identity"], stem + ": canonical genome identity mismatch")
        iw, ih, rgba = decode_bmp(files.read(stem + ".bmp", MAX_IMAGE_BYTES + 122), stem + ".bmp")
        require((iw, ih) == (width, height), stem + ": result dimensions differ from source")
        pixel_id = image_identity(iw, ih, rgba)
        require(pixel_id == item["pixel_identity"], stem + ": result RGBA identity mismatch")
        require(item["frame_identity"] == frame_identity(source_id, genome_id, frame, pixel_id), stem + ": temporal frame identity mismatch")
        require(files.read(stem + ".receipt", 256) == receipt_bytes(source_id, genome_id, frame, pixel_id), stem + ": receipt key/pixel mismatch")
        validate_project(files.read(stem + ".fmproj"), genome, genome_id, source_id, stem + ".fmproj")
        if pixel_id not in static_cache:
            static_cache[pixel_id] = static_descriptor(width, height, rgba)
        require(descriptor[:46] == static_cache[pixel_id], stem + ": static descriptor differs from pixels")
        if frame == 0:
            require(descriptor[46:] == [0, 0], stem + ": frame-zero temporal descriptor must be zero")
        address = (genome_id, frame)
        if address in by_address:
            require(by_address[address]["pixel_identity"] == pixel_id, stem + ": same canonical address has differing pixels")
        by_address[address] = item
        by_stem[stem] = item
        record = None
        if group == "mine":
            n = len(mine_items)
            radius = "low" if n < plan["count"] // 3 else "medium" if n < (2 * plan["count"]) // 3 else "high"
            record = expected_record("excavation", [parent_a_id], genome_id, seed=excavation_seed,
                                     ordinal=n, radius=radius, family=plan["family"])
            mine_items.append(item)
        elif group == "morph":
            record = expected_record("morph", [parent_a_id, parent_b_id], genome_id, numerator=frame, denominator=plan["frames"] - 1)
            if frame == 0:
                require(genome == parent_a, "first morph point differs from retained parent A")
            if frame == plan["frames"] - 1:
                require(genome == parent_b, "last morph point differs from retained parent B")
        elif group == "breeding":
            record = expected_record("family-crossover", [parent_a_id, parent_b_id], genome_id, family="structure")
        if record is not None:
            validate_record(files.read(stem + ".exploration.json"), record, stem + ".exploration.json")

    require(by_stem["macros/" + plan["macro"]]["genome_identity"] == parent_a_id, "excavation parent differs from selected macro")
    for name in SEQUENCES:
        macro_id = by_stem["macros/" + name]["genome_identity"]
        for frame in range(plan["frames"]):
            require(by_stem[f"sequence-{name}/{frame:04d}"]["genome_identity"] == macro_id,
                    "sequence genome differs from expanded macro: " + name)
    wanted_selection = novelty_indices(mine_items, 12)
    require({i for i, item in enumerate(mine_items) if item["selected_for_diversity"]} == wanted_selection,
            "novelty selection differs from descriptor distance and exact-pixel deduplication")

    temporal_verified, temporal_unavailable = 0, 0
    temporal_cache: dict[tuple[str, str], list[int]] = {}
    for item in items:
        if item["frame"] == 0:
            continue
        prior = by_address.get((item["genome_identity"], item["frame"] - 1))
        if prior is None:
            temporal_unavailable += 1
            continue
        key = (item["pixel_identity"], prior["pixel_identity"])
        if key not in temporal_cache:
            rgba = decode_bmp(files.read(item["stem"] + ".bmp", MAX_IMAGE_BYTES + 122))[2]
            previous = decode_bmp(files.read(prior["stem"] + ".bmp", MAX_IMAGE_BYTES + 122))[2]
            temporal_cache[key] = temporal_descriptor(rgba, previous)
        require(item["descriptor"][46:] == temporal_cache[key], item["stem"] + ": temporal descriptor differs from retained frame pair")
        temporal_verified += 1

    native_replayed = 0
    if native_renderer is not None:
        executable = native_renderer.resolve(strict=True)
        require(executable.is_file(), "native renderer must be an executable file")
        for item in items:
            stem = item["stem"]
            command = [str(executable), "--verify", "--frame", str(item["frame"]), str(files.root / "source.bmp"),
                       str(files.root / (stem + ".genome.json")), str(files.root / (stem + ".bmp"))]
            completed = subprocess.run(command, capture_output=True, text=True, encoding="utf-8", timeout=native_timeout, check=False)
            require(completed.returncode == 0, stem + ": native WIC/CPU verification failed: " + completed.stderr[:2000])
            native_output(completed.stdout, source_id, item["pixel_identity"], item["frame"])
            native_replayed += 1
    files.check_unchanged()
    return {"verification": "passed", "foundry_version": 1, "items": len(items), "source_identity": source_id,
            "source_recipe_reconstructed": True, "static_descriptors_verified": len(items),
            "temporal_descriptors_verified": temporal_verified, "temporal_prior_not_retained": temporal_unavailable,
            "canonical_images_replayed": native_replayed, "native_wic_cpu_replay": native_renderer is not None,
            "exploration_scope": "strict records and retained parent/result identity bindings",
            "presentation_files_not_semantically_verified": sorted(files.files - semantic), "owner_acceptance": "pending"}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="foundry output directory containing plan.json")
    parser.add_argument("--native-renderer", type=Path, help="FAULTMINE-render.exe; replay every retained item through native WIC/CPU")
    parser.add_argument("--native-timeout", type=int, default=120, help="per-item native replay timeout in seconds (1..3600)")
    options = parser.parse_args(argv)
    try:
        summary = verify_foundry(options.directory, options.native_renderer, options.native_timeout)
    except (VerificationError, OSError, subprocess.SubprocessError, UnicodeError) as error:
        print("foundry_verification_error=" + str(error), file=sys.stderr)
        return 1
    print(json.dumps(summary, ensure_ascii=False, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
