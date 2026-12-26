#include "replay_screen.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    UgAssets assets; ReplayScreen s; char error[256]; const char *path = getenv("OPENUG2_DATA");
    const int keys[] = {'[', '\r', ',', ']', 'c', 27, 'p'};
    if (!path || !*path) { puts("replay-screen-check: SKIP (OPENUG2_DATA not set)"); return 77; }
    if (!ug_assets_open_ingame(&assets,path,NULL,error,sizeof error)) { fprintf(stderr,"%s\n",error); return 1; }
    assert(replay_screen_open(&s,&assets));
    for (int i=0;i<7;i++) {
        assert(replay_screen_key(&s,keys[i]) == (ReplayAction)(i+1));
        replay_screen_reveal(&s); replay_screen_sync(&s,0,1,3,0,30,10,NULL,0,0);
        UgNode *n=&s.view.scene.nodes[s.button[i]]; float x=n->we,y=n->wf;
        replay_screen_pointer_press(&s,x,y); assert(replay_screen_pointer_release(&s,x,y) == (ReplayAction)(i+1));
        replay_screen_reveal(&s); assert(replay_screen_input(&s,(ReplayInput)i) == (ReplayAction)(i+1)); replay_screen_reveal(&s);
    }
    assert(replay_screen_key(&s, 0x40000058) == RS_PLAY_PAUSE);
    replay_screen_sync(&s,1,2,3,0,90,84.5,NULL,0,0); assert(s.view.scene.nodes[s.button[1]].app_hidden); assert(!s.view.scene.nodes[s.button[7]].app_hidden); assert(!strcmp(s.time_text,"01:24.50"));
    replay_screen_close(&s); ug_assets_close(&assets); puts("replay-screen-check: ok"); return 0;
}
