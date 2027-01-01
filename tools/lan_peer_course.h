#ifndef OPENUG2_LAN_PEER_COURSE_H
#define OPENUG2_LAN_PEER_COURSE_H

#include "lan.h"
#include "world.h"

/* Prepare an installed course using each occupied seat's stock car geometry.
 * The caller owns the returned race and slot-indexed positions. */
int peer_prepare_course(const char *data,const LanRace *settings,
                        const char *const car[LAN_PLAYERS],int own,
                        WRace *out,int *circuit,float positions[LAN_PLAYERS][3]);

#endif
