#include <stdio.h>
#include <stdlib.h>
#include "nis_flyover.h"
int main(int argc,char **argv) {
    int n=argc>1?atoi(argv[1]):7;
    if(n<2) return 2;
    NisFlyoverPose end={{1688.3f,-882.3f,35},{1695.2f,-883.6f,33},0.9f,{0,0}}, p;
    for(int i=0;i<n;i++) {
        int tick=(int)((long long)i*NIS_FLYOVER_TICKS/(n-1));
        nis_flyover_sample(tick,&end,&p);
        printf("%d eye %.3f %.3f %.3f look %.3f %.3f %.3f\n",tick,
               p.eye[0],p.eye[1],p.eye[2],p.look[0],p.look[1],p.look[2]);
    }
    return 0;
}
