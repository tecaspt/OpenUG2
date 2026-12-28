#include "drift_inputs.h"

int drift_inputs_event_group(const UG2TrackCollision *data,int event) {
    if(!data || event<=0)return -1;
    char name[32];
    int n=snprintf(name,sizeof name,"BARRIERS_%d",event);
    if(n<0 || (size_t)n>=sizeof name)return -1;
    for(size_t i=1;i<data->activation.count;i++)
        if(!strcmp((const char *)data->activation.records[i]+9,name))return (int)i;
    return -1;
}
