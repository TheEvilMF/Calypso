// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - the reader of a cellAudio ring that never runs past the writer (pure, host-independent)
 *
 * A title's audio driver that keeps the whole ring filled looks every few milliseconds how far the reader is and
 * writes up to there. It knows places only modulo the ring's length. When the reader has taken a whole round between
 * two looks, the driver takes the empty ring for a full one and writes nothing at all. The console rules that out: the
 * driver's thread goes before every other one there. On a PC it shares the processors with everything else, and a
 * reader that went on regardless turned 43 ms without a look into two lost rounds, 85 ms of silence (Twisted Metal,
 * 2026-12-22).
 *
 * So the last written block stays in the ring until the next one is there. The driver then always sees how much is
 * missing, no block is lost, and the way from the title to the speakers does not get longer. What the device plays
 * meanwhile: what it still has, then a filler (audio_conceal). A late block costs what it is late beyond the ring and
 * the device's queue together, instead of two rounds.
 *
 * Not written yet: a consumed block is filled with zeros of both signs in a fixed pattern. That is silence for whoever
 * reads it as sound, as on the console, but nothing a title writes, silence included.
 */

#ifndef PS3RECOMP_AUDIO_RING_H
#define PS3RECOMP_AUDIO_RING_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define AUDIO_RING_LINE 32u             /* words: an SPU's DMA writes whole 128-byte lines */
#define AUDIO_RING_SIGNS 0x5A3CC5A3u    /* the signs of a line's 32 zeros */

static inline void audio_ring_pattern(uint32_t line[AUDIO_RING_LINE])
{
    for (uint32_t i = 0; i < AUDIO_RING_LINE; i++) line[i] = (AUDIO_RING_SIGNS >> i & 1u) << 7;   /* -0.0 as a big-endian word */
}

static inline void audio_ring_clear(void* at, uint32_t bytes)
{
    uint32_t line[AUDIO_RING_LINE];
    audio_ring_pattern(line);
    for (uint32_t k = 0; k < bytes; k += sizeof line) memcpy((char*)at + k, line, sizeof line);
}

/* Has every line of the block been written to since audio_ring_clear? */
static inline bool audio_ring_written(const void* block, uint32_t bytes)
{
    uint32_t line[AUDIO_RING_LINE];
    audio_ring_pattern(line);
    for (uint32_t k = 0; k < bytes; k += sizeof line)
        if (!memcmp((const char*)block + k, line, sizeof line)) return false;
    return true;
}

typedef struct {
    uint32_t ahead;      /* written blocks in a row, from the place of reading on */
    bool     left_out;   /* the one behind them is not written, but a later one is: the title left it out */
} audio_ring_view;

static inline audio_ring_view audio_ring_look(const void* ring, uint32_t block_bytes, uint32_t nblock, uint32_t at)
{
    audio_ring_view v = { 0, false };
    while (v.ahead < nblock && audio_ring_written((const char*)ring + (at + v.ahead) % nblock * block_bytes, block_bytes)) v.ahead++;
    for (uint32_t k = v.ahead + 1u; k < nblock && !v.left_out; k++)
        v.left_out = audio_ring_written((const char*)ring + (at + k) % nblock * block_bytes, block_bytes);
    return v;
}

typedef struct {
    bool     deep;           /* the title keeps this ring filled */
    uint32_t filled;         /* blocks taken in a row with more than half of the ring written */
    bool     held;
    uint64_t since;          /* held since, ns */
} audio_ring_state;

/* The reader has taken a block, `ahead` written ones from it on. A whole round of them makes the ring a deep one. That
 * takes a title that goes on filling it: not one that clears the ring once, and not one that writes just ahead of the
 * reader (Sony's mixer for films writes the very block that is read next). */
static inline void audio_ring_taken(audio_ring_state* s, uint32_t ahead, uint32_t nblock)
{
    s->filled = ahead > nblock / 2u ? s->filled + 1u : 0u;
    if (s->filled >= nblock) s->deep = true;
}

typedef enum {
    AUDIO_RING_TAKE,         /* the next block, whatever is in it */
    AUDIO_RING_HOLD,         /* nothing: the ring stays as it is; ask again in a moment */
    AUDIO_RING_LET_GO        /* held for `limit` ns, the title has stopped: go on as the console does, from here on */
} audio_ring_action;

static inline audio_ring_action audio_ring_decide(audio_ring_state* s, audio_ring_view v, uint64_t now, uint64_t limit)
{
    if (!s->deep || v.ahead >= 2u || v.left_out) {
        s->held = false;
        return AUDIO_RING_TAKE;
    }
    if (!s->held) { s->held = true; s->since = now; }
    if (now - s->since < limit) return AUDIO_RING_HOLD;
    memset(s, 0, sizeof *s);
    return AUDIO_RING_LET_GO;
}

/* What the device gets while a block is missing: the sound just played, backwards and fading out within 21 ms, then
 * silence. The first block after it is faded in over the rest. No click at either end. */
#define AUDIO_CONCEAL_FRAMES 1024u
#define AUDIO_CONCEAL_JOIN   128u
typedef struct {
    float    past[AUDIO_CONCEAL_FRAMES][2];
    uint32_t at;             /* where the next frame goes */
    uint32_t gap;            /* frames filled so far, AUDIO_CONCEAL_FRAMES at most; 0: none */
} audio_conceal;

static inline float audio_conceal_frame(const audio_conceal* c, uint32_t k, int ch)
{
    if (k >= AUDIO_CONCEAL_FRAMES) return 0.0f;
    return c->past[(c->at - 1u - k) % AUDIO_CONCEAL_FRAMES][ch] * (1.0f - (float)k / AUDIO_CONCEAL_FRAMES);
}

/* A block of filler (stereo). */
static inline void audio_conceal_fill(audio_conceal* c, float* out, uint32_t frames)
{
    for (uint32_t i = 0; i < frames; i++, c->gap += c->gap < AUDIO_CONCEAL_FRAMES)
        for (int ch = 0; ch < 2; ch++) out[i * 2u + (uint32_t)ch] = audio_conceal_frame(c, c->gap, ch);
}

/* Every block of the title (stereo) on its way to the device: unchanged, but for the join after a gap. */
static inline void audio_conceal_block(audio_conceal* c, float* block, uint32_t frames)
{
    if (c->gap) {
        for (uint32_t i = 0; i < AUDIO_CONCEAL_JOIN && i < frames; i++) {
            const float in = (float)(i + 1u) / (AUDIO_CONCEAL_JOIN + 1u);
            for (int ch = 0; ch < 2; ch++) {
                float* const s = &block[i * 2u + (uint32_t)ch];
                *s = *s * in + audio_conceal_frame(c, c->gap + i, ch) * (1.0f - in);
            }
        }
        c->gap = 0;
    }
    for (uint32_t i = 0; i < frames; i++, c->at = (c->at + 1u) % AUDIO_CONCEAL_FRAMES)
        memcpy(c->past[c->at], block + i * 2u, 2u * sizeof(float));
}

#endif /* PS3RECOMP_AUDIO_RING_H */
