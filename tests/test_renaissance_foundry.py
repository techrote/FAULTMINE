#!/usr/bin/env python3
"""Independent package verifier qualification; stdlib and temporary fixtures.

Set FAULTMINE_FOUNDRY to a built foundry executable to additionally generate and
validate a real 32-item CPU gallery. Set FAULTMINE_RENDER as well on Windows to
replay every generated item through WIC. No physical display is involved.
"""
from __future__ import annotations

import copy
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest


REPOSITORY = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("foundry_verifier", REPOSITORY / "scripts" / "verify-renaissance-foundry.py")
assert SPEC is not None and SPEC.loader is not None
verifier = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(verifier)

# Straight RGBA with nonzero RGB even at zero alpha. Frozen independently from
# the source identity domain tag, LE32 dimensions, and these exact sixteen bytes.
WIC_ALPHA_RGBA = bytes((13, 29, 71, 0, 239, 17, 83, 1, 41, 151, 223, 127, 251, 113, 7, 255))
WIC_ALPHA_IDENTITY = "3c641a00901a29144512bebfa8931dcbf1e808f838dd487ce6561a08851d7be4"


def bmp(width: int, height: int, rgba: bytes) -> bytes:
    header = bytearray(122)
    header[:2] = b"BM"
    for offset, value in ((2, 122 + len(rgba)), (10, 122), (14, 108), (18, width), (22, height), (30, 3),
                          (34, len(rgba)), (38, 2835), (42, 2835), (54, 0xff0000), (58, 0xff00),
                          (62, 0xff), (66, 0xff000000), (70, 0x73524742)):
        struct.pack_into("<I", header, offset, value)
    struct.pack_into("<HH", header, 26, 1, 32)
    pixels = bytearray()
    for y in reversed(range(height)):
        for x in range(width):
            r, g, b, a = rgba[(y * width + x) * 4:(y * width + x + 1) * 4]
            pixels.extend((b, g, r, a))
    return bytes(header + pixels)


def write_json(path: Path, value: object) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(verifier.compact(value))


def fixture(root: Path) -> dict:
    """Minimal coherent package, with a known neutral genome and 32 records."""
    recipe = {"source_lab_version": 1, "pattern": "test-chart", "width": 4, "height": 3, "seed": "f001cafe12345678"}
    rgba = verifier.generated_source(recipe)
    image = bmp(4, 3, rgba)
    source_id = verifier.image_identity(4, 3, rgba)
    genome = {"schema_version": 1, "engine_contract_version": 1, "root_seed": recipe["seed"], "operators": []}
    genome_bytes = verifier.canonical_genome(genome)
    genome_id = verifier.digest(genome_bytes)
    plan = {"foundry_version": 1, "source_recipe": recipe, "source_identity": source_id,
            "macro": "broken-decoder", "count": 2, "frames": 2, "family": "structure"}
    write_json(root / "plan.json", plan)
    write_json(root / "source-recipe.json", recipe)
    (root / "source.bmp").write_bytes(image)
    (root / "OPEN-REVIEW.html").write_text("<!doctype html><title>Neutral verifier fixture</title>", encoding="utf-8")
    (root / "OWNER-REVIEW.txt").write_text("Fixture; owner acceptance pending.\n", encoding="utf-8")
    write_json(root / "parents/excavation.genome.json", genome)
    write_json(root / "parents/morph-target.genome.json", genome)
    seed = f"{verifier.mix64(int(recipe['seed'], 16)):016x}"
    write_json(root / "parents/morph-target.exploration.json", verifier.expected_record(
        "excavation", [genome_id], genome_id, seed=seed, ordinal=701, radius="high", direction=1))
    static = verifier.static_descriptor(4, 3, rgba)
    items = []
    for stem, group, frame in verifier.item_plan(plan):
        descriptor = static + [0, 0]
        item = {"stem": stem, "title": stem, "group": group, "genome_identity": genome_id,
                "pixel_identity": source_id, "frame_identity": verifier.frame_identity(source_id, genome_id, frame, source_id),
                "frame": frame, "selected_for_diversity": stem == "mine/0000", "descriptor": descriptor,
                "axes": verifier.descriptor_axes(descriptor, frame > 0)}
        items.append(item)
        write_json(root / (stem + ".genome.json"), genome)
        write_json(root / (stem + ".fmproj"), verifier.expected_project(genome, genome_id, source_id))
        (root / (stem + ".bmp")).write_bytes(image)
        (root / (stem + ".receipt")).write_bytes(verifier.receipt_bytes(source_id, genome_id, frame, source_id))
        record = None
        if group == "mine":
            n = int(stem.split("/")[1])
            record = verifier.expected_record("excavation", [genome_id], genome_id, seed=seed, ordinal=n,
                                              radius="medium" if n == 0 else "high", family="structure")
        elif group == "morph":
            record = verifier.expected_record("morph", [genome_id, genome_id], genome_id, numerator=frame, denominator=1)
        elif group == "breeding":
            record = verifier.expected_record("family-crossover", [genome_id, genome_id], genome_id, family="structure")
        if record is not None:
            write_json(root / (stem + ".exploration.json"), record)
    manifest = {"foundry_version": 1, "complete": True, "canonical_cpu": True, "source_identity": source_id, "items": items}
    write_json(root / "foundry.json", manifest)
    return manifest


