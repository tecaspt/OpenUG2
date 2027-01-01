#include "fe_lan.h"
#include "fe_menu.h"
#include "race.h"
#include "lan_event.h"
#include "lan_room.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define OPEN_SLOT 0x0f636a00u
static int find(const FeLan *f, uint32_t name) { return ug_scene_find_name(&f->scr->scene, name); }
static int numbered(const FeLan *f, const char *pattern, int number) {
    char name[32]; snprintf(name, sizeof name, pattern, number); return find(f, ug_hash_upper(name));
}
static void script(FeLan *f, int node, const char *name) { if (node >= 0) ug_scene_start_script(&f->scr->scene, node, ug_hash_upper(name)); }
static void text(FeLan *f, uint32_t node, const char *value) { int n = find(f, node); if (n >= 0) f->scr->scene.nodes[n].text_override = value; }
static void hide(FeLan *f, int node, int hidden) { if (node >= 0) f->scr->scene.nodes[node].app_hidden = hidden; }
static const char *word(const FeLan *f, uint32_t key, const char *otherwise) { return gv_text(f->scr->assets, key, otherwise); }

/* The list's five columns. The authored names count on from a second base after the ninth row. */
static uint32_t cell(int column, int row) {
    static const uint32_t base[5][2] = {{0x59931102u, 0x8bf53172u}, {0x5af8583fu, 0xba03604fu}, {0xcc1c741du, 0x4faaf7edu},
                                        {0x54d8b82eu, 0xefefbe1eu}, {0x50811d6bu, 0x60a4cafbu}};
    if (row >= 9) return base[column][1] + (uint32_t)(row - 9);
    return base[column][0] + (uint32_t)row;
}
static const struct { uint32_t box, glow, label; float x; } button[4] = {         /* dispatch 0x4fceec: join, create, refresh, filter */
    {0x69ba0835u, 0xe0af7b8du, 0x626eb826u, -234}, {0x69ba0836u, 0xe0af7b8eu, 0xd4d9d042u, -130},
    {0x69ba0837u, 0xe0af7b8fu, 0x14b76941u, -26}, {0x69ba0838u, 0xe0af7b90u, 0x68cf7b18u, 78}};
enum { B_CREATE, B_JOIN, B_REFRESH, B_FILTER, B_USED = B_FILTER + 1 };

