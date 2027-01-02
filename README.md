[README.md](https://github.com/user-attachments/files/37079756/README.md)
# BlockScope
Binary file redundancy and block deduplication analyzer in C
# BlockScope

**BlockScope** is a lightweight binary-file redundancy analyzer written in C.
It divides a file into fixed-size blocks, hashes each block, verifies candidate
matches with an exact byte comparison, and reports duplicate block locations
and estimated storage savings.

> BlockScope is an analyzer. It does not modify, compress, or deduplicate the
> input file.

## Features

- Analyze arbitrary files in binary mode (for example, PDF, image, archive,
  executable, and data files).
- Configurable fixed-size blocks.
- 64-bit FNV-1a block hashing.
- Exact byte comparison after hash matches, so hash collisions do not cause
  false duplicate reports.
- Reports original and duplicate block indices and zero-based inclusive byte
  ranges.
- Reports unique blocks, duplicate blocks, redundant bytes, and potential
  savings percentage.
- Optional wrap-around comparison for the boundary-change metric.

## Build

Requirements: a C compiler with C11 support and `make` (optional).

```sh
make
```

Or compile directly:

```sh
cc -std=c11 -O2 -Wall -Wextra -Wpedantic \
  src/blockscope.c -o blockscope
```

## Usage

```sh
./blockscope <file> <block-size> [--wrap]
```

Examples:

```sh
./blockscope document.pdf 4096
./blockscope image.jpg 1024
./blockscope archive.zip 4096 --wrap
```

`--wrap` includes a comparison between the final block and the first block
when calculating boundary changes. It does not affect duplicate detection.

Use `--json` to emit a machine-readable JSON report for scripts and automation.
The `--wrap` and `--json` options may be used together. Use `--help` for usage.

## JSON automation example

```sh
./blockscope document.pdf 4096 --json > report.json
```

The JSON report includes file and block sizes, duplicate groups and locations,
redundant bytes, estimated unique data, potential savings, and boundary changes.
The output is suitable for parsing with tools such as Python or `jq`.

## Example

Create a small test file containing three 4-byte blocks: `AAAA`, `BBBB`,
`AAAA`.

```sh
printf 'AAAABBBBAAAA' > sample.bin
./blockscope sample.bin 4
```

The analyzer should report block 2 as a duplicate of block 0, with byte ranges
`[0, 3]` and `[8, 11]`. The estimated redundant data is 4 bytes (33.33%).

## How it works

1. The file is read in binary mode.
2. The file is split into consecutive blocks. The final block may be shorter.
3. Each block receives an FNV-1a 64-bit hash.
4. A hash table narrows the search to blocks with matching hash values.
5. Candidate blocks are compared byte-for-byte with `memcmp`.
6. The first occurrence is treated as the original; later occurrences are
   reported as duplicates.

### Metrics

- **Unique blocks:** number of distinct block contents.
- **Duplicate blocks:** number of block occurrences after the first occurrence
  of each distinct block.
- **Redundant bytes:** sum of the lengths of duplicate occurrences.
- **Potential savings:** redundant bytes divided by original file size.
- **Boundary changes:** number of unequal adjacent block pairs. With
  `--wrap`, the last-to-first pair is also counted.

## Important limitations

- **Fixed alignment:** only blocks starting at multiples of the selected block
  size are compared. Identical byte sequences at different, unaligned offsets
  may not be found.
- **Memory use:** the current implementation reads the entire file into RAM
  and allocates hash-table metadata proportional to the number of blocks.
  It is best suited to small and medium-sized files.
- **No file rewriting:** reported savings are an estimate for a block-based
  deduplication scheme, not a compressed output size. A real storage system
  also needs an index/manifest and a reconstruction mechanism.
- **No cryptographic guarantee:** FNV-1a is used for fast indexing, not
  security. Exact comparison verifies matches within this program.
- **File size portability:** file-size discovery uses `fseek`/`ftell`; very
  large files may be limited by the C library and platform.

## Tests

Run:

```sh
make test
```

The test script creates temporary binary fixtures and checks duplicate
detection, partial final blocks, and the no-duplicate case.

## Project structure

```text
blockscope/
├── src/
│   └── blockscope.c
├── tests/
│   └── test_blockscope.py
├── .gitignore
├── LICENSE
├── Makefile
└── README.md
```

## Roadmap

- [ ] Streaming analysis for large files.
- [x] JSON output for automation.
- [ ] Configurable minimum/maximum block sizes.
- [ ] Content-defined chunking for unaligned duplicates.
- [ ] Export a deduplication manifest.
- [ ] Reconstruct and verify files from a manifest.
- [ ] Benchmarking against different block sizes and file types.

## Contributing

Bug reports, feature requests, and pull requests are welcome. Please include
reproduction steps and test coverage for behavior changes.

## License

MIT. See [LICENSE](LICENSE).
