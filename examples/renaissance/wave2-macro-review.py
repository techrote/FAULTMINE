#!/usr/bin/env python3
"""Verify the finite wave2 macro gallery; optionally compose contact sheets.

Verification uses only the standard library and the repository's independent
source/BMP/identity reference. Pillow is optional presentation tooling. Contact
sheets are explicitly noncanonical; the individual CPU BMPs are authority.
"""
from __future__ import annotations

import argparse
import importlib.util
import json
from pathlib import Path
import re
import sys


def reference_module():
    path = Path(__file__).resolve().parents[2] / "scripts" / "verify-renaissance-foundry.py"
    spec = importlib.util.spec_from_file_location("wave2_gallery_reference", path)
    reference = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = reference
    spec.loader.exec_module(reference)
    # Extend this private reader instance. The frozen foundry-v1 validator and
    # its allowlist on disk remain unchanged.
    U, I, S = reference.U, reference.I, reference.S
    fields = {
        "fault.wavelet-bands": {
            "levels": U(1, 6), "routing": S("identity", "cycle", "coarse"),
            "bands": S("all", "horizontal", "vertical", "diagonal"),
            "active_levels": S("all", "finest", "coarsest"),
            "phase_x": I(-64, 64), "phase_y": I(-64, 64),
            "quant_step": U(1, 1024), "gain_256": I(-1024, 1024),
        },
        "fault.scan-predictor": {
            "encode_filter": S("none", "sub", "up", "average", "paeth"),
            "decode_filter": S("none", "sub", "up", "average", "paeth"),
            "decode_bpp": U(1, 8), "residual_xor": U(0, 255),
            "restart_rows": U(0, 256), "scan_order": S("forward", "serpentine"),
        },
        "fault.chroma-reconstruction": {
            "block_width": U(1, 32), "block_height": U(1, 32),
            **{name: I(-256, 256) for name in ("co_dx", "co_dy", "cg_dx", "cg_dy")},
            "plane_order": S("normal", "swap", "co-as-y", "cg-as-y"),
            "chroma_quant": U(1, 256), "chroma_gain_256": I(-1024, 1024),
            "reconstruction": S("nearest", "linear"), "boundary": S("wrap", "clamp", "fill"),
        },
        "fault.contour-advection": {
            "field_scale": U(1, 64), "steps": U(1, 16), "step_pixels": I(-128, 128),
            "mode": S("normal", "tangent", "saddle"), "threshold": U(0, 255),
            "field_channel": S("luma", "red", "green", "blue"), "boundary": S("wrap", "clamp", "fill"),
        },
    }
    for params in fields.values():
        params.update(reference.COMMON_MASK)
    reference.PARAMETERS = {**reference.PARAMETERS, **fields}
    return reference


