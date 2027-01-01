/* Development clients have no room dialog. The user supplies the public
 * fingerprint seen on the host's screen before starting a guest. */
#ifndef OPENUG2_LAN_CLI_H
#define OPENUG2_LAN_CLI_H
#include "lan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline int lan_cli_parse_pin(const char *text,unsigned char pin[32]) {
    if(!text || !pin)return 0;
    int count=0;
    for(;*text;text++) {
        int v=*text;
        if(v==' ' || v==':' || v=='-')continue;
        if(v>='0' && v<='9')v-='0';
        else if(v>='a' && v<='f')v=v-'a'+10;
        else if(v>='A' && v<='F')v=v-'A'+10;
        else return 0;
        if(count==64)return 0;
        if(count%2)pin[count/2]|=(unsigned char)v;
        else pin[count/2]=(unsigned char)(v<<4);
        count++;
    }
    return count==64;
}

static inline void lan_cli_show_host(const Lan *l) {
    unsigned char pin[32];
    if(!lan_room_pin(l,pin))return;
    fputs("LAN public room fingerprint ",stdout);
    for(int k=0;k<32;k++)printf("%02X",(unsigned)pin[k]);
    putchar('\n');fflush(stdout);
}

static inline int lan_cli_join(Lan *l,const unsigned char *address,const char *name,
                               const char *car,int allow_password) {
    if(lan_state(l)==LAN_SEARCHING) {
        LanGame games[LAN_FOUND];
        int n=lan_games(l,games,LAN_FOUND);
        for(int k=0;k<n;k++) {
            if(!games[k].open || (address && memcmp(address,games[k].addr,4)))continue;
            return lan_join(l,&games[k],name,car);
        }
    } else if(lan_state(l)==LAN_JOINING) {
        if(lan_join_step(l)==LAN_COMPARE) {
            unsigned char pin[32];
            if(!lan_cli_parse_pin(getenv("OPENUG2_LAN_FINGERPRINT"),pin) || !lan_confirm_pin(l,pin)) {
                fputs("LAN join needs the matching public host fingerprint in OPENUG2_LAN_FINGERPRINT.\n",stderr);
                return 0;
            }
        } else if(lan_join_step(l)==LAN_NEED_PASSWORD) {
            if(!allow_password || !lan_submit_password(l,getenv("PASSWORD"))) {
                fputs("This room requires a password.\n",stderr);
                return 0;
            }
        }
    }
    return 1;
}
#endif
