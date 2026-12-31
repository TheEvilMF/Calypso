// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * What is done to a microphone's sound before it goes to other people: what the player's own loudspeakers play is taken out of it, then the hum and hiss of the
 * room, then it gets the loudness everybody has, and it is said whether somebody speaks at all. 16 kHz mono, blocks of 16 ms, one block late.
 * Only the arithmetic, like voice_codec.h: no clock, no threads, no device.
 */
#ifndef VOICE_IN_H
#define VOICE_IN_H
#include "voice_codec.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { VI_BLOCK = 256, VI_FFT = 512, VI_LINES = VI_FFT / 2 + 1, VI_PLACES = 8, VI_PARTS = 12 /* blocks: the way from the mixer through loudspeaker and room back into the microphone, 192 ms */ };

typedef struct {
    vc_cpx tw[VI_FFT]; float win[VI_FFT];
    float hp[3][4];                                             /* against rumble: the microphone, the loudspeakers' left and right */
    /* the loudspeakers (two channels) */
    float play_last[2][VI_BLOCK]; vc_cpx play[VI_PARTS][2][VI_LINES]; int newest;
    vc_cpx way[2][VI_PARTS][2][VI_LINES];                       /* how each of them comes back: 0 what is used, 1 what learns */
    float play_power[VI_LINES], loudest[VI_PLACES], comes[VI_PLACES], share, d_slow, d_var; int turn; int plays; float learnt, leak, left, pey, pyy, eh[VI_LINES], yh[VI_LINES];
    /* the room */
    float last[VI_BLOCK], echo_last[VI_BLOCK], over[VI_BLOCK]; float smooth[VI_LINES], low[VI_LINES], low_next[VI_LINES], noise[VI_LINES], was[VI_LINES], back[VI_LINES]; int blocks;
    /* the speaker */
    float loud, gain; int speaks, hang; float over_noise, level, early[3][VI_BLOCK]; int turn3, kept;
} voice_in;
void voice_in_start(voice_in* v);
/* mic: VI_BLOCK samples. play: what the loudspeakers got at that time or somewhat earlier, left and right, NULL = nothing. others: somebody else's voice is heard here now.
 * always: no button tells us that he wants to speak, so it has to be plain. out: VI_BLOCK samples. 1 = he speaks (a little longer: words have pauses). */
int  voice_in_block(voice_in* v, const float* mic, const float* const play[2], int others, int always, float* out);

#ifdef __cplusplus
}
#endif
#endif
