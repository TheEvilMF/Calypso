// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * One other player's voice, from the packets as the net brings them (late, twice, in the wrong order, not at all, or made up by somebody who means harm) to an even
 * stream of sound. A packet waits just as long as this player's packets have been late lately; his clock and ours need not agree. Only the arithmetic, like
 * voice_codec.h: the caller says what time it is.
 *
 * A packet: 'V', flags (1: the last one before a pause), the number of its first frame (two bytes, the higher one first; it goes on in his pauses), then voice_codec.h's.
 */
#ifndef VOICE_LINE_H
#define VOICE_LINE_H
#include "voice_codec.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Any rate into any other, and a little faster or slower while it runs. */
enum { VR_PHASES = 32, VR_TAPS = 48, VR_ROOM = 4096 };
typedef struct { float tab[VR_PHASES + 1][VR_TAPS]; int taps, n; double at; float buf[VR_ROOM]; } voice_rate;
void voice_rate_start(voice_rate* r, int taps, double upto);      /* upto: the highest sound that stays, as a part of the incoming rate (below 0.5) */
void voice_rate_put(voice_rate* r, const float* x, int n);        /* without room the oldest go */
int  voice_rate_get(voice_rate* r, float* out, int n, double step);      /* step: how many samples of the incoming rate for one of the outgoing. How many there were; the rest of out is not touched */
int  voice_rate_ready(const voice_rate* r, double step);          /* how many voice_rate_get could give now */

enum { VL_HEAD = 4, VL_SLOTS = 32, VL_SEEN = 48 };
typedef struct {
    vc_dec dec; voice_rate rate;
    struct { uint32_t at; uint8_t has, len, end; uint8_t d[VC_BYTES]; } slot[VL_SLOTS];
    int on, ends, known; uint32_t next, newest, stop_at;             /* on: he speaks; next: the frame to be read next */
    float way[VL_SEEN]; double base; float wait; int seen, turn;    /* when his last packets came, against their numbers (ms); the quickest; how long a frame waits after that */
    uint32_t good, late, twice, lost, bad;                          /* frames, for the log and the tests */
} voice_line;
void voice_line_start(voice_line* l);
void voice_line_packet(voice_line* l, double ms, const uint8_t* d, int len);
/* The next n samples at 48 kHz (at most 960) to be heard from ms on; 0 = he is silent (out is not touched). */
int  voice_line_take(voice_line* l, double ms, float* out, int n);

#ifdef __cplusplus
}
#endif
#endif
