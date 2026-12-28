/* input_script.c -- see input_script.h. */
#include "input_script.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_err(char *err, size_t n, const char *fmt, const char *tok) {
    if (err && n) snprintf(err, n, fmt, tok ? tok : "");
}

static const char *const TC_NAMES[] = { "steer_l", "steer_r", "gas", "brake", "nos", "handbrake", "camera",
                                        "pause", "shift_up", "shift_down", "enter_race" };

/* Action names of hold/rel/tap: the CB_ACT_* values of controls_bind.h (pinned by input_script_test) and the menu actions. */
static const struct { const char *name; int act; } ACT_NAMES[] = {
    { "throttle", 1 }, { "brake", 2 }, { "steer_left", 3 }, { "steer_right", 4 }, { "handbrake", 5 }, { "nitrous", 6 },
    { "nos", 6 }, { "shift_up", 7 }, { "shift_down", 8 }, { "look_back", 9 }, { "camera", 10 }, { "hud", 11 },
    { "pause", 12 }, { "reset_car", 14 }, { "enter_race", 15 }, { "world_map", 16 }, { "read_sms", 17 },
    { "career_stats", 18 }, { "start", IS_ACT_START }, { "accept", IS_ACT_ACCEPT }, { "back", IS_ACT_BACK },
};

static int parse_long(const char *s, long *v, const char **end) {
    char *e;
    long r;
    if (*s < '0' || *s > '9') return 0;
    r = strtol(s, &e, 10);
    *v = r;
    *end = e;
    return 1;
}

static int parse_float(const char *s, float *v, const char **end) {
    char *e;
    double r = strtod(s, &e);
    if (e == s) return 0;
    *v = (float)r;
    *end = e;
    return 1;
}

static int tc_button(const char *s) {
    unsigned i;
    long v;
    const char *e;
    if (parse_long(s, &v, &e) && !*e) return v < 64 ? (int)v : -1;
    for (i = 0; i < sizeof TC_NAMES / sizeof *TC_NAMES; i++)
        if (strcmp(s, TC_NAMES[i]) == 0) return (int)i;
    return -1;
}

/* Screen names of wait=, in the order the host's SCRIPT screen= table spells them (main.c names the
 * FEM_SCR_* screens; PAUSE is the pause overlay). Stored in first-seen order: a name the host's table
 * does not carry is accepted and simply never latches, so the engine can never crash, and the host
 * refuses to start a run whose script waits on a screen it can never report (unknown_screen). */
const char *const IS_SCREEN_NAMES[IS_SCREEN_COUNT + 1] = {
    "MAIN", "QR_MODE", "QR_TRACK", "QR_OPTIONS", "QR_CAR", "LOADING", "OPTIONS", "PROFILE",
    "CAREER", "GARAGE", "CAREER_LOT", "WORLD_MAP", "SMS", "STATUS", "MAGAZINE", "AWARD", "CRIB", "PAUSE", "DYNO", NULL
};

static int screen_index(const char *name) {
    int i;
    for (i = 0; i < IS_SCREEN_COUNT; i++)
        if (IS_SCREEN_NAMES[i] && strcmp(IS_SCREEN_NAMES[i], name) == 0) return i;
    return -1;
}

void is_screen(InputScript *s, const char *screen_name) {
    int i;
    if (!s || !screen_name) return;
    i = screen_index(screen_name);
    if (i >= 0) s->screens_seen |= 1u << (unsigned)i;
}

int is_screen_seen(const InputScript *s, const char *screen_name) {
    int i;
    if (!s) return 0;
    i = screen_index(screen_name ? screen_name : "");
    return i >= 0 && (s->screens_seen & (1u << (unsigned)i)) != 0;
}

/* Clears a latch. The host calls it when a screen a later gate waits on could only have been
   named by an earlier, unrelated phase of the run - a stale latch would release that gate before
   the reload it is meant to wait for. Unknown names are ignored, like is_screen. */
void unscreen(InputScript *s, const char *screen_name) {
    int i;
    if (!s || !screen_name) return;
    i = screen_index(screen_name);
    if (i >= 0) s->screens_seen &= ~(1u << (unsigned)i);
}

/* 1 once the gate item `gi`'s screen has latched - the frame is checked by the caller, which works
   in script time. Releasing sets the total wait_shift, so the tail resumes on the
   gate's own frame and keeps its relative spacing from there. */
static int gate_latched(const InputScript *s, int gi) {
    return (s->screens_seen & (1u << (unsigned)s->item[gi].a)) != 0;
}