def verify(directory: Path):
    ref = reference_module()
    root = directory.resolve(strict=True)
    ref.require(root.is_dir(), "Gallery must be a directory")
    expected_files = {"macro-review.json"}

    def read(relative, maximum=1024 * 1024):
        ref.require(isinstance(relative, str) and re.fullmatch(r"[a-z0-9./-]+", relative), "Invalid gallery filename")
        parts = relative.split("/")
        ref.require(all(part not in ("", ".", "..") for part in parts), "Invalid gallery path component")
        path = root
        for part in parts:
            path /= part
            ref.require(not path.is_symlink(), "Gallery does not follow symbolic links")
        ref.require(path.is_file() and path.stat().st_size <= maximum, "Missing or excessive gallery file: " + relative)
        data = path.read_bytes()
        ref.require(len(data) <= maximum, "Gallery file grew beyond its ceiling")
        expected_files.add(relative)
        return data

    raw = read("macro-review.json")
    manifest = ref.strict_json(raw)
    ref.exact(manifest, ("format", "version", "canonical_authority", "artistic_admission", "width", "height", "sources", "recipes", "frames"), "review")
    ref.require(manifest["format"] == "faultmine-wave2-macro-review" and manifest["canonical_authority"] == "CPU" and
                manifest["artistic_admission"] == "candidate-only", "Unsupported gallery authority or format")
    ref.integer(manifest["version"], 1, 1, "version")
    ref.integer(manifest["width"], 384, 384, "width")
    ref.integer(manifest["height"], 256, 256, "height")
    ref.require(type(manifest["sources"]) is list and len(manifest["sources"]) == 3 and
                type(manifest["recipes"]) is list and len(manifest["recipes"]) in (4, 12, 16) and
                type(manifest["frames"]) is list and len(manifest["frames"]) == 9 * len(manifest["recipes"]), "Review counts differ from the finite contract")
    sources, recipes, frames = {}, {}, {}
    for source in manifest["sources"]:
        ref.exact(source, ("name", "file", "identity", "recipe"), "source")
        name = source["name"]
        ref.require(name in ("relay-garden", "glyph-grid", "contour-field") and name not in sources, "Duplicate or unknown source")
        ref.require(source["file"] == f"sources/{name}.bmp" and source["recipe"]["pattern"] == name, "Source filename or recipe name differs")
        image = ref.decode_bmp(read(source["file"]))
        recipe = ref.validate_source_recipe(source["recipe"])
        ref.require(image[:2] == (384, 256) and image[2] == ref.generated_source(recipe), "Independent source generator replay differs")
        ref.require(ref.image_identity(*image) == source["identity"], "Normalized source identity differs")
        sources[name] = (source, image)
    for recipe in manifest["recipes"]:
        ref.exact(recipe, ("name", "expanded_from", "file", "identity", "genome"), "recipe")
        name = recipe["name"]
        ref.require(isinstance(name, str) and re.fullmatch(r"[a-z0-9-]{1,64}", name) and name not in recipes, "Invalid or repeated recipe name")
        ref.require(recipe["expanded_from"] in ("wavelet-tide", "predictor-bloom", "chroma-rift", "contour-river") and
                    recipe["file"] == f"genomes/{name}.genome.json", "Invalid macro expansion or genome filename")
        canonical = ref.canonical_genome(recipe["genome"])
        ref.require(read(recipe["file"]) == canonical and ref.digest(canonical) == recipe["identity"], "Expanded canonical genome identity differs")
        recipes[name] = recipe
    if len(recipes) == 4:
        ref.require(set(recipes) == {"wavelet-tide", "predictor-bloom", "chroma-rift", "contour-river"}, "Curated review must contain exactly the four declared macros")
    for frame in manifest["frames"]:
        ref.exact(frame, ("source", "recipe", "file", "receipt_file", "receipt"), "frame")
        ref.require(frame["source"] in sources and frame["recipe"] in recipes, "Frame references unknown source or genome")
        receipt = frame["receipt"]
        ref.exact(receipt, ("source_identity", "genome_identity", "frame_index", "output_identity", "frame_identity"), "receipt")
        index = ref.integer(receipt["frame_index"], 0, 15, "frame")
        ref.require(index in (0, 7, 15), "Unrequested semantic frame")
        key = (frame["source"], frame["recipe"], index)
        ref.require(key not in frames, "Repeated gallery frame")
        expected = f"{key[0]}/{key[1]}-frame-{index}.bmp"
        ref.require(frame["file"] == expected and frame["receipt_file"] == expected + ".receipt.json", "Frame/receipt filename pair differs")
        image = ref.decode_bmp(read(frame["file"]))
        ref.require(image[:2] == (384, 256), "Frame dimensions differ from its canonical canvas")
        ref.require(receipt["source_identity"] == sources[key[0]][0]["identity"] and
                    receipt["genome_identity"] == recipes[key[1]]["identity"] and
                    receipt["output_identity"] == ref.image_identity(*image), "Frame source/genome/pixel binding differs")
        ref.require(receipt["frame_identity"] == ref.frame_identity(receipt["source_identity"], receipt["genome_identity"], index, receipt["output_identity"]),
                    "Semantic temporal frame identity differs")
        ref.require(read(frame["receipt_file"]) == ref.compact(receipt), "Independent frame sidecar bytes differ")
        frames[key] = (frame, image)
    ref.require(set(frames) == {(source, recipe, tick) for source in sources for recipe in recipes for tick in (0, 7, 15)}, "Incomplete source/recipe/frame Cartesian product")
    actual_files = set()
    allowed_directories = {"sources", "genomes", *sources}
    for item in root.iterdir():
        ref.require(not item.is_symlink(), "Nonportable gallery root entry")
        if item.is_dir():
            ref.require(item.name in allowed_directories, "Unexpected gallery directory")
            for child in item.iterdir():
                relative = f"{item.name}/{child.name}"
                ref.require(child.is_file() and not child.is_symlink() and relative in expected_files, "Unexpected gallery file")
                actual_files.add(relative)
        else:
            ref.require(item.name in expected_files, "Unexpected root file")
            actual_files.add(item.name)
    ref.require(actual_files == expected_files, "Gallery file inventory differs")
    result = {"qualification": "independent-container-provenance-source-replay", "canonical_fault_replay": "C++ gallery producer and dedicated macro tests",
              "manifest_identity": ref.digest(raw), "sources": len(sources), "recipes": len(recipes), "frames": len(frames), "files": len(expected_files),
              "temporal_unique_pixels": {source: {recipe: len({frames[source, recipe, tick][0]["receipt"]["output_identity"] for tick in (0, 7, 15)})
                                                 for recipe in recipes} for source in sources}}
    return result, manifest, sources, frames


