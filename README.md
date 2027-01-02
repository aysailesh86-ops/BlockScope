# BlockScope

**A C11-based streaming file redundancy analyzer and evolving storage-optimization project.**

BlockScope studies how repeated data can be identified, measured, stored and reconstructed. The current V2.0.0 implementation provides fixed-size block analysis. The `v3-v7-development` branch is an incremental development track for a more capable deduplication and backup platform.

> **Development status:** V2.0.0 is the current implemented baseline. V3–V7 items below are roadmap goals unless explicitly marked implemented. Do not treat planned functionality as available in the current executable.

## Project goals

- Analyze repeated binary data without loading an entire input file into memory.
- Measure redundancy and potential storage savings.
- Provide machine-readable reports for automation.
- Preserve a simple, testable C implementation.
- Establish reproducible benchmarks before making performance claims.
- Evolve towards content-defined chunking, verified storage, backup workflows and optional distributed operation.

## Current features

The V2.0.0 baseline includes:

- Streaming fixed-size block analysis.
- Temporary-file-backed storage for unique blocks and duplicate records.
- FNV-1a fingerprints to narrow duplicate candidates.
- Exact byte comparison after a fingerprint match.
- Text, JSON and CSV reports.
- Configurable block size.
- Optional wrap comparison for the boundary-change metric.
- Command-line help and version output.
- Automated regression tests.

The development branch additionally contains a reproducible benchmark harness and CI workflow updates.

## Build

Requirements:
- A C11-compatible compiler (GCC or Clang).
- GNU Make (for the provided Makefile).
- Python 3 (for the test and benchmark scripts).

Build with Make:

```sh
make
```

Or compile directly:

```sh
cc -std=c11 -O2 -Wall -Wextra -Wpedantic src/blockscope.c -o blockscope
```

## Usage

General form:

```text
blockscope <file> <block-size> [--wrap] [--json | --csv]
```

Examples:

```sh
# Human-readable report
./blockscope archive.zip 4096

# JSON report
./blockscope disk.img 65536 --json > report.json

# CSV report
./blockscope backup.bin 8192 --csv > report.csv

# Include a final-to-first comparison in the boundary metric
./blockscope sample.bin 4096 --wrap

# Display help and version
./blockscope --help
./blockscope --version
```

Only one machine-readable output format may be selected at a time. The `--wrap` option affects the boundary-change metric; it does not change duplicate detection. Check `--help` for the exact options supported by the checked-out version.

## Understanding the metrics

- **Total blocks:** number of blocks read, including a shorter final block.
- **Unique blocks:** number of distinct block contents.
- **Duplicate blocks:** repeated occurrences after the first occurrence of each content.
- **Duplicate groups:** distinct block contents that occur more than once.
- **Redundant bytes:** bytes represented by duplicate occurrences.
- **Potential savings:** estimated redundant bytes relative to input size.
- **Boundary changes:** unequal adjacent block pairs under the selected comparison mode.

Potential savings are an estimate for the analyzed fixed-block layout. They are not a guarantee of actual disk savings and do not include compression, metadata, indexing or storage overhead. The analyzer does not rewrite or delete the input file.

## How the current implementation works

1. Read the input in fixed-size blocks.
2. Calculate a lightweight FNV-1a fingerprint for each block.
3. Use fingerprints to narrow possible matches.
4. Confirm candidate duplicates with an exact byte comparison.
5. Record unique block data and duplicate records using temporary files.
6. Produce a text, JSON or CSV report.

### Current limitations

- Fixed-size boundaries can miss identical content that appears at different offsets.
- FNV-1a is a non-cryptographic fingerprint and must not be treated as a security or integrity guarantee.
- Temporary storage requires sufficient free disk space.
- Memory use includes block buffers and indexing metadata; streaming does not mean constant memory.
- Large-file behavior can be limited by platform file-offset and standard-library constraints.
- The current baseline is an analyzer, not a complete backup product or distributed storage service.

## Tests

Run the regression suite:

```sh
make test
```

The existing tests cover core analysis behavior such as duplicate detection, partial final blocks, repeated occurrences, JSON escaping, CSV metrics, wrap comparisons, help/version output and invalid arguments.

For a debug build with common runtime sanitizers (where supported):

```sh
make debug
```

Run the test suite with the debug executable only if the test script and local build setup support that executable name; otherwise compile and run the relevant test command explicitly.

