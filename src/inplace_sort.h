#ifndef OPENUG2_INPLACE_SORT_H
#define OPENUG2_INPLACE_SORT_H
#include <stddef.h>

/* In-place heapsort keeps runtime road queries allocation-free. */
static inline void inplace_sort_sift(unsigned char *base,size_t count,size_t size,size_t root,
                         int (*compare)(const void *,const void *)) {
    while(root<count/2) {
        size_t child=root*2+1;
        if(child+1<count && compare(base+child*size,base+(child+1)*size)<0)child++;
        if(compare(base+root*size,base+child*size)>=0)break;
        for(size_t i=0;i<size;i++) {
            unsigned char tmp=base[root*size+i];
            base[root*size+i]=base[child*size+i];base[child*size+i]=tmp;
        }
        root=child;
    }
}
static inline void inplace_sort(void *array,size_t count,size_t size,
                    int (*compare)(const void *,const void *)) {
    unsigned char *base=array;
    for(size_t i=count/2;i>0;i--)inplace_sort_sift(base,count,size,i-1,compare);
    for(size_t end=count;end>1;end--) {
        for(size_t i=0;i<size;i++) {
            unsigned char tmp=base[i];base[i]=base[(end-1)*size+i];base[(end-1)*size+i]=tmp;
        }
        inplace_sort_sift(base,end-1,size,0,compare);
    }
}
#endif
