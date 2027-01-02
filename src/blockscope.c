
#define _FILE_OFFSET_BITS 64

#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint64_t hash;
    size_t first_block;
    size_t count;
    size_t next; /* Entry index + 1; zero means end. */
} Entry;

typedef struct {
    size_t original_block;
    size_t duplicate_block;
    size_t original_offset;
    size_t duplicate_offset;
    size_t length;
} DuplicateOccurrence;

typedef struct {
    size_t total_blocks;
    size_t unique_blocks;
    size_t duplicate_blocks;
    size_t duplicate_groups;
    size_t redundant_bytes;
    size_t boundary_changes;
    DuplicateOccurrence *duplicates;
} Report;

static size_t block_length(size_t file_size, size_t block_size,
                           size_t block_index)
{
    const size_t offset = block_index * block_size;
    const size_t remaining = file_size - offset;
    return remaining < block_size ? remaining : block_size;
}

static uint64_t fnv1a64(const unsigned char *data, size_t length)
{
    uint64_t hash = UINT64_C(14695981039346656037);

    for (size_t i = 0; i < length; ++i) {
        hash ^= data[i];
        hash *= UINT64_C(1099511628211);
    }

    return hash;
}

static size_t table_slot(uint64_t hash, size_t mask)
{
    /* SplitMix64 finalizer: distributes FNV hashes across table slots. */
    hash ^= hash >> 30;
    hash *= UINT64_C(0xbf58476d1ce4e5b9);
    hash ^= hash >> 27;
    hash *= UINT64_C(0x94d049bb133111eb);
    hash ^= hash >> 31;
    return (size_t)hash & mask;
}

static int blocks_equal(const unsigned char *data,
                        size_t file_size,
                        size_t block_size,
                        size_t a,
                        size_t b)
{
    const size_t a_len = block_length(file_size, block_size, a);
    const size_t b_len = block_length(file_size, block_size, b);

    return a_len == b_len &&
           memcmp(data + a * block_size,
                  data + b * block_size, a_len) == 0;
}

static int read_file(const char *path, unsigned char **buffer,
                     size_t *length)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "blockscope: cannot open '%s': %s\n",
                path, strerror(errno));
        return 0;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fprintf(stderr, "blockscope: cannot seek '%s'\n", path);
        fclose(file);
        return 0;
    }

    const long end = ftell(file);
    if (end < 0) {
        fprintf(stderr, "blockscope: cannot determine file size for '%s'\n",
                path);
        fclose(file);
        return 0;
    }

    if ((uintmax_t)end > (uintmax_t)SIZE_MAX) {
        fprintf(stderr, "blockscope: file is too large for this platform\n");
        fclose(file);
        return 0;
    }

    const size_t size = (size_t)end;
    if (size == 0) {
        fprintf(stderr, "blockscope: '%s' is empty\n", path);
        fclose(file);
        return 0;
    }

    unsigned char *data = malloc(size);
    if (data == NULL) {
        fprintf(stderr, "blockscope: unable to allocate %zu bytes\n", size);
        fclose(file);
        return 0;
    }

    rewind(file);
    const size_t read_count = fread(data, 1, size, file);
    if (read_count != size || ferror(file)) {
        fprintf(stderr, "blockscope: failed while reading '%s'\n", path);
        free(data);
        fclose(file);
        return 0;
    }

    if (fclose(file) != 0) {
        fprintf(stderr, "blockscope: warning: error closing '%s'\n", path);
    }

    *buffer = data;
    *length = size;
    return 1;
}

