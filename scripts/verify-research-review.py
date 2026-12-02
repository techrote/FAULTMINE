#!/usr/bin/env python3
"""Independently inspect a bounded FAULTMINE research review package.

Uses Python's standard library only. BMP normalization, phenotype descriptors,
pixel identities and score receipt bindings are recomputed independently of the
C++ engine. Optional native verification performs fresh canonical CPU replay.
This script never rewrites a package.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys

SOURCE_DOMAIN = b"FAULTMINE-SOURCE-RGBA8-v1"
SCALE = 65535
AXES = ("brightness", "edge-energy", "colour-separation", "spatial-variation",
        "asymmetry", "block-seams", "temporal-change")
GROUP_BOUNDS = (0, 8, 20, 36, 38, 41, 43, 46, 48)
MAX_JSON_BYTES = 8 * 1024 * 1024
MAX_IMAGE_BYTES = 64 * 1024 * 1024
IDENTITY = re.compile(r"^[a-f0-9]{64}$")


class ReviewError(ValueError):
    pass


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ReviewError(message)


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, "Duplicate JSON field: " + key)
        result[key] = value
    return result


def parse_json(data: bytes):
    require(len(data) <= MAX_JSON_BYTES, "JSON exceeds 8 MiB inspection ceiling")
    try:
        return json.loads(data.decode("utf-8"), object_pairs_hook=unique_object,
                          parse_constant=lambda value: (_ for _ in ()).throw(
                              ReviewError("Nonfinite JSON value: " + value)))
    except (UnicodeError, json.JSONDecodeError, RecursionError) as error:
        raise ReviewError("Invalid research JSON: " + str(error)) from error


def compact(value) -> bytes:
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode("utf-8")


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def canonical_genome(genome: dict) -> bytes:
    # Genome v1 has a fixed field order and lexicographically ordered parameters.
    keys = ("schema_version", "engine_contract_version", "root_seed", "operators")
    require(set(genome) == set(keys), "Unknown or missing canonical genome fields")
    ordered = {key: genome[key] for key in keys}
    operators = []
    for op in genome["operators"]:
        op_keys = ("instance_id", "type_id", "type_version", "enabled", "parameters")
        require(set(op) == set(op_keys), "Unknown or missing operator fields")
        item = {key: op[key] for key in op_keys}
        parameters = {}
        for name in sorted(op["parameters"]):
            parameter = op["parameters"][name]
            require(set(parameter) == {"kind", "value"},
                    "Unknown or missing typed parameter fields")
            parameters[name] = {"kind": parameter["kind"], "value": parameter["value"]}
        item["parameters"] = parameters
        operators.append(item)
    ordered["operators"] = operators
    return compact(ordered) + b"\n"


def normalized_identity(image) -> str:
    width, height, pixels = image
    digest = hashlib.sha256(SOURCE_DOMAIN)
    digest.update(struct.pack("<II", width, height))
    digest.update(pixels)
    return digest.hexdigest()


def bmp_header(width: int, height: int) -> bytes:
    size = width * height * 4
    header = b"BM" + struct.pack("<III", size + 122, 0, 122)
    header += struct.pack("<IIIHHIIIIII", 108, width, height, 1, 32, 3,
                          size, 2835, 2835, 0, 0)
    header += struct.pack("<IIIII", 0x00FF0000, 0x0000FF00,
                          0x000000FF, 0xFF000000, 0x73524742)
    return header.ljust(122, b"\0")


def decode_bmp(data: bytes):
    require(122 <= len(data) <= MAX_IMAGE_BYTES + 122,
            "BMP exceeds the bounded canonical image size")
    require(data[:2] == b"BM", "Research image is not a BMP")
    width, height = struct.unpack_from("<II", data, 18)
    require(width > 0 and height > 0 and width * height * 4 <= MAX_IMAGE_BYTES,
            "Invalid BMP dimensions or byte budget")
    size = width * height * 4
    require(len(data) == size + 122 and data[:122] == bmp_header(width, height),
            "BMP header/length differs from canonical RGBA8 V4 export")
    stride = width * 4
    pixels = bytearray(size)
    for row in range(height):
        source = 122 + row * stride
        target = (height - 1 - row) * stride
        pixels[target:target + stride:4] = data[source + 2:source + stride:4]
        pixels[target + 1:target + stride:4] = data[source + 1:source + stride:4]
        pixels[target + 2:target + stride:4] = data[source:source + stride:4]
        pixels[target + 3:target + stride:4] = data[source + 3:source + stride:4]
    return width, height, bytes(pixels)


class Package:
    def __init__(self, directory: Path, max_pixels: int = 64 * 1024 * 1024):
        self.root = directory.resolve(strict=True)
        require(self.root.is_dir(), "Review package must be a directory")
        require(1 <= max_pixels <= 512 * 1024 * 1024, "Invalid inspection pixel ceiling")
        self.max_pixels = max_pixels
        self.pixel_visits = 0
        self.images_seen = set()
        self.files_seen = set()

    def path(self, relative: str) -> Path:
        require(isinstance(relative, str) and 0 < len(relative) <= 512,
                "Invalid relative package path")
        pieces = relative.split("/")
        require(all(piece not in (".", "..") and
                    re.fullmatch(r"[A-Za-z0-9_.-]+", piece) for piece in pieces),
                "Unsafe relative package path: " + relative)
        path = self.root.joinpath(*pieces)
        require(not path.is_symlink(), "Symlink is not a portable review artifact")
        resolved = path.resolve(strict=True)
        require(resolved.is_relative_to(self.root) and resolved.is_file(),
                "Review path escapes package or is not a file")
        self.files_seen.add(relative)
        require(len(self.files_seen) <= 8192, "Package exceeds file-inspection ceiling")
        return path

    def read(self, relative: str, limit: int = MAX_JSON_BYTES) -> bytes:
        path = self.path(relative)
        require(path.stat().st_size <= limit, "Artifact exceeds byte ceiling: " + relative)
        data = path.read_bytes()
        require(len(data) <= limit, "Artifact grew beyond byte ceiling")
        return data

    def json(self, relative: str):
        return parse_json(self.read(relative))

    def image(self, relative: str):
        image = decode_bmp(self.read(relative, MAX_IMAGE_BYTES + 122))
        if relative not in self.images_seen:
            self.images_seen.add(relative)
            self.pixel_visits += image[0] * image[1]
            require(self.pixel_visits <= self.max_pixels,
                    "Independent image inspection exceeds --max-pixels")
        return image


def phenotype(image, previous=None) -> list[int]:
    width, height, pixels = image
    if previous is not None:
        require(previous[:2] == image[:2], "Temporal descriptor dimensions differ")
    count = width * height
    hist = [0] * 20
    cells = [0] * 16
    cell_counts = [0] * 16
    luma = bytearray(count)
    sums = [0] * 12
    samples = [0] * 12
    for y in range(height):
        for x in range(width):
            n = y * width + x
            at = n * 4
            red, green, blue = pixels[at:at + 3]
            value = (54 * red + 183 * green + 19 * blue + 128) >> 8
            luma[n] = value
            hist[value // 32] += 1
            hist[8 + red // 64] += 1
            hist[12 + green // 64] += 1
            hist[16 + blue // 64] += 1
            cell = (y * 4 // height) * 4 + x * 4 // width
            cells[cell] += value
            cell_counts[cell] += 1
            sums[2] += abs(red - green)
            sums[3] += abs(green - blue)
            sums[4] += abs(blue - red)
            if previous is not None:
                prior = previous[2][at:at + 3]
                sums[10] += sum(abs(a - b) for a, b in zip((red, green, blue), prior))
                sums[11] += int(bytes((red, green, blue)) != prior)
    for y in range(height):
        for x in range(width):
            n = y * width + x
            value = luma[n]
            if x:
                delta = abs(value - luma[n - 1])
                sums[0] += delta
                samples[0] += 1
                if x % 8 == 0:
                    sums[7] += delta
                    samples[7] += 1
            if y:
                delta = abs(value - luma[n - width])
                sums[1] += delta
                samples[1] += 1
                if y % 8 == 0:
                    sums[7] += delta
                    samples[7] += 1
            sums[5] += abs(value - luma[y * width + width - 1 - x])
            sums[6] += abs(value - luma[(height - 1 - y) * width + x])
            if 0 < x < width - 1:
                sums[8] += abs(2 * value - luma[n - 1] - luma[n + 1])
                samples[8] += 1
            if 0 < y < height - 1:
                sums[8] += abs(2 * value - luma[n - width] - luma[n + width])
                samples[8] += 1
    fraction = lambda total, divisor: (total * SCALE + divisor // 2) // divisor if divisor else 0
    values = [fraction(value, count) for value in hist]
    values += [fraction(cells[n], cell_counts[n] * 255) for n in range(16)]
    for n in range(2, 7):
        samples[n] = count
    values += [fraction(sums[n], samples[n] * (510 if n == 8 else 255)) for n in range(9)]
    concentration = sum(value * value for value in values[:8])
    values.append(SCALE - min(SCALE, (concentration + SCALE // 2) // SCALE))
    values += [fraction(sums[10], count * 3 * 255), fraction(sums[11], count)]
    require(len(values) == 48, "Independent descriptor dimension error")
    return values


def axes(values: list[int], temporal: bool):
    return [
        min(SCALE, (sum(values[n] * (2 * n + 1) for n in range(8)) + 8) // 16),
        (values[36] + values[37] + 1) // 2,
        (values[38] + values[39] + values[40] + 1) // 3,
        max(values[20:36]) - min(values[20:36]),
        (values[41] + values[42] + 1) // 2,
        values[43],
        (values[46] + values[47] + 1) // 2 if temporal else None,
    ]


def descriptor_distance(first, second, weights, temporal=True):
    result = []
    for group in range(8):
        begin, end = GROUP_BOUNDS[group:group + 2]
        size = end - begin
        result.append((sum(abs(first[n] - second[n]) for n in range(begin, end)) +
                       size // 2) // size if group != 7 or temporal else 0)
    return result, sum(value * weight for value, weight in zip(result, weights))


def raw_object_fields(text: str) -> dict[str, str]:
    """Retain the exact emitted JSON bytes for versioned hash domains."""
    decoder = json.JSONDecoder()
    position = 0
    while position < len(text) and text[position].isspace():
        position += 1
    require(position < len(text) and text[position] == "{", "Expected JSON object")
    position += 1
    result = {}
    while True:
        while position < len(text) and text[position].isspace():
            position += 1
        if position < len(text) and text[position] == "}":
            return result
        key, position = decoder.raw_decode(text, position)
        require(isinstance(key, str) and key not in result, "Invalid object key")
        while text[position].isspace():
            position += 1
        require(text[position] == ":", "Missing JSON field separator")
        position += 1
        while text[position].isspace():
            position += 1
        start = position
        _, position = decoder.raw_decode(text, position)
        result[key] = text[start:position]
        while position < len(text) and text[position].isspace():
            position += 1
        require(position < len(text), "Truncated object")
        if text[position] == "}":
            return result
        require(text[position] == ",", "Missing JSON member separator")
        position += 1


def checkpoint_document(data: bytes):
    document = parse_json(data)
    require(set(document) == {"checkpoint_identity", "payload"},
            "Unknown checkpoint wrapper fields")
    outer = raw_object_fields(data.decode("utf-8"))
    raw_payload = outer["payload"].encode("utf-8")
    require(sha(b"FAULTMINE-EXPLORATION-CHECKPOINT-v1\n" + raw_payload) ==
            document["checkpoint_identity"], "Checkpoint receipt digest differs")
    payload = document["payload"]
    require(payload["checkpoint_version"] == 1, "Unsupported campaign policy")
    fields = raw_object_fields(outer["payload"])
    immutable = ('{"request":' + fields["request"] +
                 ',"anchor":' + fields["anchor"] + "}").encode("utf-8")
    require(sha(b"FAULTMINE-EXPLORATION-CAMPAIGN-v1\n" + immutable) ==
            payload["campaign_identity"], "Campaign request/anchor identity differs")
    return payload


def integer(value, minimum=0, maximum=(1 << 64) - 1):
    require(type(value) is int and minimum <= value <= maximum, "Invalid bounded integer")
    return value


def score_source_at(score: dict, frame: int):
    cues = [cue for cue in score["source_cues"] if cue["frame"] <= frame]
    require(bool(cues), "Frame has no source cue")
    cue = cues[-1]
    order = cue["source_indices"]
    require(order and 1 <= cue["frames_per_source"], "Invalid source cue sequence")
    step = (frame - cue["frame"]) // cue["frames_per_source"]
    if cue["mode"] == "hold":
        selected = min(step, len(order) - 1)
    elif cue["mode"] == "loop":
        selected = step % len(order)
    elif cue["mode"] == "ping-pong":
        period = max(1, 2 * (len(order) - 1))
        phase = step % period
        selected = phase if phase < len(order) else period - phase
    else:
        raise ReviewError("Unsupported score source mode")
    return cue, order[selected]


def generated_source(recipe):
    """Source laboratory v1 reference, explicit integer and uint64 arithmetic."""
    require(set(recipe) == {"source_lab_version", "pattern", "width", "height", "seed"},
            "Unknown generated source recipe field")
    integer(recipe["source_lab_version"], 1, 1)
    width, height = integer(recipe["width"], 1, 4096), integer(recipe["height"], 1, 4096)
    require(isinstance(recipe["seed"], str) and re.fullmatch(r"[a-fA-F0-9]{16}", recipe["seed"]),
            "Invalid generated source seed")
    seed, pattern = int(recipe["seed"], 16), recipe["pattern"]
    require(pattern in ("noise", "test-chart", "contour-field", "glyph-grid", "relay-garden"),
            "Unknown source laboratory pattern")
    mask = (1 << 64) - 1

    def mix(value):
        value = ((value ^ (value >> 30)) * 0xBF58476D1CE4E5B9) & mask
        value = ((value ^ (value >> 27)) * 0x94D049BB133111EB) & mask
        return value ^ (value >> 31)

    def trunc(value, divisor):
        return value // divisor if value >= 0 else -((-value) // divisor)

    bars = ((235, 235, 235), (230, 210, 40), (40, 210, 215), (40, 195, 80),
            (220, 55, 180), (215, 55, 40), (45, 65, 210), (16, 20, 27))
    pixels = bytearray()
    for y in range(height):
        for x in range(width):
            u, v = x * 1024 // width, y * 768 // height
            dx, dy = u - 512, v - 384
            r2 = dx * dx + dy * dy
            if pattern == "noise":
                key = mix(seed ^ (x << 32) ^ y)
                colour = (key & 255, (key >> 8) & 255, (key >> 16) & 255)
            elif pattern == "test-chart":
                if v < 384:
                    colour = bars[min(7, u // 128)]
                else:
                    size = 2 + u // 128
                    value = u * 255 // 1023 if v < 576 else (224 if (u // size + v // size) & 1 else 24)
                    colour = (value, value, value)
            elif pattern == "contour-field":
                band = (trunc(dx * dx - dy * dy, 700) + trunc(dx * dy, 310) +
                        u * 3 + v * 2 + 16384) % 256
                colour = (32 + band * 3 // 4, 25 + (255 - band) // 2, 65 + band // 2)
                if band < 7:
                    colour = (236, 209, 138)
                if u % 128 < 2 or v % 128 < 2:
                    colour = (44, 182, 176)
            elif pattern == "glyph-grid":
                cx, cy, lx, ly = u // 128, v // 128, u % 128, v % 128
                glyph = mix(seed ^ cx ^ (cy << 24))
                bit = (lx // 22 + (ly // 22) * 5) % 32
                if 16 < lx < 112 and 16 < ly < 112 and ((glyph >> bit) & 1):
                    colour = (240 if cx & 1 else 57, 132 + cy * 15, 102 if cx & 1 else 204)
                else:
                    colour = (52, 64, 79) if lx < 2 or ly < 2 else (12, 18, 29)
            else:
                colour = (25, 38, 49) if u % 64 < 2 or v % 64 < 2 else (12, 18, 28)
                if 174 * 174 < r2 < 185 * 185:
                    colour = (55, 210, 198)
                if 232 * 232 < r2 < 238 * 238:
                    colour = (219, 160, 71)
                if 271 * 271 < r2 < 275 * 275 and (u + v) % 51 < 34:
                    colour = (112, 136, 170)
                if 344 < v < 355 and 72 < u < 420:
                    colour = (232, 174, 72)
                if 604 < u < 614 and 80 < v < 330:
                    colour = (208, 93, 137)
                if 620 < u < 950 and 465 < v < 474:
                    colour = (56, 211, 194)
                cx, cy, lx, ly = u // 128, v // 128, u % 128, v % 128
                if r2 > 300 * 300 and 20 < lx < 102 and 26 < ly < 96:
                    if lx < 27 or lx > 95 or ly < 33 or ly > 89:
                        colour = (48, 181, 180) if (cx + cy) % 2 == 0 else (221, 153, 76)
                    if 35 < lx < 87 and 45 < ly < 76 and (cx + cy) % 3 == 0:
                        colour = (137, 78, 125)
                if r2 < 155 * 155:
                    colour = (8, 13, 21)
                if -38 < dx < 38 and -84 < dy < 84 and abs(dx) + abs(dy) < 87:
                    colour = (226, 217, 176)
                if v < 30 and 30 < u < 985 and (u // 11) % 3 != 0:
                    colour = (103, 142, 157)
            pixels.extend((*colour, 255))
    return width, height, bytes(pixels)


def transformed_source(origin, spec):
    fields = {"source_transform_version", "original_identity", "transformed_identity",
              "crop_x", "crop_y", "crop_width", "crop_height", "output_width", "output_height",
              "tiles_x", "tiles_y", "mirror_alternate", "channels"}
    require(set(spec) == fields, "Unknown source transform field")
    integer(spec["source_transform_version"], 1, 1)
    sw, sh, source = origin
    x0, y0 = integer(spec["crop_x"], 0, sw - 1), integer(spec["crop_y"], 0, sh - 1)
    cw = integer(spec["crop_width"], 0, sw - x0) or sw - x0
    ch = integer(spec["crop_height"], 0, sh - y0) or sh - y0
    width, height = integer(spec["output_width"], 1, 4096), integer(spec["output_height"], 1, 4096)
    tx, ty = integer(spec["tiles_x"], 1, 64), integer(spec["tiles_y"], 1, 64)
    require(type(spec["mirror_alternate"]) is bool and spec["channels"] in ("rgba", "r", "g", "b", "luminance"),
            "Invalid source mirror or channel extraction")
    output = bytearray()
    for y in range(height):
        vy = y * ty * ch // height
        sy = ch - 1 - vy % ch if spec["mirror_alternate"] and (vy // ch) % 2 else vy % ch
        for x in range(width):
            vx = x * tx * cw // width
            sx = cw - 1 - vx % cw if spec["mirror_alternate"] and (vx // cw) % 2 else vx % cw
            at = ((y0 + sy) * sw + x0 + sx) * 4
            colour = source[at:at + 4]
            if spec["channels"] != "rgba":
                value = ((54 * colour[0] + 183 * colour[1] + 19 * colour[2] + 128) >> 8
                         if spec["channels"] == "luminance" else colour["rgb".index(spec["channels"])])
                colour = bytes((value, value, value, colour[3]))
            output.extend(colour)
    return width, height, bytes(output)


def verify_source_provenance(package, bank, expected_identity):
    ledger_path = package.root / "source-provenance.json"
    origins_path = package.root / "origins"
    present = ledger_path.exists() or ledger_path.is_symlink()
    if not present:
        require(expected_identity is None and not origins_path.exists() and not origins_path.is_symlink(),
                "Score plan or origins directory has no retained source ledger")
        return {"present": False}
    ledger_bytes = package.read("source-provenance.json", 1024 * 1024)
    require(sha(ledger_bytes) == expected_identity, "Score plan source provenance byte identity differs")
    ledger = parse_json(ledger_bytes)
    require(set(ledger) == {"source_provenance_version", "origins"}, "Unknown source provenance field")
    integer(ledger["source_provenance_version"], 1, 1)
    origins = ledger["origins"]
    require(isinstance(origins, list) and 1 <= len(origins) <= 64,
            "Source provenance origin count exceeds bound")
    expected_files, transform_count = set(), 0
    generation_pixels = transform_pixels = 0
    for entry in origins:
        require(set(entry) == {"identity", "recipe", "transforms"} and
                isinstance(entry["identity"], str) and IDENTITY.fullmatch(entry["identity"]),
                "Invalid generated original identity or fields")
        expected_files.add(entry["identity"] + ".bmp")
        recipe = entry["recipe"]
        generation_pixels += integer(recipe["width"], 1, 4096) * integer(recipe["height"], 1, 4096)
        require(isinstance(entry["transforms"], list), "Origin transform list is missing")
        transform_count += len(entry["transforms"])
        for spec in entry["transforms"]:
            require(spec["original_identity"] == entry["identity"] and
                    spec["transformed_identity"] in bank, "Transform is not bound to its original and source bank")
            size = (integer(spec["output_width"], 1, 4096), integer(spec["output_height"], 1, 4096))
            target = bank[spec["transformed_identity"]]
            require(size == (target["width"], target["height"]), "Transform and normalized source dimensions differ")
            transform_pixels += size[0] * size[1]
    require(transform_count <= 256 and generation_pixels <= 32 * 1024 * 1024 and
            transform_pixels <= 128 * 1024 * 1024, "Source provenance replay exceeds declared work limits")
    require(generation_pixels + transform_pixels <= package.max_pixels,
            "Independent source replay exceeds --max-pixels work allowance")
    require(origins_path.is_dir() and not origins_path.is_symlink(), "Missing portable origins directory")
    actual_files = set()
    for path in origins_path.iterdir():
        require(path.name in expected_files and path.is_file() and not path.is_symlink(),
                "Unlisted or nonportable item in origins namespace")
        actual_files.add(path.name)
    require(actual_files == expected_files, "Source provenance original bitmap is missing")
    covered = set()
    for entry in origins:
        origin = package.image("origins/" + entry["identity"] + ".bmp")
        require(origin[:2] == (entry["recipe"]["width"], entry["recipe"]["height"]) and
                normalized_identity(origin) == entry["identity"], "Generated original normalized identity differs")
        require(generated_source(entry["recipe"]) == origin, "Independent generator replay differs from retained original")
        if entry["identity"] in bank:
            require(package.image("sources/" + entry["identity"] + ".bmp") == origin,
                    "Direct original source differs from its bank image")
            covered.add(entry["identity"])
        require(entry["transforms"] or entry["identity"] in bank,
                "Unrelated original has no normalized source contribution")
        for spec in entry["transforms"]:
            transformed = transformed_source(origin, spec)
            target_id = spec["transformed_identity"]
            require(normalized_identity(transformed) == target_id and
                    package.image("sources/" + target_id + ".bmp") == transformed,
                    "Independent source transform replay differs from normalized bank")
            covered.add(target_id)
    require(covered == set(bank), "Generated source provenance does not cover the complete normalized bank")
    return {"present": True, "identity": expected_identity, "origin_records": len(origins),
            "unique_origins": len(expected_files), "transforms": transform_count,
            "generation_pixels": generation_pixels, "transform_pixels": transform_pixels,
            "independent_generator_and_transform_replay": True}


def verify_score_trajectory(package, score, score_identity, plan, manifest):
    expected = plan.get("trajectory_identity")
    path = package.root / "piece.trajectory.json"
    if expected is None:
        require(manifest.get("trajectory") is None and not path.exists() and not path.is_symlink(),
                "Unbound trajectory sidecar")
        return {"present": False}
    require(isinstance(expected, str) and IDENTITY.fullmatch(expected) and
            manifest.get("trajectory") == {"identity": expected, "file": "piece.trajectory.json"},
            "Trajectory plan/manifest binding differs")
    data = package.read("piece.trajectory.json")
    require(sha(b"FAULTMINE-SCORE-TRAJECTORY-v1\n" + data) == expected,
            "Trajectory sidecar byte identity differs")
    record = parse_json(data)
    require(set(record) == {"format", "schema_version", "policy_version", "score_identity",
                            "operation", "excavation", "ordered_parents", "keys"} and
            record["format"] == "faultmine-score-trajectory" and
            record["schema_version"] == record["policy_version"] == 1 and
            record["score_identity"] == score_identity, "Trajectory score binding differs")
    operation = record["operation"]
    require(operation in ("excavation", "morph") and
            (record["excavation"] is not None) == (operation == "excavation"),
            "Trajectory operation and recipe disagree")
    parents = record["ordered_parents"]
    require(len(parents) == (1 if operation == "excavation" else 2),
            "Trajectory parent count differs")
    for parent in parents:
        require(set(parent) == {"genome_identity", "genome"} and
                sha(canonical_genome(parent["genome"])) == parent["genome_identity"],
                "Trajectory ordered parent genome binding differs")
    require(parents[0]["genome"] == score["keyframes"][0]["genome"],
            "Trajectory first parent differs from initial key")
    require(len(record["keys"]) == len(score["keyframes"]), "Trajectory key count differs")
    for index, (entry, key) in enumerate(zip(record["keys"], score["keyframes"])):
        require(set(entry) == {"frame", "derivation"} and entry["frame"] == key["frame"],
                "Trajectory key placement differs")
        derivation = entry["derivation"]
        if operation == "excavation" and index == 0:
            require(derivation is None, "Excavation anchor must not claim a derivation")
        else:
            require(isinstance(derivation, dict) and
                    derivation["ordered_parent_identities"] == [p["genome_identity"] for p in parents] and
                    derivation["result_genome_identity"] == key["genome_identity"],
                    "Trajectory key derivation identity differs")
    return {"present": True, "identity": expected, "operation": operation,
            "ordered_parents": len(parents), "keys": len(record["keys"]),
            "independent_derivation_algorithm_replay": False}


def verify_score(package: Package) -> dict:
    score_bytes = package.read("piece.fmscore")
    score = parse_json(score_bytes)
    require(score.get("format") == "faultmine-score" and score.get("schema_version") == 1,
            "Unsupported authored score format")
    identity = sha(b"FAULTMINE-SCORE-v1\n" + score_bytes)
    manifest = package.json("frames.json")
    plan = package.json("render.plan.json")
    require(manifest["score_export_version"] == 1 and
            manifest["score_identity"] == plan["score_identity"] == identity,
            "Score plan/manifest identity differs")
    begin = integer(plan["begin"], 0, 4095)
    end = integer(plan["end"], begin + 1, 4096)
    require(end <= score["frame_count"] and end - begin <= 512,
            "Score export range exceeds its recorded duration or ceiling")
    require(manifest["begin"] == begin and manifest["end"] == end and
            len(manifest["frames"]) == end - begin,
            "Score manifest is incomplete")
    require(plan["canonical_authority"] == "CPU" and plan["format"] == "rgba-bitmap-v4",
            "Score export is not the declared canonical CPU bitmap format")
    require(1 <= len(score["sources"]) <= 64, "Invalid bounded source bank")
    source_ids = set()
    for source in score["sources"]:
        source_id = source["identity"]
        require(IDENTITY.fullmatch(source_id) and source_id not in source_ids,
                "Source bank identities must be canonical and unique")
        source_ids.add(source_id)
        image = package.image("sources/" + source_id + ".bmp")
        require(image[:2] == (source["width"], source["height"]) and
                normalized_identity(image) == source_id, "Normalized source binding differs")
    provenance = verify_source_provenance(
        package, {source["identity"]: source for source in score["sources"]},
        plan.get("source_provenance_identity"))
    for keyframe in score["keyframes"]:
        require(sha(canonical_genome(keyframe["genome"])) == keyframe["genome_identity"],
                "Score keyframe genome identity differs")
    trajectory = verify_score_trajectory(package, score, identity, plan, manifest)
    output_ids = []
    fields = ("format", "policy_version", "score_identity", "frame_index",
              "source_index", "source_cue_frame", "source_identity",
              "genome_identity", "output_identity")
    for expected, entry in zip(range(begin, end), manifest["frames"]):
        require(re.fullmatch(r"frames/frame-[0-9]{6,}\.bmp", entry["file"]),
                "Unexpected score frame path")
        receipt = entry["receipt"]
        require(set(receipt) == set(fields) | {"frame_identity"}, "Unknown frame receipt fields")
        require(receipt["format"] == "faultmine-score-frame" and
                receipt["policy_version"] == 1 and receipt["frame_index"] == expected and
                receipt["score_identity"] == identity, "Frame receipt context differs")
        sidecar = package.json(entry["file"][:-4] + ".receipt.json")
        require(sidecar == receipt, "Manifest and standalone frame receipts differ")
        cue, source_index = score_source_at(score, expected)
        require(receipt["source_index"] == source_index and
                receipt["source_cue_frame"] == cue["frame"] and
                receipt["source_identity"] == score["sources"][source_index]["identity"],
                "Frame selected source differs from explicit source schedule")
        image = package.image(entry["file"])
        require(image[:2] == (score["sources"][source_index]["width"],
                             score["sources"][source_index]["height"]),
                "Frame dimensions differ from source")
        require(normalized_identity(image) == receipt["output_identity"],
                "Frame normalized pixels disagree with its receipt")
        binding = compact({key: receipt[key] for key in fields}) + b"\n"
        require(sha(b"FAULTMINE-SCORE-FRAME-v1\n" + binding) == receipt["frame_identity"],
                "Frame identity binding differs")
        output_ids.append(receipt["output_identity"])
    package.path("OPEN-SCORE.html")
    return {"kind": "score", "identity": identity, "frames": end - begin,
            "source_count": len(source_ids), "first_frame": begin,
            "end_exclusive": end, "output_identities": output_ids, "source_provenance": provenance,
            "trajectory": trajectory,
            "independent_checks": ["normalized source pixels", "keyframe genome identities",
                                   "ordered source schedule", "frame pixel identities",
                                   "standalone/manifest receipts", "frame binding hashes"]}


def expected_archive(items: list[dict], grid: dict):
    """Independent fixed-grid membership and geometric representatives."""
    cells = {}
    seen_pixels = set()
    for item in sorted(items, key=lambda value: (1 << 64) - 1 if value["ordinal"] is None
                       else int(value["ordinal"])):
        if not item["admissible"] or item["pixel_identity"] in seen_pixels:
            continue
        seen_pixels.add(item["pixel_identity"])
        xy = [item["axes"][AXES.index(grid[axis + "_axis"])] for axis in ("x", "y")]
        if any(value is None or value < grid[axis + "_min"] or value > grid[axis + "_max"]
               for axis, value in zip(("x", "y"), xy)):
            continue
        position = []
        distance = 0
        for axis, value in zip(("x", "y"), xy):
            minimum, maximum, bins = (grid[axis + suffix] for suffix in ("_min", "_max", "_bins"))
            span = maximum - minimum + 1
            index = (value - minimum) * bins // span
            centre = min(maximum, minimum + (2 * index + 1) * span // (2 * bins))
            distance += abs(value - centre) * SCALE // span
            position.append(index)
        cell = cells.setdefault(tuple(position), {"members": [], "distance": None, "representative": None})
        cell["members"].append(item["ordinal"])
        if cell["distance"] is None or distance < cell["distance"]:
            cell["distance"], cell["representative"] = distance, item["ordinal"]
    return cells


def expected_assessment(values, intent):
    reference = intent["reference"]
    components, total = descriptor_distance(
        values, reference["values"], intent["weights"], reference["has_temporal_reference"])
    projected = axes(values, reference["has_temporal_reference"])
    failed = []
    for constraint in intent["constraints"]:
        value = projected[AXES.index(constraint["axis"])]
        if value is None or not constraint["minimum"] <= value <= constraint["maximum"]:
            failed.append(constraint["axis"])
    outside = intent["maximum_distance"] is not None and total > intent["maximum_distance"]
    progress = None
    below = False
    if intent["mode"] == "directional":
        axis = AXES.index(intent["direction_axis"])
        target = axes(reference["values"], reference["has_temporal_reference"])[axis]
        if projected[axis] is None or target is None:
            below = True
        else:
            progress = (projected[axis] - target) * intent["direction"]
            below = progress < intent["minimum_progress"]
    return not failed and not outside and not below, components, total, progress, failed


def presentation_numbers(value):
    """CLI presentation preserves long integer literals as decimal strings."""
    if type(value) is int:
        return str(value) if len(str(value)) > 15 else value
    if isinstance(value, list):
        return [presentation_numbers(item) for item in value]
    if isinstance(value, dict):
        return {key: presentation_numbers(item) for key, item in value.items()}
    return value


def verify_campaign(package: Package) -> dict:
    payload = checkpoint_document(package.read("campaign.checkpoint.json"))
    initial = checkpoint_document(package.read("campaign.plan.json"))
    request, anchor = payload["request"], payload["anchor"]
    identity = payload["campaign_identity"]
    require(initial["campaign_identity"] == identity and initial["request"] == request and
            initial["anchor"] == anchor and initial["evaluations"] == [],
            "Retained initial campaign plan differs")
    source = package.image("source.bmp")
    require(normalized_identity(source) == request["source_identity"],
            "Campaign normalized source differs")
    provenance = package.json("source.provenance.json")
    require(set(provenance) == {"campaign_source_version", "source_identity", "generated_recipe_identity"} and
            provenance["campaign_source_version"] == 1 and
            provenance["source_identity"] == request["source_identity"],
            "Campaign source provenance identity differs")
    recipe_path = package.root / "source.recipe.json"
    recipe_id = provenance["generated_recipe_identity"]
    if recipe_id is None:
        require(not recipe_path.exists() and not recipe_path.is_symlink(),
                "Unbound campaign source recipe")
    else:
        recipe_bytes = package.read("source.recipe.json", 16 * 1024)
        require(sha(recipe_bytes) == recipe_id, "Campaign generated recipe identity differs")
        recipe = parse_json(recipe_bytes)
        require((recipe["width"], recipe["height"]) == source[:2] and
                source[0] * source[1] <= package.max_pixels,
                "Generated recipe exceeds the retained source dimensions or inspection budget")
        require(generated_source(recipe) == source, "Independent campaign generator replay differs")
    manifest = package.json("campaign.json")
    require(manifest["navigator_version"] == 1 and manifest["campaign_identity"] == identity and
            manifest["source_identity"] == request["source_identity"],
            "Campaign navigator context differs")
    require(manifest["grid"] == request["grid"], "Navigator changed fixed archive geometry")
    require(manifest["intent"] == presentation_numbers(request) and
            manifest["checkpoint"] == "campaign.checkpoint.json",
            "Navigator changed its inspectable search request or checkpoint link")
    observations = payload["evaluations"]
    budget = integer(request["candidate_budget"], 1, 1024)
    epoch_size = integer(request["epoch_size"], 1, 64)
    first = integer(request["first_ordinal"])
    require(len(observations) <= budget and len(manifest["items"]) == len(observations) + 1,
            "Campaign specimen count differs from receipts")
    ordinals = [integer(item["ordinal"], first, first + budget - 1) for item in observations]
    require(ordinals == sorted(set(ordinals)), "Checkpoint addresses are not unique and increasing")
    observed = set(ordinals)
    committed = 0
    completed_epochs = 0
    while committed < budget:
        end = min(budget, committed + epoch_size)
        expected = set(range(first + committed, first + end))
        if not expected <= observed:
            require(all(value < first + end for value in observed),
                    "Later-epoch receipts precede an incomplete epoch")
            break
        committed = end
        completed_epochs += 1
    complete = len(observations) == budget
    require(manifest["complete"] == complete and len(manifest["epochs"]) == completed_epochs,
            "Navigator completion or committed epoch count differs")
    items = {}
    for item in manifest["items"]:
        key = item["ordinal"]
        require(key is None or (isinstance(key, str) and re.fullmatch(r"0|[1-9][0-9]{0,19}", key)),
                "Navigator ordinals must be full-precision decimal strings")
        require(key not in items, "Duplicate navigator ordinal")
        items[key] = item
    require(None in items and set(items) == {None} | {str(n) for n in ordinals},
            "Navigator and checkpoint address sets differ")
    root_id = sha(canonical_genome(anchor["genome"]))
    records = [(None, {"genome_identity": root_id, "pixel_identity": anchor["pixel_identity"],
                       "reference_pixel_identity": anchor["reference_pixel_identity"],
                       "descriptor": anchor["descriptor"]})]
    records += [(str(item["ordinal"]), item) for item in observations]
    genomes = {}
    image_ids = []
    temporal = request["reference_frame"] is not None
    for key, receipt in records:
        item = items[key]
        stem = item["stem"]
        require(item["genome_identity"] == receipt["genome_identity"] and
                item["pixel_identity"] == receipt["pixel_identity"] and
                item["frame"] == request["frame_index"] and
                item["reference_frame"] == request["reference_frame"],
                "Navigator specimen identity/frame context differs")
        genome_bytes = package.read(stem + ".genome.json")
        genome = parse_json(genome_bytes)
        require(genome_bytes == canonical_genome(genome) and sha(genome_bytes) == receipt["genome_identity"],
                "Exported genome is not its exact canonical identity")
        genomes[key] = genome
        current = package.image(stem + ".bmp")
        require(normalized_identity(current) == receipt["pixel_identity"],
                "Campaign current pixels differ from checkpoint")
        previous = package.image(stem + ".reference.bmp") if temporal else None
        if previous is not None:
            require(normalized_identity(previous) == receipt["reference_pixel_identity"],
                    "Campaign reference pixels differ from checkpoint")
        else:
            require(receipt["reference_pixel_identity"] is None, "Unexpected temporal reference identity")
        values = phenotype(current, previous)
        require(receipt["descriptor"] == {"version": 1, "has_temporal_reference": temporal, "values": values},
                "Independent 48-component descriptor differs from checkpoint")
        require(item["descriptor"] == values and item["axes"] == axes(values, temporal),
                "Navigator descriptor or named axes differ")
        admitted, components, total, progress, failed = expected_assessment(values, request["intent"])
        require((item["admissible"], item["distance_components"], item["distance_total"],
                 item["directional_progress"], item["failed_constraints"]) ==
                (admitted, components, total, progress, failed),
                "Navigator search-intent assessment differs")
        sidecar = package.json(stem + ".evaluation.json")
        require(sidecar["campaign_evaluation_version"] == 1 and
                sidecar["campaign_identity"] == identity and
                sidecar["source_identity"] == request["source_identity"] and
                sidecar["ordinal"] == key and sidecar["frame"] == request["frame_index"] and
                sidecar["reference_frame"] == request["reference_frame"] and
                sidecar["genome_identity"] == receipt["genome_identity"] and
                sidecar["pixel_identity"] == receipt["pixel_identity"] and
                sidecar["reference_pixel_identity"] == receipt["reference_pixel_identity"] and
                sidecar["descriptor"] == values, "Standalone campaign evaluation differs")
        project = package.json(stem + ".fmproj")
        require(project["genome"] == genome and
                project["source"]["identity"] == request["source_identity"] and
                project["source"]["path"] == "../source.bmp" and
                project["lineage"]["active_genome_identity"] == receipt["genome_identity"],
                "Project source/genome identity differs")
        lineage = project["lineage"]["specimens"]
        require(len(lineage) == 1 and lineage[0]["genome"] == genome and
                lineage[0]["genome_identity"] == receipt["genome_identity"] and
                lineage[0]["source_identity"] == request["source_identity"],
                "Research project is not one exact imported root")
        if key is not None:
            parent_key = item["parent_ordinal"]
            require(parent_key in genomes and (parent_key is None or int(parent_key) < int(key)),
                    "Candidate parent is absent or not earlier")
            parent_id = sha(canonical_genome(genomes[parent_key]))
            derivation = package.json(stem + ".exploration.json")
            require(derivation["exploration_policy_version"] == 1 and
                    derivation["operation"] == "excavation" and
                    derivation["ordered_parent_identities"] == [parent_id] and
                    derivation["result_genome_identity"] == receipt["genome_identity"] and
                    derivation["seed"] == request["seed"] and
                    derivation["ordinal"] == int(key) and
                    derivation["radius"] == item["radius"] and
                    derivation["family"] == request["family"] and
                    derivation["direction"] == request["numeric_direction"] and
                    derivation["locks"] == request["locks"],
                    "Candidate derivation/ordered-parent bindings differ")
            require(item["epoch"] == (int(key) - first) // epoch_size and
                    (parent_key is None or items[parent_key]["epoch"] < item["epoch"]),
                    "Candidate parent or epoch depends on current-epoch completion")
            require(genome["root_seed"] == anchor["genome"]["root_seed"] and
                    len(genome["operators"]) == len(anchor["genome"]["operators"]),
                    "Campaign changed its retained scaffold/root seed")
            for child_op, root_op in zip(genome["operators"], anchor["genome"]["operators"]):
                for field in ("instance_id", "type_id", "type_version", "enabled"):
                    require(child_op[field] == root_op[field], "Excavation changed locked scaffold metadata")
                if root_op["instance_id"] in request["locks"]["operators"]:
                    require(child_op == root_op, "Whole-operator lock changed")
                for lock in request["locks"]["parameters"]:
                    if lock["instance_id"] == root_op["instance_id"]:
                        name = lock["parameter"]
                        require(child_op["parameters"][name] == root_op["parameters"][name],
                                "Parameter lock changed")
        image_ids.append(receipt["pixel_identity"])
    archive_inputs = [item for key, item in items.items()
                      if key is None or int(key) < first + committed]
    cells = expected_archive(archive_inputs, request["grid"])
    membership = {}
    representatives = set()
    for position, cell in cells.items():
        representatives.add(cell["representative"])
        for key in cell["members"]:
            membership[key] = list(position)
    for key, item in items.items():
        require(item["cell"] == membership.get(key) and item["representative"] == (key in representatives),
                "Archive membership or geometric representative differs")
    if manifest["epochs"]:
        require(manifest["epochs"][-1]["occupied_after"] == len(cells),
                "Epoch coverage count differs from reconstructed archive")
    package.path("OPEN-EXPLORATION.html")
    return {"kind": "campaign", "identity": identity, "candidates": len(observations),
            "candidate_budget": budget, "complete": complete, "completed_epochs": completed_epochs,
            "occupied_cells": len(cells), "first_ordinal": str(first),
            "output_identities": image_ids,
            "independent_checks": ["checkpoint/campaign hashes", "normalized source pixels",
                                   "current/reference pixel identities", "all 48 descriptor components",
                                   "named axes", "distance components and constraints",
                                   "fixed archive bins and representatives", "project source/genome bindings",
                                   "ordered parent derivation bindings", "primary locks and scaffold"]}


def verify_review(directory: Path, kind="auto", max_pixels=64 * 1024 * 1024,
                  native: Path | None = None, timeout=180) -> dict:
    package = Package(directory, max_pixels)
    if kind == "auto":
        kind = "campaign" if (package.root / "campaign.checkpoint.json").is_file() else "score"
    report = verify_campaign(package) if kind == "campaign" else verify_score(package)
    report.update(status="PASS", fresh_cpu_replay=False,
                  files_checked=len(package.files_seen),
                  images_checked=len(package.images_seen),
                  pixels_inspected=package.pixel_visits)
    if native is not None:
        command = ([str(native), "verify", "--out", str(package.root)] if kind == "campaign"
                   else [str(native), "render", "--score", str(package.root / "piece.fmscore"),
                         "--out", str(package.root), "--verify",
                         "--begin", str(report["first_frame"]),
                         "--end", str(report["end_exclusive"])])
        process = subprocess.run(command, capture_output=True, text=True, timeout=timeout)
        require(process.returncode == 0, "Fresh CPU verification failed: " + process.stderr.strip())
        report["fresh_cpu_replay"] = True
        report["native_stdout"] = process.stdout.strip()
    return report


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--kind", choices=("auto", "score", "campaign"), default="auto")
    parser.add_argument("--native", type=Path, help="Corresponding native CLI for fresh read-only CPU replay")
    parser.add_argument("--max-pixels", type=int, default=64 * 1024 * 1024)
    parser.add_argument("--report", type=Path)
    options = parser.parse_args(argv)
    try:
        result = verify_review(options.directory, options.kind, options.max_pixels, options.native)
        text = json.dumps(result, indent=2) + "\n"
        if options.report:
            require(not options.report.resolve().is_relative_to(options.directory.resolve()),
                    "Write the inspection report outside the immutable package")
            options.report.parent.mkdir(parents=True, exist_ok=True)
            options.report.write_text(text, encoding="utf-8")
        print(text, end="")
        return 0
    except (ValueError, OSError, KeyError, TypeError, IndexError, subprocess.SubprocessError) as error:
        print("Research review verification failed: " + str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())