static const GcEvent *event_of(const FeLan *f, uint32_t id) {
    for (int k = 0; f->cat && k < f->cat->nev; k++) if ((uint32_t)f->cat->ev[k].id == id) return &f->cat->ev[k];
    return NULL;
}
/* Original 0x4a0b80 cycles the seven actual modes; there is no Any entry. */
static const int filter_modes[] = {N2_RACE_CIRCUIT,N2_RACE_SPRINT,N2_RACE_DRAG,N2_RACE_DRIFT,N2_RACE_STREETX,N2_RACE_URL,LAN_RACE_OUTRUN};
static const uint32_t filter_keys[] = {0x93fdee74u,0xdcb9f861u,0x35102edfu,0xd7162cfau,0x30da61e1u,0x75f903f4u,0x613d3106u};
static int breaker_enabled(int mode) { return mode!=3 && mode!=4; }
int fln_filter_match(const FeLan *f, const LanGame *g, const FlnFilter *filter) {
    const GcEvent *e=event_of(f,g->race.event);
    return filter->mode>=0 && filter->mode<7 && e && (g->race.kind==LAN_RACE_OUTRUN?LAN_RACE_OUTRUN:e->kind)==filter_modes[filter->mode] &&
        g->restrictions==filter->restrictions && g->collision==filter->collision &&
        (!breaker_enabled(filter->mode) || g->breaker==filter->breaker);
}
int fln_filter_input(FeLan *f, int in) {
    if(in==FLN_IN_BACK){f->filter_open=0;return FLN_FILTER_DONE;}
    if(in==FLN_IN_UP && f->filter_row>0)f->filter_row--;
    if(in==FLN_IN_DOWN && f->filter_row<4)f->filter_row++;
    if(f->filter_row==2 && !breaker_enabled(f->pending_filter.mode))f->filter_row=in==FLN_IN_UP?1:3;
    if(in==FLN_IN_ACCEPT && f->filter_row==4){
        f->filter=f->pending_filter;f->filtered=1;f->filter_open=0;f->row=0;return FLN_FILTER_DONE;
    }
    if(in==FLN_IN_LEFT || in==FLN_IN_RIGHT){
        if(!f->filter_row)f->pending_filter.mode=(f->pending_filter.mode+(in==FLN_IN_LEFT?6:1))%7;
        else if(f->filter_row==1)f->pending_filter.restrictions=!f->pending_filter.restrictions;
        else if(f->filter_row==2)f->pending_filter.breaker=!f->pending_filter.breaker;
        else if(f->filter_row==3)f->pending_filter.collision=!f->pending_filter.collision;
        if(!breaker_enabled(f->pending_filter.mode))f->pending_filter.breaker=0;
    }
    return FLN_NONE;
}
static void sync_filter(FeLan *f, float ms) {
    GvListRow rows[5];FlnFilter *v=&f->pending_filter;
    rows[0]=(GvListRow){.label=word(f,0xfd81b9f7u,"Game Mode"),.value=word(f,filter_keys[v->mode],""),.enabled=1};
    rows[1]=(GvListRow){.label=word(f,0x96a1e80fu,"Car Performance Restrictions"),.value=word(f,v->restrictions?0xfabfc6dcu:0xfac4999eu,v->restrictions?"Evenly Matched":"None"),.enabled=1};
    rows[2]=(GvListRow){.label=word(f,0xb82a976eu,"Race Breaker"),.value=word(f,v->breaker?0xf770u:0x61cu,v->breaker?"Yes":"No"),.enabled=breaker_enabled(v->mode)};
    rows[3]=(GvListRow){.label=word(f,0x7712e575u,"Collision Detection"),.value=word(f,v->collision?0xf770u:0x61cu,v->collision?"Yes":"No"),.enabled=1};
    rows[4]=(GvListRow){.label=word(f,0xb18a5de4u,"Apply Filter"),.value=NULL,.enabled=1};
    gv_list_sync_rows(&f->filter_list,rows,5,f->filter_row,ms);
}
static const char *mode_name(const FeLan *f, const GcEvent *e) {                   /* 0x4d148b */
    static const uint32_t key[] = {0, 0x93fdee74u, 0xdcb9f861u, 0x35102edfu, 0xd7162cfau, 0x30da61e1u, 0x75f903f4u};
    static const int kind[] = {-1, N2_RACE_CIRCUIT, N2_RACE_SPRINT, N2_RACE_DRAG, N2_RACE_DRIFT, N2_RACE_STREETX, N2_RACE_URL};
    for (int k = 1; e && k < 7; k++) if (kind[k] == e->kind) return word(f, key[k], "");
    if(e && e->id>=4091 && e->id<=4094)return word(f,0x613d3106u,"Outrun");
    return "";
}
static const char *course_name(FeLan *f, const GcEvent *e) {
    if (!e) return "???";
    for (int k = 0; k < f->known; k++) if (f->known_event[k] == (uint32_t)e->id) return word(f, f->known_name[k], "???");
    if (f->known == LAN_FOUND) f->known = 0;
    f->known_event[f->known] = (uint32_t)e->id; f->known_name[f->known] = fet_event_name(f->cat, f->scr->assets, e, NULL);
    return word(f, f->known_name[f->known++], "???");
}


