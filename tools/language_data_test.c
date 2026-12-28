/* Optional installed-data audit: no game launch or modifications to the install. */
#include "ugui/ugui_assets.h"
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

int main(void) {
    const char *root = getenv("OPENUG2_DATA");
    if (!root || !*root) { puts("language data: SKIP (set OPENUG2_DATA)"); return 0; }
    char path[4096], err[256];
    if (snprintf(path,sizeof path,"%s/LANGUAGES",root) >= (int)sizeof path) return 1;
    DIR *dir=opendir(path);
    if (!dir) { fprintf(stderr,"language data: cannot open %s\n",path); return 1; }
    UgStrTab english; ug_strtab_init(&english);
    if (!ug_assets_load_language(&english,root,"English",err,sizeof err)) {
        fprintf(stderr,"language data: English: %s\n",err); closedir(dir); return 1;
    }
    UgAssets fonts;
    (void)ug_assets_open(&fonts,root,"English",err,sizeof err);
    int tested=0, failed=0;
    struct dirent *entry;
    while ((entry=readdir(dir))) {
        size_t len=strlen(entry->d_name);
        if (len <= 4 || len >= 36 || strcasecmp(entry->d_name+len-4,".bin")) continue;
        char name[32]; memcpy(name,entry->d_name,len-4); name[len-4]=0;
        if (!strcasecmp(name,"Labels") || !strcasecmp(name,"Largest") || !strcasecmp(name,"LanguageTextures")) continue;
        ++tested;
        UgStrTab table; ug_strtab_init(&table);
        int ok=ug_assets_load_language(&table,root,name,err,sizeof err);
        if (ok) {
            for (int i=0;i<english.n;i++) if (!ug_strtab_get(&table,english.e[i].hash)) {
                fprintf(stderr,"%s: missing %08x\n",name,english.e[i].hash); failed=1; break;
            }
            const char *keys[]={"UI_MAIN_CAREER", "HUD_BANK", "SMS_HEADER", "QR_CIRCUIT"};
            for (size_t i=0;i<sizeof keys/sizeof keys[0];i++) if (!ug_strtab_get(&table,ug_hash_upper(keys[i]))) {
                fprintf(stderr,"%s: missing label %s\n",name,keys[i]); failed=1;
            }
            const uint32_t extra[] = {0x75e2a098u, 0x9986a6e3u, 0xa14caf1eu, 0xab0e817du, 0xd33186adu, 0xe3fa9491u, 0x001578c3u, 0x6bb2d6afu, 0x32a2cd8eu, 0x86ffe723u, 0xbfd1936fu, 0x9b2af3c7u, 0x783202b0u, 0x18b97380u, 0xdc089c64u, 0x5d1621b2u};
            for (size_t i=0;i<sizeof extra/sizeof extra[0];i++) if (!ug_strtab_get(&table,extra[i])) {
                fprintf(stderr,"%s: missing label %08x\n",name,extra[i]); failed=1;
            }
            uint32_t missing=0; int glyphs=ug_assets_language_supported(&fonts,root,name,&missing);
            printf("%s: %d labels, automatic=%s",name,table.n,glyphs?"yes":"no");
            if (missing) printf(" missing U+%04X",missing);
            putchar('\n');
            if (!strcasecmp(name,"Korean")) {
                UgAssets localized;
                (void)ug_assets_open(&localized,root,name,err,sizeof err);
                const UgFace *main_face=ug_assets_main_face(&localized);
                const UgFace *small=ug_assets_face(&localized,"ConduitMdITC_TT14i.ffn");
                if (!main_face || strcmp(main_face->name,"conduitmditc_tt21i_korean") ||
                    main_face->tex<=0 || !small || strcmp(small->name,"conduitmditc_tt14i_korean") ||
                    small->tex<=0 || glyphs || !missing) failed=1;
                const char *go=ug_strtab_get(&table,0x535u);
                int hangul=0;
                if(go)while(*go){uint32_t cp=ug_utf8_next(&go);if(cp>=0xac00&&cp<=0xd7af)hangul=1;}
                if(!hangul)failed=1;
                ug_assets_close(&localized);
            }
        } else {
            printf("%s: unsupported (%s), whole-table English fallback\n",name,err);
            UgAssets fallback; (void)ug_assets_open(&fallback,root,name,err,sizeof err);
            if (strcmp(fallback.language,"English") || fallback.strings.n != english.n) failed=1;
            for (int i=0;i<english.n;i++) {
                const char *text=ug_strtab_get(&fallback.strings,english.e[i].hash);
                if (!text || strcmp(text,english.e[i].text)) { failed=1; break; }
            }
            ug_assets_close(&fallback);
        }
        ug_strtab_free(&table);
    }
    closedir(dir); ug_assets_close(&fonts); ug_strtab_free(&english);
    if (!tested || failed) return 1;
    puts("language data: PASS"); return 0;
}
