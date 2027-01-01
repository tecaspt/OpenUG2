#include "music_chyron.h"
#include "data_path.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int chyron_length_class(const char *a,const char *b,const char *c) {
    size_t n=strlen(a), x=strlen(b), y=strlen(c);
    if(x>n)n=x;
    if(y>n)n=y;
    return n<=17?0:n<=35?1:2;
}
static unsigned u16(const unsigned char *p){return p[0]|(unsigned)p[1]<<8;}
static unsigned u32(const unsigned char *p){return u16(p)|(unsigned)u16(p+2)<<16;}
/* Translate PE32 virtual addresses through the executable's section table. */
static size_t va_offset(const unsigned char *p,size_t n,unsigned va) {
    if(n<64 || p[0]!='M' || p[1]!='Z')return 0;
    unsigned pe=u32(p+60); if(pe>n-24 || memcmp(p+pe,"PE\0\0",4))return 0;
    unsigned ns=u16(p+pe+6), os=u16(p+pe+20); size_t opt=(size_t)pe+24, sec=opt+os;
    if(os<32 || opt+os>n || u16(p+opt)!=0x10b || sec+(size_t)ns*40>n)return 0;
    unsigned base=u32(p+opt+28); if(va<base)return 0; unsigned rva=va-base;
    for(unsigned i=0;i<ns;i++){const unsigned char *s=p+sec+i*40;unsigned v=u32(s+12),sz=u32(s+16),off=u32(s+20);
        if(rva>=v && rva-v<sz && (size_t)off+(rva-v)<n)return (size_t)off+(rva-v);
    }return 0;
}
/* The install's text pool is usable even when its pointer table is unavailable.
 * Require one unambiguous complete group; never guess names for an unknown file. */
