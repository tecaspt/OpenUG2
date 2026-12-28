#include "career.h"
#include "settings.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
    CareerState s={0}, t; CareerData d={0}; unsigned char a[16384], b[16384], body[16384];
    CHECK(!cr_outrun_result_seen(&s,&d));
    size_t n=cr_serialize(&s,a,sizeof a); CHECK(n && cr_parse(&t,a,n)==ST_OK && !cr_outrun_result_seen(&t,&d));
    CHECK(cr_apply_outrun(&s,&d,0)==0 && s.outrun_result_seen);
    n=cr_serialize(&s,a,sizeof a); CHECK(n && cr_parse(&t,a,n)==ST_OK && t.outrun_result_seen);
    StContainerView view; CHECK(st_container_parse(a,n,&view)==ST_OK && view.size_b+24<sizeof body);
    memcpy(body,view.b,view.size_b);
    CHECK(body[0]==1 && body[11]==1);
    body[11]=2;
    size_t z=st_container_build(b,sizeof b,view.a,view.size_a,body,view.size_b);
    CHECK(z && cr_parse(&t,b,z)==ST_E_CORRUPT);
    /* The last released schema reserved the fourth CORE byte. */
    unsigned char head[8];
    CHECK(view.size_a==sizeof head);
    memcpy(head,view.a,sizeof head);head[4]=11;
    z=st_container_build(b,sizeof b,head,sizeof head,body,view.size_b);
    CHECK(z && cr_parse(&t,b,z)==ST_OK && !t.outrun_result_seen);
    memset(&s,0,sizeof s);s.outrun_result_seen=1;
    const unsigned char opaque[]={19,0,0,0,1,0,0,0,77,20,0,0,0,1,0,0,0,88};
    memcpy(s.extra,opaque,sizeof opaque);s.nextra=sizeof opaque;
    n=cr_serialize(&s,a,sizeof a);CHECK(n && cr_parse(&t,a,n)==ST_OK);
    CHECK(t.outrun_result_seen && t.nextra==sizeof opaque && !memcmp(t.extra,opaque,sizeof opaque));
    n=cr_serialize(&t,b,sizeof b);CHECK(n && cr_parse(&s,b,n)==ST_OK);
    CHECK(s.outrun_result_seen && s.nextra==sizeof opaque && !memcmp(s.extra,opaque,sizeof opaque));
    memset(&s,0,sizeof s); memset(&d,0,sizeof d);
    s.nsms=CD_MAX_SMS;
    for (int i=0;i<CD_MAX_SMS;++i) s.sms[i].hash=(unsigned)i+1;
    d.nsms=1; d.sms[0].name_hash=0xfedcba; d.sms[0].trigger=6;
    CHECK(cr_apply_outrun(&s,&d,0)==0 && s.outrun_result_seen && s.nsms==CD_MAX_SMS);
    n=cr_serialize(&s,a,sizeof a); CHECK(n && cr_parse(&t,a,n)==ST_OK && t.outrun_result_seen);
    memset(&s,0,sizeof s); s.outrun_wins[1]=1; CHECK(cr_outrun_result_seen(&s,&d));
    memset(&s,0,sizeof s); s.nrec=1; s.rec[0].hash=cd_hash("DDAY_EVENT_A"); s.rec[0].flags=CR_REC_WON;
    CHECK(cr_outrun_result_seen(&s,&d));
    memset(&s,0,sizeof s); s.nsms=1; s.sms[0].hash=77; s.sms[0].read=s.sms[0].deleted=1;
    d.nsms=1; d.sms[0].name_hash=77; d.sms[0].trigger=6; CHECK(cr_outrun_result_seen(&s,&d));
    d.sms[0].trigger=1; CHECK(!cr_outrun_result_seen(&s,&d));
    puts("Outrun save missing flag, zero-bank loss, roundtrip, corruption and migration: PASS");
    return 0;
}
