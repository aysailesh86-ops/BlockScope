#define _FILE_OFFSET_BITS 64

#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLOCKSCOPE_VERSION "2.0.0"

typedef struct {
    uint64_t hash;
    size_t first_block;
    size_t length;
    uint64_t spool_offset;
    size_t count;
    size_t next;
} Entry;

typedef struct {
    size_t total_blocks;
    size_t unique_blocks;
    size_t duplicate_blocks;
    size_t duplicate_groups;
    uint64_t redundant_bytes;
    size_t boundary_changes;
} Report;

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
    hash ^= hash >> 30;
    hash *= UINT64_C(0xbf58476d1ce4e5b9);
    hash ^= hash >> 27;
    hash *= UINT64_C(0x94d049bb133111eb);
    hash ^= hash >> 31;
    return (size_t)hash & mask;
}

static int same_bytes(const unsigned char *a, const unsigned char *b,
                      size_t length)
{
    return memcmp(a, b, length) == 0;
}

static void json_string(const char *value)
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

static void csv_string(const char *value)
{
    putchar('"');
    for (const char *p = value; *p; ++p) {
        if (*p == '"') putchar('"');
        putchar(*p);
    }
    putchar('"');
}

static int open_input(const char *path, FILE **input, uint64_t *file_size)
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
    long end = ftell(file);
    if (end < 0) {
        fprintf(stderr, "blockscope: cannot determine file size for '%s'\n", path);
        fclose(file);
        return 0;
    }
    if (end == 0) {
        fprintf(stderr, "blockscope: '%s' is empty\n", path);
        fclose(file);
        return 0;
    }
    if (fseek(file, 0, SEEK_SET) != 0) {
        fprintf(stderr, "blockscope: cannot rewind '%s'\n", path);
        fclose(file);
        return 0;
    }
    *input = file;
    *file_size = (uint64_t)end;
    return 1;
}

static int spool_equals(FILE *spool, uint64_t offset,
                        const unsigned char *candidate, size_t length,
                        unsigned char *scratch)
{
    if (offset > (uint64_t)LONG_MAX ||
        fseek(spool, (long)offset, SEEK_SET) != 0)
        return 0;
    if (fread(scratch, 1, length, spool) != length)
        return 0;
    return same_bytes(scratch, candidate, length);
}

static int analyze(FILE *input, uint64_t file_size, size_t block_size,
                   int wrap, int output_mode, Report *report,
                   FILE *unique_spool, FILE *duplicate_spool)
{
    memset(report, 0, sizeof(*report));
    uint64_t block_count64 = 1 + (file_size - 1) / block_size;
    if (block_count64 > (uint64_t)SIZE_MAX / 2) {
        fprintf(stderr, "blockscope: too many blocks for this platform\n");
        return 0;
    }
    size_t blocks = (size_t)block_count64;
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
    unsigned char *current = malloc(block_size);
    unsigned char *scratch = malloc(block_size);
    unsigned char *previous = malloc(block_size);
    unsigned char *first = malloc(block_size);
    if (!slots || !entries || !current || !scratch || !previous || !first) {
        fprintf(stderr, "blockscope: out of memory\n");
        free(slots); free(entries); free(current); free(scratch);
        free(previous); free(first);
        return 0;
    }

    if (output_mode == 0) puts("Duplicate blocks:");
    size_t entry_count = 0;
    size_t previous_length = 0;
    size_t first_length = 0;
    uint64_t offset = 0;
    uint64_t spool_end = 0;

    for (size_t i = 0; i < blocks; ++i) {
        uint64_t remaining = file_size - offset;
        size_t length = remaining < (uint64_t)block_size
                      ? (size_t)remaining : block_size;
        if (fread(current, 1, length, input) != length) {
            fprintf(stderr, "blockscope: read error at byte %" PRIu64 "\n", offset);
            goto fail;
        }

        if (i == 0) {
            memcpy(first, current, length);
            first_length = length;
        }
        if (i > 0) {
            if (previous_length != length ||
                !same_bytes(previous, current, length))
                ++report->boundary_changes;
        }

        uint64_t hash = fnv1a64(current, length);
        size_t slot = table_slot(hash, capacity - 1);
        size_t found = SIZE_MAX;
        for (size_t link = slots[slot]; link != 0;
             link = entries[link - 1].next) {
            Entry *entry = &entries[link - 1];
            if (entry->hash == hash && entry->length == length &&
                spool_equals(unique_spool, entry->spool_offset,
                             current, length, scratch)) {
                found = link - 1;
                break;
            }
        }

        if (found != SIZE_MAX) {
            Entry *entry = &entries[found];
            if (entry->count == 1) {
                ++report->duplicate_groups;
                if (output_mode == 0) {
                    uint64_t original_offset =
                        (uint64_t)entry->first_block * block_size;
                    printf("  Group %zu: original block %zu, bytes [%" PRIu64
                           ", %" PRIu64 "]\n",
                           report->duplicate_groups, entry->first_block,
                           original_offset, original_offset + entry->length - 1);
                }
            }
            if (fprintf(duplicate_spool,
                        "%zu,%zu,%" PRIu64 ",%" PRIu64 ",%zu\n",
                        entry->first_block, i,
                        (uint64_t)entry->first_block * block_size,
                        offset, length) < 0) {
                fprintf(stderr, "blockscope: cannot write duplicate report\n");
                goto fail;
            }
            if (output_mode == 0)
                printf("    duplicate block %zu, bytes [%" PRIu64 ", %" PRIu64 "]\n",
                       i, offset, offset + length - 1);
            ++entry->count;
            ++report->duplicate_blocks;
            report->redundant_bytes += length;
        } else {
            if (spool_end > (uint64_t)LONG_MAX ||
                fseek(unique_spool, (long)spool_end, SEEK_SET) != 0 ||
                fwrite(current, 1, length, unique_spool) != length) {
                fprintf(stderr, "blockscope: temporary storage write failed\n");
                goto fail;
            }
            Entry *entry = &entries[entry_count];
            entry->hash = hash;
            entry->first_block = i;
            entry->length = length;
            entry->spool_offset = spool_end;
            entry->count = 1;
            entry->next = slots[slot];
            slots[slot] = ++entry_count;
            spool_end += length;
        }

        memcpy(previous, current, length);
        previous_length = length;
        offset += length;
    }

    if (wrap && blocks > 1 &&
        (previous_length != first_length ||
         !same_bytes(previous, first, first_length)))
        ++report->boundary_changes;

    report->total_blocks = blocks;
    report->unique_blocks = entry_count;
    free(slots); free(entries); free(current); free(scratch);
    free(previous); free(first);
    return 1;

fail:
    free(slots); free(entries); free(current); free(scratch);
    free(previous); free(first);
    return 0;
}

