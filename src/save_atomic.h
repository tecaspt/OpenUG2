/* Same-directory, exclusive temporary writes for persistent save data. */
#ifndef SAVE_ATOMIC_H
#define SAVE_ATOMIC_H
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#ifdef _WIN32
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <unistd.h>
#include <sys/stat.h>
#endif

typedef struct { FILE *file; char path[1200]; } SaveAtomic;
static int save_atomic_begin(SaveAtomic *s, const char *path) {
    int fd = -1;
    s->file = NULL;
    for (unsigned i = 0; i < 10000; i++) {
#ifdef _WIN32
        int n = snprintf(s->path, sizeof s->path, "%s.tmp.%ld.%u", path, (long)_getpid(), i);
        if (n < 0 || (size_t)n >= sizeof s->path) return 0;
        fd = _open(s->path, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
#else
        int n = snprintf(s->path, sizeof s->path, "%s.tmp.%ld.%u", path, (long)getpid(), i);
        if (n < 0 || (size_t)n >= sizeof s->path) return 0;
        fd = open(s->path, O_WRONLY | O_CREAT | O_EXCL, 0600);
#endif
        if (fd >= 0) break;
        if (errno != EEXIST) return 0;
    }
    if (fd < 0) return 0;
#ifdef _WIN32
    s->file = _fdopen(fd, "wb");
    if (!s->file) _close(fd);
#else
    s->file = fdopen(fd, "wb");
    if (!s->file) close(fd);
#endif
    if (!s->file) { remove(s->path); return 0; }
    return 1;
}
static int save_atomic_end(SaveAtomic *s, const char *path, int ok) {
    if (fflush(s->file) != 0) ok = 0;
#ifdef _WIN32
    if (_commit(_fileno(s->file)) != 0) ok = 0;
#else
    if (fsync(fileno(s->file)) != 0) ok = 0;
#endif
    if (fclose(s->file) != 0) ok = 0;
    if (ok) {
#ifdef _WIN32
        ok = MoveFileExA(s->path, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        ok = rename(s->path, path) == 0;
#endif
    }
    if (!ok) remove(s->path);
    return ok;
}
#endif
