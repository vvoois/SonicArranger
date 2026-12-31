/* Direct hardware bus for a host which already owns Paula and custom DMA.
 * No operating-system takeover, interrupt vector, or CIA modification. */
#include "internal.h"
#if defined(__m68k__)
static void direct_write(void *user,uint16_t reg,uint16_t value){(void)user;*(volatile uint16_t *)(uintptr_t)(0xdff000u+reg)=value;}
static unsigned scanline(void){
    volatile uint16_t *vpos=(volatile uint16_t *)(uintptr_t)0xdff004u;
    volatile uint16_t *vhpos=(volatile uint16_t *)(uintptr_t)0xdff006u;
    unsigned a,b,h;
    do { a=*vpos&1u; h=*vhpos>>8; b=*vpos&1u; } while(a!=b);
    return (a<<8)|h;
}
static void wait_lines(void *user,unsigned n){unsigned last=scanline();(void)user;/* First crossing may be partial, then n whole lines. */++n;while(n--){unsigned now;do{now=scanline();}while(now==last);last=now;}}
int sc_is_direct_bus(sc_bus b){return b.write16==direct_write;}
sc_bus sc_amiga_bus(void){sc_bus b={0,direct_write,wait_lines,0};return b;}
#endif
