#!/usr/bin/env python3
# compare.py | testing/compare.py | rev 1.0.0
"""Alternate two benchmark binaries, verify every output and report medians."""
import csv
import hashlib
from pathlib import Path
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory

ROUNDS = 9
CASES = [(name, c) for c in (1, 3)
         for name in ("box", "guided", "grid", "lattice", "propagated", "cas", "domain")
         if c == 1 or name != "guided"]


def measure(binary, image, dump):
    rows = subprocess.check_output([binary, "--dump", dump, image], text=True)
    timings = {}
    size = 0
    for name, channels, count, elapsed in csv.reader(rows.splitlines()):
        timings[name, int(channels)] = float(elapsed)
        size += int(count)
    pixels = dump.read_bytes()
    if list(timings) != CASES or len(pixels) != size or not size:
        raise ValueError(f"Incomplete output from {binary} on {image}")
    return timings, pixels


def compare(before, after, image, records):
    samples = [[], []]
    expected = None
    with TemporaryDirectory() as tmp:
        for trial in range(ROUNDS):
            for side in (trial % 2, 1 - trial % 2):
                binary = (before, after)[side]
                times, pixels = measure(binary, image, Path(tmp) / "out.bin")
                if expected is None:
                    expected = pixels
                if pixels != expected:
                    offset = next((i for i, (x, y) in enumerate(zip(expected, pixels))
                                   if x != y), min(len(pixels), len(expected)))
                    raise ValueError(f"{binary}: {image} trial {trial + 1}, "
                                     f"first difference at output byte {offset}")
                samples[side].append(times)
    print(f"{image}: {len(expected)} bytes match, SHA-256 {hashlib.sha256(expected).hexdigest()}")
    print("cas and domain use local scalar references. Other rows use b22dfff with repairs.")
    print("filter          c    before ms     after ms   speedup")
    for key in CASES:
        old, new = ([row[key] for row in side] for side in samples)
        a, b = median(old), median(new)
        print(f"{key[0]:15} {key[1]} {a:12.3f} {b:12.3f} {a/b:8.2f}x", flush=True)
        records.writerow([image.name, *key, *old, *new])


if __name__ == "__main__":
    if len(sys.argv) < 4:
        raise SystemExit("Usage: compare.py before after image.ppm [...]")
    with open("build/measurements.csv", "w", newline="") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(["image", "filter", "channels"] +
                        [f"{version}_ms_{i + 1}" for version in ("before", "after")
                         for i in range(ROUNDS)])
        for filename in sys.argv[3:]:
            compare(*sys.argv[1:3], Path(filename), writer)
