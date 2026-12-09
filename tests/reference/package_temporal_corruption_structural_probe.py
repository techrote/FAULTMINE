#!/usr/bin/env python3
"""Package CPU structural studies without changing any canonical image pixels."""
import hashlib
import json
from pathlib import Path
import statistics
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

DOMAIN = b"FAULTMINE-SOURCE-RGBA8-v1"
FAMILIES = ("geometry-gradient", "architecture")
NAMES = (
    "00-source", "01-address-fold", "02-address-carry", "03-address-gated",
    "04-bits-31", "05-bits-112", "06-bits-224", "07-erasure-72",
    "08-erasure-144", "09-erasure-parity",
)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def identity(raw, width, height):
    return digest(DOMAIN + struct.pack("<II", width, height) + raw)


def package(root):
    root = Path(root)
    records = [json.loads(line) for line in (root / "receipts.jsonl").read_text().splitlines()]
    expected = {(family, name) for family in FAMILIES for name in NAMES}
    actual = {(r["family"], r["name"]) for r in records}
    if len(records) != 20 or actual != expected:
        raise ValueError("missing, duplicate, extra or unsafe study path")
    lookup = {(r["family"], r["name"]): r for r in records}
    checks = []
    readme = [
        "# Matched structural studies",
        "",
        "Experimental / Draft / HOLD. CPU canonical pixels; diagnostic studies, not selected final works.",
        "Two original integer-generated source families, 320x208, root seed 0123456789abcdef.",
        "All twenty attempted conditions are retained. Each render was repeated three times with exact pixel identity agreement.",
        "The C++ probe is tests/reference/temporal_corruption_structural_probe.cpp.",
        "Contact sheets are presentation layouts; individual PNG files preserve all canonical RGBA bytes.",
        "",
        "| Source | Condition | Render ms (all three) | Peak pixel bytes | Output identity |",
        "| --- | --- | --- | --- | --- |",
    ]
    font = ImageFont.load_default(size=14)
    for family in FAMILIES:
        directory = root / family
        first = lookup[(family, NAMES[0])]
        width, height = first["width"], first["height"]
        source = (directory / "source.rgba").read_bytes()
        if len(source) != width * height * 4 or identity(source, width, height) != first["source_identity"]:
            raise ValueError("source bytes changed: " + family)
        source_png = directory / "source.png"
        Image.frombytes("RGBA", (width, height), source).save(source_png)
        if Image.open(source_png).convert("RGBA").tobytes() != source:
            raise ValueError("source PNG encoding altered pixels")
        sheet = Image.new("RGB", (4 * width, 3 * (height + 44)), (18, 22, 28))
        draw = ImageDraw.Draw(sheet)
        slots = ((0, 0), (1, 0), (2, 0), (3, 0), (0, 1), (1, 1), (2, 1), (0, 2), (1, 2), (2, 2))
        for name, (column, row) in zip(NAMES, slots):
            receipt = lookup[(family, name)]
            if receipt["width"] != width or receipt["height"] != height or receipt["source_identity"] != first["source_identity"]:
                raise ValueError("unmatched comparison source or extent")
            if len(receipt["render_ms"]) != 3 or any(v < 0 for v in receipt["render_ms"]):
                raise ValueError("invalid timing receipt")
            raw_path, genome_path = directory / (name + ".rgba"), directory / (name + ".genome.json")
            raw, genome = raw_path.read_bytes(), genome_path.read_bytes()
            if len(raw) != width * height * 4 or identity(raw, width, height) != receipt["output_identity"]:
                raise ValueError("output bytes changed: " + name)
            if digest(genome) != receipt["genome_identity"]:
                raise ValueError("genome bytes changed: " + name)
            json.loads(genome)
            output_png = directory / (name + ".png")
            canonical = Image.frombytes("RGBA", (width, height), raw)
            canonical.save(output_png)
            if Image.open(output_png).convert("RGBA").tobytes() != raw:
                raise ValueError("PNG encoding altered canonical output")
            x, y = column * width, row * (height + 44)
            sheet.paste(canonical.convert("RGB"), (x, y + 44))
            draw.text((x + 7, y + 4), name, font=font, fill=(232, 238, 246))
            draw.text((x + 7, y + 23), receipt["output_identity"][:16], font=font, fill=(155, 177, 197))
            checks.append({
                "path": str(output_png.relative_to(root)),
                "canonical_identity": receipt["output_identity"],
                "png_file_sha256": digest(output_png.read_bytes()),
                "rgba_file_sha256": digest(raw),
                "genome_file_sha256": digest(genome),
                "roundtrip_rgba_equal": True,
            })
            timings = "/".join(f"{n:.3f}" for n in receipt["render_ms"])
            readme.append(f"| {family} | {name} | {timings} | {receipt['peak_pixel_bytes']} | {receipt['output_identity']} |")
        note_x = 3 * width + 12
        draw.multiline_text((note_x, height + 58), "BITPLANE COUPLING\nLower 5 / middle 3 / upper 3\nSame dyadic neighbourhood,\nchannel shift and majority rule.", font=font, fill=(180, 200, 218), spacing=8)
        draw.multiline_text((note_x, 2 * (height + 44) + 14), "ERASURE RECONSTRUCTION\nSame 8x12 packets.\nCompare 72/256 and 144/256\nadmission, then parity.\nAll original alpha retained.", font=font, fill=(180, 200, 218), spacing=8)
        sheet.save(root / (family + "-contact.png"))
    summary = {
        "status": "experimental-draft-hold",
        "source_families": list(FAMILIES),
        "attempted_conditions": len(records),
        "unique_output_identities": len({r["output_identity"] for r in records}),
        "png_roundtrip_checks": len(checks),
        "median_render_ms_by_condition": {
            family + "/" + name: statistics.median(lookup[(family, name)]["render_ms"])
            for family in FAMILIES for name in NAMES
        },
        "files": checks,
    }
    (root / "packaging-verification.json").write_text(json.dumps(summary, indent=2) + "\n")
    (root / "README.md").write_text("\n".join(readme) + "\n")
    print(json.dumps({k: v for k, v in summary.items() if k not in ("files", "median_render_ms_by_condition")}, indent=2))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: package_temporal_corruption_structural_probe.py PROBE_DIRECTORY")
    package(sys.argv[1])
