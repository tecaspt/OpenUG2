#include "options_menu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void tick(OptionsMenu *m){om_update(m,2);}
static void every_profile_row(void) {
    static StProfile profile, loaded;
    static unsigned char before[ST_PAYLOAD_SIZE], after[ST_PAYLOAD_SIZE], again[ST_PAYLOAD_SIZE];
    StGraphics gfx; StGfxCaps caps; StRegStore store;
    st_gfx_defaults(&gfx); st_gfx_caps_full(&caps,1);
    assert(st_reg_open_memory(&store)==ST_OK);
    for(int ctx=0;ctx<2;ctx++)for(int roam=0;roam<2;roam++)for(int page=0;page<4;page++) {
        if(page==1)continue;
        st_profile_defaults(&profile,0);
        OmConfig cfg; om_config_default(&cfg,ctx?OM_CTX_INGAME:OM_CTX_FRONTEND);
        cfg.profile=&profile; cfg.free_roam=roam;
        OptionsMenu menu={0}; om_open_hub(&menu,&cfg,&gfx,&caps,&store);
        for(int k=0;k<page;k++)om_input(&menu,OM_IN_RIGHT);
        om_input(&menu,OM_IN_ACCEPT);tick(&menu);
        assert(menu.screen==(page==0?OM_SCREEN_AUDIO:page==2?OM_SCREEN_GAMEPLAY:OM_SCREEN_PLAYER));
        for(int row=0;row<menu.nrows;row++) {
            st_profile_pack_payload(&profile,before);
            om_input(&menu,OM_IN_LEFT);
            st_profile_pack_payload(&profile,after);
            if(!memcmp(before,after,sizeof before)) {
                om_input(&menu,OM_IN_RIGHT);
                st_profile_pack_payload(&profile,after);
            }
            assert(memcmp(before,after,sizeof before));
            assert(om_take_profile_request(&menu));
            memset(&loaded,0,sizeof loaded);
            st_profile_unpack_payload(&loaded,after);
            st_profile_pack_payload(&loaded,again);
            assert(!memcmp(after,again,sizeof after));
            om_input(&menu,OM_IN_DOWN);
        }
        om_input(&menu,OM_IN_BACK);tick(&menu);
        assert(menu.screen==OM_SCREEN_HUB);
        om_close(&menu);
    }
    st_reg_close(&store);
}
int main(void) {
    every_profile_row();
    static StProfile profile;st_profile_defaults(&profile,0);
    OptionsMenu menu={0};OmConfig cfg;om_config_default(&cfg,OM_CTX_FRONTEND);cfg.profile=&profile;
    StGraphics gfx;StGfxCaps caps;StRegStore store;st_gfx_defaults(&gfx);st_gfx_caps_full(&caps,1);assert(st_reg_open_memory(&store)==ST_OK);
    om_open_hub(&menu,&cfg,&gfx,&caps,&store);assert(menu.cfg.ctx==OM_CTX_FRONTEND);assert(!strcmp(om_package_name(menu.cfg.ctx,menu.screen),"UI_OptionsMain.fng"));
    om_input(&menu,OM_IN_ACCEPT);tick(&menu);assert(menu.screen==OM_SCREEN_AUDIO && menu.nrows==8);
    float before=profile.audio.master;om_input(&menu,OM_IN_LEFT);assert(profile.audio.master<before);assert(om_take_profile_request(&menu));assert(!om_take_profile_request(&menu));
    om_input(&menu,OM_IN_BACK);tick(&menu);assert(menu.screen==OM_SCREEN_HUB);
    for(int i=0;i<3;i++)om_input(&menu,OM_IN_RIGHT);
    om_input(&menu,OM_IN_ACCEPT);tick(&menu);assert(menu.screen==OM_SCREEN_PLAYER);
    /* Retail order: Transmission first; Gauges is the fourth row. */
    int manual=profile.player[0].transmission,gauges=profile.player[0].gauges;
    om_input(&menu,OM_IN_RIGHT);assert(menu.nrows==11 && profile.player[0].transmission!=manual);
    for(int i=0;i<3;i++)om_input(&menu,OM_IN_DOWN);
    om_input(&menu,OM_IN_RIGHT);assert(profile.player[0].gauges!=gauges);
    for(int i=0;i<3;i++)om_input(&menu,OM_IN_DOWN);
    assert(om_row(&menu,6)->label_key==0x084bc378u && !strcmp(om_row_value_text(&menu,6,NULL),"Leader"));
    om_input(&menu,OM_IN_LEFT);assert(profile.player[0].split_time==4 && !strcmp(om_row_value_text(&menu,6,NULL),"Off"));
    om_input(&menu,OM_IN_BACK);tick(&menu);om_input(&menu,OM_IN_LEFT);om_input(&menu,OM_IN_ACCEPT);tick(&menu);assert(menu.screen==OM_SCREEN_GAMEPLAY && menu.nrows==7);
    assert(om_row(&menu,0)->label_key==0xf26a5cbfu && om_row(&menu,3)->label_key==0xbc0e6c55u);
    for(int i=0;i<3;i++)om_input(&menu,OM_IN_DOWN);
    profile.career_difficulty=2;om_input(&menu,OM_IN_RIGHT);assert(profile.career_difficulty==0);
    for(int i=0;i<3;i++)om_input(&menu,OM_IN_DOWN);
    profile.autosave=profile.save_prompt=0;                 /* Right: Off, Autosave, Prompt, Off */
    om_input(&menu,OM_IN_RIGHT);assert(profile.autosave && profile.save_prompt);
    om_input(&menu,OM_IN_RIGHT);assert(!profile.autosave && profile.save_prompt);
    om_input(&menu,OM_IN_RIGHT);assert(!profile.autosave && !profile.save_prompt);
    om_input(&menu,OM_IN_BACK);tick(&menu);om_input(&menu,OM_IN_BACK);tick(&menu);assert(!om_is_open(&menu));
    /* In game: Career Difficulty first; free roam leaves out the race rows and Ask for Transmission. */
    cfg.ctx=OM_CTX_INGAME;cfg.free_roam=1;om_open_hub(&menu,&cfg,&gfx,&caps,&store);
    om_input(&menu,OM_IN_RIGHT);om_input(&menu,OM_IN_RIGHT);om_input(&menu,OM_IN_ACCEPT);tick(&menu);
    assert(menu.screen==OM_SCREEN_GAMEPLAY && om_row(&menu,0)->label_key==0xbc0e6c55u);
    om_input(&menu,OM_IN_BACK);tick(&menu);om_input(&menu,OM_IN_RIGHT);om_input(&menu,OM_IN_ACCEPT);tick(&menu);
    assert(menu.screen==OM_SCREEN_PLAYER && menu.nrows==6);
    menu.cfg.free_roam=0;om_input(&menu,OM_IN_BACK);tick(&menu);om_input(&menu,OM_IN_ACCEPT);tick(&menu);
    assert(menu.nrows==10);om_close(&menu);
    st_reg_close(&store);puts("fe_options_test: frontend context/audio/player/gameplay/profile edits/back PASS");return 0;
}
