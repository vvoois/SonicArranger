#ifndef SC_DMA_WAIT_H
#define SC_DMA_WAIT_H
#include <stdint.h>
/* All callers clamp the old period to 0..65535. Keep the exact existing
 * 227-color-clock calculation, including its rounding and margin.
 * DIVU.W divides a 32-bit dividend by a 16-bit divisor. The maximum
 * dividend is 131296, quotient 578: no overflow and no truncation.
 * The high word is the remainder, so discard it before adding 2.
 * This changes calculation cost only, not the DMA wait contract. */
static inline unsigned wait_for_period(unsigned period){
#if SC_FAST_DMA_WAIT && defined(__m68k__) && defined(__GNUC__)
    uint32_t dividend = 2u*(uint32_t)period+226u;
    __asm__("divu.w %1,%0" : "+d"(dividend) : "d"((uint16_t)227) : "cc");
    return 2u+(uint16_t)dividend;
#else
    return 2u+(2u*(uint32_t)period+226u)/227u;
#endif
}
#endif
