// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* AUDIO_TRACE=<file>: every step of a block of sound on its way from the title's audio driver through its mixer
 * (a SPURS workload) to the host's device, one 48-byte record each. Off, a step costs one test of a global. */
#ifndef PS3RECOMP_AUDIO_TRACE_H
#define PS3RECOMP_AUDIO_TRACE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {
    AT_TAKE = 1,      /* the reader took a block: a = its slot | port << 8 | what was in it << 16 (0 nothing, 1 silence, 2 sound) | written blocks ahead << 20, b = frames queued in the device before it */
    AT_HOLD,          /* the reader waits for a block that is not written yet; b = frames queued */
    AT_HOLD_END,      /* a = 1: it came, 0: not in time; b = frames queued */
    AT_FILL,          /* a block of our own instead: a = port, b = frames queued */
    AT_DRIVER,        /* the title's driver starts to prepare a block: a = its address in the ring, b = 1 first, 2 last of this round */
    AT_DRIVER_END,    /* ... has prepared it (the last one: handed the round to the mixer) */
    AT_DRIVER_POLL,   /* ... waits for the round before (sys_timer_usleep) */
    AT_READY,         /* the driver asks for the mixer: b = value stored */
    AT_ADMIT,         /* the SPURS coordinator gives the mixer to a worker: a = 1 asked for, 0 an idle look */
    AT_RUN,           /* the worker starts */
    AT_RUN_END,       /* the worker is done: a = how often it looked for work */
    AT_BUSY,          /* every 100 ms and when the title's A/B setting changes: a = processors busy, per mille; b = the setting */
    AT_TICK,          /* an lv2 timer sends its event: a = us late, b = whole periods passed over */
    AT_DRY,           /* the device had nothing left to play before this block came: a = for so many us at least */
    AT_WAIT           /* one of these threads waited for a lock, up to a block ago: a = which (ps3_lend.h) | the holder's thread << 8, b = us */
};
typedef struct {
    int64_t  qpc;
    uint64_t tsc;
    uint64_t cycles;           /* of the calling thread so far (QueryThreadCycleTime): how much of a span it really ran */
    uint32_t tid, a, b;
    uint16_t cpu;
    volatile uint16_t kind;    /* written last */
    uint64_t spare;
} audio_trace_rec;
#ifdef _WIN32
extern int g_audio_trace;
void audio_trace_put(int kind, uint32_t a, uint32_t b);
#define AUDIO_TRACE(kind, a, b) do { if (g_audio_trace) audio_trace_put((kind), (uint32_t)(a), (uint32_t)(b)); } while (0)
#else
#define AUDIO_TRACE(kind, a, b) ((void)0)
#endif
#ifdef __cplusplus
}
#endif
#endif
