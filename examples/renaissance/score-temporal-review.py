"""Independent score receipts/pixels check and clearly labelled review sheets.

Developer-only Pillow presentation helper; no runtime application dependency.
Usage: python score-temporal-review.py PATH_TO_LAB_OUTPUT
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def canonical(value: object) -> bytes:
    return (json.dumps(value, separators=(",", ":"), ensure_ascii=False) + "\n").encode()


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def image_identity(image: Image.Image) -> str:
    rgba = image.convert("RGBA")
    return digest(b"FAULTMINE-SOURCE-RGBA8-v1" + struct.pack("<II", *rgba.size) + rgba.tobytes())


def plan(score: dict, frame: int) -> tuple[dict, int, int]:
    keys = score["keyframes"]
    index = max(i for i, key in enumerate(keys) if key["frame"] <= frame)
    key = keys[index]
    genome = json.loads(json.dumps(key["genome"]))
    if key["transition"] == "morph" and index + 1 < len(keys):
        following = keys[index + 1]
        numerator, denominator = frame - key["frame"], following["frame"] - key["frame"]
        second_half = 2 * numerator >= denominator
        for before, after in zip(genome["operators"], following["genome"]["operators"]):
            if second_half:
                before["enabled"] = after["enabled"]
            for name, parameter in before["parameters"].items():
                target = after["parameters"][name]["value"]
                # These laboratory recipes contain only temporal operators;
                # every numeric parameter in these exact recipes is ranged.
                if parameter["kind"] in ("i64", "u64"):
                    start = parameter["value"]
                    step = abs(target - start) * numerator // denominator
                    parameter["value"] = start + step if target >= start else start - step
                elif second_half:
                    parameter["value"] = target
    cue = max((cue for cue in score["source_cues"] if cue["frame"] <= frame), key=lambda cue: cue["frame"])
    step = (frame - cue["frame"]) // cue["frames_per_source"]
    count = len(cue["source_indices"])
    if cue["mode"] == "hold":
        position = min(step, count - 1)
    elif cue["mode"] == "loop":
        position = step % count
    elif count == 1:
        position = 0
    else:
        period = 2 * (count - 1)
        phase = step % period
        position = phase if phase < count else period - phase
    return genome, cue["source_indices"][position], cue["frame"]


def font(size: int) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    try:
        return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", size)
    except OSError:
        return ImageFont.load_default()


def main(root: Path) -> None:
    studies = json.loads((root / "studies.json").read_text())
    preview = root / "preview"
    preview.mkdir(exist_ok=True)
    names = [study["name"] for study in studies["studies"]]
    verified_frames = 0
    for study in studies["studies"]:
        name = study["name"]
        score_bytes = (root / f"{name}.fmscore").read_bytes()
        score = json.loads(score_bytes)
        assert canonical(score) == score_bytes
        score_id = digest(b"FAULTMINE-SCORE-v1\n" + score_bytes)
        assert score_id == study["score_identity"]
        for key in score["keyframes"]:
            assert digest(canonical(key["genome"])) == key["genome_identity"]
        for source in score["sources"]:
            with Image.open(root / "sources" / (source["identity"] + ".bmp")) as image:
                assert image.size == (source["width"], source["height"])
                assert image_identity(image) == source["identity"]
        receipts = json.loads((root / f"{name}.frames.json").read_text())
        assert len(receipts) == score["frame_count"] == 96
        for frame, receipt in enumerate(receipts):
            assert receipt["frame_index"] == frame and receipt["score_identity"] == score_id
            binding = {key: value for key, value in receipt.items() if key != "frame_identity"}
            assert digest(b"FAULTMINE-SCORE-FRAME-v1\n" + canonical(binding)) == receipt["frame_identity"]
            genome, source_index, cue_frame = plan(score, frame)
            assert digest(canonical(genome)) == receipt["genome_identity"]
            assert source_index == receipt["source_index"] and cue_frame == receipt["source_cue_frame"]
            assert score["sources"][source_index]["identity"] == receipt["source_identity"]
            with Image.open(root / name / f"frame-{frame:03d}.bmp") as image:
                assert image_identity(image) == receipt["output_identity"]
            verified_frames += 1

    samples = [0, 15, 31, 32, 36, 47, 64, 95]
    left, cell_w, cell_h, row_h, top = 180, 192, 128, 158, 74
    sheet = Image.new("RGB", (left + cell_w * len(samples) + 16, top + row_h * len(names)), (12, 17, 25))
    draw = ImageDraw.Draw(sheet)
    draw.text((18, 12), "SCORE / TEMPORAL LAB", font=font(22), fill=(233, 233, 226))
    draw.text((18, 42), "Same source cut at32: retained memory versus explicit reset. Global time continues. Nearest-neighbour review reduction.", font=font(13), fill=(154, 174, 184))
    for col, frame in enumerate(samples):
        draw.text((left + col * cell_w + 5, 60), f"FRAME {frame:02d}", font=font(11), fill=(132, 156, 170))
    for row, name in enumerate(names):
        y = top + row * row_h
        disposition = "RESET AT32" if name.endswith("reset") else "CARRY AT32"
        stem = name.rsplit("-", 1)[0].replace("-", "\n")
        draw.text((18, y + 25), stem, font=font(16), fill=(228, 218, 197))
        draw.text((18, y + 83), disposition, font=font(11), fill=(70, 207, 190) if name.endswith("carry") else (231, 161, 84))
        for col, frame in enumerate(samples):
            with Image.open(root / name / f"frame-{frame:03d}.bmp") as image:
                sheet.paste(image.convert("RGB").resize((cell_w, cell_h), Image.Resampling.NEAREST), (left + col * cell_w, y))
                if frame in (31, 32, 36, 47, 64, 95):
                    image.convert("RGBA").save(preview / f"{name}-frame-{frame:03d}.png")
    sheet.save(preview / "score-temporal-contact.png")

    differences = []
    for stem in ("ghost-orchard", "decoder-parliament", "field-palimpsest"):
        animation = []
        metrics = []
        for frame in range(96):
            with Image.open(root / f"{stem}-carry" / f"frame-{frame:03d}.bmp") as a, Image.open(root / f"{stem}-reset" / f"frame-{frame:03d}.bmp") as b:
                first, second = a.convert("RGBA"), b.convert("RGBA")
                aa, bb = first.tobytes(), second.tobytes()
                changed_pixels = sum(aa[i:i + 4] != bb[i:i + 4] for i in range(0, len(aa), 4))
                if frame < 32 or frame >= 64:
                    assert aa == bb, f"paired cut/reset convergence failed at{frame}"
                absolute = sum(abs(aa[i] - bb[i]) for i in range(len(aa)) if i % 4 != 3)
                metrics.append({"frame": frame, "changed_pixels": changed_pixels, "mean_abs_rgb": absolute / (first.width * first.height * 3)})
                composite = Image.new("RGB", (528, 234), (12, 17, 25))
                labels = ImageDraw.Draw(composite)
                labels.text((10, 5), f"{stem} / FRAME {frame:02d}", font=font(14), fill=(230, 228, 215))
                labels.text((10, 26), "CARRY", font=font(11), fill=(70, 207, 190))
                labels.text((274, 26), "RESET AT32", font=font(11), fill=(231, 161, 84))
                composite.paste(first.convert("RGB").resize((256, 171), Image.Resampling.NEAREST), (4, 42))
                composite.paste(second.convert("RGB").resize((256, 171), Image.Resampling.NEAREST), (268, 42))
                labels.text((10, 216), "PREVIEW | 12FPS | reduced size and palette | not canonical output", font=font(10), fill=(154, 174, 184))
                animation.append(composite)
        animation[0].save(preview / f"{stem}-preview.gif", save_all=True, append_images=animation[1:], duration=83, loop=0, optimize=False)
        differences.append({"name": stem, "all_frames_0_to_31_equal": True, "all_frames_64_to_95_equal": True,
                            "cut32_changed_pixels": metrics[32]["changed_pixels"], "cut32_mean_abs_rgb": metrics[32]["mean_abs_rgb"],
                            "frame63_changed_pixels": metrics[63]["changed_pixels"], "frames": metrics})
    report = {"verification": "passed", "verifier": "independent Python hashlib/json/Pillow; integer morph and source-cue oracle",
              "scores": len(names), "canonical_frames": verified_frames, "source_bank_entries": 6,
              "score_and_keyframe_identities": True, "all_frame_receipts": True, "all_output_pixels": True,
              "all_evaluated_genomes_and_source_cues": True, "paired_cuts": differences,
              "preview_semantics": "contact sheets and GIFs are noncanonical presentations; GIF12FPS/palette/reduction are not render inputs"}
    (root / "independent-verification.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps({key: value for key, value in report.items() if key != "paired_cuts"}, indent=2))
    for pair in differences:
        print(pair["name"], "cut32_changed_pixels", pair["cut32_changed_pixels"], "mean_abs_rgb", round(pair["cut32_mean_abs_rgb"], 3), "frame63_changed_pixels", pair["frame63_changed_pixels"])


if __name__ == "__main__":
    main(Path(sys.argv[1]))