class FormatTests(unittest.TestCase):
    def test_strict_json_duplicate_unicode_numbers_depth(self):
        bad = [b'{"a":1,"a":2}', b'{"a":{"b":1,"b":2}}', b'{"a":1.0}', b'{"a":NaN}',
               b'{"a":Infinity}', b'{"a":"\\ud800"}', b'{"a":18446744073709551616}',
               b'{"a":' + b'9' * 10000 + b'}', b'\xff', b'[' * 66 + b'0' + b']' * 66]
        for data in bad:
            with self.subTest(data=data[:40]), self.assertRaises(verifier.VerificationError):
                verifier.strict_json(data)
        for value in (True, False, "1", None, [], {}):
            with self.subTest(integer=value), self.assertRaises(verifier.VerificationError):
                verifier.integer(value, 0, 1, "integer")

    def test_bmp_exact_header_order_alpha_and_lengths(self):
        rgba = WIC_ALPHA_RGBA
        encoded = bmp(2, 2, rgba)
        self.assertEqual(verifier.decode_bmp(encoded), (2, 2, rgba))
        self.assertEqual(verifier.image_identity(2, 2, rgba), WIC_ALPHA_IDENTITY)
        for offset in range(122):
            changed = bytearray(encoded)
            changed[offset] ^= 1
            with self.subTest(offset=offset), self.assertRaises(verifier.VerificationError):
                verifier.decode_bmp(bytes(changed))
        for changed in (encoded[:-1], encoded + b'\0', encoded[:121], b''):
            with self.assertRaises(verifier.VerificationError):
                verifier.decode_bmp(changed)

    def test_source_default_frozen_identity_and_all_patterns(self):
        recipe = {"source_lab_version": 1, "pattern": "relay-garden", "width": 384, "height": 256, "seed": "f001cafe12345678"}
        rgba = verifier.generated_source(recipe)
        self.assertEqual(verifier.image_identity(384, 256, rgba),
                         "9280583ee00fa5db362280d4cc432e8c7d9d58acb08b8d8bbaa5c4ca3af0398c")
        for pattern in verifier.PATTERNS:
            recipe.update(pattern=pattern, width=7, height=5)
            result = verifier.generated_source(recipe)
            self.assertEqual(len(result), 140)
            self.assertEqual(result[3::4], bytes([255]) * 35)
        recipe["pattern"] = []
        with self.assertRaises(verifier.VerificationError):
            verifier.generated_source(recipe)

    def test_descriptor_analytic_black_white_pair_and_alpha(self):
        rgba = bytes((0, 0, 0, 99, 255, 255, 255, 3))
        descriptor = verifier.static_descriptor(2, 1, rgba)
        self.assertEqual(descriptor[:8], [32768, 0, 0, 0, 0, 0, 0, 32768])
        self.assertEqual(descriptor[36:45], [65535, 0, 0, 0, 0, 65535, 0, 0, 0])
        self.assertEqual(verifier.temporal_descriptor(rgba, bytes((0, 0, 0, 0, 255, 255, 255, 0))), [0, 0])
        self.assertEqual(verifier.temporal_descriptor(rgba, bytes((255, 255, 255, 99, 0, 0, 0, 3))), [65535, 65535])

    def test_genome_schema_and_canonical_order(self):
        genome = json.loads((REPOSITORY / "examples/renaissance/structural-hadamard-blocks.genome.json").read_bytes())
        canonical = verifier.canonical_genome(genome)
        genome["operators"][0]["parameters"] = dict(reversed(list(genome["operators"][0]["parameters"].items())))
        self.assertEqual(verifier.canonical_genome(genome), canonical)
        for key, value in (("type_version", True), ("enabled", 1), ("type_id", "unknown")):
            invalid = copy.deepcopy(genome)
            invalid["operators"][0][key] = value
            with self.assertRaises(verifier.VerificationError):
                verifier.canonical_genome(invalid)
        invalid = copy.deepcopy(genome)
        invalid["operators"][0]["parameters"]["quant_step"]["value"] = 0
        with self.assertRaises(verifier.VerificationError):
            verifier.canonical_genome(invalid)

    def test_native_output_requires_exact_success_identities_and_frame(self):
        valid = "source_identity=a\noutput_identity=b\nframe=7\nverification=passed\n"
        verifier.native_output(valid, "a", "b", 7)
        for bad in (valid + "frame=7\n", valid.replace("frame=7", "frame=8"), valid.replace("passed", "failed"), valid + "ignored=true\n"):
            with self.assertRaises(verifier.VerificationError):
                verifier.native_output(bad, "a", "b", 7)


class PackageTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="faultmine-verifier-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.manifest = fixture(self.root)

    def reject(self, expression: str):
        with self.assertRaisesRegex(verifier.VerificationError, expression):
            verifier.verify_foundry(self.root)

    def test_complete_neutral_package_and_read_only(self):
        before = {p.relative_to(self.root): p.read_bytes() for p in self.root.rglob("*") if p.is_file()}
        summary = verifier.verify_foundry(self.root)
        self.assertEqual(summary["items"], 32)
        self.assertEqual(summary["static_descriptors_verified"], 32)
        self.assertEqual(summary["canonical_images_replayed"], 0)
        self.assertFalse(summary["native_wic_cpu_replay"])
        self.assertEqual(summary["temporal_prior_not_retained"], 0)
        self.assertGreater(summary["temporal_descriptors_verified"], 0)
        self.assertEqual(before, {p.relative_to(self.root): p.read_bytes() for p in self.root.rglob("*") if p.is_file()})

    def test_missing_pair(self):
        (self.root / "mine/0001.receipt").unlink()
        self.reject("missing package files")

    def test_orphan_semantic_file(self):
        (self.root / "unused.receipt").write_text("stale", encoding="utf-8")
        self.reject("orphan/unknown")

    def test_receipt_does_not_bind_frame(self):
        path = self.root / "mine/0000.receipt"
        path.write_bytes(path.read_bytes().replace(b'\n', b'\r\n'))
        self.reject("receipt key/pixel")

    def test_duplicate_manifest_key(self):
        path = self.root / "foundry.json"
        path.write_bytes(path.read_bytes().replace(b'"complete":true', b'"complete":true,"complete":true', 1))
        self.reject("duplicate JSON key")

    def test_path_escape(self):
        self.manifest["items"][0]["stem"] = "../outside"
        write_json(self.root / "foundry.json", self.manifest)
        self.reject("order/stem/group")

    def test_bool_frame_is_not_integer(self):
        self.manifest["items"][0]["frame"] = False
        write_json(self.root / "foundry.json", self.manifest)
        self.reject("expected integer")

    def test_frame_identity_mismatch(self):
        self.manifest["items"][0]["frame_identity"] = "0" * 64
        write_json(self.root / "foundry.json", self.manifest)
        self.reject("temporal frame identity")

    def test_pixel_identity_mismatch(self):
        path = self.root / "macros/v1-reference.bmp"
        data = bytearray(path.read_bytes()); data[-1] ^= 1; path.write_bytes(data)
        self.reject("result RGBA identity")

    def test_source_reconstruction(self):
        plan = json.loads((self.root / "plan.json").read_bytes())
        plan["source_recipe"]["pattern"] = "noise"
        write_json(self.root / "plan.json", plan)
        write_json(self.root / "source-recipe.json", plan["source_recipe"])
        self.reject("do not reconstruct")

    def test_project_lineage_cannot_be_changed(self):
        path = self.root / "mine/0000.fmproj"
        project = json.loads(path.read_bytes())
        project["lineage"]["specimens"][0]["derivation"]["kind"] = "mutation"
        write_json(path, project)
        self.reject("exact imported root")

    def test_project_bool_integer_substitution(self):
        path = self.root / "mine/0000.fmproj"
        project = json.loads(path.read_bytes())
        project["session"]["proxy_enabled"] = 0
        write_json(path, project)
        self.reject("exact imported root")

    def test_sidecar_wrong_parent_and_unknown_fields(self):
        path = self.root / "mine/0000.exploration.json"
        record = json.loads(path.read_bytes())
        record["ordered_parent_identities"] = ["0" * 64]
        write_json(path, record)
        self.reject("ordered parents")
        record["unknown"] = False
        write_json(path, record)
        self.reject("missing/unknown fields")

    def test_descriptor_and_selection_not_trusted(self):
        self.manifest["items"][0]["descriptor"][0] ^= 1
        self.manifest["items"][0]["axes"] = verifier.descriptor_axes(self.manifest["items"][0]["descriptor"], False)
        write_json(self.root / "foundry.json", self.manifest)
        self.reject("static descriptor differs")
        self.manifest = fixture(self.root)
        for item in self.manifest["items"]:
            if item["group"] == "mine":
                item["selected_for_diversity"] = not item["selected_for_diversity"]
        write_json(self.root / "foundry.json", self.manifest)
        self.reject("novelty selection")

    def test_symlink_rejected(self):
        try:
            (self.root / "linked").symlink_to(self.root / "source.bmp")
        except (OSError, NotImplementedError):
            self.skipTest("platform does not permit symlink creation")
        self.reject("symlink")