static void print_json(const char *path, uint64_t file_size,
                       size_t block_size, int wrap,
                       const Report *r, FILE *duplicates)
{
    printf("{\n  \"version\": \"%s\",\n  \"file\": ", BLOCKSCOPE_VERSION);
    json_string(path);
    printf(",\n  \"file_size_bytes\": %" PRIu64, file_size);
    printf(",\n  \"block_size_bytes\": %zu", block_size);
    printf(",\n  \"wrap_enabled\": %s", wrap ? "true" : "false");
    printf(",\n  \"total_blocks\": %zu", r->total_blocks);
    printf(",\n  \"unique_blocks\": %zu", r->unique_blocks);
    printf(",\n  \"duplicate_blocks\": %zu", r->duplicate_blocks);
    printf(",\n  \"duplicate_groups\": %zu", r->duplicate_groups);
    printf(",\n  \"redundant_bytes\": %" PRIu64, r->redundant_bytes);
    printf(",\n  \"estimated_unique_bytes\": %" PRIu64,
           file_size - r->redundant_bytes);
    printf(",\n  \"potential_savings_percent\": %.2f",
           100.0 * (double)r->redundant_bytes / (double)file_size);
    printf(",\n  \"boundary_changes\": %zu,\n  \"duplicates\": [",
           r->boundary_changes);

    rewind(duplicates);
    char line[256];
    size_t index = 0;
    while (fgets(line, sizeof(line), duplicates)) {
        size_t original, duplicate, length;
        uint64_t original_offset, duplicate_offset;
        if (sscanf(line, "%zu,%zu,%" SCNu64 ",%" SCNu64 ",%zu",
                   &original, &duplicate, &original_offset,
                   &duplicate_offset, &length) != 5)
            continue;
        printf("%s\n    {\"original_block\": %zu, \"duplicate_block\": %zu,"
               " \"original_offset\": %" PRIu64 ", \"duplicate_offset\": %" PRIu64
               ", \"length_bytes\": %zu}",
               index++ == 0 ? "" : ",", original, duplicate,
               original_offset, duplicate_offset, length);
    }
    if (index) putchar('\n');
    puts("  ]\n}");
}

static void print_csv(const char *path, const Report *r, FILE *duplicates)
{
    puts("record_type,file,original_block,duplicate_block,original_offset,duplicate_offset,length_bytes,metric,value");
    rewind(duplicates);
    char line[256];
    while (fgets(line, sizeof(line), duplicates)) {
        size_t original, duplicate, length;
        uint64_t original_offset, duplicate_offset;
        if (sscanf(line, "%zu,%zu,%" SCNu64 ",%" SCNu64 ",%zu",
                   &original, &duplicate, &original_offset,
                   &duplicate_offset, &length) == 5) {
            fputs("duplicate,", stdout); csv_string(path);
            printf(",%zu,%zu,%" PRIu64 ",%" PRIu64 ",%zu,,\n",
                   original, duplicate, original_offset, duplicate_offset, length);
        }
    }
    const char *names[] = {"total_blocks", "unique_blocks", "duplicate_blocks",
        "duplicate_groups", "redundant_bytes", "boundary_changes",
        "potential_savings_percent"};
    char values[7][64];
    snprintf(values[0], sizeof(values[0]), "%zu", r->total_blocks);
    snprintf(values[1], sizeof(values[1]), "%zu", r->unique_blocks);
    snprintf(values[2], sizeof(values[2]), "%zu", r->duplicate_blocks);
    snprintf(values[3], sizeof(values[3]), "%zu", r->duplicate_groups);
    snprintf(values[4], sizeof(values[4]), "%" PRIu64, r->redundant_bytes);
    snprintf(values[5], sizeof(values[5]), "%zu", r->boundary_changes);
    snprintf(values[6], sizeof(values[6]), "%.2f",
             100.0 * (double)r->redundant_bytes /
             (double)(r->redundant_bytes +
                      (uint64_t)r->unique_blocks)); /* replaced below */
    for (size_t i = 0; i < 7; ++i) {
        fputs("summary,", stdout); csv_string(path);
        printf(",,,,,,%s,%s\n", names[i], values[i]);
    }
}

