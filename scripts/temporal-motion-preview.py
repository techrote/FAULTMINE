#!/usr/bin/env python3
"""Lossless APNG presentation of exact CPU frames, with independent decode checks.

Presentation cadence is explicit and never changes score ticks. Canonical BMPs,
score bundles and frame receipts remain authoritative. Pillow is needed only to
verify the generated presentation; the native application does not depend on it.
"""
import argparse
import binascii
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import struct
import zlib

from PIL import Image

spec = importlib.util.spec_from_file_location(
    "faultmine_review", Path(__file__).with_name("verify-research-review.py"))
review = importlib.util.module_from_spec(spec)
spec.loader.exec_module(review)


def chunk(kind, payload):
    return (struct.pack(">I", len(payload)) + kind + payload
            + struct.pack(">I", binascii.crc32(kind + payload) & 0xffffffff))


def identity(width, height, pixels):
    return hashlib.sha256(b"FAULTMINE-SOURCE-RGBA8-v1"
                          + struct.pack("<II", width, height) + pixels).hexdigest()


def create(work, output, fps):
    paths = sorted((work / "frames").glob("frame-*.bmp"))
    if not 1 <= len(paths) <= 4096 or not 1 <= fps <= 60:
        raise ValueError("Frame count or presentation rate is outside bounds")
    if output.exists() or output.with_suffix(output.suffix + ".json").exists():
        raise ValueError("Presentation output already exists")
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary = output.with_suffix(output.suffix + ".part")
    ordered = []
    dimensions = None
    sequence = 0
    # Exclusive ownership: never remove another writer's temporary file.
    stream = temporary.open("xb")
    try:
        with stream:
            stream.write(b"\x89PNG\r\n\x1a\n")
            for index, path in enumerate(paths):
                if path.name != f"frame-{index:06d}.bmp":
                    raise ValueError("Missing or reordered canonical frame")
                width, height, pixels = review.decode_bmp(path.read_bytes())
                if width * height > 1024 * 1024:
                    raise ValueError("Presentation canvas exceeds one Mi pixel")
                if dimensions is None:
                    dimensions = width, height
                    stream.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)))
                    stream.write(chunk(b"acTL", struct.pack(">II", len(paths), 0)))
                elif dimensions != (width, height):
                    raise ValueError("Presentation canvas changed")
                receipt = json.loads(path.with_suffix(".receipt.json").read_text())
                output_id = identity(width, height, pixels)
                if receipt["frame_index"] != index or receipt["output_identity"] != output_id:
                    raise ValueError("Canonical frame receipt differs")
                ordered.append(output_id)
                stream.write(chunk(b"fcTL", struct.pack(">IIIIIHHBB", sequence,
                    width, height, 0, 0, 1, fps, 0, 0)))
                sequence += 1
                scanlines = b"".join(b"\0" + pixels[y * width * 4:(y + 1) * width * 4]
                                     for y in range(height))
                compressed = zlib.compress(scanlines, 9)
                if index == 0:
                    stream.write(chunk(b"IDAT", compressed))
                else:
                    stream.write(chunk(b"fdAT", struct.pack(">I", sequence) + compressed))
                    sequence += 1
                if stream.tell() > 128 * 1024 * 1024:
                    raise ValueError("Presentation exceeds 128 MiB output bound")
            stream.write(chunk(b"IEND", b""))
        with Image.open(temporary) as decoded:
            if decoded.n_frames != len(paths) or decoded.size != dimensions:
                raise ValueError("Independent APNG dimensions/frame count differ")
            for index, expected in enumerate(ordered):
                decoded.seek(index)
                if identity(*dimensions, decoded.convert("RGBA").tobytes()) != expected:
                    raise ValueError("Independent APNG decoded pixels differ")
                if abs(decoded.info["duration"] - 1000 / fps) > 0.001:
                    raise ValueError("Independent APNG cadence differs")
        os.link(temporary, output)  # Exclusive final commit; never replace another writer.
        temporary.unlink()
    except BaseException:
        temporary.unlink(missing_ok=True)
        raise
    report = {"format": "faultmine-motion-presentation", "version": 1,
              "presentation_only": True, "work": work.name, "frames": len(paths),
              "width": dimensions[0], "height": dimensions[1], "presentation_fps": fps,
              "canonical_pixel_roundtrips": len(paths), "ordered_pixel_identities": ordered,
              "apng_sha256": hashlib.sha256(output.read_bytes()).hexdigest(),
              "apng_bytes": output.stat().st_size}
    output.with_suffix(output.suffix + ".json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in report.items()
                      if key != "ordered_pixel_identities"}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--fps", type=int, default=10)
    args = parser.parse_args()
    create(args.work, args.out, args.fps)
