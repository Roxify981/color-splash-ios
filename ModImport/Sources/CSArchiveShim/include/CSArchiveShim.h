#ifndef CS_ARCHIVE_SHIM_H
#define CS_ARCHIVE_SHIM_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct CSArchiveReader CSArchiveReader;
/* kind: 1 ZIP, 2 RAR/RAR5, 3 7z. No other format or filter. */
CSArchiveReader *cs_archive_open(const char *path, int kind);
/* 1 regular/directory entry, 0 clean EOF, -1 unsupported or error.
 * UTF-8 pathname remains valid until next header. directory is 0/1. */
int cs_archive_next(CSArchiveReader *reader, const char **path, uint64_t *size, int *directory);
/* Stream one entry to a caller-controlled private destination. */
int64_t cs_archive_read(CSArchiveReader *reader, void *data, size_t capacity);
int cs_archive_skip(CSArchiveReader *reader);
void cs_archive_close(CSArchiveReader *reader);
#ifdef __cplusplus
}
#endif
#endif
