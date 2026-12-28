#include "outspeech.h"
#include "loader_task.h"
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* Resolve spelling without retaining a directory snapshot. */
static int speech_path_equal(const char *a, const char *b)
{
    while (*a && *b)
        if (tolower((unsigned char)*a++) != tolower((unsigned char)*b++)) return 0;
    return *a == *b;
}

static int speech_resolve_path(const char *path, char *out, size_t cap)
{
    struct stat st;
    size_t used = 0;
    if (!cap || strlen(path) >= cap) return 0;
    const char *p = path;
    if (*p == '/') { out[used++] = '/'; ++p; }
#ifdef _WIN32
    else if (p[0] && p[1] == ':') {
        out[used++] = *p++; out[used++] = *p++;
        if (*p == '/' || *p == '\\') out[used++] = *p++;
    }
#endif
    out[used] = 0;
    while (*p) {
        while (*p == '/') ++p;
        if (!*p) break;
        const char *end = strchr(p, '/');
        size_t n = end ? (size_t)(end - p) : strlen(p);
        if (used && out[used - 1] != '/') { if (used + 1 >= cap) return 0; out[used++] = '/'; }
        if (used + n >= cap || n >= 4096) return 0;
        char component[4096]; memcpy(component, p, n); component[n] = 0;
        memcpy(out + used, component, n + 1);
        if (stat(out, &st)) {
            size_t parent_len = used;
            if (parent_len > 1 && out[parent_len - 1] == '/') --parent_len;
            char saved = out[parent_len]; out[parent_len] = 0;
            DIR *dir = opendir(parent_len ? out : "."); out[parent_len] = saved;
            if (!dir) return 0;
            char best[4096] = {0};
            struct dirent *entry;
            while ((entry = readdir(dir))) {
                if (speech_path_equal(entry->d_name, component) &&
                    (!best[0] || strcmp(entry->d_name, best) < 0)) {
                    size_t m = strlen(entry->d_name);
                    if (m < sizeof best) memcpy(best, entry->d_name, m + 1);
                }
            }
            closedir(dir);
            n = strlen(best);
            if (!n || used + n >= cap) return 0;
            memcpy(out + used, best, n + 1);
        }
        used += n; p = end ? end + 1 : p + strlen(p);
    }
    return used && !stat(out, &st);
}

struct OutSpeech {
    char *root;
    SpeechOutrun *bank;
    WLoaderTask *task;
    unsigned generation, job_generation;
    int kind, attempted, pending, selected;
    unsigned moment, voice;
    uint32_t random_value, requested;
    SpeechOutrun *job_bank;
    Speech *job_clip;
    size_t job_id, selected_id;
    void (*hook)(void *);
    void *hook_data;
};

static int outrun_work(void *data)
{
    OutSpeech *s = data;
    if (s->kind == 1) {
        char path[4096], resolved[4096];
        if (snprintf(path, sizeof path, "%s/SDATA/sdat.viv", s->root) < (int)sizeof path &&
            speech_resolve_path(path, resolved, sizeof resolved))
            s->job_bank = speech_outrun_load_file(resolved);
    } else {
        if (s->hook) s->hook(s->hook_data);
        s->job_clip = speech_outrun_decode(s->bank, s->job_id);
    }
    return 1;
}

OutSpeech *outspeech_create(const char *root)
{
    if (!root) return NULL;
    OutSpeech *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    size_t n = strlen(root) + 1;
    s->root = malloc(n);
    if (!s->root) { free(s); return NULL; }
    memcpy(s->root, root, n);
    return s;
}

void outspeech_set_decode_hook(OutSpeech *s, void (*hook)(void *), void *data)
{
    if (s && !s->task) { s->hook = hook; s->hook_data = data; }
}

void outspeech_request(OutSpeech *s, unsigned moment, unsigned voice, uint32_t random_value, uint32_t now)
{
    if (!s) return;
    ++s->generation;
    s->moment = moment; s->voice = voice; s->random_value = random_value;
    s->requested = now; s->pending = 1; s->selected = 0;
}

void outspeech_cancel(OutSpeech *s)
{
    if (!s) return;
    ++s->generation;
    s->pending = 0;
}

int outspeech_busy(const OutSpeech *s) { return s && s->task != NULL; }

Speech *outspeech_update(OutSpeech *s, uint32_t now, int enabled)
{
    if (!s) return NULL;
    Speech *ready = NULL;
    int result;
    if (s->task && world_loader_task_take(&s->task, &result)) {
        if (s->kind == 1) {
            s->bank = s->job_bank;
            s->attempted = 1;
            s->job_bank = NULL;
        } else {
            if (s->job_generation == s->generation && enabled &&
                (uint32_t)(now - s->requested) <= 1500u)
                ready = s->job_clip;
            else speech_destroy(s->job_clip);
            s->job_clip = NULL;
        }
        s->kind = 0;
    }
    if (!enabled) return ready;
    if (s->pending && (uint32_t)(now - s->requested) > 1500u) s->pending = 0;
    if (!s->task && !s->bank && !s->attempted) {
        s->kind = 1; s->job_generation = s->generation;
        if (!world_loader_task_start_sized(&s->task, outrun_work, s, "speech index", 256u << 10)) s->kind = 0;
    } else if (!s->task && s->bank && s->pending) {
        if (!s->selected) {
            s->selected = speech_outrun_select_id(s->bank, s->moment, s->voice,
                                                   s->random_value, &s->selected_id);
            if (!s->selected) s->pending = 0;
        }
        if (s->pending) {
            s->kind = 2; s->job_id = s->selected_id; s->job_generation = s->generation;
            if (world_loader_task_start_sized(&s->task, outrun_work, s, "speech decode", 256u << 10)) s->pending = 0;
            else s->kind = 0;
        }
    }
    return ready;
}

void outspeech_destroy(OutSpeech *s)
{
    if (!s) return;
    world_loader_task_cancel(&s->task);
    speech_outrun_destroy(s->job_bank);
    speech_destroy(s->job_clip);
    speech_outrun_destroy(s->bank);
    free(s->root);
    free(s);
}
