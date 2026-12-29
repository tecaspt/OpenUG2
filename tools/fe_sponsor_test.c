/* Sponsor navigation and real menu input routing, without retail art. */
#include "fe_menu.h"
#include "fe_screen.h"
#include "fe_rewards.h"
#include "fe_magazine.h"
#include "gui_view.h"
#include <stdio.h>
#include <string.h>
static int checks, fails;
#define CK(x) do {checks++; if(!(x)){fails++;fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);}}while(0)
static FemRequest input(FeMenu *m, int type, int code) {
    SDL_Event e; memset(&e,0,sizeof e);e.type=type;
    if(type==SDL_KEYDOWN)e.key.keysym.sym=code;else e.cbutton.button=code;
    fem_event(m,&e,NULL);return fem_update(m,.04f);
}
static float measure_chars(const char *text, void *ctx) {
    (void)ctx; return (float)strlen(text);
}
static float measure_token(const char *name, void *ctx) {
    (void)ctx; return !strcmp(name, "BUTTON") ? 3.0f : 0.0f;
}
static float measure_inline_test(const char *text, void *ctx) {
    return fsp_measure_inline(text, measure_chars, measure_token, ctx);
}
int main(void) {
    {
        UgTexture tex = {0}; UgAssets assets = {0};
        tex.key = ug_hash_upper("ICON_SPACER"); tex.w = 24;
        assets.tex.t = &tex; assets.tex.n = 1;
        CK(fsp_token_width("ICON_SPACER", &assets, NULL, .5f) == 12);
        CK(fsp_token_width("ICON_SPACER", NULL, NULL, .5f) == 0);
        CK(fsp_token_width("UNKNOWN", &assets, NULL, .5f) == 0);
        /* A bound icon is measured from the controller's texture library,
         * while a missing or invalid handle contributes zero (0x52013c-0x520167). */
        UgTexture icon = {0}; UgTexLib icons = {0}; UgController controller;
        icon.w = 32; icons.t = &icon; icons.n = 1;
        ug_controller_init(&controller);
        controller.lib = &icons; controller.available = 1;
        controller.icons[0] = 1;
        CK(ug_controller_select(&controller, UG_CONTROLLER_PS2) == UG_VIS_OK);
        CK(ug_controller_bind(&controller, "ACCEPT", ug_controller_icon_key(0)) == UG_VIS_OK);
        CK(fsp_token_width("JOY_EVENT_FENG_SELECT", &assets, &controller, .5f) == 16);
        controller.icons[0] = 2;
        CK(fsp_token_width("ACCEPT", &assets, &controller, .5f) == 0);
        controller.icons[0] = 0;
        CK(fsp_token_width("ACCEPT", &assets, &controller, .5f) == 0);
    }
    {
        UgFGlyph glyphs[2] = {{0}}; UgFace face = {0};
        glyphs[0].cp = ' '; glyphs[0].adv = 3;
        glyphs[1].cp = 'A'; glyphs[1].adv = 8;
        face.g = glyphs; face.ng = 2;
        CK(fsp_text_width("A ", &face, 1) == 11);
        CK(fsp_text_width(" A  ", &face, .5f) == 8.5f);
    }
    {
        UgFGlyph glyphs[2] = {{0}}; UgKern kern[2] = {{'B', -3}, {'B', -2}};
        UgFace face = {0};
        glyphs[0].cp = 'A'; glyphs[0].adv = 10; glyphs[0].nkern = 1;
        glyphs[1].cp = 'B'; glyphs[1].adv = 8; glyphs[1].nkern = 1; glyphs[1].kfirst = 1;
        face.g = glyphs; face.ng = 2; face.k = kern; face.nk = 2;
        CK(fsp_text_width("AB", &face, 1) == 16);
        CK(fsp_rendered_width("A$MISSING$B", &face, NULL, NULL, 1) == 18);
        CK(fsp_rendered_width("$MISSING$AB", &face, NULL, NULL, 1) == 16);
    }
    {
        UgFngObject o[4] = {0}; UgNode n[4] = {0}; UgScene scene = {0};
        const char *names[] = {"SideScroll_Backing", "SideScroll_Handle",
                               "SideScroll_Arrow_1", "SideScroll_Arrow_2"};
        for (int i = 0; i < 4; i++) { o[i].name_hash = ug_hash_upper(names[i]); n[i].obj = &o[i]; }
        scene.nodes = n; scene.n = 4;
        o[0].pos[1] = 72; o[0].size[1] = 124; o[1].size[1] = 16;
        fsp_scrollbar(&scene, 9, 0);
        CK(n[1].app_hidden && n[2].app_hidden && n[3].app_hidden);
        fsp_scrollbar(&scene, 11, 0);
        CK(!n[1].app_hidden && !n[2].app_hidden && !n[3].app_hidden);
        CK(n[1].props.w[UG_P_POS + 1] == 18);
        fsp_scrollbar(&scene, 11, 1); CK(n[1].props.w[UG_P_POS + 1] == 72);
        fsp_scrollbar(&scene, 11, 2); CK(n[1].props.w[UG_P_POS + 1] == 126);
        fsp_scrollbar(&scene, 11, -1); CK(n[1].props.w[UG_P_POS + 1] == 18);
        fsp_scrollbar(&scene, 11, 3); CK(n[1].props.w[UG_P_POS + 1] == 126);
        fsp_scrollbar(&scene, 0, 0); CK(n[1].app_hidden && n[2].app_hidden && n[3].app_hidden);
    }
    CK(fsp_measure_inline("ab$BUTTON$cd", measure_chars, measure_token, NULL) == 7);
    CK(fsp_measure_inline("a$MISSING$b", measure_chars, measure_token, NULL) == 2);
    CK(fsp_measure_inline("a$BUTTON", measure_chars, measure_token, NULL) == 4);
    CK(fsp_measure_inline("a$$b", measure_chars, measure_token, NULL) == 2);
    static CareerData cd;CareerState s;FeSponsor p;
    /* Empty or unavailable scenes have no record-dependent detail to draw. */
    {
        FeSponsor empty = {0}; GvScreen screen = {0};
        empty.page = 2;
        fsp_draw(&empty, &screen, NULL);
        fsp_draw(&empty, NULL, NULL);
    }
    {
        char text[32], short_text[4];
        fsp_wrap_text(text, sizeof text, "a $MISSING$ b c", 4, measure_inline_test, NULL);
        CK(!strcmp(text, "a $MISSING$ b \nc"));
        /* Consecutive list rows preserve empty paragraphs and stop at the
         * visible window (0x539810-0x5398a8). */
        char rows[9][1024];
        memset(rows, 'x', sizeof rows);
        fsp_project_rows(rows, "one\n\ntwo");
        CK(!strcmp(rows[0], "one") && !strcmp(rows[1], "") && !strcmp(rows[2], "two"));
        CK(!strcmp(rows[3], "") && !strcmp(rows[8], ""));
        fsp_project_rows(rows, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10");
        CK(!strcmp(rows[8], "9"));
        fsp_project_rows_at(rows, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10", 1);
        CK(!strcmp(rows[0], "2") && !strcmp(rows[8], "10"));
        fsp_project_rows_at(rows, "one\n\ntwo", 1);
        CK(!strcmp(rows[0], "") && !strcmp(rows[1], "two") && !strcmp(rows[2], ""));
        fsp_project_rows_at(rows, "one", 3);
        CK(!strcmp(rows[0], "") && !strcmp(rows[8], ""));
        FeSponsor scroll = {0};
        scroll.rewards = 1; scroll.n = 2; scroll.detail_count = 11;
        fsp_input(&scroll, 6); fsp_input(&scroll, 6); fsp_input(&scroll, 6);
        CK(scroll.detail_first == 2);
        fsp_input(&scroll, 5); CK(scroll.detail_first == 1);
        fsp_input(&scroll, FES_IN_RIGHT); CK(scroll.sel == 1 && scroll.detail_first == 0);
        fsp_visible_rows(text, sizeof text, "one\n\ntwo\nthree", 1, 2);
        CK(!strcmp(text, "\ntwo"));
        fsp_visible_rows(text, sizeof text, "\ntwo\nthree", 0, 2);
        CK(!strcmp(text, "\ntwo"));
        fsp_visible_rows(text, sizeof text, "one\n\ntwo", 1, 2);
        CK(!strcmp(text, "\ntwo"));
        /* The first nine retail row slots exclude later entries rather than
         * scaling the whole list (0x539810-0x5398a8). */
        fsp_visible_rows(text, sizeof text, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10", 0, 9);
        CK(!strcmp(text, "1\n2\n3\n4\n5\n6\n7\n8\n9"));
        fsp_visible_rows(text, sizeof text, "one\ntwo", 3, 2);
        CK(!strcmp(text, ""));
        fsp_visible_rows(short_text, sizeof short_text, "abcdef", 0, 1);
        CK(!strcmp(short_text, "abc"));
        fsp_detail_text(text, sizeof text, "one^^two\nthree^");
        CK(!strcmp(text, "one\n\ntwo\nthree"));
        fsp_detail_text(text, sizeof text, "^^");
        CK(!strcmp(text, "\n"));
        CK(fsp_detail_row_count("", "") == 0);
        CK(fsp_detail_row_count("^", "") == 1);
        CK(fsp_detail_row_count("^^", "\n") == 2);
        CK(fsp_detail_row_count("one^^two", "one\n\ntwo") == 3);
        fsp_detail_text(text, sizeof text, "^word^");
        CK(!strcmp(text, "\nword"));
        fsp_detail_text(short_text, sizeof short_text, "a^bcde");
        CK(!strcmp(short_text, "a\nb"));
        fsp_detail_text(text, sizeof text, NULL);
        CK(!strcmp(text, ""));
        fsp_detail_text(NULL, 0, "ignored");
        fsp_wrap_text(text, sizeof text, "one two three", 7, measure_chars, NULL);
        CK(!strcmp(text, "one two \nthree"));
        /* Overflow on the final character does not trigger a word break. */
        fsp_wrap_text(text, sizeof text, "one two", 6, measure_chars, NULL);
        CK(!strcmp(text, "one two"));
        fsp_wrap_text(text, sizeof text, "one two^next", 6, measure_chars, NULL);
        CK(!strcmp(text, "one two\nnext"));
        fsp_wrap_text(text, sizeof text, "one twoX", 6, measure_chars, NULL);
        CK(!strcmp(text, "one \ntwoX"));
        fsp_wrap_text(text, sizeof text, "ab^^cd^", 20, measure_chars, NULL);
        CK(!strcmp(text, "ab\n\ncd"));
        fsp_wrap_text(text, sizeof text, "^^", 20, measure_chars, NULL);
        CK(!strcmp(text, "\n"));
        fsp_wrap_text(text, sizeof text, "^word^", 20, measure_chars, NULL);
        CK(!strcmp(text, "\nword"));
        fsp_wrap_text(short_text, sizeof short_text, "abcdef", 2, measure_chars, NULL);
        CK(!strcmp(short_text, "abc"));
        fsp_wrap_text(text, sizeof text, "a $BUTTON$ z", 4, measure_chars, NULL);
        CK(!strcmp(text, "a \n$BUTTON$\n z"));
        /* The backward space search also visits a token's contents. */
        fsp_wrap_text(text, sizeof text, "x $AB CD$z", 4, measure_chars, NULL);
        CK(!strcmp(text, "x $AB \nCD$z"));
        /* Unterminated nonempty tokens are scanned as one item too
         * (0x520110-0x520138, 0x520177-0x5201ac). */
        fsp_wrap_text(text, sizeof text, "a $BUTTON$", 4, measure_chars, NULL);
        CK(!strcmp(text, "a $BUTTON$"));
        fsp_wrap_text(text, sizeof text, "a $BUTTON", 4, measure_chars, NULL);
        CK(!strcmp(text, "a $BUTTON"));
        /* Separators within a token are consumed by the token scanner;
         * a separator following its closing dollar still starts a row. */
        fsp_wrap_text(text, sizeof text, "a $FOO^BAR$^next", 100, measure_chars, NULL);
        CK(!strcmp(text, "a $FOO^BAR$\nnext"));
        fsp_wrap_text(text, sizeof text, "a $FOO\nBAR$^next", 100, measure_chars, NULL);
        CK(fsp_detail_row_count("a $FOO\nBAR$^next", text) == 2);
        fsp_project_rows(rows, text);
        CK(!strcmp(rows[0], "a $FOO\nBAR$") && !strcmp(rows[1], "next"));
        fsp_visible_rows(text, sizeof text, "a $FOO\nBAR$\nnext", 1, 1);
        CK(!strcmp(text, "next"));
        /* A long inline token must remain one measured item. */
        char long_token[1104], wrapped[1200];
        long_token[0] = '$'; memset(long_token + 1, 'x', 1100);
        long_token[1101] = '$'; long_token[1102] = 'z'; long_token[1103] = 0;
        fsp_wrap_text(wrapped, sizeof wrapped, long_token, 10, measure_chars, NULL);
        CK(strlen(wrapped) == 1104 && wrapped[1101] == '$' && wrapped[1102] == '\n' && wrapped[1103] == 'z');
    }
    /* Builder order, language keys and independent availability flags:
     * 0x4afbc0–0x4afcd1. Exercise every combination, including an
     * unrelated bit, so a locked category never disappears from the list. */
    {
        static const uint32_t keys[FE_REWARD_COUNT] = {
            0xc7993f9au, 0x7647b08cu, 0xe0004602u
        };
        FeEntry entries[GC_MAX];
        CK(fe_reward_entries(NULL, 0) == 0);
        for (unsigned mask = 0; mask < (1u << FE_REWARD_COUNT); mask++) {
            memset(entries, 0xa5, sizeof entries);
            CK(fe_reward_entries(entries, mask | (1u << FE_REWARD_COUNT)) == FE_REWARD_COUNT);
            for (int i = 0; i < FE_REWARD_COUNT; i++) {
                CK(entries[i].id == i && entries[i].label_key == keys[i]);
                CK(entries[i].disabled == !(mask & (1u << i)));
                CK(!entries[i].inert);
            }
        }
    }
    /* The menu resolves the builder's keys through the active language
     * table (0x4afbc0–0x4afcd1), with a fallback for missing strings. */
    {
        UgStrEntry translations[] = {
            {0x7647b08cu, "DVD translated"},
            {0xc7993f9au, "Magazines translated"},
            {0xe0004602u, "Sponsors translated"}
        };
        const char *expected[] = {"Magazines translated", "DVD translated", "Sponsors translated"};
        UgAssets assets = {0}; FeEntry entries[GC_MAX];
        assets.have_strings = 1;
        assets.strings.e = translations; assets.strings.n = 3;
        fe_reward_entries(entries, 0);
        for (int i = 0; i < FE_REWARD_COUNT; i++)
            CK(!strcmp(gv_text(&assets, entries[i].label_key, entries[i].label), expected[i]));
        assets.have_strings = 0;
        CK(!strcmp(gv_text(&assets, entries[0].label_key, entries[0].label), entries[0].label));
    }
    /* Each earned cover gates its category and appears in its viewer;
     * selection and Back traverse the list and reader (0x510d50–0x510de6,
     * 0x54b150–0x54b201, 0x54b259–0x54b28a). */
    {
        CareerState state = {0}; FeMagazine list;
        for (int dvd=0; dvd<2; dvd++) {
            int count = dvd ? CR_DVD_COVERS : CR_MAG_COVERS;
            unsigned gate = 1u << (dvd ? FE_REWARD_DVD : FE_REWARD_MAGAZINES);
            for (int i=0; i<count; i++) {
                state.mag_mask=state.dvd_mask=0;
                if (dvd) state.dvd_mask=1u<<i; else state.mag_mask=1u<<i;
                CK(fe_reward_availability(&state)==gate);
                if (dvd) fmag_open_dvds(&list,&state,&cd); else fmag_open(&list,&state,&cd,0);
                CK(list.dvd==dvd && list.nwon==1 && list.won[0]==i);
                CK(fmag_input(&list,FES_IN_ACCEPT)==FMAG_EV_NONE && fmag_shown(&list)==i);
                CK(fmag_input(&list,FES_IN_BACK)==FMAG_EV_NONE && fmag_page(&list)==FMAG_SELECT);
                CK(fmag_input(&list,FES_IN_BACK)==FMAG_EV_BACK);
            }
            state.mag_mask=state.dvd_mask=0;
            if (dvd) state.dvd_mask=(1u<<0)|(1u<<2)|(1u<<(count-1));
            else state.mag_mask=(1u<<0)|(1u<<2)|(1u<<(count-1));
            if (dvd) fmag_open_dvds(&list,&state,&cd); else fmag_open(&list,&state,&cd,0);
            CK(list.nwon==3 && list.won[0]==0 && list.won[1]==2 && list.won[2]==count-1);
            fmag_input(&list,FES_IN_RIGHT); fmag_input(&list,FES_IN_RIGHT);
            fmag_input(&list,FES_IN_ACCEPT); CK(fmag_shown(&list)==count-1);
        }
        /* Bits outside the known cover records must not unlock an empty
         * category (0x510d50–0x510de6). */
        state.mag_mask=1u<<CR_MAG_COVERS;
        state.dvd_mask=1u<<CR_DVD_COVERS;
        CK(fe_reward_availability(&state)==0);
        fmag_open(&list,&state,&cd,0); CK(list.nwon==0);
        fmag_open_dvds(&list,&state,&cd); CK(list.nwon==0);
    }
    {
        FeMagazine m = {0}; m.nwon = 3;
        fmag_input(&m, FES_IN_LEFT); CK(m.first + m.sel == 0);
        fmag_input(&m, FES_IN_RIGHT); fmag_input(&m, FES_IN_RIGHT);
        fmag_input(&m, FES_IN_RIGHT); CK(m.first + m.sel == 2);
        fmag_input(&m, FES_IN_LEFT); CK(m.first + m.sel == 1);
        memset(&m, 0, sizeof m); m.nwon = FMAG_WINDOW + 2;
        for (int i=0; i<FMAG_WINDOW+1; i++) fmag_input(&m, FES_IN_RIGHT);
        for (int i=0; i<FMAG_WINDOW; i++) fmag_input(&m, FES_IN_LEFT);
        CK(m.first == 1 && m.sel == 0);
    }
    {
        UgTrack tracks[2] = {0}; UgScript scripts[2] = {0};
        UgFngObject object = {0}; UgNode node = {0}; UgScene scene = {0};
        for (int i=0; i<2; i++) {
            tracks[i].type=UG_VT_COLOR; tracks[i].prop=UG_P_COLOR;
            tracks[i].has_base=1; tracks[i].base.v[3]=i ? 255 : 0;
            scripts[i].id=i ? 0x001ca7c0u : 0x0016a259u;
            scripts[i].tracks=&tracks[i]; scripts[i].ntracks=1;
        }
        object.name_hash=0xa2f11b13u; node.obj=&object;
        node.pl.scripts=scripts; node.pl.nscripts=2;
        scene.nodes=&node; scene.n=1;
        fe_reward_sync_lock(&scene,1); CK(node.props.w[UG_P_COLOR+3]==255);
        fe_reward_sync_lock(&scene,0); CK(node.props.w[UG_P_COLOR+3]==0);
    }
    cd.nstage=1;cd.stage[0].index=2;cd.stage[0].nsponsors=2;
    cd.nsponsor=2;
    for(int i=0;i<2;i++) {
        cd.stage[0].sponsor[i]=cd.sponsor[i].hash=100+i;
        strcpy(cd.sponsor[i].name,"TEST");cd.sponsor[i].signing=1000+i;
        cd.sponsor[i].race_purse=200+i;
    }
    cd.sponsor[1].reputation=75;
    cr_new(&s,&cd,"CAR");s.stage=2;
    fsp_open(&p,&cd,&s);
    CK(p.n==2 && p.page==0 && p.sel==0);
    CK(!strcmp(fsp_package(&p),"UI_SponsorPopup.fng"));
    CK(fsp_input(&p,FES_IN_ACCEPT)==FSP_PAGE && p.page==1);
    fsp_input(&p,FES_IN_RIGHT);CK(p.sel==1);
    CK(fsp_input(&p,FES_IN_ACCEPT)==FSP_NONE);
    p.detail_count=11;                              /* up and down move the contract, not the choice */
    fsp_input(&p,6);fsp_input(&p,6);fsp_input(&p,6);CK(p.sel==1 && p.detail_first==2);
    fsp_input(&p,5);CK(p.sel==1 && p.detail_first==1);
    fsp_input(&p,FES_IN_LEFT);CK(p.sel==0 && p.detail_first==0 && fsp_input(&p,FES_IN_ACCEPT)==FSP_SIGN);
    CK(fsp_input(&p,FES_IN_BACK)==FSP_PAGE && p.page==0);
    CK(fsp_input(&p,FES_IN_BACK)==FSP_LEAVE);
    CK(fe_reward_availability(NULL)==0 && fe_reward_availability(&s)==0);
    /* The availability gate scans every slot, regardless of stage or whether
     * the saved key resolves in the catalogue (0x5009e0–0x500a3e). */
    for (int st=0; st<CD_MAX_STAGES; st++) {
        s.sponsor[st]=999;
        CK(fe_reward_availability(&s)==(1u<<FE_REWARD_SPONSORS));
        s.sponsor[st]=0;
    }
    s.mag_mask=1; CK(fe_reward_availability(&s)==(1u<<FE_REWARD_MAGAZINES));
    s.dvd_mask=1; CK(fe_reward_availability(&s)==((1u<<FE_REWARD_MAGAZINES)|(1u<<FE_REWARD_DVD)));
    s.sponsor[CD_MAX_STAGES-1]=999; /* The retail gate counts even future or unknown records. */
    CK(fe_reward_availability(&s)==((1u<<FE_REWARD_COUNT)-1));
    fsp_open_rewards(&p,&cd,&s); CK(p.n==0);
    {
        UgFngObject objects[8] = {0}; UgNode nodes[8] = {0}; GvScreen screen = {0};
        objects[0].name_hash=0xf13f76b4u; /* sponsor name */
        objects[1].name_hash=0xb04669e3u; /* logo */
        objects[2].is_text=1; objects[2].text="99999";
        objects[3].name_hash=0x195d8d22u; /* race purse, even without sample text */
        objects[4].name_hash=ug_hash_upper("SideScroll_Handle");
        objects[5].name_hash=ug_hash_upper("SideScroll_Arrow_1");
        objects[6].name_hash=ug_hash_upper("SideScroll_Arrow_2");
        objects[7].name_hash=0xfcc58ddau; /* first detail row */
        for (int i=0;i<8;i++) nodes[i].obj=&objects[i];
        screen.loaded=1; screen.scene.nodes=nodes; screen.scene.n=8;
        p.sel=2; p.detail_first=1; p.detail_count=12;
        strcpy(p.detail_rows[0], "stale");
        CK(fsp_sync(&p,&screen)==1);
        CK(p.sel==0 && p.detail_first==0 && p.detail_count==0 && !p.detail_rows[0][0]);
        CK(fsp_input(&p,6)==FSP_NONE && p.detail_first==0);
        CK(nodes[0].app_hidden && nodes[1].app_hidden && nodes[2].app_hidden && nodes[3].app_hidden);
        CK(nodes[4].app_hidden && nodes[5].app_hidden && nodes[6].app_hidden && nodes[7].app_hidden);
        CK(fsp_input(&p,FES_IN_ACCEPT)==FSP_NONE && p.page==2);
        CK(fsp_input(&p,FES_IN_LEFT)==FSP_NONE && p.sel==0);
        CK(fsp_input(&p,FES_IN_RIGHT)==FSP_NONE && p.sel==0);
        CK(fsp_input(&p,FES_IN_BACK)==FSP_LEAVE);
    }
    s.mag_mask=0; s.dvd_mask=0; s.sponsor[CD_MAX_STAGES-1]=0;
    /* A missing host hash does not discard later resolved stage entries. */
    s.sponsor[0]=999; s.sponsor[1]=101; s.sponsor[2]=100;
    fsp_open_rewards(&p,&cd,&s);
    CK(p.n==2 && p.offer[0].hash==101 && p.offer[1].hash==100);
    s.sponsor[0]=s.sponsor[1]=0;
    s.sponsor[2]=100; s.sponsor[4]=101;
    cd.nrace=2; cd.race[0].stage=2; cd.race[0].category=CD_CAT_URL; cd.race[0].purse=250;
    cd.race[1].stage=4; cd.race[1].category=CD_CAT_URL; cd.race[1].purse=500;
    fsp_open_rewards(&p,&cd,&s);
    CK(p.n==1 && p.offer[0].hash==100);
    s.stage=4;
    fsp_open_rewards(&p,&cd,&s);
    CK(p.n==2 && p.page==2 && p.offer[0].hash==100 && p.url_purse==500);
    CK(!strcmp(fsp_package(&p),"UI_RewardsSponsor.fng"));
    CK(fsp_input(&p,FES_IN_LEFT)==FSP_NONE && p.sel==0);
    CK(fsp_input(&p,FES_IN_RIGHT)==FSP_NONE && p.sel==1 && p.offer[1].hash==101 &&
       p.offer[1].signing==1001 && p.offer[1].race_purse==201 && p.url_purse==500);
    CK(fsp_input(&p,FES_IN_RIGHT)==FSP_NONE && p.sel==1);
    CK(fsp_input(&p,FES_IN_LEFT)==FSP_NONE && p.sel==0);
    CK(fsp_input(&p,FES_IN_BACK)==FSP_LEAVE);
    for (int st=0; st<CD_MAX_STAGES; st++) s.sponsor[st]=100+(st%2);
    s.stage=CD_MAX_STAGES-1;
    fsp_open_rewards(&p,&cd,&s);
    CK(p.n==CD_MAX_STAGES);
    for (int st=0; st<CD_MAX_STAGES; st++) CK(p.offer[st].hash==100u+(unsigned)(st%2));
    /* Unresolved saved keys are omitted without disturbing the order of the
     * remaining records; future stages are excluded. Retail stores pointers
     * (0x4afd44–0x4afde4), so unresolved host hashes have no retail analogue. */
    memset(s.sponsor, 0, sizeof s.sponsor);
    s.sponsor[0]=101; s.sponsor[1]=999; s.sponsor[2]=100; s.sponsor[3]=101;
    s.stage=2;
    fsp_open_rewards(&p,&cd,&s);
    CK(p.n==2 && p.offer[0].hash==101 && p.offer[1].hash==100);
    CK(fsp_input(&p,FES_IN_RIGHT)==FSP_NONE && p.sel==1);
    CK(fsp_input(&p,FES_IN_RIGHT)==FSP_NONE && p.sel==1);
    s.stage=2;
    FeMenu *menu=fem_create("/missing",NULL,0);CK(menu!=NULL);
    fem_open_sponsor(menu,&cd,&s);
    CK(fem_screen(menu)==FEM_SCR_SPONSOR);
    CK(input(menu,SDL_KEYDOWN,SDLK_RETURN).kind==FEM_REQ_NONE);
    input(menu,SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    CK(input(menu,SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_A).kind==FEM_REQ_NONE);
    input(menu,SDL_KEYDOWN,SDLK_LEFT);
    FemRequest r=input(menu,SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_A);
    CK(r.kind==FEM_REQ_SPONSOR_SIGN && r.sponsor_index==0);
    fem_sponsor_signed(menu,1000);
    CK(input(menu,SDL_KEYDOWN,SDLK_RETURN).kind==FEM_REQ_CAREER_ROAM);
    /* Reward options retain locked entries in the movement order, reject their
     * selection and return to the crib on Back (0x4afbc0–0x4afcd1,
     * 0x51fa23–0x51fb37, 0x543da3–0x543ddb, 0x543d30–0x54411d). */
    fem_open_crib_rewards(menu, 1u << FE_REWARD_DVD);
    CK(fem_screen(menu)==FEM_SCR_CRIB_REWARDS);
    CK(input(menu,SDL_KEYDOWN,SDLK_RETURN).kind==FEM_REQ_NONE);
    CK(fem_screen(menu)==FEM_SCR_CRIB_REWARDS);
    input(menu,SDL_KEYDOWN,SDLK_RIGHT);
    r=input(menu,SDL_KEYDOWN,SDLK_RETURN);
    CK(r.kind==FEM_REQ_CRIB_REWARD && r.event_id==FE_REWARD_DVD);
    fem_open_crib_rewards(menu, 0);
    CK(input(menu,SDL_KEYDOWN,SDLK_ESCAPE).kind==FEM_REQ_NONE);
    CK(fem_screen(menu)==FEM_SCR_CRIB);
    fem_destroy(menu);
    /* Each available category dispatches its own ID after moving across
     * locked entries (0x4afbc0–0x4afcd1, 0x543da3–0x543ddb). */
    for (int target=0; target<FE_REWARD_COUNT; target++) {
        menu=fem_create("/missing",NULL,0); CK(menu!=NULL);
        fem_open_crib_rewards(menu, 1u << target);
        for (int i=0; i<target; i++) {
            CK(input(menu,SDL_KEYDOWN,SDLK_RETURN).kind==FEM_REQ_NONE);
            input(menu,SDL_KEYDOWN,SDLK_RIGHT);
        }
        r=input(menu,SDL_KEYDOWN,SDLK_RETURN);
        CK(r.kind==FEM_REQ_CRIB_REWARD && r.event_id==target);
        /* Host return preserves focus; a newly locked category must still
         * reject selection (0x4afbc0–0x4afcd1, 0x543da3–0x543ddb). */
        fem_open_crib_rewards(menu, 0);
        CK(input(menu,SDL_KEYDOWN,SDLK_RETURN).kind==FEM_REQ_NONE);
        fem_open_crib_rewards(menu, 1u << target);
        r=input(menu,SDL_KEYDOWN,SDLK_RETURN);
        CK(r.kind==FEM_REQ_CRIB_REWARD && r.event_id==target);
        fem_destroy(menu);
    }
    /* Exercise every availability combination through the real menu. Locked
     * entries remain focusable (0x51fa23–0x51fb37) but Select is gated
     * by +0x22 (0x543da3–0x543ddb). */
    for (unsigned mask=0; mask<(1u<<FE_REWARD_COUNT); mask++) {
        for (int target=0; target<FE_REWARD_COUNT; target++) {
            menu=fem_create("/missing",NULL,0); CK(menu!=NULL);
            fem_open_crib_rewards(menu, mask);
            for (int i=0; i<target; i++) input(menu,SDL_KEYDOWN,SDLK_RIGHT);
            r=input(menu,SDL_KEYDOWN,SDLK_RETURN);
            if (mask & (1u<<target))
                CK(r.kind==FEM_REQ_CRIB_REWARD && r.event_id==target);
            else {
                CK(r.kind==FEM_REQ_NONE && fem_screen(menu)==FEM_SCR_CRIB_REWARDS);
                CK(input(menu,SDL_KEYDOWN,SDLK_ESCAPE).kind==FEM_REQ_NONE);
                CK(fem_screen(menu)==FEM_SCR_CRIB);
            }
            fem_destroy(menu);
        }
    }
    /* The menu routes Back through the cover reader before leaving its
     * selector (0x54b259–0x54b28a); sponsor Back leaves its viewer
     * through the shared handler (0x543d30–0x54411d). */
    for (int dvd=0; dvd<2; dvd++) {
        CareerState state = {0};
        state.mag_mask=1; state.dvd_mask=1;
        menu=fem_create("/missing",NULL,0); CK(menu!=NULL);
        if (dvd) fem_open_dvd_covers(menu,&state,&cd);
        else fem_open_magazines(menu,&state,&cd,0);
        CK(fem_screen(menu)==FEM_SCR_MAGAZINE);
        CK(input(menu,SDL_KEYDOWN,SDLK_RETURN).kind==FEM_REQ_NONE);
        CK(input(menu,SDL_KEYDOWN,SDLK_ESCAPE).kind==FEM_REQ_NONE);
        CK(fem_screen(menu)==FEM_SCR_MAGAZINE);
        CK(input(menu,SDL_KEYDOWN,SDLK_ESCAPE).kind==FEM_REQ_CAREER_ROAM);
        fem_destroy(menu);
    }
    menu=fem_create("/missing",NULL,0); CK(menu!=NULL);
    fem_open_signed_sponsors(menu,&cd,&s);
    CK(fem_screen(menu)==FEM_SCR_SPONSOR);
    CK(input(menu,SDL_KEYDOWN,SDLK_ESCAPE).kind==FEM_REQ_CAREER_ROAM);
    fem_destroy(menu);
    printf("fe_sponsor_test: %d checks, %d failures\n",checks,fails);return fails!=0;
}
