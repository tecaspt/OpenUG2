#include "flight_rec.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static long size(const char *p){FILE*f=fopen(p,"rb");if(!f)return -1;fseek(f,0,SEEK_END);long n=ftell(f);fclose(f);return n;}
int main(int c,char **v){
    const char *p=c>1?v[1]:"build/scratch/fr.log";char prev[600];snprintf(prev,sizeof prev,"%s.prev",p);remove(p);remove(prev);
    fr_line('P',"ignored");assert(!fr_on()&&!fr_every_second(0));
    assert(fr_open(p)&&!fr_open(p));fr_frame(1.0);fr_line('P',"%d\t%.1f",7,2.5);assert(size(p)==0);
    fr_frame(3.5);char b[64]={0};FILE*f=fopen(p,"rb");assert(fread(b,1,63,f)>0);fclose(f);assert(!strcmp(b,"1.00\tP\t7\t2.5\n"));
    assert(fr_every_second(0)&&!fr_every_second(0)&&fr_every_second(1));fr_frame(4.1);assert(fr_every_second(0));
    FrWatch w={0};float a[2]={1,0};assert(fr_changed(&w,a,2,.2f,.01f)&&!fr_changed(&w,a,2,.2f,.01f));
    a[0]=1.1f;assert(!fr_changed(&w,a,2,.2f,.01f));a[0]=1.6f;assert(fr_changed(&w,a,2,.2f,.01f));a[1]=.005f;assert(!fr_changed(&w,a,2,.2f,.01f));
    char big[400];memset(big,'x',399);big[399]=0;for(int i=0;i<30000;i++)fr_line('E',"%s",big);
    fr_close();assert(size(p)>FR_CAP-1024&&size(p)<=FR_CAP);
    assert(fr_open(p));fr_close();assert(size(prev)>FR_CAP-1024&&size(p)==0);remove(p);remove(prev);
    puts("flight_rec_test: PASS");return 0;}