static void gate_release(InputScript *s, int gi, long latch_real_frame) {
    s->gate_release |= 1u << (unsigned)gi;
    /* The stream parked on the frame before the anchor while the screen stayed unseen; the release
       pulls the clock back to the anchor itself, so the stuck frame's commands are NOT re-fired
       (is_events only emits an UP one frame after a DOWN) and the anchor's own command fires one
       last time - a key written on the gate's anchor frame thus rides the wait as a per-frame
       repeat and fires exactly once more on release, which is how a script crosses a transition
       the screen table cannot name. The tail keeps the spacing it was written with, shifted by the
       frames actually waited. */
    /* This difference already includes earlier waits; adding it would count them twice. */
    s->wait_shift = latch_real_frame - s->item[gi].frame;
    if (s->verbose) printf("script: wait %s released at frame %ld (shift %ld)\n",
                           IS_SCREEN_NAMES[s->item[gi].a], s->item[gi].frame, s->wait_shift);
}

/* Scripted frame `frame` as actually read. wait_shift is the total deferral every released gate
 * imposed; the stream reads wait_shift frames behind real time. A closed gate is a ceiling: the
 * moment the (already shifted) clock would pass it, the clock stops ON the gate's own frame and
 * that frame keeps reading - every command up to and including the gate frame has fired once, the
 * gate frame's commands repeat each real frame (main.c calls the engine exactly once per frame,
 * never with a backstep), and the one-frame tap a key command forms lands its UP on the frame
 * after each DOWN, so a key written one frame before a gate repeats as a clean tap per frame and
 * its final UP is the release frame itself. Nothing behind a closed gate arrives early; when the
 * screen latches, the tail resumes on gate frame + 1 with its written spacing. */
static long shift_frame(const InputScript *s, long frame) {
    long out = frame - s->wait_shift;
    int i;
    if (out < 0) out = 0;
    for (i = 0; i < s->n; i++) {              /* gates are frame-ordered: the first holder wins */
        if (s->item[i].kind != IS_WAIT) continue;
        if (s->gate_release & (1u << (unsigned)i)) continue;   /* released gates no longer hold */
        if (out >= s->item[i].frame)
            return s->item[i].frame;          /* stuck ON the gate frame: it repeats */
    }
    return out;
}


