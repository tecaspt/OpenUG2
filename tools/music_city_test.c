/* Synthetic city-stream selection and playback; no media files required. */
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/music_player.c"

struct MusicStream { int id, position; };
static int opens, closes, reads, empty_id=-1, unavailable_id=-1, short_loop=-1;
int music_open(MusicFile *m,const char *root) {
    (void)root; memset(m,0,sizeof *m); m->nsongs=4; m->nstreams=8;
    for(int i=0;i<4;i++) m->song_stream[i]=i+1;
    return 1;
}
void music_close(MusicFile *m) { (void)m; }
int music_song_stream(const MusicFile *m,int song) {
    return song>=0 && song<m->nsongs && song!=unavailable_id ? m->song_stream[song] : -1;
}
MusicStream *music_stream_open(MusicFile *m,int index,int *rate,int *channels) {
    (void)m; if(index==unavailable_id) return NULL;
    MusicStream *s=malloc(sizeof *s); assert(s); *s=(MusicStream){index,0};
    *rate=44100; *channels=2; opens++; return s;
}
int music_stream_read(MusicStream *s,int16_t *out,int frames) {
    reads++; if(s->id==empty_id || (s->id==short_loop && s->position>=4096)) return 0;
    for(int i=0;i<frames;i++) { int v=1000+100*s->id+(s->position++%50); out[2*i]=(int16_t)v; out[2*i+1]=(int16_t)(v/2); }
    return frames;
}
void music_stream_close(MusicStream *s) { if(s) { closes++; free(s); } }
static void flush(MusicPlayer *p) { int16_t out[2]={0}; (void)music_player_render_stereo(p,out,1,1); }
static unsigned serial(MusicPlayer *p) { unsigned s=0; (void)music_player_song(p,&s); return s; }
static void city_setup(MusicPlayer *p) {
    p->city_catalog=(CityAmbienceCatalog){0}; p->city_catalog.ready=1;
    for(int i=0;i<CITY_AMBIENCE_ZONES;i++) p->city_catalog.stream[i]=-1;
    p->city_catalog.stream[1]=5; p->city_catalog.stream[2]=5; p->city_catalog.stream[3]=6;
}
static void city_selection(void) {
    StProfile profile={0}; profile.trax[0]=(StTraxEntry){1,3}; profile.trax[1]=(StTraxEntry){2,2};
    profile.audio.master=1; profile.audio.game_music=1; profile.audio.menu_music=1;
    MusicPlayer *p=music_player_create("",44100); assert(p); city_setup(p);
    music_player_configure(p,&profile); music_player_scene(p,MUSIC_FRONT,0,0,0);
    assert(!music_player_city_active(p)); unsigned front=serial(p); assert(front>0);
    music_player_scene(p,MUSIC_WORLD,0,0,1); assert(music_player_city_active(p));
    unsigned before=serial(p); int old=opens;
    music_player_city_frame(p,1,1,.5f); assert(opens==old+1 && serial(p)==before);
    int16_t out[64]={0}; assert(!music_player_render_stereo(p,out,1,1));
    music_player_pump(p); memset(out,0,sizeof out);
    assert(music_player_render_stereo(p,out,16,1)==1);
    assert(out[4]>0 && out[5]>0 && out[4]>out[5]);
    assert(out[4]<1100); /* city gain .5 replaces supplied song gain 1 */
    old=opens; music_player_city_frame(p,1,0,.5f); assert(opens==old);
    music_player_city_frame(p,2,1,.5f); assert(opens==old+1 && serial(p)==before);
    old=opens; music_player_city_frame(p,2,1,.5f); assert(opens==old+1);
    music_player_city_frame(p,0,1,.5f); old=opens;
    music_player_city_frame(p,0,0,.5f); assert(opens==old && serial(p)==before);
    flush(p); music_player_pump(p); memset(out,0,sizeof out);
    assert(!music_player_render_stereo(p,out,16,1));
    for(int i=0;i<32;i++) assert(out[i]==0);
    music_player_city_frame(p,3,1,.5f); flush(p); music_player_pump(p);
    music_player_pause(p,1); memset(out,0,sizeof out); int prev_reads=reads;
    music_player_pump(p); assert(reads==prev_reads); (void)music_player_render_stereo(p,out,16,1);
    for(int i=0;i<32;i++) assert(!out[i]);
    music_player_pause(p,0); memset(out,0,sizeof out); assert(music_player_render_stereo(p,out,16,1)==1 && out[4]>0);
    music_player_scene(p,MUSIC_SILENT,0,0,0); assert(!music_player_city_active(p));
    old=opens; music_player_city_frame(p,1,1,1); music_player_pump(p); assert(opens==old);
    music_player_scene(p,MUSIC_WORLD,0,0,0); assert(!music_player_city_active(p) && serial(p)>before);
    music_player_scene(p,MUSIC_WORLD,1,0,1); assert(!music_player_city_active(p));
    music_player_scene(p,MUSIC_FRONT,0,0,0); assert(!music_player_city_active(p));
    music_player_destroy(p);
}
static void settings_and_eof(void) {
    StProfile profile={0}; profile.trax[0]=(StTraxEntry){1,3};
    profile.audio.master=1; profile.audio.game_music=1; profile.audio.menu_music=1;
    MusicPlayer *p=music_player_create("",44100); assert(p); city_setup(p);
    music_player_configure(p,&profile); music_player_scene(p,MUSIC_WORLD,0,0,0);
    assert(!music_player_city_active(p));
    profile.audio.game_music=0; music_player_configure(p,&profile);
    music_player_scene(p,MUSIC_WORLD,0,0,0); assert(music_player_city_active(p));
    int before=opens; unsigned s=serial(p); empty_id=5;
    music_player_city_frame(p,1,1,1); flush(p); music_player_pump(p);
    assert(opens-before<8 && serial(p)==s); empty_id=-1;
    profile.audio.game_music=1; music_player_configure(p,&profile);
    music_player_scene(p,MUSIC_WORLD,0,0,0); assert(!music_player_city_active(p) && serial(p)>s);
    profile.audio.master=0; music_player_configure(p,&profile);
    music_player_scene(p,MUSIC_WORLD,0,0,0); assert(music_player_city_active(p));
    music_player_destroy(p);
}
static void playlist_and_loops(void) {
    StProfile profile={0};
    profile.audio.master=profile.audio.game_music=1;
    profile.trax[0]=(StTraxEntry){1,1};
    profile.trax[1]=(StTraxEntry){2,2};
    profile.trax[2]=(StTraxEntry){3,2};
    MusicPlayer *p=music_player_create("",44100);assert(p);city_setup(p);
    music_player_configure(p,&profile);
    unsigned front=serial(p);
    music_player_scene(p,MUSIC_WORLD,0,1,1);
    assert(serial(p)==front && music_player_city_active(p));
    short_loop=5;int n=opens;
    music_player_city_frame(p,1,1,.25f);flush(p);music_player_pump(p);
    assert(p->stream && p->stream->id==5 && opens>n+1 && serial(p)==front);
    short_loop=-1;
    int16_t out[16]={0};
    assert(music_player_render(p,out,8,0)==1 && out[2]>0); /* music slider down */
    int prev=opens;music_player_city_frame(p,1,0,0);
    memset(out,0,sizeof out);assert(music_player_render(p,out,8,1)==1);
    assert(opens==prev && !out[3]); /* gain immediately affects buffered samples */
    music_player_scene(p,MUSIC_WORLD,1,0,1);
    assert(p->stream && p->stream->id==0 && serial(p)==front);
    assert(!music_player_render(p,out,8,1) && !out[3]); /* discard old ring */
    music_player_pump(p);assert(!music_player_render(p,out,8,1) && out[3]>0);
    music_player_scene(p,MUSIC_WORLD,0,1,1);
    assert(music_player_city_active(p) && serial(p)==front);
    music_player_city_frame(p,2,1,.5f);flush(p);music_player_pump(p);
    music_player_scene(p,MUSIC_WORLD,0,1,0);
    assert(music_player_song(p,NULL)==2 && serial(p)==front+1);
    memset(out,0,sizeof out);assert(!music_player_render(p,out,8,1) && !out[4]);
    music_player_pump(p);assert(!music_player_render(p,out,8,0) && !out[4]);
    music_player_scene(p,MUSIC_WORLD,0,0,0);
    assert(serial(p)==front+1);
    music_player_scene(p,MUSIC_WORLD,0,1,0);
    assert(music_player_song(p,NULL)==3 && serial(p)==front+2);
    profile.trax[1].mode=profile.trax[2].mode=0;
    music_player_configure(p,&profile);music_player_scene(p,MUSIC_WORLD,0,0,0);
    assert(music_player_city_active(p) && serial(p)==front+2);
    profile.trax[1].mode=2;unavailable_id=2;
    music_player_configure(p,&profile);music_player_scene(p,MUSIC_WORLD,0,0,0);
    assert(music_player_city_active(p) && serial(p)==front+2);
    unavailable_id=-1;
    music_player_scene(p,MUSIC_SILENT,0,0,0);music_player_menu_ready(p);
    assert(music_player_song(p,NULL)==1 && serial(p)==front+3);
    music_player_menu_ready(p);assert(serial(p)==front+3);
    music_player_destroy(p);
}
int main(void) {
    city_selection(); settings_and_eof(); playlist_and_loops();
    assert(closes==opens); puts("city player checks passed"); return 0;
}