int fln_bind(FeLan *f, GvScreen *s, int room) {
    int missing = 0;
    for(int k=0;k<FLN_ROWS;k++)f->shown_lock[k]=-1;
    f->scr = s; f->in_room = room; f->shown_row = f->shown_button = f->shown_slot = f->shown_games = -1; f->action = -1;
    if(f->filter_open)return gv_list_bind_rows(&f->filter_list,s);
    if (room) {
        for (int k = 0; k < FLN_SLOTS; k++) {
            f->light[k] = -1;
            missing |= numbered(f, "Ready_Indicator_%d", k + 1) < 0 || numbered(f, "STATUS_%d", k + 1) < 0 || find(f, 0xbd1c275cu + (uint32_t)k) < 0;
        }
        missing |= find(f, 0xba9ba7e3u) < 0 || find(f, 0xa6f52ee0u) < 0;
        f->countdown[0] = 0;
        f->slot = 0;
    } else {
        for (int k = 0; k < FLN_ROWS; k++) {
            missing |= numbered(f, "High_Light_%d", k + 1) < 0;
            for (int c = 0; c < 5; c++) missing |= find(f, cell(c, k)) < 0;
        }
        for (int k = 0; k < 4; k++) missing |= find(f, button[k].label) < 0;
        f->button = B_CREATE; f->row = 0;
    }
    if (missing) snprintf(s->status, sizeof s->status, "%s: authored network rows unavailable", s->name);
    return !missing;
}
static void row_light(FeLan *f, int row, int on) {
    const char *name = on ? "Highlight" : "UnHighlight";
    script(f, numbered(f, "High_Light_%d", row + 1), name);
    for (int c = 0; c < 5; c++) script(f, find(f, cell(c, row)), name);
}
static void sync_list(FeLan *f) {
    LanGame old = f->row < f->games ? f->game[f->row] : (LanGame){0};
    int players = 0;
    LanGame found[LAN_FOUND];int total=lan_games(f->net,found,LAN_FOUND);f->games=0;
    for(int k=0;k<total;k++)if(!f->filtered || fln_filter_match(f,&found[k],&f->filter))f->game[f->games++]=found[k];
    for (int k = 0; k < f->games; k++) { players += f->game[k].players; if (old.id && lan_same_room(&f->game[k],&old)) f->row = k; }
    if (f->row >= f->games) f->row = f->games ? f->games - 1 : 0;
    for (int k = 0; k < FLN_ROWS; k++) {
        const LanGame *g = k < f->games ? &f->game[k] : NULL;
        const GcEvent *e = g ? event_of(f, g->race.event) : NULL;
        if (g) {
            size_t n = sizeof g->name < sizeof *f->cell[k] ? sizeof g->name : sizeof *f->cell[k];
            memcpy(f->cell[k][0], g->name, n);
            f->cell[k][0][n - 1] = 0;
        } else f->cell[k][0][0] = 0;
        if (g) snprintf(f->cell[k][1], sizeof *f->cell[k], "%d/%d", g->players, lan_capacity(g->race.event,g->race.kind)); else f->cell[k][1][0] = 0;
        if (!g) f->cell[k][2][0] = 0;
        else if (g->ms < 999) snprintf(f->cell[k][2], sizeof *f->cell[k], "%dms", g->ms);
        else snprintf(f->cell[k][2], sizeof *f->cell[k], "???");                   /* 0x4d1567 */
        text(f, cell(0, k), f->cell[k][0]); text(f, cell(1, k), g ? mode_name(f, e) : "");
        text(f, cell(2, k), f->cell[k][1]); text(f, cell(3, k), g ? course_name(f, e) : ""); text(f, cell(4, k), f->cell[k][2]);
        int lock=g?(g->locked?2:1):0,icon=numbered(f,"Lock_Icon_%d",k+1);
        hide(f,icon,!g);
        if(f->shown_lock[k]!=lock){script(f,icon,g && g->locked?"locked":"unlocked");f->shown_lock[k]=lock;}
        if (f->shown_games != f->games) {
            hide(f, numbered(f, "U2_mini_icon_%d", k + 1), !g);
        }
    }
    snprintf(f->count[0], sizeof *f->count, "%d", players); snprintf(f->count[1], sizeof *f->count, "%d", f->games);
    text(f, 0x04059a9cu, f->count[0]); text(f, 0x154d771cu, f->count[1]);
    text(f, 0x42adb44cu, word(f, 0xe50258b1u, "LAN Lobby"));                       /* 0x4f12c6 */
    static const uint32_t unused[] = {0x444969feu, 0x444969fdu, 0x3fbb7a4eu, 0x688a1551u, 0xecd9afd7u, 0xecd9afd8u};
    for (int k = 0; k < 6; k++) hide(f, find(f, unused[k]), 1);                    /* the list never needs to scroll */
    if (!f->scr->enter_done && f->scr->time_ms < 320) return;                      /* the rows' own fade-in runs first */
    int row = f->games ? f->row : -2;
    if (row != f->shown_row) {
        if (f->shown_row == -1) for (int k = 0; k < FLN_ROWS; k++) row_light(f, k, 0);
        else if (f->shown_row >= 0) row_light(f, f->shown_row, 0);
        if (row >= 0) row_light(f, row, 1);
        f->shown_row = row;
    }
    if (f->button != f->shown_button) for (int k = 0; k < 4; k++) {
        script(f, find(f, button[k].label), k == f->button ? "Highlight" : k >= B_USED ? "GreyedOut" : "UnHighlight");
        hide(f, find(f, button[k].glow), k != f->button);
    }
    f->shown_button = f->button; f->shown_games = f->games;
}