def contacts(output: Path, sources, frames):
    from PIL import Image, ImageDraw, ImageFont
    output.mkdir(parents=True, exist_ok=True)
    font_path = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    try:
        heading = ImageFont.truetype(font_path, 24)
        label = ImageFont.truetype(font_path, 16)
        small = ImageFont.truetype(font_path, 13)
    except OSError:
        heading = label = small = ImageFont.load_default()
    arrangement = [None, ("wavelet-tide", 15), ("wavelet-coarse-tide", 15), ("chroma-rift", 15),
                   ("predictor-bloom", 15), ("predictor-sub-up", 15), ("predictor-cross-lanes", 15), ("predictor-noise-control", 15),
                   ("contour-river", 15), ("contour-fracture", 15), ("contour-ellipse", 15), ("contour-saddle-stitch", 15),
                   ("chroma-wide-rift", 0), ("chroma-wide-rift", 7), ("chroma-wide-rift", 15), "legend"]
    final_macros = len({key[1] for key in frames}) == 4
    if final_macros:
        arrangement = [None, ("wavelet-tide", 15), ("predictor-bloom", 15), ("contour-river", 15),
                       ("chroma-rift", 0), ("chroma-rift", 15)]
    columns = 2 if final_macros else 4
    for source, (metadata, original) in sources.items():
        canvas = Image.new("RGB", (800, 1000) if final_macros else (1600, 1308), (11, 15, 22))
        draw = ImageDraw.Draw(canvas)
        title = "CURATED WAVE2" if final_macros else "WAVE2 MACRO REVIEW"
        draw.text((16, 10), f"FAULTMINE / {title} / {source}", font=heading, fill=(231, 234, 238))
        caption = "Four explicit macro expansions. CPU pixels are authority; presentation only. Draft/HOLD." if final_macros else "Individually identified CPU frames; this contact sheet is presentation only. Candidate review, Draft/HOLD."
        draw.text((16, 42), caption, font=small, fill=(150, 168, 188))
        for cell, choice in enumerate(arrangement):
            x, y = 8 + (cell % columns) * 398, 72 + (cell // columns) * 308
            if choice == "legend":
                text = ("REVIEW KEY\n\nRows 1-3 show semantic frame 15.\nRow 4 follows the wider chroma recipe\nat explicit frames 0, 7 and 15.\n\nOriginal source and all genomes are\nretained in macro-review.json.\nNo score ranks artistic quality.\n\nCPU output is authority;\nowner selection remains pending.")
                draw.multiline_text((x + 12, y + 12), text, font=label, spacing=8, fill=(173, 189, 207))
                continue
            if choice is None:
                image, title, identity = original, "ORIGINAL NORMALIZED SOURCE", metadata["identity"]
            else:
                recipe, tick = choice
                frame, image = frames[source, recipe, tick]
                title, identity = f"{recipe} / F{tick}", frame["receipt"]["output_identity"]
            rgba = Image.frombytes("RGBA", image[:2], image[2])
            tile = Image.alpha_composite(Image.new("RGBA", rgba.size, (19, 25, 33, 255)), rgba).convert("RGB")
            canvas.paste(tile, (x, y))
            draw.text((x + 2, y + 261), title, font=label, fill=(222, 229, 239))
            draw.text((x + 2, y + 284), f"pixel {identity[:20]}", font=small, fill=(131, 151, 173))
        canvas.save(output / f"wave2-macro-{source}.png", optimize=True)
        if (source, "contour-flow-normal", 15) in frames:
            contour_order = [None, "contour-river", "contour-fracture", "contour-flow-normal", "contour-flow-tangent",
                             "contour-flow-saddle", "contour-etched", "contour-ellipse", "contour-saddle-stitch"]
            study = Image.new("RGB", (1200, 1000), (11, 15, 22))
            detail = ImageDraw.Draw(study)
            detail.text((16, 10), f"FAULTMINE / CONTOUR COMPOSITION STUDY / {source}", font=heading, fill=(231, 234, 238))
            detail.text((16, 42), "One bounded original, explicit ordinary stacks, semantic frame 15. Contact sheet is presentation only.", font=small, fill=(150, 168, 188))
            for cell, recipe in enumerate(contour_order):
                x, y = 8 + (cell % 3) * 398, 72 + (cell // 3) * 308
                if recipe is None:
                    image, title, identity = original, "ORIGINAL NORMALIZED SOURCE", metadata["identity"]
                else:
                    frame, image = frames[source, recipe, 15]
                    title, identity = recipe, frame["receipt"]["output_identity"]
                rgba = Image.frombytes("RGBA", image[:2], image[2])
                tile = Image.alpha_composite(Image.new("RGBA", rgba.size, (19, 25, 33, 255)), rgba).convert("RGB")
                study.paste(tile, (x, y))
                detail.text((x + 2, y + 261), title, font=label, fill=(222, 229, 239))
                detail.text((x + 2, y + 284), f"pixel {identity[:20]}", font=small, fill=(131, 151, 173))
            study.save(output / f"wave2-contour-{source}.png", optimize=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gallery", type=Path)
    parser.add_argument("--contacts", type=Path, help="optional separate output directory; requires Pillow")
    parser.add_argument("--report", type=Path, help="write the independent qualification report")
    args = parser.parse_args()
    result, _, sources, frames = verify(args.gallery)
    if args.contacts:
        contacts(args.contacts, sources, frames)
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in result.items() if key != "temporal_unique_pixels"}, indent=2))


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, KeyError, TypeError) as error:
        print(f"Wave2 macro review failed: {error}", file=sys.stderr)
        sys.exit(1)
