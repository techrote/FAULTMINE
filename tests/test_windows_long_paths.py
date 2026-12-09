#!/usr/bin/env python3
"""Actual five-CLI Windows replay beyond MAX_PATH; fixture I/O uses explicit prefixes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


def main():
    parser = argparse.ArgumentParser()
    for name in ("temporal", "exhibition", "score", "explore", "foundry"):
        parser.add_argument("--" + name, required=True, type=Path)
    parser.add_argument("--report", required=True, type=Path)
    args = parser.parse_args()
    checks, commands = [], []
    def check(name, value):
        checks.append({"name": name, "passed": bool(value)})
        if not value:
            raise AssertionError(name)
    def access(path):
        text = str(path.absolute())
        if text.startswith("\\\\?\\"):
            return Path(text)
        return Path("\\\\?\\UNC\\" + text[2:] if text.startswith("\\\\") else "\\\\?\\" + text)
    def run(executable, *arguments, ok=True, cwd=None):
        values = [str(executable.resolve()), *map(str, arguments)]
        check("CLI receives ordinary logical paths", all(not value.startswith("\\\\?\\") for value in values[1:]))
        started = time.perf_counter()
        result = subprocess.run(values, cwd=cwd, capture_output=True, text=True, encoding="utf-8", timeout=180)
        commands.append({"command": values, "returncode": result.returncode,
                         "seconds": time.perf_counter() - started,
                         "stdout": result.stdout[-1600:], "stderr": result.stderr[-2400:]})
        if (result.returncode == 0) != ok:
            raise AssertionError("unexpected command status: " + repr(values) + "\n" + result.stderr)
        return result
    def snapshot(path):
        physical = access(path)
        return {str(p.relative_to(physical)): (hashlib.sha256(p.read_bytes()).hexdigest(), p.stat().st_mtime_ns)
                for p in physical.rglob("*") if p.is_file()}
    status = "passed"
    longest = 0
    try:
        if os.name != "nt":
            status = "not_applicable"
        else:
            with tempfile.TemporaryDirectory(prefix="faultmine-path-regression-") as temporary:
                root = Path(temporary)
                try:
                    long_root = root / "owner-λ-雪" / ("a" * 96) / ("b" * 96) / ("c" * 64)
                    access(long_root).mkdir(parents=True)
                    short_base, base = root / "short", long_root / "campaign"
                    shared = ["--edition", "2", "--count", "20", "--frames", "12", "--width", "40", "--height", "32"]
                    run(args.temporal, "--out", short_base, *shared)
                    run(args.temporal, "--out", base, *shared)
                    short_files, long_files = snapshot(short_base), snapshot(base)
                    check("short and long output paths preserve every authoritative byte",
                          {k: v[0] for k, v in short_files.items()} == {k: v[0] for k, v in long_files.items()})
                    source_dir = base / "02-tidal-fracture" / "sources"
                    photograph = source_dir / next(access(source_dir).glob("*.bmp")).name
                    genome = base / "01-vault-ignition" / "key-00.fmgenome"
                    longest = max(len(str(base / relative)) for relative in long_files)
                    check("tested canonical source path exceeds 350 UTF-16 characters",
                          len(str(photograph).encode("utf-16-le")) // 2 > 350)
                    before = snapshot(base)
                    run(args.temporal, "--out", base, *shared, "--verify")
                    check("temporal long-path verification is read-only", snapshot(base) == before)

                    score_directory = long_root / "authored-score"
                    score_file = score_directory / "piece.fmscore"
                    # Forward slashes must be normalized before adding the extended prefix.
                    run(args.score, "create", "--out", score_file, "--source", str(photograph).replace("\\", "/"),
                        "--genome", genome, "--frames", "12")
                    run(args.score, "inspect", "--score", score_file)
                    run(args.score, "render", "--score", score_file, "--out", score_directory, "--end", "12")
                    before = snapshot(score_directory)
                    relative_score = score_file.relative_to(root)
                    relative_out = score_directory.relative_to(root)
                    run(args.score, "render", "--score", relative_score, "--out", relative_out,
                        "--end", "12", "--verify", cwd=root)
                    check("score relative long-path replay is read-only", snapshot(score_directory) == before)

                    search = long_root / "search"
                    run(args.explore, "start", "--out", search, "--source", photograph, "--genome", genome,
                        "--count", "2", "--epoch", "2", "--frame", "3", "--reference-frame", "1",
                        "--workers", "1", "--fixed-radius")
                    before = snapshot(search)
                    run(args.explore, "verify", "--out", search, "--workers", "1")
                    check("exploration long-path replay is read-only", snapshot(search) == before)

                    exhibition = long_root / "exhibition"
                    inputs = ["--campaign", base, "--photo", photograph, "--out", exhibition]
                    run(args.exhibition, *inputs)
                    before = snapshot(exhibition)
                    run(args.exhibition, *inputs, "--verify")
                    check("exhibition long-path verification is read-only", snapshot(exhibition) == before)
                    check("all 1600 exhibition frames survive long owner paths",
                          len(list(access(exhibition).glob("*/frames/*.bmp"))) == 1600)

                    foundry = long_root / "historical-foundry"
                    run(args.foundry, "--out", foundry, "--count", "2", "--frames", "2")
                    before = snapshot(foundry)
                    resumed = run(args.foundry, "--out", foundry, "--count", "2", "--frames", "2", "--resume")
                    fields = dict(line.split("=", 1) for line in resumed.stdout.splitlines() if "=" in line)
                    check("historical foundry long-path resume reuses exact cache entries", int(fields.get("reused", "0")) > 0)
                    check("historical foundry long-path resume is read-only", snapshot(foundry) == before)
                    run(args.foundry, "--out", foundry, "--count", "2", "--frames", "2", "--verify")
                    check("historical foundry long-path replay is read-only", snapshot(foundry) == before)

                    source = base / "01-vault-ignition" / "sources"
                    source = source / next(access(source).glob("*.bmp")).name
                    original = access(source).read_bytes()
                    damaged = bytearray(original); damaged[-2] ^= 64
                    access(source).write_bytes(damaged)
                    before = snapshot(base)
                    run(args.temporal, "--out", base, *shared, "--verify", ok=False)
                    check("changed long-path immutable source is rejected without writes", snapshot(base) == before)
                    access(source).write_bytes(original)
                finally:
                    # Only this TemporaryDirectory belongs to the fixture.
                    shutil.rmtree(access(root), ignore_errors=True)
    except Exception as error:
        status = "failed"
        checks.append({"name": "execution", "passed": False, "error": str(error)})
    report = {"format": "faultmine-windows-long-path-qualification", "version": 1, "status": status,
              "registry_modified": False, "manifest_change_required": False,
              "longest_tested_logical_path_characters": longest, "checks": checks, "commands": commands}
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": status, "checks": len(checks), "commands": len(commands), "report": str(args.report)}))
    return 1 if status == "failed" else 0


if __name__ == "__main__":
    raise SystemExit(main())
