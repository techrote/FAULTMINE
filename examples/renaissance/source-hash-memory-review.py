#!/usr/bin/env python3
"""Linux developer measurement; old/new executables use identical probe source.

Each sample runs in a separate child and records wait4 maximum RSS. The child
fills a fixed pattern, and hashlib independently checks the exact source hash.
This measures whole-process peaks, not an operating-system-independent budget.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import statistics
import struct
import tempfile
import time


def source_hash(width, height):
    digest = hashlib.sha256(b"FAULTMINE-SOURCE-RGBA8-v1" + struct.pack("<II", width, height))
    block = bytes(range(256)) * 4096
    remaining = width * height * 4
    while remaining:
        count = min(len(block), remaining)
        digest.update(block[:count])
        remaining -= count
    return digest.hexdigest()


def sample(binary, mode, width, height):
    with tempfile.TemporaryFile() as output:
        begin = time.monotonic()
        child = os.fork()
        if child == 0:
            os.dup2(output.fileno(), 1)
            os.execv(str(binary), [str(binary), mode, str(width), str(height)])
        _, status, usage = os.wait4(child, 0)
        if os.waitstatus_to_exitcode(status) != 0:
            raise RuntimeError("hash probe child failed")
        output.seek(0)
        row = json.load(output)
        row.update(max_rss_kib=usage.ru_maxrss, wall_ms=(time.monotonic() - begin) * 1000)
        if mode == "hash" and row["identity"] != source_hash(width, height):
            raise RuntimeError("hash probe identity differs from independent hashlib answer")
        return row


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--old", type=Path, required=True)
    parser.add_argument("--new", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    if not hasattr(os, "fork") or not hasattr(os, "wait4"):
        raise SystemExit("This RSS qualification helper requires Linux fork/wait4")
    if args.out.exists():
        raise SystemExit("Refusing to overwrite an existing qualification receipt")
    old, new = args.old.resolve(strict=True), args.new.resolve(strict=True)
    rows = []
    for width, height in ((1920, 1080), (4096, 4096)):
        for index in range(3):
            for label, binary, mode in (("baseline", old, "baseline"), ("old", old, "hash"), ("new", new, "hash")):
                row = sample(binary, mode, width, height)
                row.update(implementation=label, sample=index)
                rows.append(row)
    summary = []
    for width, height in ((1920, 1080), (4096, 4096)):
        result = dict(width=width, height=height, source_bytes=width * height * 4)
        for label in ("baseline", "old", "new"):
            selected = [row for row in rows if row["width"] == width and row["implementation"] == label]
            result[label + "_median_rss_kib"] = statistics.median(row["max_rss_kib"] for row in selected)
            result[label + "_median_hash_ms"] = statistics.median(row["hash_ms"] for row in selected)
        result["identity"] = source_hash(width, height)
        summary.append(result)
    receipt = dict(protocol="Linux separate child per sample; three interleaved baseline/old/new samples per canvas",
                   independent_hashlib_verification=True, native_windows_measurement=False,
                   old_binary_sha256=hashlib.sha256(old.read_bytes()).hexdigest(),
                   new_binary_sha256=hashlib.sha256(new.read_bytes()).hexdigest(), samples=rows, summary=summary)
    args.out.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
