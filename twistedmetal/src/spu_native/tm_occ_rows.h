// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The pixel loop of the game's occlusion jobs, eight pixels a step instead of four.
 *
 * Four times a frame the game thread waits for these jobs (Graphics/Occlusion.cpp): 0x00E5B580 draws the things that hide others into a
 * depth picture of 384x224, 0x00E58700 (lights) and 0x00E55600 (boxes) ask that picture what can be seen. Nearly all of their time is one
 * loop: depth = a / w + b for eight pixels a round, two estimates of 1/w one after the other. tools/occ_rows.py puts a call of one of
 * these two in front of that loop (src/spu_gen/job_*, spu_regions.c). They do all rounds but the last, which the loop itself does: so
 * every register behind it is what the loop would have left. A row with values that are not ordinary, and a row of two rounds, is the
 * loop's alone. 18.7 -> 5.9 ns a round; same bits as the loop (tests/occ_rows/occ_rows_test.py, which cuts the loops out of the jobs).
 * TM_OCC_ROWS=0: off; =ab: by TM_AB's halves. */
#pragma once
#include "spu_region.h"
#if SPU_REGIONS_OK && defined(__AVX2__)
#include <immintrin.h>
int tm_occ_rows_on(void);                                                   /* tm_occ_rows.c */

/* fi(x, frest(x)) of eight numbers: the rules of spu_helpers.h in whole numbers */
static inline __attribute__((always_inline)) __m256i tm_occ_rcp(__m256i x)
{
    const __m256i idx = _mm256_and_si256(_mm256_srli_epi32(x, 18), _mm256_set1_epi32(31)), row = _mm256_srli_epi32(idx, 3);
    __m256i t = _mm256_permutevar8x32_epi32(_mm256_loadu_si256((const __m256i*)spu_frest_fraction_lut), idx);
    for (int k = 1; k < 4; k++)
        t = _mm256_blendv_epi8(t, _mm256_permutevar8x32_epi32(_mm256_loadu_si256((const __m256i*)(spu_frest_fraction_lut + 8 * k)), idx),
                               _mm256_cmpeq_epi32(row, _mm256_set1_epi32(k)));
    const __m256i xe = _mm256_and_si256(_mm256_srli_epi32(x, 23), _mm256_set1_epi32(255));
    const __m256i re = _mm256_sub_epi32(_mm256_set1_epi32(253), xe);        /* ordinary numbers only (tm_occ_plain) */
    const __m256i y = _mm256_and_si256(x, _mm256_set1_epi32(0x7FFFF)), b19 = _mm256_slli_epi32(_mm256_srli_epi32(t, 10), 19);
    const __m256i sy = _mm256_mullo_epi32(_mm256_and_si256(t, _mm256_set1_epi32(0x3FF)), y);
    const __m256i big = _mm256_cmpeq_epi32(_mm256_max_epu32(b19, sy), b19), d = _mm256_sub_epi32(b19, sy);
    const __m256i fr = _mm256_and_si256(_mm256_blendv_epi8(_mm256_srli_epi32(d, 8), _mm256_srli_epi32(d, 9), big), _mm256_set1_epi32(0x7FFFFF));
    const __m256i e2 = _mm256_sub_epi32(re, _mm256_andnot_si256(big, _mm256_set1_epi32(1)));
    return _mm256_or_si256(_mm256_slli_epi32(e2, 23), fr);
}
/* may rounds of this row be done here? w stays between 2^-40 and 2^40 from end to end (equal steps; the end taken one step too far), a and b below 2^40 */
static inline __attribute__((always_inline)) int tm_occ_plain(uint32_t s6, uint32_t left, V w, V step, V a, V b, V mask)
{
    if (left < 4u || left > 512u || (s6 & 15u) || s6 + 16u * left > 0x3FFF0u) return 0;
    const __m128 lo = _mm_set1_ps(0x1p-40f), hi = _mm_set1_ps(0x1p40f), mag = _mm_castsi128_ps(_mm_set1_epi32(0x7FFFFFFF));
    const __m128 w0 = spr_f(w), w9 = _mm_add_ps(w0, _mm_mul_ps(spr_f(step), _mm_set1_ps((float)(2u * left - 2u))));
    const __m128 ok = _mm_and_ps(_mm_and_ps(_mm_and_ps(_mm_cmpge_ps(w0, lo), _mm_cmple_ps(w0, hi)), _mm_and_ps(_mm_cmpge_ps(w9, lo), _mm_cmple_ps(w9, hi))),
                                 _mm_and_ps(_mm_cmple_ps(_mm_and_ps(spr_f(a), mag), hi), _mm_cmple_ps(_mm_and_ps(spr_f(b), mag), hi)));
    const V want = _mm_setr_epi32(0x00010405, 0x08090C0D, 0x10111415, 0x18191C1D);     /* the upper halves of both words */
    return _mm_movemask_ps(ok) == 15 && _mm_movemask_epi8(_mm_cmpeq_epi32(mask, want)) == 0xFFFF && tm_occ_rows_on();
}
typedef struct { __m256 a, b; __m128 w, step; } tm_occ_row;
static inline __attribute__((always_inline)) tm_occ_row tm_occ_begin(V w, V step, V a, V b)
{
    tm_occ_row o = { _mm256_set_m128(spr_f(a), spr_f(a)), _mm256_set_m128(spr_f(b), spr_f(b)), spr_f(w), spr_f(step) };
    return o;
}
/* the next eight depths, 0 to FFFF */
static inline __attribute__((always_inline)) __m128i tm_occ_next(tm_occ_row* o)
{
    const __m128 w1 = _mm_add_ps(o->w, o->step);
    const __m256 r = _mm256_castsi256_ps(tm_occ_rcp(_mm256_castps_si256(_mm256_set_m128(w1, o->w))));
    const __m256i u = _mm256_cvttps_epi32(_mm256_mul_ps(_mm256_min_ps(_mm256_fmadd_ps(o->a, r, o->b), _mm256_set1_ps(1.0f)), _mm256_set1_ps(65536.0f)));
    o->w = _mm_add_ps(o->step, w1);
    return _mm_packus_epi32(_mm256_castsi256_si128(u), _mm256_extracti128_si256(u, 1));
}
/* the picture's numbers, first byte the higher one, to this processor's and back; and to a register's order */
#define TM_OCC_BS _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14)
#define TM_OCC_REG(v) _mm_shufflehi_epi16(_mm_shufflelo_epi16((v), 0xB1), 0xB1)

