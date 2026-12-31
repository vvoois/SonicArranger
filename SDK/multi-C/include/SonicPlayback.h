#ifndef SONIC_PLAYBACK_H
#define SONIC_PLAYBACK_H
#include <stdint.h>
#include <stddef.h>
#if defined(_WIN32) && defined(SAP_BUILD_DLL)
#define SAP_API __declspec(dllexport)
#elif defined(_WIN32) && defined(SAP_USE_DLL)
#define SAP_API __declspec(dllimport)
#elif defined(__GNUC__)
#define SAP_API __attribute__((visibility("default")))
#else
#define SAP_API
#endif
#if defined(_WIN32)
#define SAP_CALL __cdecl
#else
#define SAP_CALL
#endif
#ifdef __cplusplus
extern "C" {
#endif
/* ABI v1 (API 1.2). All handles are owned by this library. Calls on one handle must be serialized. */
typedef struct sap_player sap_player;
enum { SAP_OK=0, SAP_ERROR=-1 };
enum { SAP_SOAR=1, SAP_PACKED=2, SAP_LH=3, SAP_ULTRA=4, SAP_PREFIXED_PACKED=5 };
enum { SAP_PAL=1, SAP_FILTER=2, SAP_INTERPOLATE=4, SAP_REPEAT=8 };
enum { SAP_LRRL=0, SAP_RLLR=1, SAP_LRLR=2, SAP_RLRL=3 };
SAP_API uint32_t SAP_CALL sap_api_version(void);
/* Returns thread-local error text, valid until the next API call on this thread. */
SAP_API const char* SAP_CALL sap_last_error(void);
/* Copies input; caller may release it immediately. Path is UTF-8. */
SAP_API sap_player* SAP_CALL sap_open_memory(const void* bytes, size_t size);
SAP_API sap_player* SAP_CALL sap_open_file(const char* utf8_path);
SAP_API void SAP_CALL sap_close(sap_player* player);
SAP_API int32_t SAP_CALL sap_format(const sap_player* player);
SAP_API int32_t SAP_CALL sap_subsong_count(const sap_player* player);
/* Subsong is zero-based; rate 2000..200000; channels 1, 2 (stereo, defaults to LRRL) or 4 (Paula order). */
SAP_API int32_t SAP_CALL sap_start(sap_player* player, int32_t subsong, uint32_t rate, uint32_t channels, uint32_t flags);
SAP_API int32_t SAP_CALL sap_stop(sap_player* player);
SAP_API int32_t SAP_CALL sap_set_repeat(sap_player* player, int32_t repeat);
/* Set stereo routing and symmetric crossfeed, 0..100. 100 = selected layout,
   50 = dual mono, 0 = reversed layout. Default LRRL/100.
   May be called before start or between renders; persists across stop/start.
   Has no effect on mono/quad. Changes apply to newly rendered frames only. */
SAP_API int32_t SAP_CALL sap_set_stereo_mix(sap_player* player, int32_t layout, int32_t percent);
/* Post-mix linear gain, 0..65536 (unity), duration in output frames.
   0 frames applies immediately. Fade to zero does not stop the module. */
SAP_API int32_t SAP_CALL sap_fade(sap_player* player,uint32_t gain,uint32_t frames);
/* Independent incoming module/subsong, using destination render settings.
   The source handle need not be started and may be closed after this call.
   automatic=0: begin at next render; automatic=1: overlap the actual end
   using bounded PCM lookahead (disables repeat). Up to 30 seconds overlap.
   Only one pending transition. The handle's loaded module metadata remains
   unchanged; sap_start restarts the originally loaded module. */
SAP_API int32_t SAP_CALL sap_crossfade(sap_player* player,const sap_player* source,int32_t subsong,uint32_t frames,int32_t automatic);
/* Fade out at the actual end (disables repeat), up to 30 seconds. */
SAP_API int32_t SAP_CALL sap_fade_at_end(sap_player* player,uint32_t frames);
/* Fade the current audible mix to silence, then finish output. Cancels a
   queued transition that has not begun; preserves an ongoing mix until mute. */
SAP_API int32_t SAP_CALL sap_fade_stop(sap_player* player,uint32_t frames);
/* Pull signed interleaved PCM16. Buffer must hold frames*channels samples.
   Call sap_start successfully before rendering; sap_stop retains the output format.
   Returns frames produced, 0 at end/stopped, -1 on error. On successful renders,
   unwritten buffer samples are zeroed.
   Requests may be larger than one second; internal chunks are bounded. Not hard real-time safe. */
SAP_API int32_t SAP_CALL sap_render(sap_player* player, int16_t* output, uint32_t frames);
#ifdef __cplusplus
}
#endif
#endif
