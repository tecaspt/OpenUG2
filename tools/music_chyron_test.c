#include <stdlib.h>
#include "music_chyron.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv){
    const char *root=argc>1?argv[1]:(getenv("OPENUG2_DATA")?getenv("OPENUG2_DATA"):".");UgAssets a;char msg[256];MusicChyron c;
    assert(ug_assets_open_ingame(&a,root,0,msg,sizeof msg));assert(chyron_init(&c,&a,root));
    for(int k=0;k<2;k++)for(int j=0;j<3;j++)assert(c.nodes[k][j]>=0 && c.scene[k].nodes[c.nodes[k][j]].obj->is_text);
    {   /* Retail draw order at equal depth (title trace frame 1340): end, mid, tail, logo, ring. */
        static const unsigned want[5]={0xece956c5u,0xece97828u,0x8a1c32b8u,0x5ed3f261u,0x0444e6d0u};
        UgScene *s=&c.scene[1];int next=0;ug_scene_update(s,0);
        for(int i=0;i<s->n && next<5;i++)if(s->nodes[s->order[i]].obj->name_hash==want[next])next++;
        assert(next==5);
    }
    assert(chyron_length_class("12345678901234567","","")==0);
    assert(chyron_length_class("","123456789012345678","")==1);
    assert(chyron_length_class("","","12345678901234567890123456789012345")==1);
    assert(chyron_length_class("","","123456789012345678901234567890123456")==2);
    assert(strstr(c.songs[0].text[0],"Riders on the Storm"));
    assert(strstr(c.songs[0].text[1],"Snoop Dogg"));
    assert(!strcmp(c.songs[0].text[2],"Need for Speed Underground 2 Exclusive"));
    assert(!strcmp(c.songs[13].text[1],"Killing Joke"));
    assert(!strcmp(c.songs[13].text[2],"Killing Joke"));
    chyron_update(&c,0,1,1,3.9f);assert(c.state==1);chyron_update(&c,0,1,1,.2f);assert(c.state==2);
    assert(c.scene[1].nodes[c.nodes[1][0]].text_override==c.songs[0].text[0]);
    assert(c.scene[1].nodes[c.nodes[1][2]].text_override==c.songs[0].text[2]);
    assert(ug_scene_script_id(&c.scene[1],c.handler[1])==ug_hash("LONG"));
    UgCanvas cv; UgCtx ctx; ug_cv_init(&cv); ug_ctx_init(&ctx);
    ug_text_set_face(ug_assets_main_face(&a));
    chyron_update(&c,0,1,1,1.0f); chyron_draw(&c,&ctx,&cv);
    assert(cv.n>0 && ug_cv_visual_status(&cv)==UG_VIS_OK);
    ug_cv_free(&cv); ug_text_set_face(NULL);
    chyron_update(&c,0,1,0,0);assert(c.state==2 && c.mode==0);
    chyron_update(&c,0,1,1,7.3f);assert(c.state==3);
    chyron_update(&c,13,2,0,0);assert(c.state==2 && c.mode==0);
    assert(!strcmp(c.scene[0].nodes[c.nodes[0][2]].text_override,"Killing Joke"));
    chyron_update(&c,-1,2,0,0);assert(c.state==0);
    chyron_free(&c);ug_assets_close(&a);puts("music chyron: ok");return 0;
}
