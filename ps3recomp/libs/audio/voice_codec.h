// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Speech for the way through the net: 16 kHz mono in frames of 20 ms, some 16 to 24 kbit/s, and what is heard in the place of a frame that never came.
 * Only the arithmetic: no clock, no threads, no memory of its own, nothing of a title. Everything that decides what the bits mean is done with whole
 * numbers, so two programs built with different compilers read each other.
 *
 * How it works: overlapping cosine transform (40 ms window, 320 lines of 25 Hz), the loudness of 23 bands in steps of 3 dB, every line divided by a step that follows
 * its band's loudness by half (the noise hides under the speech) and coded by a range coder; how likely a value is comes from the band's loudness and
 * from the lines beside and before it. Lines that became 0 are heard as noise of the right loudness.
 *
 * A packet (1 to 3 frames) needs no other packet to be read; a lost one costs only itself.
 */
#ifndef VOICE_CODEC_H
#define VOICE_CODEC_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { VC_RATE = 16000, VC_FRAME = 320, VC_BANDS = 23, VC_LINES = 288, VC_PACK = 3 /* frames in a packet at most */, VC_BYTES = 240 /* a packet at most */ };

typedef struct { float re, im; } vc_cpx;
/* The plain transform both ways, any n whose prime factors are small. tw: n twiddles from vc_twiddles. in and out must not be the same. */
void vc_twiddles(vc_cpx* tw, int n);
void vc_fft(const vc_cpx* in, vc_cpx* out, int n, const vc_cpx* tw);

typedef struct { float last[VC_FRAME]; } vc_enc;
void vc_enc_start(vc_enc* e);
/* frames * VC_FRAME samples (-1..1) into one packet of at most `most` bytes; fine: how good it may get, 0..6 (each 1.5 dB less noise): easy frames then take less. Its length comes back. */
int  vc_encode(vc_enc* e, const float* pcm, int frames, uint8_t* out, int most, int fine);

typedef struct {
    float half[VC_FRAME];                   /* the second half of the last window */
    float past[2 * VC_FRAME];               /* what was heard last, for a lost frame */
    int   lost; uint32_t noise;
} vc_dec;
void vc_dec_start(vc_dec* d);
/* A packet as it came from the net. How many frames are in it, their samples in pcm (frames * VC_FRAME, room for VC_PACK); 0 = this is no such packet, and nothing has changed. Any bytes are fine. */
int  vc_decode(vc_dec* d, const uint8_t* in, int len, float* pcm);
/* One frame that did not come: the voice goes on for a moment and fades away. */
void vc_conceal(vc_dec* d, float* pcm);

#ifdef __cplusplus
}
#endif
#endif
