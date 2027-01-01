#!/usr/bin/env python3
import pathlib
import subprocess
import sys
import tempfile

PROGRAM = str(pathlib.Path(sys.argv[1]).resolve())

def run(data: bytes, block_size: int):
    with tempfile.NamedTemporaryFile() as f:
        f.write(data)
        f.flush()
        return subprocess.run(
            [PROGRAM, f.name, str(block_size)],
            text=True, capture_output=True, check=False
        )

def expect(condition, message):
    if not condition:
        raise AssertionError(message)

# Three full blocks: AAAA, BBBB, AAAA.
result = run(b"AAAABBBBAAAA", 4)
expect(result.returncode == 0, result.stderr)
expect("duplicate block 2" in result.stdout, "duplicate block 2 not reported")
expect("Redundant bytes       : 4" in result.stdout,
       "expected 4 redundant bytes")
expect("Potential savings     : 33.33%" in result.stdout,
       "expected 33.33% savings")

# Partial final block: AA, BB, AA, C (block size 2).
result = run(b"AABBAAC", 2)
expect(result.returncode == 0, result.stderr)
expect("duplicate block 2" in result.stdout,
       "duplicate full block before partial tail not reported")
expect("Redundant bytes       : 2" in result.stdout,
       "expected 2 redundant bytes")

# No duplicates.
result = run(b"AAAABBBBCCCC", 4)
expect(result.returncode == 0, result.stderr)
expect("Duplicate blocks      : 0" in result.stdout,
       "unexpected duplicate blocks")
expect("Potential savings     : 0.00%" in result.stdout,
       "expected zero savings")

print("All BlockScope tests passed.")
