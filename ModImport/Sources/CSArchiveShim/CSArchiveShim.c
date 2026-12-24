#include "CSArchiveShim.h"
#include <archive.h>
#include <archive_entry.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
struct CSArchiveReader {
    struct archive *handle;
    uint64_t remaining;
    int live;
};
static int magic_matches(const char *path, int kind) {
    unsigned char b[8] = {0};
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    static const unsigned char zip[] = {0x50,0x4b,0x03,0x04};
    static const unsigned char rar[] = {0x52,0x61,0x72,0x21,0x1a,0x07};
    static const unsigned char seven[] = {0x37,0x7a,0xbc,0xaf,0x27,0x1c};
    if (kind == 1) return n >= sizeof zip && !memcmp(b,zip,sizeof zip);
    if (kind == 2) return n >= sizeof rar && !memcmp(b,rar,sizeof rar);
    if (kind == 3) return n >= sizeof seven && !memcmp(b,seven,sizeof seven);
    return 0;
}
CSArchiveReader *cs_archive_open(const char *path, int kind) {
    if (!path || !magic_matches(path,kind)) return NULL;
    CSArchiveReader *r = calloc(1,sizeof *r);
    if (!r) return NULL;
    r->handle = archive_read_new();
    if (!r->handle) goto error;
    if (archive_read_support_filter_none(r->handle) != ARCHIVE_OK) goto error;
    if (kind == 1 && archive_read_support_format_zip(r->handle) != ARCHIVE_OK) goto error;
    if (kind == 2 && (archive_read_support_format_rar(r->handle) != ARCHIVE_OK ||
                     archive_read_support_format_rar5(r->handle) != ARCHIVE_OK)) goto error;
    if (kind == 3 && archive_read_support_format_7zip(r->handle) != ARCHIVE_OK) goto error;
    if (archive_read_open_filename(r->handle,path,128*1024) != ARCHIVE_OK) goto error;
    return r;
error:
    cs_archive_close(r);
    return NULL;
}
int cs_archive_skip(CSArchiveReader *r) {
    if (!r || !r->live) return 0;
    if (archive_read_data_skip(r->handle) != ARCHIVE_OK) return -1;
    r->remaining=0; r->live=0; return 0;
}
int cs_archive_next(CSArchiveReader *r, const char **path, uint64_t *size, int *directory) {
    if (!r || !path || !size || !directory || r->live) return -1;
    struct archive_entry *e=NULL;
    int code=archive_read_next_header(r->handle,&e);
    if (code==ARCHIVE_EOF) return archive_read_has_encrypted_entries(r->handle)>0 ? -1 : 0;
    if (code!=ARCHIVE_OK || !e || archive_entry_is_encrypted(e)>0 ||
        archive_entry_symlink(e) || archive_entry_hardlink(e)) return -1;
    int type=archive_entry_filetype(e);
    if (type!=AE_IFREG && type!=AE_IFDIR) return -1;
    *path=archive_entry_pathname_utf8(e);
    if (!*path || !**path) return -1;
    *directory = (type==AE_IFDIR);
    if (!*directory && (!archive_entry_size_is_set(e) || archive_entry_size(e)<0)) return -1;
    *size=*directory ? 0 : (uint64_t)archive_entry_size(e);
    r->remaining=*size; r->live=1; return 1;
}
int64_t cs_archive_read(CSArchiveReader *r, void *data, size_t capacity) {
    if (!r || !r->live || !data || !capacity) return -1;
    /* Allow one extra byte read when expected remaining is zero, so overlong
       decompression is treated as a format error rather than ignored. */
    size_t request = capacity;
    if (r->remaining < (uint64_t)capacity) request = (size_t)r->remaining + 1;
    la_ssize_t got=archive_read_data(r->handle,data,request);
    if (got<0 || (uint64_t)got>r->remaining) return -1;
    if (!got) {
        if (r->remaining) return -1;
        r->live=0; return 0;
    }
    r->remaining-=(uint64_t)got; return (int64_t)got;
}
void cs_archive_close(CSArchiveReader *r) {
    if (!r) return;
    if (r->handle) archive_read_free(r->handle);
    free(r);
}