int chyron_parse_songs(ChyronSong *songs, const unsigned char *p, size_t size)
{
    ChyronSong group[CHYRON_SONGS] = {{{{0}}}}, result[CHYRON_SONGS];
    char previous[2][CHYRON_TEXT] = {{0}};
    size_t last = 0;
    int n = 0, found = 0, adjacent = 0;
    if (!songs || !p) return 0;
    for (size_t i = 0; i <= size; ) {
        size_t start = i, len = 0;
        if (i < size) {
            while (i < size && p[i] >= 32 && p[i] < 127) i++;
            len = i - start;
        }
        if (len && len < CHYRON_TEXT && i < size && !p[i]) {
            int quoted = len >= 3 && p[start] == '"' && p[i-1] == '"';
            if (quoted) {
                if (n && start - last > 512) {
                    if (n == CHYRON_SONGS) { memcpy(result, group, sizeof result); found++; }
                    n = 0;
                }
                if (n < CHYRON_SONGS) {
                    ChyronSong *s = &group[n]; memset(s, 0, sizeof *s);
                    memcpy(s->text[0], p + start + 1, len - 2);
                    if (adjacent) strcpy(s->text[1], previous[1]);
                    if (adjacent > 1) strcpy(s->text[2], previous[0]);
                }
                n++; last = start; adjacent = 0;
            } else {
                if (adjacent) strcpy(previous[0], previous[1]);
                memcpy(previous[1], p + start, len); previous[1][len] = 0;
                adjacent++;
            }
        } else if (len || (i < size && p[i])) adjacent = 0;
        if (i == size) break;
        i++;
    }
    if (n == CHYRON_SONGS) { memcpy(result, group, sizeof result); found++; }
    if (found != 1) return 0;
    for (int i = 0; i < CHYRON_SONGS; i++)
        if (!result[i].text[0][0] || !result[i].text[1][0]) return 0;
    for (int i = 0; i < CHYRON_SONGS; i++) songs[i] = result[CHYRON_SONGS - 1 - i];
    return 1;
}
int chyron_load_songs(ChyronSong songs[CHYRON_SONGS],const char *root) {
    char path[1024]; if(!songs || !root || snprintf(path,sizeof path,"%s/speed2.exe",root)>=(int)sizeof path)return 0;
    FILE *f=n2_data_fopen(path,"rb"); if(!f)return 0;
    if(fseek(f,0,SEEK_END)){fclose(f);return 0;} long len=ftell(f);
    if(len<1024 || len>64*1024*1024 || fseek(f,0,SEEK_SET)){fclose(f);return 0;}
    unsigned char *p=malloc((size_t)len); if(!p){fclose(f);return 0;}
    int fully_read=fread(p,1,(size_t)len,f)==(size_t)len; fclose(f);
    int ok=fully_read;
    ChyronSong temp[CHYRON_SONGS]={0};
    /* Table and pointer order: executable 0x7ecd80, accessed at 0x47b021. */
    size_t table=ok?va_offset(p,(size_t)len,0x7ecd80):0;
    if(!table || table+CHYRON_SONGS*16>(size_t)len)ok=0;
    /* 0x7ecd80, version 1.2: virtual addresses of its three string pointers. The protected
     * executable has an encoded table on disk, while these strings remain in
     * .rdata. Validate its layout before using the documented reference table. */
    static const unsigned refs[CHYRON_SONGS][3]={
        {0x789c20,0x789c04,0x789bdc},{0x789bc8,0x789bc0,0x789bdc},
        {0x789bb8,0x789bb0,0x789ba0},{0x789b8c,0x789b80,0x789b6c},
        {0x789b64,0x789b5c,0x789b40},{0x789b34,0x789b24,0x789b18},
        {0x789b08,0x789b00,0x789af8},{0x789ae8,0x789ad0,0x789ac0},
        {0x789aa0,0x789a8c,0x789a6c},{0x789a60,0x789a5c,0x789a48},
        {0x789a24,0x789a18,0x789a0c},{0x7899e8,0x7899d8,0x7899cc},
        {0x7899c0,0x7899b0,0x789998},{0x789978,0x789968,0x789968},
        {0x789958,0x789948,0x789924},{0x789918,0x78990c,0x7898f4},
        {0x7898dc,0x7898d0,0x7898d0},{0x7898c8,0x7898bc,0x7898a8},
        {0x789898,0x789880,0x789868},{0x789858,0x78984c,0x783fe5},
        {0x789838,0x78982c,0x78980c},{0x7897f4,0x7897ec,0x7897dc},
        {0x7897c8,0x7897c0,0x7897ac},{0x78979c,0x789790,0x789780},
        {0x789774,0x789768,0x789760},{0x789754,0x789748,0x789738},
        {0x789720,0x789710,0x789708}
    };
    int protected_table=ok && !va_offset(p,(size_t)len,u32(p+table));
    size_t marker=va_offset(p,(size_t)len,0x789708);
    if(protected_table && (!marker || marker+0x540>(size_t)len ||
       ug_hash_n((const char *)p+marker,0x540)!=0x08037b30u))ok=0;
    for(int i=0;ok && i<CHYRON_SONGS;i++)for(int j=0;j<3;j++) {
        unsigned addr=protected_table?refs[i][j]:u32(p+table+i*16+j*4);
        size_t off=va_offset(p,(size_t)len,addr);
        if(!off){ok=0;break;} size_t k=0;
        while(off+k<(size_t)len && p[off+k] && k<CHYRON_TEXT-1)k++;
        if(off+k>=(size_t)len || p[off+k]){ok=0;break;}
        memcpy(temp[i].text[j],p+off,k);
    }
    if(!ok && fully_read)ok=chyron_parse_songs(temp,p,(size_t)len);
    if(ok)memcpy(songs,temp,sizeof temp);
    free(p); return ok;
}
int chyron_init(MusicChyron *c,const UgAssets *a,const char *root) {
    memset(c,0,sizeof *c); c->song=-1;c->delay_pending=1;
    if(!chyron_load_songs(c->songs,root))return 0;
    const char *names[]={"Chyron_IG.fng","Chyron_FE.fng"};
    const unsigned hashes[]={0xf5387816,0x11db9e17,0x48097852};
    for(int k=0;k<2;k++) {
        const UgAssetPackage *ap=ug_assets_package(a,names[k]);char err[128];
        if(!ap || !ug_fng_parse(ap->data,ap->len,&c->package[k],err,sizeof err))continue;
        if(!ug_scene_init(&c->scene[k],&c->package[k],&a->strings)){ug_fng_free(&c->package[k]);continue;}
        c->loaded[k]=1;ug_scene_set_assets(&c->scene[k],a);c->scene[k].pc_build=1;
        /* Retail draws the equal-depth parts end, mid, tail, logo, ring: the reverse of file order
         * (title trace cap-title-track.trace frame 1340). */
        c->scene[k].tie_reverse=1;
        c->handler[k]=ug_scene_find_name(&c->scene[k],0x47ff4e7c);
        for(int j=0;j<3;j++)c->nodes[k][j]=ug_scene_find_name(&c->scene[k],hashes[j]);
        if(c->handler[k]<0 || c->nodes[k][0]<0 || c->nodes[k][1]<0 || c->nodes[k][2]<0){ug_scene_free(&c->scene[k]);ug_fng_free(&c->package[k]);c->loaded[k]=0;}
    }
    return c->loaded[0] && c->loaded[1];
}
void chyron_free(MusicChyron *c){for(int i=0;i<2;i++)if(c->loaded[i]){ug_scene_free(&c->scene[i]);ug_fng_free(&c->package[i]);}memset(c,0,sizeof *c);}
static void animate(MusicChyron *c,int exit_animation){
    static const char *names[2][3]={{"SHORT","MID","LONG"},{"SHORT_GO","MID_GO","LONG_GO"}};
    ChyronSong *s=&c->songs[c->song];int n=chyron_length_class(s->text[0],s->text[1],s->text[2]);
    UgScene *scene=&c->scene[c->mode]; for(int i=0;i<3;i++)scene->nodes[c->nodes[c->mode][i]].text_override=s->text[i];
    ug_scene_start_script(scene,c->handler[c->mode],ug_hash(names[exit_animation][n]));
}
static int reset_scene(MusicChyron *c,int mode) {
    UgScene *scene=&c->scene[mode]; const UgAssets *assets=scene->assets;
    ug_scene_free(scene);
    if(!ug_scene_init(scene,&c->package[mode],&assets->strings))return 0;
    ug_scene_set_assets(scene,assets);scene->pc_build=1;scene->tie_reverse=1;ug_scene_update(scene,0);
    return 1;
}
void chyron_update(MusicChyron *c,int song,unsigned serial,int frontend,float seconds){
    int mode=!!frontend;if(seconds<0)seconds=0;
    if(song<0){c->state=0;return;}
    if(!c->seen || serial!=c->serial){
        c->seen=1;c->serial=serial;c->song=song;c->mode=mode;c->elapsed=0;
        c->state=song>=0 && song<CHYRON_SONGS && c->loaded[mode]?1:0;
        if(c->state && !reset_scene(c,mode))c->state=0;
    } else if(c->state && c->mode!=mode) {
        c->mode=mode;
        if(!c->loaded[mode] || !reset_scene(c,mode))c->state=0;
        else if(c->state>=2)animate(c,c->state==3);
    }
    /* 0x4db9c0 consumes the first delay. 0x4cb1d0 starts the exit
     * script and closes on a later update using the same show clock. */
    if(c->state)c->elapsed+=seconds;
    if(c->state==1 && (!c->delay_pending || c->elapsed>4.0f)) {
        c->delay_pending=0;c->elapsed=0;c->state=2;animate(c,0);
    } else if(c->state==2 && c->elapsed>7.2f) {
        c->state=3;animate(c,1);
    } else if(c->state==3 && c->elapsed>8.2f) {
        c->state=0;
    }
    if(c->state>=2)ug_scene_update(&c->scene[c->mode],seconds*1000);
}
void chyron_draw(MusicChyron *c,UgCtx *ctx,UgCanvas *cv){if(c->state>=2)ug_scene_draw(&c->scene[c->mode],ctx,cv);}
