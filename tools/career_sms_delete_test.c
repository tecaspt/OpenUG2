/* Receipt tombstones, schema compatibility and corruption checks. */
#include "career.h"
#include "settings.h"
#include "world_tips.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static CareerState s, t;
    static CareerData cd;
    static unsigned char buf[65536], out[65536], block[65536], header[8];
    cr_new(&s, &cd, ""); s.bank=54321; s.rep=99;
    assert(cr_sms_receive(&s,101,0) && cr_sms_receive(&s,202,1));
    assert(cr_sms_unread(&s)==1 && cr_sms_delete(&s,101));
    assert(s.nsms==2 && s.sms[0].deleted && s.sms[0].read && !cr_sms_unread(&s));
    assert(!cr_sms_delete(&s,101) && !cr_sms_read(&s,101));
    assert(!cr_sms_delete(&s,999) && !cr_sms_receive(&s,101,0));
    assert(s.bank==54321 && s.rep==99);
    size_t n=cr_serialize(&s,buf,sizeof buf); assert(n);
    assert(cr_parse(&t,buf,n)==ST_OK && t.nsms==2 && t.sms[0].deleted && t.sms[0].read);
    assert(!cr_sms_receive(&t,101,0) && cr_sms_delete(&t,202) && !cr_sms_unread(&t));
    StContainerView v; assert(st_container_parse(buf,n,&v)==ST_OK);
    assert(v.size_a==8 && v.size_b<sizeof block); memcpy(header,v.a,8); memcpy(block,v.b,v.size_b);
    size_t pos=0; while(pos+8<=v.size_b && block[pos]!=8) {
        unsigned len=(unsigned)block[pos+4]|((unsigned)block[pos+5]<<8)|((unsigned)block[pos+6]<<16)|((unsigned)block[pos+7]<<24);
        pos+=8+len;
    }
    assert(pos+20<=v.size_b && block[pos]==8);
    size_t q=pos+12;
    header[4]=11; block[q+5]=0;
    n=st_container_build(out,sizeof out,header,8,block,v.size_b);
    assert(n && cr_parse(&t,out,n)==ST_OK && !t.sms[0].deleted && t.sms[0].read);
    block[q+5]=1;
    n=st_container_build(out,sizeof out,header,8,block,v.size_b);
    assert(cr_parse(&t,out,n)==ST_E_CORRUPT);
    header[4]=12; block[q+4]=0;
    n=st_container_build(out,sizeof out,header,8,block,v.size_b);
    assert(cr_parse(&t,out,n)==ST_E_CORRUPT);
    block[q+4]=1; block[q+5]=2;
    n=st_container_build(out,sizeof out,header,8,block,v.size_b);
    assert(cr_parse(&t,out,n)==ST_E_CORRUPT);
    block[q+5]=1; block[q+6]=1;
    n=st_container_build(out,sizeof out,header,8,block,v.size_b);
    assert(cr_parse(&t,out,n)==ST_E_CORRUPT);
    block[q+6]=0; block[q+7]=1;
    n=st_container_build(out,sizeof out,header,8,block,v.size_b);
    assert(cr_parse(&t,out,n)==ST_E_CORRUPT);
    s.sms[0].deleted=2; assert(!cr_serialize(&s,buf,sizeof buf));
    s.sms[0].deleted=1; s.sms[0].read=0; assert(!cr_serialize(&s,buf,sizeof buf));
    {
        static CareerState tip; static CareerData data;
        data.nzone=1; data.zone[0].hash=777;
        data.zone[0].poly[0][0]=-1; data.zone[0].poly[0][1]=-1;
        data.zone[0].poly[1][0]=1; data.zone[0].poly[1][1]=-1;
        data.zone[0].poly[2][0]=1; data.zone[0].poly[2][1]=1;
        data.zone[0].poly[3][0]=-1; data.zone[0].poly[3][1]=1;
        data.nsms=1; data.sms[0].name_hash=303; data.sms[0].arg=777;
        data.sms[0].kind=CD_SMS_TIP; data.sms[0].trigger=15; data.sms[0].raw[12]=50;
        assert(world_tip_collect(&data,&tip,0,0)==0 && tip.bank==50);
        assert(cr_sms_delete(&tip,303) && world_tip_received(&tip,303));
        assert(world_tip_collect(&data,&tip,0,0)==-1 && tip.bank==50);
    }
    puts("career_sms_delete_test: PASS"); return 0;
}