static int analyze(const unsigned char *data, size_t file_size,
                   size_t block_size, int wrap, int json, Report *report)
{
    memset(report, 0, sizeof(*report));

    const size_t blocks = 1 + (file_size - 1) / block_size;
    report->total_blocks = blocks;

    if (blocks > SIZE_MAX / 2) {
        fprintf(stderr, "blockscope: too many blocks for hash table\n");
        return 0;
    }

    size_t capacity = 16;
    while (capacity < blocks * 2) {
        if (capacity > SIZE_MAX / 2) {
            fprintf(stderr, "blockscope: hash table capacity overflow\n");
            return 0;
        }
        capacity *= 2;
    }

    if (capacity > SIZE_MAX / sizeof(size_t) ||
        blocks > SIZE_MAX / sizeof(Entry)) {
        fprintf(stderr, "blockscope: allocation size overflow\n");
        return 0;
    }

    size_t *slots = calloc(capacity, sizeof(*slots));
    Entry *entries = calloc(blocks, sizeof(*entries));
    if (slots == NULL || entries == NULL) {
        fprintf(stderr, "blockscope: out of memory\n");
        free(slots);
        free(entries);
        return 0;
    }

    const size_t comparisons = wrap ? blocks : blocks - (blocks > 0);
    if (blocks > 1) {
        for (size_t i = 0; i < comparisons; ++i) {
            const size_t next = (i + 1) % blocks;
            if (!blocks_equal(data, file_size, block_size, i, next)) {
                ++report->boundary_changes;
            }
        }
    }

    size_t entry_count = 0;
    report->duplicates = calloc(blocks, sizeof(*report->duplicates));
    if (report->duplicates == NULL) {
        fprintf(stderr, "blockscope: out of memory for duplicate report\n");
        free(slots);
        free(entries);
        return 0;
    }

    if (!json) {
        puts("Duplicate blocks:");
    }
    for (size_t i = 0; i < blocks; ++i) {
        const size_t length = block_length(file_size, block_size, i);
        const size_t offset = i * block_size;
        const uint64_t hash = fnv1a64(data + offset, length);
        const size_t slot = table_slot(hash, capacity - 1);

        size_t found = SIZE_MAX;
        for (size_t link = slots[slot]; link != 0;
             link = entries[link - 1].next) {
            Entry *candidate = &entries[link - 1];
            if (candidate->hash == hash &&
                blocks_equal(data, file_size, block_size,
                             candidate->first_block, i)) {
                found = link - 1;
                break;
            }
        }

        if (found != SIZE_MAX) {
            Entry *entry = &entries[found];

            if (entry->count == 1) {
                const size_t original_offset =
                    entry->first_block * block_size;
                const size_t original_length =
                    block_length(file_size, block_size,
                                 entry->first_block);

                ++report->duplicate_groups;
                if (!json) {
                    printf("  Group %zu: original block %zu, bytes "
                           "[%zu, %zu]\n",
                           report->duplicate_groups,
                           entry->first_block,
                           original_offset,
                           original_offset + original_length - 1);
                }
            }

            if (!json) {
                printf("    duplicate block %zu, bytes [%zu, %zu]\n",
                       i, offset, offset + length - 1);
            }

            DuplicateOccurrence *occurrence =
                &report->duplicates[report->duplicate_blocks];
            occurrence->original_block = entry->first_block;
            occurrence->duplicate_block = i;
            occurrence->original_offset = entry->first_block * block_size;
            occurrence->duplicate_offset = offset;
            occurrence->length = length;

            ++entry->count;
            ++report->duplicate_blocks;
            report->redundant_bytes += length;
        } else {
            Entry *entry = &entries[entry_count];
            entry->hash = hash;
            entry->first_block = i;
            entry->count = 1;
            entry->next = slots[slot];
            slots[slot] = ++entry_count;
        }
    }

    report->unique_blocks = entry_count;
    free(slots);
    free(entries);
    return 1;
}

static void json_write_string(const char *value)
{
    putchar('"');
    for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
        switch (*p) {
        case '"':  fputs("\\\"", stdout); break;
        case '\\': fputs("\\\\", stdout); break;
        case '\b': fputs("\\b", stdout); break;
        case '\f': fputs("\\f", stdout); break;
        case '\n': fputs("\\n", stdout); break;
        case '\r': fputs("\\r", stdout); break;
        case '\t': fputs("\\t", stdout); break;
        default:
            if (*p < 0x20) printf("\\u%04x", (unsigned int)*p);
            else putchar(*p);
        }
    }
    putchar('"');
}

