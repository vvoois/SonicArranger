#include "internal.h"
#include <stdio.h>
static unsigned count,regs[5],vals[5];
static void record(volatile uint16_t *aud,unsigned r,uint16_t v){
    if(count>=5||r>=5)abort();regs[count]=r;vals[count++]=v;aud[r]=v;
}
#define SC_PAULA_STORE(aud,index,value) record((aud),(index),(uint16_t)(value))
#include "paula_flush.h"
int main(void){
    static const unsigned ps[]={0,112,113,114,856,65535,65536,UINT_MAX};
    static const unsigned vs[]={0,1,63,64,65,UINT_MAX};
    unsigned i,j,dirty,cache,pm,vm,t,total=0;
    for(t=0;t<4;t++)for(i=0;i<sizeof ps/sizeof *ps;i++)for(j=0;j<sizeof vs/sizeof *vs;j++)
    for(dirty=0;dirty<2;dirty++)for(cache=0;cache<2;cache++)for(pm=0;pm<2;pm++)for(vm=0;vm<2;vm++){
        uint16_t memory[32],expected[32];unsigned r[5],v[5],n=0,k;
        Channel h={0x1234fedcu,65535,ps[i],vs[j],1,(int)dirty};
        unsigned period=SC_MAX(113,SC_MIN(65535,ps[i])),volume=SC_MIN(64,vs[j]);
        uint16_t lp=(uint16_t)(pm?period:(period^1)),lv=(uint16_t)(vm?volume:(volume^1));
        int force=dirty||!cache;uint16_t wantp=lp,wantv=lv;
        for(k=0;k<32;k++)memory[k]=expected[k]=0xabcd;
#define EXPECT(idx,val) do{r[n]=(idx);v[n++]=(uint16_t)(val);expected[8*t+(idx)]=(uint16_t)(val);}while(0)
        if(dirty){EXPECT(0,0x1234);EXPECT(1,0xfedc);EXPECT(2,65535);}
        if(force||lp!=period){EXPECT(3,period);wantp=(uint16_t)period;}
        if(force||lv!=volume){EXPECT(4,volume);wantv=(uint16_t)volume;}
        count=0;sc_flush_direct(&h,memory+8*t,&lp,&lv,period,volume,force);
        if(count!=n||lp!=wantp||lv!=wantv||h.dirty||h.dma!=1||memcmp(memory,expected,sizeof memory))return 1;
        for(k=0;k<n;k++)if(regs[k]!=r[k]||vals[k]!=v[k])return 2;
        total++;
#undef EXPECT
    }
    printf("PASS: %u direct register order/cache/bounds cases\n",total);return 0;
}
