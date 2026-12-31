#include "stream_compare.h"
#include <stdio.h>
int main(void){
    uint16_t a[66],b[66];unsigned i,j,k;unsigned long tests=0;
    uint8_t *x=(uint8_t*)a,*y=(uint8_t*)b;
    for(i=0;i<4;i++)for(j=0;j<4;j++){
        for(k=0;k<128;k++)x[i+k]=y[j+k]=(uint8_t)(k*37+5);
        if(!sc_stream_wave_equal(x+i,y+j))return 1;
        ++tests;
        for(k=0;k<128;k++){y[j+k]^=0x81;if(sc_stream_wave_equal(x+i,y+j))return 2;y[j+k]^=0x81;++tests;}
    }
    printf("%lu waveform comparisons passed\n",tests);return 0;
}