static void print_json_report(const char *path, size_t file_size,
                              size_t block_size, int wrap,
                              const Report *report)
{
    const double saving = 100.0 * (double)report->redundant_bytes /
                          (double)file_size;
    puts("{");
    fputs("  \"file\": ", stdout);
    json_write_string(path);
    printf(",\n  \"file_size_bytes\": %zu,", file_size);
    printf("\n  \"block_size_bytes\": %zu,", block_size);
    printf("\n  \"wrap_enabled\": %s,", wrap ? "true" : "false");
    printf("\n  \"total_blocks\": %zu,", report->total_blocks);
    printf("\n  \"unique_blocks\": %zu,", report->unique_blocks);
    printf("\n  \"duplicate_blocks\": %zu,", report->duplicate_blocks);
    printf("\n  \"duplicate_groups\": %zu,", report->duplicate_groups);
    printf("\n  \"redundant_bytes\": %zu,", report->redundant_bytes);
    printf("\n  \"estimated_unique_bytes\": %zu,",
           file_size - report->redundant_bytes);
    printf("\n  \"potential_savings_percent\": %.2f,", saving);
    printf("\n  \"boundary_changes\": %zu,", report->boundary_changes);
    fputs("\n  \"duplicates\": [", stdout);
    for (size_t i = 0; i < report->duplicate_blocks; ++i) {
        const DuplicateOccurrence *d = &report->duplicates[i];
        printf("%s\n    {\n"
               "      \"original_block\": %zu,\n"
               "      \"duplicate_block\": %zu,\n"
               "      \"original_offset\": %zu,\n"
               "      \"duplicate_offset\": %zu,\n"
               "      \"length_bytes\": %zu\n"
               "    }",
               i == 0 ? "" : ",", d->original_block, d->duplicate_block,
               d->original_offset, d->duplicate_offset, d->length);
    }
    if (report->duplicate_blocks != 0) {
        putchar('\n');
        fputs("  ", stdout);
    }
    fputs("]\n}\n", stdout);
}

static void print_usage(const char *program)
{
    fprintf(stderr,
        "Usage: %s <file> <block-size> [--wrap] [--json]\n"
        "\n"
        "Arguments:\n"
        "  file         Path to a file to analyze\n"
        "  block-size   Block size in bytes (positive integer)\n"
        "  --wrap       Also compare the last block with the first\n"
        "  --json       Print a machine-readable JSON report\n"
        "\n"
        "Example:\n"
        "  %s sample.bin 4096\n",
        program, program);
}

int main(int argc, char **argv)
{
    if (argc == 2 && (strcmp(argv[1], "--help") == 0 ||
                      strcmp(argv[1], "-h") == 0)) {
        print_usage(argv[0]);
        return EXIT_SUCCESS;
    }

    if (argc < 3 || argc > 5) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    errno = 0;
    char *end = NULL;
    const unsigned long long parsed = strtoull(argv[2], &end, 10);
    if (errno != 0 || argv[2][0] == '\0' || *end != '\0' ||
        parsed == 0 || parsed > SIZE_MAX) {
        fprintf(stderr, "blockscope: invalid block size '%s'\n", argv[2]);
        return EXIT_FAILURE;
    }

    int wrap = 0;
    int json = 0;
    for (int i = 3; i < argc; ++i) {
        if (strcmp(argv[i], "--wrap") == 0 && !wrap) {
            wrap = 1;
        } else if (strcmp(argv[i], "--json") == 0 && !json) {
            json = 1;
        } else {
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    unsigned char *data = NULL;
    size_t file_size = 0;
    if (!read_file(argv[1], &data, &file_size)) {
        return EXIT_FAILURE;
    }

    Report report;
    const int ok = analyze(data, file_size, (size_t)parsed,
                           wrap, json, &report);
    if (ok) {
        if (json) {
            print_json_report(argv[1], file_size, (size_t)parsed,
                              wrap, &report);
        } else {
            const double saving =
                100.0 * (double)report.redundant_bytes / (double)file_size;
            puts("\nSummary:");
            printf("  File size             : %zu bytes\n", file_size);
            printf("  Block size            : %zu bytes\n", (size_t)parsed);
            printf("  Total blocks          : %zu\n", report.total_blocks);
            printf("  Unique blocks         : %zu\n", report.unique_blocks);
            printf("  Duplicate blocks      : %zu\n", report.duplicate_blocks);
            printf("  Duplicate groups      : %zu\n", report.duplicate_groups);
            printf("  Redundant bytes       : %zu\n", report.redundant_bytes);
            printf("  Estimated unique data : %zu bytes\n",
                   file_size - report.redundant_bytes);
            printf("  Potential savings     : %.2f%%\n", saving);
            printf("  Boundary changes      : %zu\n", report.boundary_changes);
        }
        free(report.duplicates);
    }

    free(data);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
