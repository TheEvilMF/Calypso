/* The sound of the films: AC-3 (Dolby Digital) 5.1 at 48 kHz, decoded by ourselves, so that every PC has the voices. New
 * Windows installations come without a decoder for it. The decoder is Simon SAR's (project/runtime/src/ac3.cpp of his port of
 * the same game), written from ATSC A/52; read line by line and guarded for damaged data here. No Windows, no other library. */
#pragma once
#include <stdint.h>

struct TmAc3;
enum { TM_AC3_SAMPLES = 1536, TM_AC3_CHANNELS = 6 };
enum { TM_AC3_GOOD, TM_AC3_SHORT, TM_AC3_NO_SYNC, TM_AC3_BAD_CRC, TM_AC3_DAMAGED, TM_AC3_OTHER };   /* OTHER: AC-3, but not 48 kHz with 5.1 channels */

TmAc3* tm_ac3_new(void);
void   tm_ac3_free(TmAc3* a);
void   tm_ac3_dither(TmAc3* a, float how_much);      /* the noise in places the stream left empty (7.3.4): 1 as the standard has it, 0 for comparisons */
/* One frame in, always 1536 samples of six channels out, interleaved, in the console's order L C R Ls Rs LFE, 1.0 = full
 * scale. Anything but TM_AC3_GOOD: the sound before it fades out within 5 ms, silence behind. Reads nothing behind data + size. */
int    tm_ac3_decode(TmAc3* a, const uint8_t* data, uint32_t size, float* out);