## Benchmarking

The development branch includes a repeatable baseline harness:

```sh
make benchmark
```

For a configurable run:

```sh
python3 bench/benchmark.py ./blockscope \
  --size-mib 128 \
  --repeats 5 \
  --block-sizes 4096,16384,65536 \
  --output results.csv
```

The harness creates deterministic input data, runs the analyzer for each requested block size and repeat, and writes elapsed time and throughput to CSV.

For meaningful comparisons, record:
- CPU, memory, storage device and operating system.
- Compiler name and version, plus optimization flags.
- Dataset size, content type and generation method.
- Block or chunk parameters.
- Number of repetitions and whether filesystem cache effects were controlled.

Compare algorithms on identical data and equivalent settings. Report throughput, memory use, deduplication ratio, index overhead and restore correctness where applicable. Benchmark results should be measured and published; do not infer performance from algorithm names or theoretical complexity alone.

## Architecture direction

The planned platform is organized around separable components:

- **Input and chunking:** fixed-size and future content-defined chunking strategies.
- **Fingerprint and integrity:** fast candidate fingerprints plus cryptographic digests for integrity-sensitive operations.
- **Index:** scalable lookup of previously seen chunks.
- **Storage:** content-addressed chunk data and manifests.
- **Recovery:** reconstruction, validation and version-aware restore workflows.
- **Execution:** profiling-led buffering, parallelism and resource controls.
- **Platform services:** optional remote repositories, backup policies and operational reporting.

The original fixed-block implementation will be retained as a baseline so that future approaches can be compared fairly.

## Roadmap

### V3 — Core deduplication and performance
- [x] Establish a reproducible baseline benchmark harness.
- [ ] Replace linear candidate lookup with a scalable indexed structure.
- [ ] Improve buffered input and output paths.
- [ ] Implement and test content-defined chunking.
- [ ] Add cryptographic content digests for integrity-sensitive workflows.
- [ ] Implement pack, manifest, verify and restore operations.
- [ ] Benchmark against fixed-block and established CDC approaches.

### V4 — Adaptive chunking
- [ ] Add workload-aware chunk-size configuration.
- [ ] Evaluate adaptive chunking policies against fixed-parameter CDC.
- [ ] Measure deduplication ratio, throughput, memory and metadata overhead.
- [ ] Keep adaptation deterministic and configurable.

### V5 — High-performance execution
- [ ] Add a safe parallel processing pipeline.
- [ ] Evaluate SIMD/vectorized operations where supported.
- [ ] Add bounded queues and memory/resource limits.
- [ ] Profile before optimizing; preserve deterministic output and correctness.
- [ ] Test concurrency, error handling and recovery from interrupted work.

### V6 — Distributed and multi-device storage
- [ ] Design repository and chunk-index interfaces for remote backends.
- [ ] Add optional multi-device or remote storage support.
- [ ] Define consistency, retry and synchronization semantics.
- [ ] Add failure, corruption and interrupted-transfer tests.
- [ ] Document trust boundaries and operational requirements.

### V7 — Storage optimization platform
- [ ] Add incremental backup and version management.
- [ ] Add compression as a separately measurable storage stage.
- [ ] Add authenticated encryption and secure key-management interfaces.
- [ ] Add integrity monitoring and recovery workflows.
- [ ] Provide repository inspection and storage analytics.
- [ ] Document restore guarantees and disaster-recovery procedures.

Roadmap checkboxes will be marked complete only after the feature is implemented, documented and covered by relevant tests. A release number alone is not evidence that a feature is complete.

## Security and data safety

Do not use the current V2 analyzer as a substitute for a verified backup system. Keep independent copies of important data. Before using future pack/restore or remote-storage features with valuable files, validate integrity, interruption handling, access control and recovery procedures. Cryptographic integrity and encryption features must be reviewed and tested before being relied upon.

## Contributing

Contributions are welcome through issues and pull requests. Please include:
- A clear description of the problem or proposed change.
- Reproduction steps for bugs.
- Tests for new behavior and regressions.
- Benchmark methodology and raw results for performance claims.
- Documentation updates for user-visible changes.

Keep changes focused and avoid mixing unrelated refactors with algorithm changes.

## License

This project is licensed under the MIT License. See [LICENSE](LICENSE).
