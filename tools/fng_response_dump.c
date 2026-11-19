/* Response-graph census for the fe_status/fe_magazine hosts (see tools/fe_binding_gen.py's header
 * for why a Python re-read of the retail tags is not trustworthy and the game's parser must be).
 *
 * Prints every object of a package in parse order - identity, kind, resource alias, authored text,
 * label hash, position, and every response it carries (message + the commands, with the package a
 * SCREEN_REPLACE names) - then the package-level responses, the target table, and the type table.
 * The routing between the UI_Status_* / UI_Magazine* packages is asserted to exist only where this
 * prints it; hosts must not invent a transition the data does not show.
 *
 * Usage: fng_response_dump <data-root> <bundle-relative-path> <package-name>
 */
#include "ugui/ugui_bundle.h"
#include "ugui/ugui_fng.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *want;
static int found, failed;

static const char *kind_name(uint32_t t) {
    switch (t) {
    case UG_OBJ_IMAGE: return "IMAGE";
    case UG_OBJ_TEXT: return "TEXT";
    case UG_OBJ_MODEL: return "MODEL";
    case UG_OBJ_LIST: return "LIST";
    case UG_OBJ_GROUP: return "GROUP";
    case UG_OBJ_CODELIST: return "CODELIST";
    case UG_OBJ_MOVIE: return "MOVIE";
    case UG_OBJ_EFFECT: return "EFFECT";
    case UG_OBJ_GRADIENT: return "GRADIENT";
    case UG_OBJ_ANIMIMAGE: return "ANIMIMAGE";
    case UG_OBJ_SIMPLEIMAGE: return "SIMPLEIMAGE";
    case UG_OBJ_MULTIIMAGE: return "MULTIIMAGE";
    default: return "OTHER";
    }
}

static const char *cmd_name(uint32_t id) {
    switch (id) {
    case UG_CMD_START_SCRIPT: return "START_SCRIPT";
    case UG_CMD_POST_GUI: return "POST_GUI";
    case UG_CMD_POST_APP: return "POST_APP";
    case UG_CMD_POST_SOUND: return "POST_SOUND";
    case UG_CMD_FOCUS: return "FOCUS";
    case UG_CMD_INPUT_ENABLE: return "INPUT_ENABLE";
    case UG_CMD_FOCUS_SAVE: return "FOCUS_SAVE";
    case UG_CMD_FOCUS_RESTORE: return "FOCUS_RESTORE";
    case UG_CMD_SCREEN_REPLACE: return "SCREEN_REPLACE";
    case UG_CMD_SCREEN_POP: return "SCREEN_POP";
    case UG_CMD_IF_SCRIPT_IS: return "IF_SCRIPT_IS";
    case UG_CMD_IF_SCRIPT_NOT: return "IF_SCRIPT_NOT";
    case UG_CMD_ELSE: return "ELSE";
    case UG_CMD_ENDIF: return "ENDIF";
    default: return "UNKNOWN";
    }
}

static void dump_responses(const UgFngResponse *r, int n, const UgFngPackage *p, const char *at) {
    for (int i = 0; i < n; i++, r++) {
        printf("  %s msg=%08x ncmds=%d\n", at, r->msg, r->ncmds);
        for (int k = 0; k < r->ncmds; k++) {
            const UgFngCmd *c = &r->cmds[k];
            printf("    cmd %s(%03x) arg=%08x target=%08x", cmd_name(c->id), (unsigned)c->id,
                   c->arg, c->target);
            if (c->str) {
                printf(" str=\"%s\"", c->str);
                /* [data] SCREEN_REPLACE names its destination package in Rs; the arg is the resource
                 * index into the type/package table. */
                if (c->id == UG_CMD_SCREEN_REPLACE && c->arg < (uint32_t)p->ntypes)
                    printf(" [type %u]", c->arg);
            }
            printf("\n");
        }
    }
}

static int visit(void *user, const UgChunkRef *c) {
    (void)user;
    if (c->id != UG_CHUNK_PKG_HASHED && c->id != UG_CHUNK_PKG_RAW) return 0;
    UgPackageBlob blob; char err[256];
    /* On failure ug_package_from_chunk leaves blob zeroed (ugui_bundle.c:84): do not touch it. */
    if (!ug_package_from_chunk(c, &blob, err, sizeof err)) return 1;
    if (!blob.name || strcmp(blob.name, want)) { free(blob.name); free(blob.data); return 1; }
    UgFngPackage p;
    if (!ug_fng_parse(blob.data, blob.len, &p, err, sizeof err)) {
        fprintf(stderr, "FAIL %s: %s\n", want, err);
        failed++; free(blob.name); free(blob.data); return 1;
    }
    found++;
    printf("PACKAGE %s objects=%d resources=%d pkg_responses=%d targets=%d types=%d\n",
           p.name ? p.name : "?", p.nobj, p.nres, p.npkg_resp, p.ntargets, p.ntypes);

    /* Object table, in parse order. The response graph hangs off each object; the text/label columns
     * are what a host would replace, the resource alias what it would retarget. */
    for (int i = 0; i < p.nobj; i++) {
        const UgFngObject *o = &p.obj[i];
        const char *alias = (o->res_index >= 0 && o->res_index < p.nres) ? p.res[o->res_index].name : NULL;
        char tbuf[96];
        tbuf[0] = 0;
        if (o->text) {
            int q = 0;
            for (const char *s = o->text; *s && q < (int)sizeof tbuf - 4; s++, q++)
                tbuf[q] = (unsigned char)*s < 32u || (unsigned char)*s > 126u ? '.' : *s;
            tbuf[q] = 0;
        }
        printf("OBJ %3d guid=%08x name=%08x parent=%08x kind=%-11s res=%d/%s flags=%08x pos=%.1f,%.1f size=%.1f,%.1f",
               i, o->guid, o->name_hash, o->parent_guid, kind_name(o->type), (int)o->res_index,
               alias ? alias : "-", o->flags, o->pos[0], o->pos[1], o->size[0], o->size[1]);
        if (o->has_label_hash) printf(" label=%08x", o->label_hash);
        if (o->nscripts) printf(" scripts=%d", o->nscripts);
        if (o->is_text) printf(" text=\"%s\"", tbuf);
        if (o->buffer_len) printf(" buflen=%u", o->buffer_len);
        printf("%s\n", (o->flags & UG_OF_BUTTON) ? " BUTTON" : "");
        dump_responses(o->resp, o->nresp, &p, "   RESP");
    }
    dump_responses(p.pkg_resp, p.npkg_resp, &p, "PKGRESP");
    for (int i = 0; i < p.ntargets; i++) {
        printf("TARGET %d msg=%08x nguids=%d:", i, p.targets[i].msg, p.targets[i].nguids);
        for (int k = 0; k < p.targets[i].nguids; k++) printf(" %08x", p.targets[i].guids[k]);
        printf("\n");
    }
    for (int i = 0; i < p.ntypes; i++)
        printf("TYPE %d id=%08x size=%u\n", i, p.type_sizes[i][0], p.type_sizes[i][1]);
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
