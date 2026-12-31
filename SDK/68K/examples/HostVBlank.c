/* Integration sketch for an existing PAL 50 Hz demo framework.
 * The framework must claim all four audio channels, disable their DMA/IRQs,
 * and supply Chip RAM, install its own VBlank or CIA timer handler, and restore
 * hardware state when finished. Do not call this from an unmodified OS task. */
#include "SonicPlayback68k.h"
#if defined(__m68k__)
static sc_player *music;
int music_init(const void *module,size_t bytes,void *chip,size_t chip_bytes){
    music=sc_open(module,bytes,0);
    if(!music)return 0;
    if(sc_tick_hz(music,0)!=50||sc_start(music,0,chip,chip_bytes,(uint32_t)(uintptr_t)chip,sc_amiga_bus(),1)!=SC_OK){sc_close(music);music=0;return 0;}
    return 1;
}
/* Invoke from existing PAL VBlank handler once per frame. */
void music_vblank(void){if(music)(void)sc_tick(music);}
/* Host removes the tick callback before calling this. */
void music_shutdown(void){sc_close(music);music=0;}
#endif