/* One token "F:what" (modified in place). */
static int parse_token(InputScript *s, char *tok, char *err, size_t en) {
    IsItem *it;
    long fr;
    const char *p, *e;
    char *val;
    char name[64];
    if (s->n >= IS_MAX_ITEMS) { set_err(err, en, "too many commands (max %d)", "512"); return 0; }
    if (!parse_long(tok, &fr, &p) || *p != ':') { set_err(err, en, "bad command '%s' (expected FRAME:what)", tok); return 0; }
    p++;
    it = &s->item[s->n];
    memset(it, 0, sizeof *it);
    it->frame = fr;
    if (strcmp(p, "quit") == 0) {
        it->kind = IS_QUIT;
    } else {
        val = strchr((char *)p, '=');
        if (!val) { set_err(err, en, "bad command '%s' (missing '=')", tok); return 0; }
        *val++ = 0;
        if (!*val) { set_err(err, en, "empty value in '%s'", tok); return 0; }
        if (strcmp(p, "key") == 0) {
            SDL_Keycode k;
            size_t i;
            snprintf(name, sizeof name, "%s", val);
            k = SDL_GetKeyFromName(name);
            if (k == SDLK_UNKNOWN) {
                for (i = 0; name[i]; i++) if (name[i] == '_') name[i] = ' ';
                k = SDL_GetKeyFromName(name);
            }
            if (k == SDLK_UNKNOWN && strcmp(val, "Comma") == 0) k = SDLK_COMMA;   /* a comma ends a command */
            if (k == SDLK_UNKNOWN) { set_err(err, en, "unknown key name '%s'", val); return 0; }
            it->kind = IS_KEY;
            it->a = (int)k;
            it->scancode = (int)SDL_GetScancodeFromKey(k);
            if (it->scancode == SDL_SCANCODE_UNKNOWN) it->scancode = (int)SDL_GetScancodeFromName(name);
        } else if (strcmp(p, "text") == 0) {
            if (strlen(val) >= SDL_TEXTINPUTEVENT_TEXT_SIZE) { set_err(err, en, "text too long: '%s'", val); return 0; }
            it->kind = IS_TEXT;
            memcpy(it->path, val, strlen(val) + 1);
        } else if (strcmp(p, "pad") == 0) {
            SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(val);
            if (b == SDL_CONTROLLER_BUTTON_INVALID) { set_err(err, en, "unknown pad button '%s'", val); return 0; }
            it->kind = IS_PAD;
            it->a = (int)b;
        } else if (strcmp(p, "click") == 0 || strcmp(p, "move") == 0) {
            if (!parse_float(val, &it->x, &e) || *e != ':' || !parse_float(e + 1, &it->y, &e) || *e) {
                set_err(err, en, "bad click position '%s' (expected X:Y)", val); return 0;
            }
            if (it->x < 0 || it->x > 1 || it->y < 0 || it->y > 1) { set_err(err, en, "click position '%s' out of 0..1", val); return 0; }
            it->kind = p[0] == 'm' ? IS_MOVE : IS_CLICK;
        } else if (strcmp(p, "fdown") == 0) {
            long id;
            if (!parse_long(val, &id, &e) || *e != ':' || !parse_float(e + 1, &it->x, &e) || *e != ':' ||
                !parse_float(e + 1, &it->y, &e) || *e) {
                set_err(err, en, "bad fdown '%s' (expected ID:X:Y)", val); return 0;
            }
            if (it->x < 0 || it->x > 1 || it->y < 0 || it->y > 1) { set_err(err, en, "fdown position '%s' out of 0..1", val); return 0; }
            it->kind = IS_FDOWN;
            it->a = (int)id;
        } else if (strcmp(p, "fup") == 0) {
            long id;
            if (!parse_long(val, &id, &e) || *e) { set_err(err, en, "bad fup id '%s'", val); return 0; }
            it->kind = IS_FUP;
            it->a = (int)id;
        } else if (strcmp(p, "tdown") == 0 || strcmp(p, "tup") == 0) {
            int b = tc_button(val);
            if (b < 0) { set_err(err, en, "unknown touch button '%s'", val); return 0; }
            it->kind = p[1] == 'd' ? IS_TDOWN : IS_TUP;
            it->a = b;
        } else if (strcmp(p, "hold") == 0 || strcmp(p, "rel") == 0 || strcmp(p, "tap") == 0) {
            const char *colon = strchr(val, ':');
            char src[16];
            unsigned i;
            int si = -1, act = -1;
            if (!colon || colon == val || (size_t)(colon - val) >= sizeof src || !colon[1]) {
                set_err(err, en, "bad hold/rel/tap '%s' (expected SRC:ACT)", val); return 0;
            }
            memcpy(src, val, (size_t)(colon - val));
            src[colon - val] = 0;
            if (strcmp(src, "kb") == 0) si = 0;
            else if (strncmp(src, "pad", 3) == 0 && src[3] >= '0' && src[3] <= '4' && !src[4]) si = 1 + (src[3] - '0');
            if (si < 0) { set_err(err, en, "unknown input source '%s' (kb or pad0..pad4)", src); return 0; }
            for (i = 0; i < sizeof ACT_NAMES / sizeof *ACT_NAMES; i++)
                if (strcmp(colon + 1, ACT_NAMES[i].name) == 0) act = ACT_NAMES[i].act;
            if (act < 0) { set_err(err, en, "unknown action '%s'", colon + 1); return 0; }
            it->kind = p[0] == 'h' ? IS_SHOLD : p[0] == 'r' ? IS_SREL : IS_STAP;
            it->a = si;
            it->b = act;
        } else if (strcmp(p, "shot") == 0) {
            if (strlen(val) >= IS_PATH_MAX) { set_err(err, en, "shot path too long: '%s'", val); return 0; }
            it->kind = IS_SHOT;
            snprintf(it->path, sizeof it->path, "%s", val);
        } else if (strcmp(p, "wait") == 0) {
            int si = screen_index(val);
            if (si < 0) { set_err(err, en, "unknown screen name '%s' (wait= expects one of the SCRIPT screen= names)", val); return 0; }
            if (s->n >= IS_GATE_MAX) { set_err(err, en, "too many commands for a wait= gate (max %s)", "32"); return 0; }
            it->kind = IS_WAIT;
            it->a = si;
            
        } else {
            set_err(err, en, "unknown command '%s'", p);
            return 0;
        }
    }
    s->n++;
    return 1;
}

