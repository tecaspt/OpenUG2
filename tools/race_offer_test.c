#include "race_offer.h"
#include "race_offer_map.h"
#include "ugui/ugui_assets.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

int main(void) {
    const char *root=getenv("OPENUG2_DATA");
    if (!root || !*root) { fprintf(stderr,"race offer: OPENUG2_DATA required\n"); return 1; }
    CareerData *cd=calloc(1,sizeof *cd);
    if (!cd || !cd_load(cd,root)) { fprintf(stderr,"race offer: career data unavailable\n"); free(cd); return 1; }
    char path[4096], err[256];
    snprintf(path,sizeof path,"%s/LANGUAGES",root);
    DIR *dir=opendir(path);
    if (!dir) { free(cd); return 1; }
    UgAssets assets;
    if (!ug_assets_open_ingame(&assets,root,"English",err,sizeof err)) { closedir(dir); free(cd); return 1; }
    const UgFace *face=ug_assets_face(&assets,"ConduitMdITC_TT21i.ffn");
    if (!face) { ug_assets_close(&assets); closedir(dir); free(cd); return 1; }
    ug_text_set_face(face);
    int languages=0, checks=0, failed=0, max_lines=0, max_map_lines=0, scripted=0;
    uint32_t length=0;
    if (!offer_track_length(root,4102,&length) || length!=4216 ||
        offer_track_length(root,UINT16_MAX,&length) || offer_track_length(root,0,&length)) {
        fprintf(stderr,"race offer: installed course length or negative control failed\n"); failed++;
    }
    uint8_t malformed[295]={0};
    OfferTrackRead read={4102,0,0,0};
    UgChunkRef bad={0}; bad.id=0x34201; bad.payload=malformed; bad.size=sizeof malformed;
    offer_track_chunk(&read,&bad);
    if (!read.bad || read.matches) { fprintf(stderr,"race offer: malformed catalog was accepted\n"); failed++; }
    /* Different lookup and catalog IDs catch use of the adjacent wrong field. */
    uint8_t record[296]={0}; record[138]=4102&255; record[139]=4102>>8;
    record[140]=17; record[152]=123;
    UgChunkRef exact=bad; exact.payload=record; exact.size=sizeof record;
    read=(OfferTrackRead){4102,0,0,0}; offer_track_chunk(&read,&exact);
    if (read.matches!=1 || read.length!=123 || read.bad) {
        fprintf(stderr,"race offer: exact signed track lookup failed\n"); failed++;
    }
    read=(OfferTrackRead){17,0,0,0}; offer_track_chunk(&read,&exact);
    if (read.matches) { fprintf(stderr,"race offer: adjacent catalog ID negative control matched\n"); failed++; }
    int solo=cd_find(cd,cd_hash("S4_SPON_DRIFT_7"));
    if (solo<0 || cd->race[solo].nai!=0 || strcmp(cd->race[solo].opponent[0],"Kristian")) {
        fprintf(stderr,"race offer: solo drift sender is missing\n"); failed++;
    }
    for (int i=0;i<cd->nrace;i++) if (cd->race[i].type==CD_TYPE_SCRIPTED) scripted++;
    if (scripted!=2) { fprintf(stderr,"expected two scripted shop events, got %d\n",scripted); failed++; }
    struct dirent *entry;
    while ((entry=readdir(dir))) {
        size_t len=strlen(entry->d_name);
        if (len<=4 || len>=36 || strcasecmp(entry->d_name+len-4,".bin")) continue;
        char name[32]; memcpy(name,entry->d_name,len-4); name[len-4]=0;
        if (!strcasecmp(name,"Labels") || !strcasecmp(name,"Largest") || !strcasecmp(name,"LanguageTextures")) continue;
        UgStrTab tab; ug_strtab_init(&tab);
        UgAssets fallback; int used_fallback=0;
        UgStrTab *selected=&tab;
        if (!ug_assets_load_language(&tab,root,name,err,sizeof err)) {
            if (!ug_assets_open_ingame(&fallback,root,name,err,sizeof err) || strcmp(fallback.language,"English")) {
                fprintf(stderr,"%s: language fallback failed\n",name); failed++; ug_strtab_free(&tab); continue;
            }
            selected=&fallback.strings; used_fallback=1;
            printf("%s: runtime English fallback\n",name);
        }
        languages++;
        const char *map_keys[]={"QR_RACE_TYPE_LABEL","QR_DISTANCE_LABEL","SMS_PURSE_LABEL",
            "UI_KILOMETERS_ABBR","UI_MILES_ABBR","MINIMAP_CIRCUIT","MINIMAP_SPRINT",
            "MINIMAP_STREETX","MINIMAP_DRAG","MINIMAP_DRIFT"};
        for (size_t key=0;key<sizeof map_keys/sizeof map_keys[0];key++) {
            const char *value=ug_strtab_get(selected,ug_hash_upper(map_keys[key]));
            if (!value || !*value) { fprintf(stderr,"%s: missing map key %s\n",name,map_keys[key]); failed++; }
        }
        for (int i=0;i<cd->nrace;i++) {
            const CdRace *race=&cd->race[i];
            if (race->type == CD_TYPE_SCRIPTED) continue;
            for (unsigned r=0;r<18;r++) {
                RaceOfferKeys k=race_offer_keys(race,r);
                const char *text=ug_strtab_get(selected,ug_hash_upper(k.body));
                const char *subject=ug_strtab_get(selected,ug_hash_upper(k.subject));
                checks++;
                if (text) {
                    UgTextLayout layout; ug_text_layout(&layout,text,512.f/.7f,0,UG_GLYPHS_MOUSE);
                    if (layout.nlines>max_lines) max_lines=layout.nlines;
                    if (layout.nlines<1 || layout.pitch<=0 || layout.width*.7f>512.01f) {
                        fprintf(stderr,"%s: %s body exceeds layout bounds\n",name,k.body); failed++;
                    }
                    ug_text_layout_free(&layout);
                    ug_text_layout(&layout,text,440.f,0,UG_GLYPHS_MOUSE);
                    if (layout.nlines>max_map_lines) max_map_lines=layout.nlines;
                    if (layout.nlines<1 || layout.pitch<=0 || layout.width>440.01f) {
                        fprintf(stderr,"%s: %s map body exceeds wrap bounds\n",name,k.body); failed++;
                    }
                    ug_text_layout_free(&layout);
                }
                if (!text || !*text || !subject || !*subject || (k.sender && !ug_strtab_get(selected,k.sender)) || (!k.sender && (!k.sender_name || !*k.sender_name))) {
                    fprintf(stderr,"%s: %s body %s subject %s sender %08x missing\n",name,race->name,k.body,k.subject,k.sender);
                    failed++; break;
                }
            }
        }
        printf("%s: audited %d marker events (%d scripted excluded)\n",name,cd->nrace-scripted,scripted);
        ug_strtab_free(&tab);
        if (used_fallback) ug_assets_close(&fallback);
    }
    closedir(dir); ug_assets_close(&assets);
    if (max_lines>8) { fprintf(stderr,"race offer: installed body exceeds the visible area\n"); failed++; }
    CdRace r={0}; r.stage=1; r.category=CD_CAT_URL; r.nheat=4; r.kind=N2_RACE_CIRCUIT;
    RaceOfferKeys a=race_offer_keys(&r,3); r.hidden=1;
    RaceOfferKeys b=race_offer_keys(&r,3);
    if (strcmp(a.body,b.body) || strcmp(a.subject,b.subject) || strcmp(a.body,"ENGAGE_URL_RANDOM_4")) failed++;
    r.category=CD_CAT_SPONSOR; r.kind=N2_RACE_SPRINT;
    a=race_offer_keys(&r,0);
    if (strcmp(a.body,"ENGAGE_SPON_SPRINT_RANDOM_1") || strcmp(a.subject,"ASK_ENTER_SPON_SPRINT_SUBJECT")) failed++;
    r.category=CD_CAT_WORLD; r.kind=N2_RACE_UNKNOWN;
    a=race_offer_keys(&r,0);
    if (strcmp(a.body,"ENGAGE_CIRCUIT_RANDOM_1")) failed++;
    printf("race offer: %d languages, %d event variants, max %d plain / %d map lines, %d failures\n",languages,checks,max_lines,max_map_lines,failed);
    free(cd);
    return !languages || failed ? 1 : 0;
}