/* drawing: picture = the smaller of picture and depth. Returns the rounds it did. */
static inline __attribute__((always_inline)) uint32_t tm_occ_draw(uint8_t* ls, uint32_t* at, uint32_t left, V* last, V* w, V step, V a, V b, V mask)
{
    if (!tm_occ_plain(*at, left, *w, step, a, b, mask)) return 0;
    const uint32_t n = left - 2u;                       /* the loop would do left - 1 */
    const __m128i bs = TM_OCC_BS; tm_occ_row o = tm_occ_begin(*w, step, a, b);
    spr_st(ls, *at, *last);
    __m128i* p = (__m128i*)(ls + *at);
    for (uint32_t i = 0; i < n; i++) {
        p++;
        _mm_storeu_si128(p, _mm_shuffle_epi8(_mm_min_epu16(_mm_shuffle_epi8(_mm_loadu_si128(p), bs), tm_occ_next(&o)), bs));
    }
    *at += 16u * n; *last = spr_ld(ls, *at); *w = spr_i(o.w);
    return n;
}
/* asking: is any depth in front of the picture? depth, pic: the last round's, seen: all before it, as the loop has them */
static inline __attribute__((always_inline)) uint32_t tm_occ_test(const uint8_t* ls, uint32_t* at, uint32_t left, V* depth, V* pic, V* seen, V* w, V step, V a, V b, V mask)
{
    if (!tm_occ_plain(*at, left, *w, step, a, b, mask)) return 0;
    const uint32_t n = left - 2u;
    const __m128i bs = TM_OCC_BS; tm_occ_row o = tm_occ_begin(*w, step, a, b);
    __m128i s = _mm_setzero_si128(), v = s, q = s; const __m128i* p = (const __m128i*)(ls + *at);
    for (uint32_t i = 0; i < n; i++) {
        v = tm_occ_next(&o); q = _mm_shuffle_epi8(_mm_loadu_si128(p++), bs);
        s = _mm_or_si128(s, _mm_xor_si128(_mm_cmpeq_epi16(_mm_max_epu16(q, v), v), _mm_set1_epi32(-1)));
    }
    *seen = spr_or(spr_or(*seen, spr_clgth(*pic, *depth)), TM_OCC_REG(s));
    *depth = TM_OCC_REG(v); *pic = TM_OCC_REG(q); *at += 16u * n; *w = spr_i(o.w);
    return n;
}
#define TM_OCC_ROWS 1
#endif
