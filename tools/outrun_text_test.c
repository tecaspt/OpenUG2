#include "outrun_text.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

int main(void) {
    char out[256];
    assert(outrun_start_key(0)==0x18b97380u);
    assert(outrun_start_key(1)==0x783202b0u);
    assert(outrun_lead_key(0)==0x9b2af3c7u);
    assert(outrun_lead_key(1)==0xbfd1936fu);
    assert(outrun_result_text(out,sizeof out,1,1,"won","time:","1:32.21","reward:","100"));
    assert(!strcmp(out,"won\ntime: 1:32.21\nreward: 100"));
    assert(outrun_result_text(out,sizeof out,1,1,
        "A deliberately long translated winning caption with many words",
        "Translated elapsed time label", "1:32.21", "Translated bank reward label", "1,000"));
    assert(strlen(out)>64 && strstr(out,"\nTranslated elapsed time label 1:32.21\nTranslated bank reward label 1,000"));
    assert(outrun_result_text(out,sizeof out,1,0,"gagné","temps:","0:05.00","banque:","100"));
    assert(!strcmp(out,"gagné\ntemps: 0:05.00"));
    assert(outrun_result_text(out,sizeof out,0,1,"perdu","temps:","0:05.00","banque:","100"));
    assert(!strcmp(out,"perdu\ntemps: 0:05.00"));
    assert(!outrun_result_text(out,sizeof out,1,1,NULL,"time:","1:32.21","reward:","100") && !out[0]);
    assert(!outrun_result_text(out,sizeof out,1,1,"won","time:",NULL,"reward:","100") && !out[0]);
    assert(!outrun_result_text(out,4,1,1,"won","time:","1:32.21","reward:","100") && !out[0]);
    assert(!outrun_result_text(NULL,0,0,0,"lost","time:","0:01.00",NULL,NULL));
    puts("outrun_text_test: PASS");
    return 0;
}