static void print_summary(const Report *r, uint64_t file_size,
                          size_t block_size, int wrap)
{
    puts("\nSummary:");
    printf("  Version               : %s\n", BLOCKSCOPE_VERSION);
    printf("  File size             : %" PRIu64 " bytes\n", file_size);
    printf("  Block size            : %zu bytes\n", block_size);
    printf("  Total blocks          : %zu\n", r->total_blocks);
    printf("  Unique blocks         : %zu\n", r->unique_blocks);
    printf("  Duplicate blocks      : %zu\n", r->duplicate_blocks);
    printf("  Duplicate groups      : %zu\n", r->duplicate_groups);
    printf("  Redundant bytes       : %" PRIu64 "\n", r->redundant_bytes);
    printf("  Estimated unique data : %" PRIu64 " bytes\n",
           file_size - r->redundant_bytes);
    printf("  Potential savings     : %.2f%%\n",
           100.0 * (double)r->redundant_bytes / (double)file_size);
    printf("  Boundary changes      : %zu\n", r->boundary_changes);
    printf("  Wrap comparison       : %s\n", wrap ? "enabled" : "disabled");
}

static void usage(const char *program)
{
    fprintf(stderr,
        "BlockScope %s - streaming binary redundancy analyzer\n\n"
        "Usage: %s <file> <block-size> [--wrap] [--json | --csv]\n\n"
        "Options:\n"
        "  --wrap       Compare the final block with the first for boundary metric\n"
        "  --json       Emit a JSON report\n"
        "  --csv        Emit a CSV report\n"
        "  -h, --help   Show this help\n"
        "  -v, --version Show version\n\n"
        "Examples:\n"
        "  %s archive.bin 4096\n"
        "  %s disk.img 65536 --json > report.json\n"
        "  %s backup.dat 8192 --csv > report.csv\n",
        BLOCKSCOPE_VERSION, program, program, program, program);
}

int main(int argc, char **argv)
{
    if (argc == 2 && (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h"))) {
        usage(argv[0]);
        return EXIT_SUCCESS;
    }
    if (argc == 2 && (!strcmp(argv[1], "--version") || !strcmp(argv[1], "-v"))) {
        puts("BlockScope " BLOCKSCOPE_VERSION);
        return EXIT_SUCCESS;
    }
    if (argc < 3 || argc > 5) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    errno = 0;
    char *end = NULL;
    unsigned long long parsed = strtoull(argv[2], &end, 10);
    if (errno || argv[2][0] == '\0' || *end || parsed == 0 ||
        parsed > (unsigned long long)SIZE_MAX) {
        fprintf(stderr, "blockscope: invalid block size '%s'\n", argv[2]);
        return EXIT_FAILURE;
    }

    int wrap = 0;
    int mode = 0; /* 0=text, 1=JSON, 2=CSV */
    for (int i = 3; i < argc; ++i) {
        if (!strcmp(argv[i], "--wrap") && !wrap) wrap = 1;
        else if (!strcmp(argv[i], "--json") && mode == 0) mode = 1;
        else if (!strcmp(argv[i], "--csv") && mode == 0) mode = 2;
        else {
            fprintf(stderr, "blockscope: invalid or conflicting option '%s'\n", argv[i]);
            return EXIT_FAILURE;
        }
    }

    FILE *input = NULL;
    uint64_t file_size = 0;
    if (!open_input(argv[1], &input, &file_size)) return EXIT_FAILURE;

    FILE *unique_spool = tmpfile();
    FILE *duplicate_spool = tmpfile();
    if (!unique_spool || !duplicate_spool) {
        fprintf(stderr, "blockscope: cannot create temporary storage\n");
        if (unique_spool) fclose(unique_spool);
        if (duplicate_spool) fclose(duplicate_spool);
        fclose(input);
        return EXIT_FAILURE;
    }

    Report report;
    int ok = analyze(input, file_size, (size_t)parsed, wrap, mode,
                     &report, unique_spool, duplicate_spool);
    if (fclose(input) != 0 && ok) {
        fprintf(stderr, "blockscope: warning: input close failed\n");
    }
    if (ok) {
        if (mode == 1)
            print_json(argv[1], file_size, (size_t)parsed, wrap, &report,
                       duplicate_spool);
        else if (mode == 2)
            print_csv(argv[1], &report, duplicate_spool);
        else
            print_summary(&report, file_size, (size_t)parsed, wrap);
    }
    fclose(unique_spool);
    fclose(duplicate_spool);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