static int parse_text(InputScript *s, char *text, char *err, size_t en) {
    char *p = text;
    int in_comment = 0;
    while (*p) {
        char *tok;
        if (in_comment) { if (*p == '\n') in_comment = 0; p++; continue; }
        if (*p == '#') { in_comment = 1; p++; continue; }
        if (*p == ',' || *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') { p++; continue; }
        tok = p;
        while (*p && *p != ',' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
        if (*p) *p++ = 0;
        if (!parse_token(s, tok, err, en)) return 0;
    }
    return 1;
}

int is_parse(InputScript *s, const char *spec, char *err, size_t n) {
    char *buf;
    int ok;
    memset(s, 0, sizeof *s);
    if (err && n) err[0] = 0;
    if (!spec || !*spec) { set_err(err, n, "empty input script%s", ""); return 0; }
    if (spec[0] == '@') {
        FILE *f = fopen(spec + 1, "rb");
        long len;
        size_t got;
        if (!f) { set_err(err, n, "cannot open script file '%s'", spec + 1); return 0; }
        fseek(f, 0, SEEK_END);
        len = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (len < 0 || len > (1 << 20)) { fclose(f); set_err(err, n, "script file '%s' too large or unreadable", spec + 1); return 0; }
        buf = (char *)malloc((size_t)len + 1);
        if (!buf) { fclose(f); set_err(err, n, "out of memory%s", ""); return 0; }
        got = fread(buf, 1, (size_t)len, f);
        fclose(f);
        buf[got] = 0;
    } else {
        buf = (char *)malloc(strlen(spec) + 1);
        if (!buf) { set_err(err, n, "out of memory%s", ""); return 0; }
        strcpy(buf, spec);
    }
    ok = parse_text(s, buf, err, n);
    free(buf);
    /* A tap releases at its last down position, including interleaved fingers.
       Resolve by frame because scripts need not list commands in time order. */
    if (ok) for (int i = 0; i < s->n; i++) if (s->item[i].kind == IS_FUP) {
        IsItem *up = &s->item[i]; const IsItem *down = NULL;
        for (int j = 0; j < s->n; j++) {
            const IsItem *q = &s->item[j];
            if (q->kind == IS_FDOWN && q->a == up->a &&
                (q->frame < up->frame || (q->frame == up->frame && j < i)) &&
                (!down || q->frame >= down->frame)) down = q;
        }
        if (down) { up->x = down->x; up->y = down->y; }
    }
    if (ok && s->n == 0) { set_err(err, n, "input script has no commands%s", ""); ok = 0; }
    if (!ok) s->n = 0;
    return ok;
}

static int px(float f, int dim) { return (int)(f * (float)dim + 0.5f); }

static int emit(const IsItem *it, int release, SDL_Event *out, int *cnt, int max, int w, int h) {
    SDL_Event e;
    int need = (it->kind == IS_CLICK && !release) ? 2 : 1;
    if (*cnt + need > max) return 0;
    memset(&e, 0, sizeof e);
    switch (it->kind) {
    case IS_KEY:
        e.type = release ? SDL_KEYUP : SDL_KEYDOWN;
        e.key.state = release ? SDL_RELEASED : SDL_PRESSED;
        e.key.keysym.sym = (SDL_Keycode)it->a;
        e.key.keysym.scancode = (SDL_Scancode)it->scancode;
        break;
    case IS_TEXT:
        e.type = SDL_TEXTINPUT;
        memcpy(e.text.text, it->path, strlen(it->path) + 1);
        break;
    case IS_PAD:
        e.type = release ? SDL_CONTROLLERBUTTONUP : SDL_CONTROLLERBUTTONDOWN;
        e.cbutton.which = 0;
        e.cbutton.button = (Uint8)it->a;
        e.cbutton.state = release ? SDL_RELEASED : SDL_PRESSED;
        break;
    case IS_MOVE:
        e.type = SDL_MOUSEMOTION;
        e.motion.x = px(it->x, w);
        e.motion.y = px(it->y, h);
        break;
    case IS_CLICK:
        if (!release) {
            e.type = SDL_MOUSEMOTION;
            e.motion.which = SDL_TOUCH_MOUSEID;
            e.motion.x = px(it->x, w);
            e.motion.y = px(it->y, h);
            out[(*cnt)++] = e;
            memset(&e, 0, sizeof e);
        }
        e.type = release ? SDL_MOUSEBUTTONUP : SDL_MOUSEBUTTONDOWN;
        e.button.which = SDL_TOUCH_MOUSEID;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.state = release ? SDL_RELEASED : SDL_PRESSED;
        e.button.clicks = 1;
        e.button.x = px(it->x, w);
        e.button.y = px(it->y, h);
        break;
    case IS_STAP:
        e.type = SDL_USEREVENT;
        e.user.code = release ? 3 : 2;
        e.user.data1 = (void *)(intptr_t)it->a;
        e.user.data2 = (void *)(intptr_t)it->b;
        break;
    default:
        return 1;
    }
    out[(*cnt)++] = e;
    return 1;
}

/* Scripted frame actually readable at real `frame`, releasing gates whose screens latched. Gate
 * frames are script time (where the script would stand had earlier gates already opened); a gate's
 * release defers the whole tail by the real frames it waited, so the tail resumes on the gate's own
 * frame and keeps its own spacing after it. Iterate: a release can carry the clock onto the next
 * gate's frame at the same real frame, and co-latching gates must release together.
 * READ-ONLY except for gate state: it never emits. */
long is_script_frame(InputScript *s, long frame) {
    long sf;
    int i;
    if (!s) return frame;
    for (;;) {
        long next = shift_frame(s, frame);
        int released = 0;
        for (i = 0; i < s->n; i++)
            if (s->item[i].kind == IS_WAIT && !(s->gate_release & (1u << (unsigned)i)) &&
                next >= s->item[i].frame && gate_latched(s, i)) {
                gate_release(s, i, frame);   /* the real frame the screen was first seen on */
                released = 1;
            }
        if (!released) { sf = next; break; }
    }
    return sf;
}

int is_script_gates_open(const InputScript *s) {
    int i, n = 0;
    for (i = 0; s && i < (int)s->n; i++)
        if (s->item[i].kind == IS_WAIT && !(s->gate_release & (1u << (unsigned)i))) n++;
    return n;
}

int is_events(InputScript *s, long frame, SDL_Event *out, int max, int win_w, int win_h) {
    int cnt = 0;
    int i;
    long sf;
    if (!s || !out || max <= 0) return 0;
    sf = is_script_frame(s, frame);
    /* releases of taps started on the previous frame */
    for (i = 0; i < s->n; i++) {
        const IsItem *it = &s->item[i];
        if (it->kind == IS_WAIT) continue;
        if (it->frame + 1 == sf && (it->kind == IS_KEY || it->kind == IS_PAD || it->kind == IS_CLICK || it->kind == IS_STAP))
            if (!emit(it, 1, out, &cnt, max, win_w, win_h)) return cnt;
    }
    for (i = 0; i < s->n; i++) {
        const IsItem *it = &s->item[i];
        SDL_Event e;
        if (it->kind == IS_WAIT || it->frame != sf) continue;
        switch (it->kind) {
        case IS_KEY: case IS_PAD: case IS_CLICK: case IS_STAP: case IS_MOVE: case IS_TEXT:
            if (!emit(it, 0, out, &cnt, max, win_w, win_h)) return cnt;
            break;
        case IS_FDOWN: case IS_FUP:
            if (cnt >= max) return cnt;
            memset(&e, 0, sizeof e);
            e.type = it->kind == IS_FDOWN ? SDL_FINGERDOWN : SDL_FINGERUP;
            e.tfinger.touchId = 1;
            e.tfinger.fingerId = (SDL_FingerID)it->a;
            e.tfinger.x = it->x;
            e.tfinger.y = it->y;
            e.tfinger.pressure = it->kind == IS_FDOWN ? 1.0f : 0.0f;
            out[cnt++] = e;
            break;
        case IS_SHOLD: case IS_SREL:
            if (cnt >= max) return cnt;
            memset(&e, 0, sizeof e);
            e.type = SDL_USEREVENT;
            e.user.code = it->kind == IS_SHOLD ? 2 : 3;
            e.user.data1 = (void *)(intptr_t)it->a;
            e.user.data2 = (void *)(intptr_t)it->b;
            out[cnt++] = e;
            break;
        case IS_TDOWN: case IS_TUP:
            if (cnt >= max) return cnt;
            memset(&e, 0, sizeof e);
            e.type = SDL_USEREVENT;
            e.user.code = it->kind == IS_TDOWN ? 1 : 0;
            e.user.data1 = (void *)(intptr_t)it->a;
            out[cnt++] = e;
            break;
        default:
            break;
        }
    }
    return cnt;
}

const char *is_shot(const InputScript *s, long frame) {
    int i;
    long sf = is_script_frame((InputScript *)s, frame);
    for (i = 0; s && i < s->n; i++)
        if (s->item[i].kind == IS_SHOT && s->item[i].frame == sf) return s->item[i].path;
    return NULL;
}

int is_quit(const InputScript *s, long frame) {
    int i;
    long sf = is_script_frame((InputScript *)s, frame);
    for (i = 0; s && i < s->n; i++)
        if (s->item[i].kind == IS_QUIT && sf >= s->item[i].frame) return 1;
    return 0;
}
