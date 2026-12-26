#include "save_atomic.h"
#include <assert.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static void check(const char *path, const char *want) {
    char buf[32] = {0};
    FILE *f = fopen(path, "rb");
    assert(f && fread(buf, 1, sizeof buf, f) == strlen(want));
    assert(!strcmp(buf, want));
    assert(!fclose(f));
}
int main(void) {
    char dir[] = "/tmp/save-atomic-test-XXXXXX", path[256], stale[280];
    SaveAtomic a, b;
    assert(mkdtemp(dir));
    assert(snprintf(path, sizeof path, "%s/save", dir) > 0);
    assert(save_atomic_begin(&a, path));
    assert(fwrite("old", 1, 3, a.file) == 3 && save_atomic_end(&a, path, 1));
    assert(save_atomic_begin(&a, path) && save_atomic_begin(&b, path));
    assert(strcmp(a.path, b.path));
    assert(fwrite("one", 1, 3, a.file) == 3 && save_atomic_end(&a, path, 1));
    assert(fwrite("two", 1, 3, b.file) == 3 && save_atomic_end(&b, path, 1));
    check(path, "two");
    assert(snprintf(stale, sizeof stale, "%s.tmp.stale", path) > 0);
    FILE *f = fopen(stale, "wb"); assert(f && fwrite("bad", 1, 3, f) == 3 && !fclose(f));
    check(path, "two");
    pid_t pid = fork(); assert(pid >= 0);
    if (!pid) {
        struct rlimit limit = {1, 1};
        signal(SIGXFSZ, SIG_IGN);
        assert(!setrlimit(RLIMIT_FSIZE, &limit));
        assert(save_atomic_begin(&a, path));
        int ok = fwrite("abcdef", 1, 6, a.file) == 6;
        _exit(save_atomic_end(&a, path, ok) ? 1 : 0);
    }
    int status; assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    check(path, "two");
    assert(!save_atomic_begin(&a, "/nonexistent-save-dir/save"));
    assert(!unlink(stale) && !unlink(path) && !rmdir(dir));
    return 0;
}
