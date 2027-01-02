#!/usr/bin/env python3
"""Repeatable baseline benchmark for BlockScope's fixed-block engine.

This is a measurement harness, not a claim that one configuration is faster.
Run: python3 bench/benchmark.py ./blockscope --size-mib 64 --repeats 3
"""
import argparse
import csv
import hashlib
import pathlib
import subprocess
import tempfile
import time

def make_dataset(path, size):
    # Deterministic mixed/repeated content: reproducible between runs.
    seed = hashlib.sha256(b"BlockScope benchmark dataset v1").digest()
    pattern = bytearray()
    for i in range(256):
        pattern.extend(hashlib.sha256(seed + i.to_bytes(4, "little")).digest())
    block = bytes(pattern)
    with path.open("wb") as f:
        remaining = size
        while remaining:
            part = block[:min(remaining, len(block))]
            f.write(part)
            remaining -= len(part)

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("binary", help="path to the compiled BlockScope executable")
    ap.add_argument("--size-mib", type=int, default=64)
    ap.add_argument("--repeats", type=int, default=3)
    ap.add_argument("--block-sizes", default="4096,16384,65536")
    ap.add_argument("--output", default="benchmark-results.csv")
    args = ap.parse_args()
    if args.size_mib <= 0 or args.repeats <= 0:
        ap.error("--size-mib and --repeats must be positive")
    sizes = [int(x) for x in args.block_sizes.split(",")]
    if not sizes or any(x <= 0 for x in sizes):
        ap.error("--block-sizes must contain positive integers")
    binary = str(pathlib.Path(args.binary).resolve())
    byte_count = args.size_mib * 1024 * 1024
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        data = pathlib.Path(tmp) / "dataset.bin"
        make_dataset(data, byte_count)
        for block_size in sizes:
            for repeat in range(1, args.repeats + 1):
                start = time.perf_counter()
                result = subprocess.run(
                    [binary, str(data), str(block_size), "--json"],
                    stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True
                )
                elapsed = time.perf_counter() - start
                if result.returncode:
                    raise SystemExit(f"BlockScope failed: {result.stderr.strip()}")
                rows.append({
                    "block_size_bytes": block_size,
                    "repeat": repeat,
                    "input_bytes": byte_count,
                    "elapsed_seconds": f"{elapsed:.6f}",
                    "throughput_mib_per_second": f"{args.size_mib / elapsed:.3f}",
                })
    output = pathlib.Path(args.output)
    with output.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    print(f"Wrote {len(rows)} measurements to {output}")
    print("Compare runs on the same machine; timings vary with cache and system load.")

if __name__ == "__main__":
    main()