class NativeFixtureTests(unittest.TestCase):
    @unittest.skipUnless(os.environ.get("FAULTMINE_RENDER"), "set FAULTMINE_RENDER for native BMP alpha/WIC parity")
    def test_native_bmp_preserves_straight_rgba_and_unicode_paths(self):
        with tempfile.TemporaryDirectory(prefix="faultmine-wic-alpha-") as temporary:
            root = Path(temporary) / "RGBA-caf\u00e9-\u8a66\u9a13"
            root.mkdir()
            source = root / "alpha-\u96f6.bmp"
            source.write_bytes(bmp(2, 2, WIC_ALPHA_RGBA))
            genome = root / "neutral.genome.json"
            write_json(genome, {"schema_version": 1, "engine_contract_version": 1,
                                "root_seed": "0123456789abcdef", "operators": []})
            before = (source.read_bytes(), genome.read_bytes())
            renderer = Path(os.environ["FAULTMINE_RENDER"]).resolve(strict=True)
            completed = subprocess.run([str(renderer), "--verify", "--frame", "0", str(source), str(genome), str(source)],
                                       capture_output=True, text=True, encoding="utf-8", timeout=120, check=False)
            self.assertEqual(completed.returncode, 0, completed.stderr)
            # Self-comparison alone could pass after identical alpha loss on
            # both decodes. The independent frozen RGBA identity closes that gap.
            self.assertIn("source_identity=" + WIC_ALPHA_IDENTITY + "\n", completed.stdout,
                          "WIC must preserve zero/partial alpha and straight RGB exactly")
            verifier.native_output(completed.stdout, WIC_ALPHA_IDENTITY, WIC_ALPHA_IDENTITY, 0)
            self.assertEqual(before, (source.read_bytes(), genome.read_bytes()))

    @unittest.skipUnless(os.environ.get("FAULTMINE_FOUNDRY"), "set FAULTMINE_FOUNDRY for a real CPU gallery")
    def test_generated_gallery_and_optional_wic_replay(self):
        with tempfile.TemporaryDirectory(prefix="faultmine-real-foundry-") as temporary:
            root = Path(temporary) / "gallery-caf\u00e9-\u8a66\u9a13"
            completed = subprocess.run([os.environ["FAULTMINE_FOUNDRY"], "--out", str(root), "--count", "2", "--frames", "2"],
                                       capture_output=True, text=True, encoding="utf-8", timeout=180, check=False)
            self.assertEqual(completed.returncode, 0, completed.stderr)
            renderer = Path(os.environ["FAULTMINE_RENDER"]) if os.environ.get("FAULTMINE_RENDER") else None
            summary = verifier.verify_foundry(root, renderer)
            self.assertEqual(summary["items"], 32)
            self.assertEqual(summary["canonical_images_replayed"], 32 if renderer else 0)


if __name__ == "__main__":
    unittest.main()