int fln_mode_available(int kind, int downhill) {
    return lan_event_supported(kind,downhill);
}
int fln_event(const FeLan *f) {
    return lan_event_index(f->cat,lan_race(f->net));
}
static int people(const FeLan *f, int *all_ready) {
    int n = 0; *all_ready = 1;
    for (int k = 0; k < LAN_PLAYERS; k++) { const LanPlayer *p = lan_player(f->net, k); if (p) { n++; *all_ready &= p->ready || k == 0; } }
    return n;
}
int fln_can_edit(const FeLan *f) { return lan_is_host(f->net) && lan_state(f->net) == LAN_LOBBY && lan_start_in(f->net, -1) < 0; }
int fln_can_start(const FeLan *f) { int ready; return lan_is_host(f->net) && lan_state(f->net) == LAN_LOBBY && fln_event(f)>=0 && people(f, &ready) >= 2 && lan_start_in(f->net, -1) < 0; }
/* The room lists the players without gaps, the host first. */
static const LanPlayer *listed(const FeLan *f, int row) {
    for (int k = 0; k < LAN_PLAYERS; k++) { const LanPlayer *p = lan_player(f->net, k); if (p && !row--) return p; }
    return NULL;
}
/* Four equal rows, eight bytes each. The two screens show every digit in
 * the same order. GenericDialog_LARGE has room for six lines. */
int fln_pin_text(char *dst,size_t cap,const unsigned char pin[32],int host) {
    static const char digits[]="0123456789ABCDEF";
    if(!dst || !cap || !pin)return 0;
    char rows[80];size_t at=0;
    for(int k=0;k<32;k++) {
        if(!(k%8))rows[at++]='^';
        else if(!(k%2))rows[at++]=' ';
        rows[at++]=digits[pin[k]>>4];rows[at++]=digits[pin[k]&15];
    }
    int n=snprintf(dst,cap,"%s%.*s^%s",host?"Room fingerprint":"Check the host's screen",
                   (int)at,rows,host?"Show all four lines to guests.":"Do all four lines match?");
    if(n<0 || (size_t)n>=cap){dst[0]=0;return 0;}
    return 1;
}
void fln_sheet(GdSpec *spec, int ask, uint32_t key, const char *message) {
    gd_spec(spec, ask==4 || ask==FLN_ROOM_OPTIONS ? GD_DELETE_PROFILE : GD_DEFAULTS, NULL);
    if(ask==FLN_ROOM_OPTIONS) {
        spec->message_key=0;spec->message=message;
        spec->label_key[0]=0;spec->label[0]="Change Event";
        spec->label_key[1]=0;spec->label[1]="Room Fingerprint";
        spec->label_key[2]=0x541389e5u;spec->label[2]="Cancel";spec->initial_focus=2;return;
    }
    if(ask==4){
        spec->message_key=key;spec->message=message;
        spec->label_key[0]=0x35aaa91cu;spec->label[0]="Kick Player";
        spec->label_key[1]=0x69b36b15u;spec->label[1]="Send Private Message";
        spec->label_key[2]=0x541389e5u;spec->label[2]="Cancel";spec->initial_focus=2;return;
    }
    spec->package = "GenericDialog_LARGE.fng"; spec->frame = gd_frame_by_package(spec->package);
    spec->message_key = key; spec->message = message;
    spec->label_key[0] = ask == 4 ? 0x35aaa91cu : 0x639u; /* Host Options 0x4d2ba0–0x4d2f67 */
    spec->label[0] = ask == 4 ? "Kick Player" : ask == 5 ? "Change Event" : "OK";
    if (ask == 5) spec->label_key[0] = 0; /* port choice: no traced original edit control */
    if (ask == 2 || ask == 4 || ask == 5) { spec->label_key[1] = 0x541389e5u; spec->label[1] = "Cancel"; spec->initial_focus = 1; }
    else if(ask==FLN_COMPARE_PIN) {
        spec->single=0;spec->label_key[0]=0;spec->label[0]="Match";
        spec->label_key[1]=0x541389e5u;spec->label[1]="Cancel";spec->initial_focus=1;
    } else spec->single = 1;
}
uint32_t fln_notice_key(int why) {
    return why == LAN_WHY_KICKED ? 0x7d162708u : why == LAN_WHY_TOO_FEW ? 0xd616e55au : 0;
}
void fln_countdown(FeLan *f) {
    double left = lan_start_in(f->net, -1);
    f->countdown[0] = 0;
    if (left < 0) return;
    /* Original 0x4e59d0 formats 0x9b8c9d7a with the seconds, on 0xa6f52ee0.
     * Only the integer conversion is accepted from a language file. */
    const char *format = f->scr ? word(f, 0x9b8c9d7au, "Race Countdown:  %d") : "Race Countdown:  %d";
    const char *at = strstr(format, "%d");
    if (at && !memchr(format, '%', (size_t)(at - format)) && !strchr(at + 2, '%'))
        snprintf(f->countdown, sizeof f->countdown, "%.*s%d%s", (int)(at - format), format, (int)ceil(left), at + 2);
    else snprintf(f->countdown, sizeof f->countdown, "Race Countdown:  %d", (int)ceil(left));
}
/* Four rendered lines (0x4d2ae0, 0x4bc060), using the authored font and width.
 * Text is copied as glyph data; frontend markup characters are displayed as '?'. */
