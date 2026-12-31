#ifndef SC_STREAM_COMPARE_H
#define SC_STREAM_COMPARE_H
#include <stdint.h>
#include <string.h>
#ifndef SC_FAST_STREAM_COMPARE
#define SC_FAST_STREAM_COMPARE 0
#endif
static inline int sc_stream_wave_equal(const void *a,const void *b){
#if SC_FAST_STREAM_COMPARE
    if(((uintptr_t)a|(uintptr_t)b)&1u)return memcmp(a,b,128)==0;
#if defined(__m68k__) && defined(__GNUC__)
    uint16_t count=31;
    uint8_t equal;
    /* DBNE repeats while Z=1, and leaves condition codes intact. */
    __asm__ volatile("1: cmpm.l (%[a])+,(%[b])+\n\tdbne %[count],1b\n\tseq %[equal]"
       :[a] "+&a"(a),[b] "+&a"(b),[count] "+&d"(count),[equal] "=&d"(equal)::"cc","memory");
    return equal!=0;
#else
    const uint8_t *x=a,*y=b;unsigned i;
    for(i=0;i<128;i+=4){uint32_t u,v;memcpy(&u,x+i,4);memcpy(&v,y+i,4);if(u!=v)return 0;}
    return 1;
#endif
#else
    return memcmp(a,b,128)==0;
#endif
}
#endif
