/* Availability styling for the tuning category carousel. */
#ifndef OPENUG2_FE_DYNO_STYLE_H
#define OPENUG2_FE_DYNO_STYLE_H
#include "gui_carousel.h"
#include "gui_view.h"
#include "fe_rewards.h"
#include <math.h>

/* Parameter title dispatch at 0x50fe90. */
static inline uint32_t fe_dyno_name_key(int id)
{
    static const uint32_t keys[25] = {
        0xfe22b6a2u,0xefdb2567u,0xb6d444b4u,0x0b161ec3u,0x93b7d1a3u,
        0x87c86448u,0xff0cbfd5u,0x534e99e4u,0x2430e6beu,0x6a71e798u,
        0x7d822b64u,0x7d822b65u,0x7d822b66u,0x7d822b67u,0x7d822b68u,
        0x7d822b69u,0x55c60293u,0xfbbdd223u,0x2308f06cu,0x3988faefu,
        0xe4eebd70u,0xd99fc2e4u,0x21d83e05u,0xc8b8fbf1u,0xfe82fde0u
    };
    return id>=0 && id<25 ? keys[id] : 0;
}
static inline int fe_dyno_endpoint_keys(int id, uint32_t *left, uint32_t *right)
{
    uint32_t a=0,b=0;
    if (id==3 || id==7) { a=0x26033125u; b=0xe66708f3u; }
    else if (id==0 || id==1 || id==2 || id==4 || id==5 || id==6)
        { a=0xe66d2a8fu; b=0xe666e852u; }
    else if (id==8) { a=0xe6692b0au; b=0xe669e1c6u; }
    else if (id==9) { a=0xcebfaa36u; b=0x95a7073du; }
    else if (id==18) { a=0x001c0cc9u; b=0x02cbdc28u; }
    else if (id>=19 && id<=22) { a=0xe66f30dbu; b=0x36c30e70u; }
    if (!a || !left || !right) return 0;
    *left=a; *right=b; return 1;
}
typedef struct {
    float name_x,name_y,value_x,value_y,left_x,right_x,arrow_y,base_x,base_y,base_w,caption_y;
} FeDynoRowLayout;
static inline int fe_dyno_row_layout(const GvAnchor *title, const GvAnchor *data,
                                     float arrow_w, float base_h, int row, int captions,
                                     float offset, FeDynoRowLayout *out)
{
    if (!title || !data || !out || !title->found || !data->found || row<0 ||
        !isfinite(arrow_w) || !isfinite(base_h) || !isfinite(offset) ||
        !(arrow_w>0) || !(base_h>0) || !isfinite(title->x) || !isfinite(title->y) ||
        !isfinite(title->w) || !isfinite(title->h) || !isfinite(data->x) ||
        !isfinite(data->y) || !isfinite(data->w) || !isfinite(data->h) ||
        !(title->w>0) || !(title->h>0) || !(data->h>0) || !(data->w>2*(arrow_w+9))) return 0;
    float tx=title->x-title->w*.5f, ty=title->y-title->h*.5f+row*title->h+offset;
    float dx=data->x-data->w*.5f, dy=data->y-data->h*.5f+row*title->h+offset;
    float ay=dy-(captions?6.f:0.f), bx=dx+arrow_w+9.f;
    *out=(FeDynoRowLayout){tx,ty-3.f,dx-50.f,dy-3.f,dx,dx+data->w-arrow_w,
                           ay,bx,ay,data->w-2.f*(arrow_w+9.f),ay+base_h};
    return 1;
}
/* Available rows consume consecutive authored widgets, starting at row 1. */
static inline int fe_dyno_row_rank(unsigned available, int row)
{
    int rank = 0;
    for (int i = 0; i < row; ++i)
        if (available & (1u << i)) ++rank;
    return rank;
}
/* Move the first visible packed row only when selection crosses a window edge. */
static inline int fe_dyno_window(int first, int selected, int count, int visible)
{
    if (count <= 0 || visible <= 0) return 0;
    if (visible > count) visible = count;
    if (selected < 0) selected = 0;
    if (selected >= count) selected = count - 1;
    if (first < 0) first = 0;
    if (first > count-visible) first = count-visible;
    if (selected < first) first = selected;
    if (selected >= first+visible) first = selected-visible+1;
    return first;
}
static inline int fe_dyno_row_anchor(const GvAnchor *anchor, float *x, float *y, float *step)
{
    if (!anchor || !anchor->found || !x || !y || !step) return 0;
    float width=fabsf(anchor->w), height=fabsf(anchor->h);
    if (!(width>0) || !(height>0) || !isfinite(width) || !isfinite(height) ||
        !isfinite(anchor->x) || !isfinite(anchor->y)) return 0;
    *x=anchor->x-width*.5f; *y=anchor->y-height*.5f-3.f; *step=height;
    return 1;
}

static inline void fe_dyno_style(GuiCarousel *carousel, UgScene *scene,
                                 unsigned available, int selected)
{
    gc_enable_fade(carousel, 1);
    for (int i = 0; i < 7; ++i)
        carousel->disabled[i] = !(available & (1u << i));
    if (selected >= 0 && selected < 7)
        fe_reward_sync_lock(scene, carousel->disabled[selected]);
}
#endif