void fln_chat_text(FeLan *f) {
    enum { WIDTH=LAN_CHAT+LAN_NAME+80, LINES=LAN_CHAT_HISTORY*8 };
    char lines[LINES][WIDTH];int count=0;
    int node=f->scr?find(f,0x4162454cu):-1;
    const UgNode *n=node>=0?&f->scr->scene.nodes[node]:NULL;
    const UgFace *face=n?n->face:NULL;
    float scale=n?fabsf(n->props.w[UG_P_SIZE]):1;
    float width=n && n->obj->max_width>0?(float)n->obj->max_width*scale:0;
    if(width<=0 && n){int arrow=find(f,0x70bae7fcu);if(arrow>=0)width=f->scr->scene.nodes[arrow].we-n->we;}
    for(int k=0;k<lan_chat_count(f->net);k++){
        const LanChat *line=lan_chat_line(f->net,k);char message[WIDTH];
        const char *private_text=line->target>=0?(f->scr?word(f,0xda2b33afu,"[Private message]"):"[Private message]"):"";
        snprintf(message,sizeof message,"%s%s%s> %s",line->target>=0?private_text:"",line->target>=0?" ":"",line->name,line->text);
        for(int j=0;message[j];j++)if(message[j]=='^' || message[j]=='$' || message[j]=='~')message[j]='?';
        const char *from=message;
        while(*from && count<LINES){
            const char *end=from,*space=NULL;float pen=0;unsigned prev=0;
            while(*end){
                const char *next=end;unsigned ch=ug_utf8_next(&next);
                const UgFGlyph *g=face?ug_face_glyph(face,ch):NULL;
                float advance=g?(g->adv+ug_face_kern(face,g,prev))*scale:0;
                if(next-from>=WIDTH || (end>from && width>0 && pen+advance>width))break;
                if(ch==' ')space=end;
                pen+=advance;prev=ch;end=next;
            }
            if(*end && space && space>from)end=space;
            if(end==from)end=from+1;
            size_t len=(size_t)(end-from);memcpy(lines[count],from,len);lines[count++][len]=0;
            from=end;while(*from==' ')from++;
        }
    }
    int max=count>4?count-4:0;if(f->chat_scroll>max)f->chat_scroll=max;
    int first=max-f->chat_scroll;size_t used=0;f->chat_text[0]=0;
    for(int k=first;k<count && k<first+4;k++){
        int wrote=snprintf(f->chat_text+used,sizeof f->chat_text-used,"%s%s",k==first?"":"\n",lines[k]);
        if(wrote<0 || (size_t)wrote>=sizeof f->chat_text-used)break;
        used+=(size_t)wrote;
    }
}
static void sync_room(FeLan *f) {
    const LanRace *race = lan_race(f->net); int index = fln_event(f), ready;
    const GcEvent *e = index >= 0 ? &f->cat->ev[index] : NULL;
    int count = people(f, &ready), most = lan_capacity(race->event,race->kind);
    const LanPlayer *me = lan_player(f->net, lan_slot(f->net));
    int settled = f->scr->enter_done || f->scr->time_ms >= 320;
    for (int k = 0; k < FLN_SLOTS; k++) {
        const LanPlayer *p = listed(f, k);
        text(f, 0xbd1c275cu + (uint32_t)k, p ? p->name : k < most ? word(f, OPEN_SLOT, "OPEN SLOT") : "");
        int light = !p ? 0 : p->ready || !k ? 2 : 1;                               /* the host counts as ready (0x4d1f80) */
        if (settled && light != f->light[k]) {
            script(f, numbered(f, "Ready_Indicator_%d", k + 1), light == 2 ? "Ready" : light ? "Not Ready" : "Hide");
            script(f, numbered(f, "STATUS_%d", k + 1), "HIDE");                    /* player options are opened through the host's kick sheet */
            f->light[k] = light;
        }
    }
    if (f->slot > count+1) f->slot = count+1;
    int host = lan_is_host(f->net);
    text(f, 0xba9ba7e3u, host ? word(f, 0x9a9f1336u, "Start Race") : me && me->ready ? word(f, 0xbbf1f488u, "Cancel Ready") : word(f, 0xfc00d963u, "Ready"));
    fln_chat_text(f);text(f,0x4162454cu,f->chat_text);
    text(f,0x759898cbu,word(f,0x7d485221u,"Chat Here"));
    script(f,find(f,0x759898cbu),f->slot==count+1?"Highlight":"UnHighlight");
    int previous = f->countdown[0] != 0;
    fln_countdown(f); text(f, 0xa6f52ee0u, f->countdown);
    int timer = find(f, 0xa6f52ee0u);
    /* 0x49f25f calls 0x50ca50: clear the authored invisible flag as well as our own hide.
     * Only the screen's owned parse is writable (attached fixture packages can be const). */
    if (f->countdown[0] && timer >= 0 && f->scr->own_pkg) for (int k = 0; k < f->scr->pkg.nobj; k++)
        if (&f->scr->pkg.obj[k] == f->scr->scene.nodes[timer].obj) f->scr->pkg.obj[k].flags &= ~UG_OF_INVISIBLE;
    hide(f, timer, !f->countdown[0]);
    if (f->countdown[0] && (!previous || f->shown_slot < 0)) script(f, timer, "Flash"); /* 0x49f240, 0x4e59c9 */
    static const uint32_t chat[] = {0x70bae7fdu, 0x70bae7fcu, 0x86e5b46du, 0x94fb9350u, 0xc6f77116u, 0xc6f77117u};
    for (int k = 0; k < 6; k++) hide(f, find(f, chat[k]), k>=2);
    const LanPlayer *p = f->slot && f->slot<=count ? listed(f, f->slot - 1) : NULL;                  /* the button shows the event only (0x4bbc6b) */
    snprintf(f->laps, sizeof f->laps, "%d", race && race->laps ? race->laps : 1);
    text(f, 0x566bf78au, course_name(f, e)); text(f, 0x566bf78bu, e && e->circuit ? f->laps : "1");
    text(f, 0x8039c059u, race && race->reverse ? word(f, 0x22f254afu, "Reverse") : word(f, 0x9e4c4648u, "Forward"));
    /* 0x4a2a18..0x4a2ac7 supplies the points/time presentation. Its
     * game-info node names are absent from PC_OL_GameRoom: reuse that package's
     * Laps and Direction rows (0x4e4676..0x4e4703), restoring them on edits. */
    int outrun=race->kind==LAN_RACE_OUTRUN;
    text(f,0x34d3579bu,word(f,outrun?0x81caa8e6u:0xa1f4476eu,outrun?"Number of Points to Win":"Laps"));
    text(f,0x5f47bcdbu,word(f,outrun?0xfe407a18u:0xa88ffeb4u,outrun?"Time Limit":"Track Direction"));
    if(outrun){
        snprintf(f->outrun_points,sizeof f->outrun_points,"%u",race->target);
        snprintf(f->outrun_time,sizeof f->outrun_time,"%u %s",race->minutes,word(f,0x542110c3u,"minutes"));
        text(f,0x566bf78bu,race->target?f->outrun_points:word(f,0x2f8344eau,"Unlimited"));
        text(f,0x8039c059u,race->minutes?f->outrun_time:word(f,0x53b157fcu,"None"));
    }
    char key[32]; snprintf(key, sizeof key, "CAR_NAME_%s", p ? p->car : "");          /* 0x5120b0 */
    text(f, 0xb26c37aeu, p ? word(f, ug_hash_upper(key), p->car) : "");
    text(f, 0x72979984u, p ? word(f, 0x7f2f7ad6u, "N/A") : "");                    /* no ranking class on a local network (0x4bbf33) */
    static const uint32_t none[] = {0x5e9f4683u, 0xcc878e5bu};                     /* challenge: compares the cars' ratings, not done */
    for (int k = 0; k < 2; k++) hide(f, find(f, none[k]), 1);
    hide(f, find(f, 0x5ed53566u), 1);                                              /* the invitation text of online private rooms */
    if (!settled) return;
    if (f->shown_slot < 0) script(f, find(f, 0x84ccbb46u), "Show");                 /* the details (0x4bbc4e) */
    int action = host && !fln_can_start(f) ? 0 : f->slot == 0 ? 2 : 1;
    if (action != f->action) {
        script(f, find(f, 0xba9ba7e3u), !action ? "GreyedOut" : action == 2 ? "Highlight" : "UnHighlight");
        script(f, find(f, 0xb1000cc7u), action == 2 ? "Highlight" : "UnHighlight");
        f->action = action;
    }
    if (f->slot != f->shown_slot) for (int k = 0; k < 3; k++)                       /* always the best state here (0x4bbf56) */
        script(f, numbered(f, "Ping_Circle_%d", k + 1), f->slot ? "GoodConnection" : "Off");
    if (f->slot != f->shown_slot) for (int k = 0; k < FLN_SLOTS; k++) {
        const char *name = k + 1 == f->slot ? "Highlight" : "UnHighlight";
        script(f, numbered(f, "High_Light_%d", k + 1), name); script(f, find(f, 0xbd1c275cu + (uint32_t)k), name);
    }
    f->shown_slot = f->slot;
}
void fln_sync(FeLan *f, float ms) {
    if (!f->net || !f->scr || !f->scr->loaded) return;
    if(f->filter_open)sync_filter(f, ms);else if (f->in_room) sync_room(f); else sync_list(f);
    ug_scene_relayout(&f->scr->scene);
}

