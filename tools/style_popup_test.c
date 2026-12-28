#include "style_popup.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

int main(void) {
    UgStrTab english,translated;ug_strtab_init(&english);ug_strtab_init(&translated);
    assert(ug_strtab_add(&english,"TEST_STYLE","English style"));
    assert(ug_strtab_add(&translated,"TEST_STYLE","Estilo"));
    uint32_t key=ug_hash_upper("TEST_STYLE");
    assert(!strcmp(style_popup_caption(&english,key),"English style"));
    assert(!strcmp(style_popup_caption(&translated,key),"Estilo"));
    assert(!style_popup_caption(&english,key+1)[0]);
    assert(!style_popup_caption(NULL,key)[0]);
    ug_strtab_free(&english);ug_strtab_free(&translated);
    StylePopupQueue q={0};StylePopupEntry e;char text[48];
    assert(style_popup_feed(&q,34,120,1,1,1,0));
    assert(style_popup_feed(&q,36,200,2,1,1,1));
    assert(style_popup_feed(&q,21,300,3,1,0,2));
    assert(style_popup_feed(&q,16,-50,1,1,0,3));
    assert(!style_popup_take(&q,4,0,1,&e));
    assert(style_popup_take(&q,4,0,0,&e) && e.row==21);
    assert(style_popup_take(&q,4,0,0,&e) && e.row==16);
    assert(style_popup_take(&q,4,0,0,&e) && e.row==36);
    assert(!style_popup_select(&q,4,0,0,0,&e)); /* timed cannot interrupt timed */
    assert(style_popup_feed(&q,19,500,1,1,0,4));
    assert(!style_popup_select(&q,4,0,1,0,&e)); /* glow blocks immediate too */
    assert(style_popup_select(&q,4,0,0,0,&e) && e.row==19);
    assert(style_popup_feed(&q,34,300,2,2,1,10));
    assert(q.count==1 && q.entry[0].score==300);
    assert(style_popup_feed(&q,34,302,2,3,1,15));
    assert(style_popup_take(&q,1015,0,0,&e) && e.row==34 && e.phase==3);
    assert(!style_popup_feed(&q,34,0,1,2,1,16));
    assert(!style_popup_feed(&q,-1,1,1,1,0,0));
    assert(!style_popup_feed(&q,1,1,1,1,0,NAN));
    assert(style_popup_feed(&q,1,1,1,1,0,100));
    assert(!style_popup_take(&q,600.01,1,0,&e) && q.count==0);
    assert(style_popup_feed(&q,1,1,1,1,0,100));
    assert(style_popup_take(&q,600,1,0,&e));
    assert(style_popup_feed(&q,1,1,1,1,0,100));
    assert(!style_popup_take(&q,99,0,0,&e));
    for(int i=0;i<STYLE_POPUP_CAPACITY;i++)assert(style_popup_feed(&q,i,1,1,1,0,200));
    assert(q.count==STYLE_POPUP_CAPACITY);
    style_popup_format(text,sizeof text,300,3,0);assert(!strcmp(text,"+100x3"));
    style_popup_format(text,sizeof text,-51,2,0);assert(!strcmp(text,"-25x2"));
    style_popup_format(text,sizeof text,25,1,1);assert(!strcmp(text,"25"));
    style_popup_format(text,sizeof text,25,0,0);assert(!strcmp(text,"+25"));
    style_popup_format(text,sizeof text,0,1,0);assert(!strcmp(text,"0"));
    puts("style_popup_test: PASS");return 0;
}
