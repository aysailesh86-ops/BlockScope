# BlockScope 2.0.0

A streaming binary block redundancy analyzer written in C11.

## What's new
- Streaming input: the entire input file is no longer loaded into RAM.
- Temporary-file-backed storage for unique blocks and duplicate records.
- Exact byte comparison after FNV-1a hash matching.
- Text, JSON and CSV reports.
- Help and version commands.
- Expanded automated tests.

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
Only one output format may be selected. --wrap adds a final-to-first comparison to the boundary metric; it does not affect duplicate detection.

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

Fixed alignment means unaligned duplicates are not detected. FNV-1a is not cryptographic. Temporary storage must have enough free space. File-size discovery and temporary-file seeking use standard C fseek/ftell and long offsets, so platform file-offset limits still apply. This is streaming input, not constant-memory operation.

## Tests
```sh
make test
```
Tests cover duplicate detection, partial blocks, repeated occurrences, JSON escaping, CSV metrics, wrap comparisons, help/version and invalid arguments.

## Roadmap
- [x] Streaming input and temporary-file-backed unique block storage.
- [x] JSON and CSV reports.
- [x] Help and version commands.
- [x] Expanded tests.
- [ ] Content-defined chunking.
- [ ] Cryptographic digest option.
- [ ] Benchmark suite.
- [ ] Cross-platform large-file I/O.
- [ ] Manifest export and verified reconstruction.

## License
MIT. See LICENSE.