int fln_input(FeLan *f, int in) {
    if(f->filter_open)return fln_filter_input(f,in);
    if (in == FLN_IN_BACK) {
        const LanPlayer *me = f->in_room ? lan_player(f->net, lan_slot(f->net)) : NULL;
        return me && me->ready && !lan_is_host(f->net) ? FLN_NONE : FLN_BACK;      /* cancel ready first (0x4e5557) */
    }
    if (f->in_room) {
        int ready, count = people(f, &ready), move = in == FLN_IN_UP ? -1 : in == FLN_IN_DOWN ? 1 : 0;
        if (f->slot + move >= 0 && f->slot + move <= count+1) f->slot += move;
        if(f->slot==count+1){
            if(in==FLN_IN_LEFT && f->chat_scroll<LAN_CHAT_HISTORY*8)f->chat_scroll++;
            if(in==FLN_IN_RIGHT && f->chat_scroll>0)f->chat_scroll--;
            if(in==FLN_IN_ACCEPT && lan_state(f->net)==LAN_LOBBY)return FLN_CHAT;
        }
        if (in != FLN_IN_ACCEPT) return FLN_NONE;
        if (f->slot && f->slot<=count) {
            if (f->slot == 1 && fln_can_edit(f)) return FLN_EDIT;
            const LanPlayer *selected = listed(f, f->slot - 1);
            f->kick_id = 0;
            if(selected && selected!=lan_player(f->net,lan_slot(f->net)) && lan_state(f->net)==LAN_LOBBY){
                for(int k=0;k<LAN_PLAYERS;k++)if(selected==lan_player(f->net,k))f->private_slot=k;
                f->private_roster=lan_roster(f->net);
                if(!lan_is_host(f->net))return FLN_PRIVATE;
            }
            if (lan_is_host(f->net) && lan_state(f->net) == LAN_LOBBY) for (int k = 1; k < LAN_PLAYERS; k++)
                if (selected && selected == lan_player(f->net, k)) {
                    f->kick_slot = k; f->kick_id = lan_player_id(f->net, k);
                    snprintf(f->kick_name, sizeof f->kick_name, "%s", selected->name); return FLN_KICK; /* 0x4e5386, 0x4d2ba0 */
                }
            return FLN_NONE;
        }
        if(f->slot)return FLN_NONE;
        if (lan_is_host(f->net)) return fln_can_start(f) ? FLN_START : FLN_NONE;
        const LanPlayer *me = lan_player(f->net, lan_slot(f->net));
        if (me && lan_state(f->net) == LAN_LOBBY && (me->ready || fln_event(f)>=0)) lan_set_ready(f->net, !me->ready);
        return FLN_NONE;
    }
    if (in == FLN_IN_LEFT && f->button > 0) f->button--;
    if (in == FLN_IN_RIGHT && f->button < B_USED - 1) f->button++;
    if ((in == FLN_IN_UP || in == FLN_IN_DOWN) && f->games) {                      /* choosing a game leads to joining it */
        if (f->button == B_JOIN) f->row += in == FLN_IN_UP ? f->row > 0 ? -1 : 0 : f->row < f->games - 1;
        f->button = B_JOIN;
    }
    if (in != FLN_IN_ACCEPT) return FLN_NONE;
    if(f->button==B_FILTER){
        f->pending_filter=f->filtered?f->filter:(FlnFilter){.collision=1};
        f->filter_row=0;f->filter_open=1;return FLN_FILTER;
    }
    if (f->button == B_CREATE) return FLN_CREATE;
    if (f->button == B_REFRESH) { lan_search(f->net, LAN_PORT); return FLN_NONE; }
    return f->games && f->game[f->row].open && lan_event_index(f->cat,&f->game[f->row].race)>=0 ? FLN_JOIN : FLN_NONE; /* 0x4f1629 */
}
int fln_tap(FeLan *f, float x, float y) {
    if(f->filter_open){
        for(int k=0;k<5;k++){
            float top=gl_row_top(&f->filter_list.anchors,k);
            if(y>=top-12 && y<=top+28){
                if(k==2 && !breaker_enabled(f->pending_filter.mode))return 0;
                f->filter_row=k;return k==4?FLN_IN_ACCEPT:x<gl_data_cx(&f->filter_list.anchors)?FLN_IN_LEFT:FLN_IN_RIGHT;
            }
        }
        return 0;
    }
    if (f->in_room) {
        int ready, count = people(f, &ready);
        if(f->scr){
            for(int k=0;k<2;k++){
                int at=find(f,k?0x70bae7fdu:0x70bae7fcu);
                if(at>=0){const UgNode *n=&f->scr->scene.nodes[at];
                    if(fabsf(x-n->we)<=fabsf(n->props.w[UG_P_SIZE])*.5f && fabsf(y-n->wf)<=fabsf(n->props.w[UG_P_SIZE+1])*.5f){
                        f->slot=count+1;if(k && f->chat_scroll>0)f->chat_scroll--;else if(!k)f->chat_scroll++;return 0;
                    }
                }
            }
            int entry=find(f,0x759898cbu);
            if(entry>=0){const UgNode *n=&f->scr->scene.nodes[entry];
                float height=n->face?(float)n->face->line_height*fabsf(n->props.w[UG_P_SIZE]):0;
                int arrow=find(f,0x70bae7fdu);float right=arrow>=0?f->scr->scene.nodes[arrow].we:n->we;
                if(x>=n->we && x<=right && y>=n->wf && y<=n->wf+height){f->slot=count+1;return FLN_IN_ACCEPT;}
            }
        }
        if (fabsf(y + 158) <= 23 && fabsf(x + 147) <= 152) { f->slot = 0; return FLN_IN_ACCEPT; }
        for (int k = 0; k < count; k++) if (fabsf(y - (30.f*(float)k - 95)) <= 15 && fabsf(x + 142) <= 140) { int again = f->slot == k + 1; f->slot = k + 1; return again ? FLN_IN_ACCEPT : 0; }
        return 0;
    }
    if (fabsf(y + 162) <= 14) for (int k = 0; k < B_USED; k++) if (fabsf(x - button[k].x) <= 51) { f->button = k; return FLN_IN_ACCEPT; }
    for (int k = 0; k < f->games; k++) if (fabsf(y - (19.f*(float)k - 99)) <= 9.5f && fabsf(x) <= 275) {
        int again = f->button == B_JOIN && f->row == k;
        f->row = k; f->button = B_JOIN;
        return again ? FLN_IN_ACCEPT : 0;
    }
    return 0;
}
