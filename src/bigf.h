/* bigf.h — read an EA BIG4 archive (the .viv container): list entries, read one.
 *
 * Clean-room: the layout below was read off the retail container's own header and index
 * and cross-checked against the public format documentation linked in
 * docs/parity/M8-MUSIC-SPEECH.md. No game executable was read at any point.
 *
 * Layout (all integers big-endian):
 *   0  'BIG4'      magic
 *   4  u32         total archive size
 *   8  u32         entry count
 *  12 u32          header size — where the first entry's data starts
 *  16 u32          index start — byte offset of the entry index (= 16 in retail, so the
 *                  index overlaps the two words that describe it; see the note below)
 *  20 u32          index size — bytes in the entry index
 *
 *  index records, `count` of them, tightly packed, each
 *     u32 offset      byte offset of the entry body
 *     u32 size        bytes of the entry body
 *     zstr name       NUL-terminated, '/' separators, NOT padded
 *
 * Two things about this index are unusual and both are load-bearing:
 *   - The record stride is 8 + strlen(name) + 1 with no alignment padding at all. The
 *     paths are not 4-aligned and the offset/size pair of the following record starts on
 *     the byte right after the previous path's NUL. Padding the stride by even one byte
 *     shifts every subsequent record, which is what produced the first draft's truncated
 *     names ("G2_Speech.csi") and garbage ranges.
 *   - The index begins at byte 16, which is where the header's own index-start and
 *     index-size words are: the first record's integers therefore sit on top of those
 *     words, and what looks like a "duplicate header size" and a "268" at 16 and 20 is
 *     really entry 0's offset and size. That overlap is why the geometry took three
 *     wrong readings before it was pinned down; the walk is validated against the
 *     archive's own sizes rather than trusted, so a wrong stride is refused, not used.
 *
 * There is no version or flags field, and the data spells the container BIG4 only; see
 * docs/parity/M8-MUSIC-SPEECH.md for that observation.
 *
 * The archive is only a container: the audio streams inside it are EA EACS
 * (SCHl/SCCl/SCDl/SCEl) and are read by tools/audio_data_dump.c, not here.
 *
 * No SDL, no globals, no allocation surprises: the file image is owned by Bigf once
 * open_file succeeds, and read_entry() copies.
 */
#ifndef BIGF_H
#define BIGF_H

#include <stddef.h>
#include <stdint.h>

#define BIGF_NAME_MAX 128

typedef struct BigfEntry {
    uint32_t off;                       /* byte offset of the entry inside the file */
    uint32_t size;
    char     name[BIGF_NAME_MAX];       /* archive-relative, '/' separators */
} BigfEntry;

typedef struct Bigf {
    unsigned char *file;                /* our copy of the whole archive image */
    size_t file_len;
    uint32_t count;
    BigfEntry *entries;
    char error[96];
} Bigf;

/* Both copy the data; *a is fully initialised either way.
 * 1 ok, 0 error (a->error says why). */
int  bigf_open_mem(Bigf *a, const void *data, size_t len);
int  bigf_open_file(Bigf *a, const char *path);

/* Entry index by exact archive path, or -1. */
int  bigf_find(const Bigf *a, const char *path);

/* Copies min(len, entry size) bytes of entry i into dst and returns the number copied,
 * or -1 on a bad index/bad dst/empty dst. dst is untouched on failure. */
int  bigf_read_entry(const Bigf *a, int i, void *dst, size_t len);

/* Entry i's declared range checked against the file: 1 usable, 0 out of bounds. */
int  bigf_entry_ok(const Bigf *a, int i);

void bigf_close(Bigf *a);

#endif /* BIGF_H */
