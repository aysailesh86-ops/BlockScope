# BlockScope 2.0.0

A streaming binary block redundancy analyzer written in C11. The V3–V7 work is being developed separately on the `v3-v7-development` branch; the executable remains version 2.0.0 until a tested release is ready.

## What's included
- Streaming input: the entire input file is not loaded into RAM.
- Temporary-file-backed storage for unique blocks and duplicate records.
- Exact byte comparison after FNV-1a hash matching.
- Text, JSON and CSV reports.
- Help and version commands.
- Automated regression tests.
- Reproducible benchmark harness (development branch).

## Build
```sh
make
```
Or compile directly:
```sh
cc -std=c11 -O2 -Wall -Wextra -Wpedantic src/blockscope.c -o blockscope
```

## Usage
```text
blockscope <file> <block-size> [--wrap] [--json | --csv]
```
Examples:
```sh
./blockscope archive.zip 4096
./blockscope disk.img 65536 --json > report.json
./blockscope backup.bin 8192 --csv > report.csv
./blockscope sample.bin 4096 --wrap
./blockscope --version
./blockscope --help
```
Only one output format may be selected. `--wrap` adds a final-to-first comparison to the boundary metric; it does not affect duplicate detection.

## Metrics
- Total blocks: blocks read, including a shorter final block.
- Unique blocks: distinct block contents.
- Duplicate blocks: occurrences after the first occurrence of each content.
- Duplicate groups: distinct contents appearing more than once.
- Redundant bytes: total size of duplicate occurrences.
- Potential savings: redundant bytes divided by input size.
- Boundary changes: unequal adjacent block pairs.

Savings are estimates for fixed-block deduplication, not compression results. The tool does not rewrite or delete input data.

## Design and limitations
The input is read one block at a time. Hashes narrow candidate lookup; candidate blocks are verified byte-for-byte. Unique block bytes are stored in a temporary spool file, and duplicate records in a second temporary file. RAM is proportional to block buffers and hash-table metadata, not the whole input.

Fixed alignment means unaligned duplicates are not detected. FNV-1a is not cryptographic. Temporary storage must have enough free space. File-size discovery and temporary-file seeking use standard C `fseek`/`ftell` and `long` offsets, so platform file-offset limits still apply. This is streaming input, not constant-memory operation.

## Tests
```sh
make test
```
Tests cover duplicate detection, partial blocks, repeated occurrences, JSON escaping, CSV metrics, wrap comparisons, help/version and invalid arguments.

## Baseline benchmark (development branch)
Build first, then run:
```sh
make benchmark
```
Or configure the workload:
```sh
python3 bench/benchmark.py ./blockscope --size-mib 128 --repeats 5 --block-sizes 4096,16384,65536 --output results.csv
```
The harness generates deterministic test data, measures repeated runs, and writes CSV results. Run comparisons on the same machine with similar system load. These measurements are baselines, not performance claims; publish comparisons only with the dataset, compiler, flags, hardware, and run count recorded.

## Development roadmap
- [x] V2: streaming fixed-block analysis, reports and regression tests.
- [x] V3 foundation: reproducible benchmark harness and CI coverage.
- [ ] V3 engine: indexed lookup, buffered I/O, CDC, cryptographic digests and verified pack/restore.
- [ ] V4: adaptive chunk sizing and workload-aware tuning.
- [ ] V5: safe parallel processing, profiling-led optimization and memory controls.
- [ ] V6: optional multi-device/remote storage with consistency and recovery tests.
- [ ] V7: backup/versioning, compression, encryption, integrity checks and recovery workflows.

Each capability will be marked complete only after implementation and automated tests. Distributed storage, encryption and recovery will require explicit threat models and failure testing.

## License
MIT. See LICENSE.
