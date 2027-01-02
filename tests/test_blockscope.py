#!/usr/bin/env python3
import json
import pathlib
import subprocess
import sys
import tempfile

PROGRAM = str(pathlib.Path(sys.argv[1]).resolve())


def run(data: bytes, *args: str):
    with tempfile.NamedTemporaryFile() as f:
        f.write(data)
        f.flush()
        return subprocess.run(
            [PROGRAM, f.name, *args],
            text=True, capture_output=True, check=False
        )


def expect(condition, message):
    if not condition:
        raise AssertionError(message)


# Duplicate full blocks.
result = run(b"AAAABBBBAAAA", "4")
expect(result.returncode == 0, result.stderr)
expect("duplicate block 2" in result.stdout, "duplicate block 2 not reported")
expect("Redundant bytes       : 4" in result.stdout, "expected 4 redundant bytes")
expect("Potential savings     : 33.33%" in result.stdout, "expected 33.33% savings")

# Partial final block.
result = run(b"AABBAAC", "2")
expect(result.returncode == 0, result.stderr)
expect("duplicate block 2" in result.stdout, "duplicate full block before partial tail not reported")
expect("Redundant bytes       : 2" in result.stdout, "expected 2 redundant bytes")

# No duplicates.
result = run(b"AAAABBBBCCCC", "4")
expect(result.returncode == 0, result.stderr)
expect("Duplicate blocks      : 0" in result.stdout, "unexpected duplicate blocks")
expect("Potential savings     : 0.00%" in result.stdout, "expected zero savings")

# JSON output must parse and contain the expected duplicate details.
result = run(b"AAAABBBBAAAA", "4", "--json")
expect(result.returncode == 0, result.stderr)
report = json.loads(result.stdout)
expect(report["duplicate_blocks"] == 1, "JSON duplicate count incorrect")
expect(report["duplicates"][0]["original_block"] == 0, "JSON original block incorrect")
expect(report["duplicates"][0]["duplicate_block"] == 2, "JSON duplicate block incorrect")
expect(report["potential_savings_percent"] == 33.33, "JSON savings incorrect")

# JSON strings must escape control characters in file paths.
with tempfile.TemporaryDirectory() as directory:
    path = pathlib.Path(directory) / "line\nbreak.bin"
    path.write_bytes(b"AAAABBBBAAAA")
    result = subprocess.run(
        [PROGRAM, str(path), "4", "--json"],
        text=True, capture_output=True, check=False
    )
    expect(result.returncode == 0, result.stderr)
    report = json.loads(result.stdout)
    expect(report["file"] == str(path), "JSON path escaping failed")

# Empty file and invalid arguments are rejected.
result = run(b"", "4")
expect(result.returncode != 0, "empty file should be rejected")
result = run(b"data", "0")
expect(result.returncode != 0, "zero block size should be rejected")

# Help exits successfully.
result = subprocess.run([PROGRAM, "--help"], text=True, capture_output=True)
expect(result.returncode == 0, "help option should succeed")

print("All BlockScope tests passed.")
