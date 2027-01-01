#include "style_shortcuts.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>

#define ROW 100

static void u16(unsigned char *p, unsigned v) { p[0]=(unsigned char)v; p[1]=(unsigned char)(v>>8); }
static void f32(unsigned char *p, float v) { memcpy(p,&v,sizeof v); }
static void box(unsigned char *r, unsigned type, float x, float y) {
    const float p[4][2]={{x,y},{x+10,y},{x+10,y+10},{x,y+10}};
    memset(r,0,ROW); r[0]=(unsigned char)type; u16(r+0x40,4); u16(r+0x42,ROW);
    f32(r+0x20,x); f32(r+0x24,y); f32(r+0x28,x+10); f32(r+0x2c,y+10);
    memcpy(r+0x44,p,sizeof p);
}
static int claim(StyleShortcuts *s, float x, float y) {
    const float p[2]={x,y}; return style_shortcuts_claim(s,p);
}

int main(void) {
    StyleShortcuts s={0}; unsigned char r[ROW*3], original[ROW*3];
    assert(style_shortcuts_add(&s,NULL,0));
    box(r,3,0,0); assert(style_shortcuts_add(&s,r,ROW));
    assert(!claim(&s,5,5));
    box(r,11,0,0); r[0x1a]=1; memcpy(original,r,ROW);
    assert(style_shortcuts_add(&s,r,ROW));
    assert(!memcmp(r,original,ROW));
    memset(r,0,ROW); /* The accepted payload must not be borrowed. */
    assert(claim(&s,5,5)); assert(!claim(&s,5,5));
    style_shortcuts_reset(&s);
    assert(!claim(&s,10,5)); assert(!claim(&s,5,10));
    assert(claim(&s,0,5)); style_shortcuts_reset(&s);
    assert(claim(&s,5,0)); style_shortcuts_reset(&s);
    assert(!claim(&s,NAN,5)); assert(!claim(&s,5,INFINITY));
    assert(claim(&s,5,5));
    style_shortcuts_free(&s); style_shortcuts_free(&s);

    /* An already claimed first overlap still masks the second region. */
    box(r,11,0,0); box(r+ROW,11,5,0);
    assert(style_shortcuts_add(&s,r,2*ROW));
    assert(claim(&s,2,5)); assert(!claim(&s,7,5));
    assert(claim(&s,12,5)); assert(!claim(&s,12,5));
    style_shortcuts_reset(&s); assert(claim(&s,7,5)); assert(!claim(&s,7,5));
    style_shortcuts_free(&s);

    /* Triangle within a larger bounding box: a box hit is not a polygon hit. */
    box(r,11,0,0); u16(r+0x40,3); u16(r+0x42,92);
    assert(style_shortcuts_add(&s,r,92));
    assert(!claim(&s,1,9)); assert(claim(&s,9,1));
    style_shortcuts_free(&s);

    box(r,11,0,0); assert(style_shortcuts_add(&s,r,ROW));
    box(r,11,20,0); box(r+ROW,11,40,0);
    /* A valid first record in a failing append must not be retained. */
    u16(r+ROW+0x42,0); assert(!style_shortcuts_add(&s,r,2*ROW));
    assert(!claim(&s,25,5)); assert(claim(&s,5,5));
    style_shortcuts_reset(&s); assert(claim(&s,5,5));
    box(r,11,20,0); assert(!style_shortcuts_add(&s,r,ROW-1));
    u16(r+0x42,0x43); assert(!style_shortcuts_add(&s,r,ROW));
    u16(r+0x42,101); assert(!style_shortcuts_add(&s,r,ROW));
    u16(r+0x42,ROW); u16(r+0x40,5); assert(!style_shortcuts_add(&s,r,ROW));
    u16(r+0x40,0xffff); assert(!style_shortcuts_add(&s,r,ROW));
    box(r,11,20,0); f32(r+0x20,NAN); assert(!style_shortcuts_add(&s,r,ROW));
    box(r,11,20,0); f32(r+0x44,INFINITY); assert(!style_shortcuts_add(&s,r,ROW));
    assert(!style_shortcuts_add(&s,NULL,1));
    assert(!claim(&s,25,5)); style_shortcuts_reset(&s); assert(claim(&s,5,5));
    style_shortcuts_free(&s); style_shortcuts_free(&s);
    /* Appending a second chunk preserves old claims; reset covers both chunks. */
    box(r,11,0,0); assert(style_shortcuts_add(&s,r,ROW));
    assert(claim(&s,5,5));
    box(r,3,40,0); box(r+ROW,11,20,0);
    assert(style_shortcuts_add(&s,r,2*ROW));
    assert(!claim(&s,5,5)); assert(claim(&s,25,5));
    style_shortcuts_reset(&s);
    assert(claim(&s,5,5)); assert(claim(&s,25,5));

    /* A damaged unrelated record rejects the entire append without changing claims. */
    box(r,11,40,0); box(r+ROW,3,60,0); u16(r+ROW+0x40,5);
    assert(!style_shortcuts_add(&s,r,2*ROW));
    assert(!claim(&s,5,5)); assert(!claim(&s,25,5)); assert(!claim(&s,45,5));
    style_shortcuts_reset(&s);
    assert(claim(&s,5,5)); assert(claim(&s,25,5)); assert(!claim(&s,45,5));
    style_shortcuts_free(&s);

    /* The ray rule includes the lower-left corner and excludes the other three. */
    box(r,11,0,0); assert(style_shortcuts_add(&s,r,ROW));
    assert(claim(&s,0,0)); style_shortcuts_reset(&s);
    assert(!claim(&s,10,0)); assert(!claim(&s,0,10)); assert(!claim(&s,10,10));
    style_shortcuts_free(&s);
    puts("style_shortcuts_test: PASS");
    return 0;
}
