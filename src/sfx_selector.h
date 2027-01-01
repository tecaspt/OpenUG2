/* Direct sample lists for single-player environment bank modules. */
#ifndef OPENUG2_SFX_SELECTOR_H
#define OPENUG2_SFX_SELECTOR_H
#include "sfx_bank.h"
#include "opponent_sound.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* The last relocation points at the player's list field. Check every
 * row, including those outside the range used by the current effect. */
static inline const unsigned char *sfx_selector_rows(const SfxBank *bank,unsigned refs,unsigned count) {
    if (!bank || !bank->file || !bank->samples || bank->count<=0 || !refs || !count) return NULL;
    const unsigned char *d=bank->file;
    size_t n=bank->file_len;
    if (n<0x40 || memcmp(d,"ABKC",4)) return NULL;
    size_t module=ops_u32(d+0x1c),list=ops_u32(d+0x34);
    if (module>n || n-module<0x40 || ops_u32(d+module)!=7 || d[module+0x24]!=1 ||
        list>n || n-list<4 || refs>(n-list-4)/4 || ops_u32(d+list)!=refs) return NULL;
    size_t base=ops_u32(d+module+0x2c),off=ops_u32(d+module+0x3c);
    if (base>n || off>n-base || n-base-off<0x1c) return NULL;
    size_t node=base+off;
    if (ops_u32(d+list+4*(size_t)refs)!=node+4) return NULL;
    size_t at=ops_u32(d+node+4);
    if (at>n || n-at<4 || ops_u32(d+at)!=count || count>(n-at-4)/12) return NULL;
    const unsigned char *rows=d+at+4;
    for (unsigned i=0;i<count;i++) {
        const unsigned char *p=rows+12*(size_t)i;
        if (ops_u32(p)!=0xff00 || ops_u32(p+8) || ops_u32(p+4)>(unsigned)bank->count) return NULL;
    }
    return rows;
}

/* Zero is an empty row. A nonzero selector refers to a one-based sample. */
static inline int sfx_selector_sample(const SfxBank *bank,const unsigned char *row,int *index,float *gain) {
    uint32_t id=ops_u32(row+4);
    if (!id || id>(unsigned)bank->count) return 0;
    const SfxSample *s=&bank->samples[id-1];
    if (!s->decodable || s->channels!=1 || !s->frames || !s->rate || s->sample_volume>127) return 0;
    *index=(int)id-1;
    *gain=s->sample_volume/127.f;
    return 1;
}
#endif
