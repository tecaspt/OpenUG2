/* Identity-row dumper for the generator in tools/fe_binding_gen.py.
 *
 * Emits one CSV line per UgFngObject in parse order, using the same fields fe_identity_find
 * matches on. Only the game's own parser can be the source of these rows: a Python reader would
 * re-derive them from the retail tags and could disagree about which field is which.
 *
 * Usage: fng_identity_dump <data-root> <bundle-relative-path> <package-name>
 */
#include "ugui/ugui_bundle.h"
#include "ugui/ugui_fng.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *want;
static int found, failed;

static int visit(void *user, const UgChunkRef *c) {
    (void)user;
    if (c->id != UG_CHUNK_PKG_HASHED && c->id != UG_CHUNK_PKG_RAW) return 0;
    UgPackageBlob blob; char err[256];
    /* On failure the out param is left zeroed (ugui_bundle.c:84), so it must not be freed. */
    if (!ug_package_from_chunk(c, &blob, err, sizeof err)) return 1;
    if (!blob.name || strcmp(blob.name, want)) { free(blob.name); free(blob.data); return 1; }
    UgFngPackage p;
    if (!ug_fng_parse(blob.data, blob.len, &p, err, sizeof err)) {
        fprintf(stderr, "FAIL %s: %s\n", want, err); failed++; free(blob.name); free(blob.data); return 1;
    }
    for (int i = 0; i < p.nobj; i++) {
        const UgFngObject *o = &p.obj[i];
        /* Field order of FeIdentity { hash, guid, parent, type, resource } -- note that the retail
         * OP tag stores the name hash first (ugui_fng.c:167 reads guid from pl+0 only after Oh),
         * so the sequence-like value is name_hash and the random one is guid. */
        printf("%d,%08x,%08x,%08x,%u,%d\n", i, o->name_hash, o->guid, o->parent_guid,
               o->type, o->res_index);
    }
    found++;
    ug_fng_free(&p);
    free(blob.name); free(blob.data);
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 4) { fprintf(stderr, "usage: %s <data-root> <bundle> <package>\n", argv[0]); return 2; }
    want = argv[3];
    char path[1024], err[256]; UgBuf b;
    snprintf(path, sizeof path, "%s/%s", argv[1], argv[2]);
    if (!ug_bundle_read(path, &b, err, sizeof err)) { fprintf(stderr, "FAIL %s\n", err); return 1; }
    if (!ug_chunks_walk(b.data, b.len, visit, NULL, err, sizeof err)) { fprintf(stderr, "FAIL %s\n", err); return 1; }
    ug_buf_free(&b);
    if (!found) { fprintf(stderr, "FAIL package not found: %s\n", argv[3]); return 1; }
    return failed ? 1 : 0;
}
