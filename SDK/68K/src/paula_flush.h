#ifndef SC_PAULA_FLUSH_H
#define SC_PAULA_FLUSH_H
/* Direct 16-bit MMIO writes; preserve the generic bus order and cache policy.
 * AUDxLC high/low, AUDxLEN, AUDxPER, AUDxVOL. No DMA changes here. */
#ifndef SC_PAULA_STORE
#define SC_PAULA_STORE(aud,index,value) ((aud)[(index)]=(uint16_t)(value))
#endif
static inline void sc_flush_direct(Channel *h,volatile uint16_t *aud,
                                   uint16_t *last_period,uint16_t *last_volume,
                                   unsigned period,unsigned volume,int force){
    if(h->dirty){
        SC_PAULA_STORE(aud,0,h->addr>>16);
        SC_PAULA_STORE(aud,1,h->addr);
        SC_PAULA_STORE(aud,2,h->len);
        h->dirty=0;
    }
    if(force||*last_period!=period){
        SC_PAULA_STORE(aud,3,period);*last_period=(uint16_t)period;
    }
    if(force||*last_volume!=volume){
        SC_PAULA_STORE(aud,4,volume);*last_volume=(uint16_t)volume;
    }
}
#endif
