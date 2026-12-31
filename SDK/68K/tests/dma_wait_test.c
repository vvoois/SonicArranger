/* Exhaustive domain test; when cross-built and run on Amiga this also
 * exercises the actual DIVU.W instruction. Host tests use the C fallback. */
#include "dma_wait.h"
#include <stdio.h>
int main(void){
    uint32_t p;
    for(p=0;p<=65535u;++p){
        uint32_t n=2u*p+226u, q=n/227u;
        unsigned actual=wait_for_period((unsigned)p);
        if(q>65535u || actual!=2u+q || (actual-2u)*227u>n ||
           (actual-1u)*227u<=n){
            fprintf(stderr,"FAIL period=%lu wait=%u\n",(unsigned long)p,actual);
            return 1;
        }
    }
    /* The largest clamped period gives the largest wait, for any mask.
     * Prove monotonicity over the entire period domain, then exercise
     * all masks with edge values including out-of-range unsigned inputs. */
    for(p=1;p<=65535u;++p)if(wait_for_period(p)<wait_for_period(p-1))return 2;
    { static const uint32_t edge[]={0,1,112,113,114,226,227,228,856,1712,65534,65535,65536,UINT32_MAX};
      unsigned a,b,c,d,mask,i;
      for(a=0;a<14;++a)for(b=0;b<14;++b)for(c=0;c<14;++c)for(d=0;d<14;++d){
        uint32_t periods[4]={edge[a],edge[b],edge[c],edge[d]};
        for(mask=1;mask<16;++mask){
          unsigned reference=0;uint32_t peak=0;
          for(i=0;i<4;++i)if(mask&(1u<<i)){
            unsigned w=wait_for_period(periods[i]>65535u?65535u:periods[i]);
            if(w>reference)reference=w;
            if(periods[i]>peak)peak=periods[i];
          }
          if(reference!=wait_for_period(peak>65535u?65535u:peak))return 3;
        }
      }
    }
    puts("PASS: monotonicity and 576240 masked period combinations");
    puts("PASS: all 65536 DMA period inputs, exact quotient and rounding");
    return 0;
}
