/* AC-3 decoder from ATSC A/52 (the numbers in the comments are the standard's sections). By Simon SAR; see tm_ac3.h.
 *
 * What damaged data can do here, and why it stays inside:
 *   - the reader (Bits) gives zeros behind the end of the frame and says so (bad); no position is used before the check
 *   - 253 coefficients is the most a channel can have (wide <= 60: 73 + 180; coupling: 37 + 12 * 18), the arrays have 256
 *   - an exponent is 0 to 24 or the frame is dropped, a pointer of the bit allocation 0 to 15 (clamp), a band 0 to 49
 *   - a frame that is dropped leaves nothing behind for the next one: State lives for one frame only
 * tests/ac3/ac3_test.py holds it against Windows' decoder and feeds it broken frames whose check sums are right. */
#include "tm_ac3.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <new>

namespace {
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32;
enum { BLOCK = 256, FULL = 5 };                         /* five channels with all of the sound; LFE has the lowest seven coefficients */
enum { CPL = 5, LOW = 6, SETS = 7 };                    /* sets of exponents: the five channels, the coupling channel, LFE */

/* ---- tables */
const u16 kRate[19] = { 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640 };
const s32 kSlowDecay[4] = { 0x0F, 0x11, 0x13, 0x15 }, kFastDecay[4] = { 0x3F, 0x53, 0x67, 0x7B };
const s32 kSlowGain[4] = { 0x540, 0x4D8, 0x478, 0x410 }, kKnee[4] = { 0x000, 0x700, 0x900, 0xB00 };
const s32 kFloor[8] = { 0x2F0, 0x2B0, 0x270, 0x230, 0x1F0, 0x170, 0x0F0, -0x800 };
const s32 kThreshold[50] = {                            /* hth at 48 kHz (7.15) */
    0x4D0, 0x4D0, 0x440, 0x400, 0x3E0, 0x3C0, 0x3B0, 0x3B0, 0x3A0, 0x3A0, 0x3A0, 0x3A0, 0x3A0, 0x390, 0x390, 0x390, 0x380, 0x380, 0x370, 0x370,
    0x360, 0x360, 0x350, 0x350, 0x340, 0x340, 0x330, 0x320, 0x310, 0x300, 0x2F0, 0x2F0, 0x2F0, 0x2F0, 0x300, 0x310, 0x340, 0x390, 0x3E0, 0x420,
    0x460, 0x490, 0x4A0, 0x460, 0x440, 0x440, 0x520, 0x800, 0x840, 0x840 };
const u8 kBand[51] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 31, 34, 37, 40, 43, 46, 49,
    55, 61, 67, 73, 79, 85, 97, 109, 121, 133, 157, 181, 205, 229, 253 };
const u8 kPointer[64] = { 0, 1, 1, 1, 1, 1, 2, 2, 3, 3, 3, 4, 4, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7, 8, 8, 8, 8, 9, 9, 9, 9, 10, 10, 10, 10, 11, 11, 11, 11,
    12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15, 15 };
const u8 kWide[16] = { 0, 0, 0, 0, 0, 0, 5, 6, 7, 8, 9, 10, 11, 12, 14, 16 };      /* bits of the two's complement mantissas */
constexpr u8 kRuns[64] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 2, 1, 1, 2, 1, 1, 2, 1, 1, 2, 1, 2, 2, 1, 2, 2, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3,
    2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6, 8, 8, 11, 14, 19, 32 };              /* how often the log-addition table (7.14) has 64, 63, ... 1 */
constexpr auto kLogAdd = [] { std::array<u8, 256> t{}; u32 at = 0; for (u32 i = 0; i < 64; i++) for (u32 n = 0; n < kRuns[i]; n++) t[at++] = (u8)(64 - i); return t; }();

struct Complex { float re, im; };
struct Tables {                                         /* window (Kaiser-Bessel, alpha 5) and rotations of the transforms (7.9.4) */
    float window[256], scale[25]; Complex turn512[128], turn256[64], fft[64]; u8 band_of[253]; u16 crc[256];
    Tables()
    {
        const double PI = 3.14159265358979323846;
        auto bessel = [](double x) { double s = 1, t = 1; for (int k = 1; k < 60; k++) { t *= x / 2 / k * (x / 2 / k); s += t; } return s; };
        double sum = 0, part[257];
        for (int i = 0; i <= 256; i++) { const double r = (i - 128) / 128.0; part[i] = sum += bessel(PI * 5 * std::sqrt(1 - r * r)); }
        for (int i = 0; i < 256; i++) window[i] = (float)std::sqrt(part[i] / sum);
        for (int k = 0; k < 128; k++) { const double a = 2 * PI * (8 * k + 1) / 4096; turn512[k] = { (float)-std::cos(a), (float)-std::sin(a) }; }
        for (int k = 0; k < 64; k++) {
            double a = 2 * PI * (8 * k + 1) / 2048; turn256[k] = { (float)-std::cos(a), (float)-std::sin(a) };
            a = 2 * PI * k / 128; fft[k] = { (float)std::cos(a), (float)std::sin(a) };
        }
        for (int i = 0; i < 25; i++) scale[i] = std::ldexp(1.0f, -i);
        for (u32 b = 0; b < 50; b++) for (u32 i = kBand[b]; i < kBand[b + 1]; i++) band_of[i] = (u8)b;
        for (u32 i = 0; i < 256; i++) { u32 c = i << 8; for (int k = 0; k < 8; k++) c = c & 0x8000 ? c << 1 ^ 0x8005 : c << 1; crc[i] = (u16)c; }
    }
};
const Tables& T() { static const Tables t; return t; }  /* made at the first film, not at the program's start */

u32 checksum(const u8* p, u32 n) { const u16* t = T().crc; u32 c = 0; while (n--) c = (c << 8 ^ t[(c >> 8 ^ *p++) & 255]) & 0xFFFF; return c; }

/* ---- reading the frame */
struct Bits {
    const u8* p; u32 end, at = 0; bool bad = false;     /* positions in bits; behind the end come zeros */
    u32 get(u32 n)                                      /* n: 1 to 16 */
    {
        if (at > end || n > end - at) { bad = true; at = end; return 0; }
        u32 x = 0; for (u32 i = at >> 3; i <= (at + n - 1) >> 3; i++) x = x << 8 | p[i];
        at += n; return x >> (7 - ((at - 1) & 7)) & ((1u << n) - 1);
    }
    s32 sget(u32 n) { return (s32)(get(n) << (32 - n)) >> (32 - n); }
    void skip(u32 n) { if (at > end || n > end - at) { bad = true; at = end; } else at += n; }
};
struct State {                                          /* what a block keeps from the one before it, within a frame */
    bool coupling, coupled[FULL]; u32 bands, size[18]; float share[FULL][18];
    u32 begin[SETS], end[SETS]; u8 exponent[SETS][256], bap[SETS][256]; float dynrng;
    s32 slow_decay, fast_decay, slow_gain, knee, floor, coarse, fine[SETS], fast_gain[SETS], fast_leak, slow_leak;
};

/* Which quantiser each coefficient has, from its exponent and the masking curve (7.2.2) */
void allocate(State& s, u32 k)
{
    const u32 start = s.begin[k], end = s.end[k]; const u8* e = s.exponent[k]; u8* bap = s.bap[k];
    bool none = !s.coarse; for (u32 i = 0; i < SETS; i++) none = none && !s.fine[i];
    if (none || start >= end || end > 253) { memset(bap, 0, 256); return; }
    s32 psd[256], band[51], excite[50], mask[50];
    const u32 b0 = T().band_of[start], b1 = T().band_of[end - 1] + 1u;
    for (u32 i = start; i < end; i++) psd[i] = 3072 - (e[i] << 7);
    for (u32 b = b0; b < b1; b++) {
        u32 i = std::max<u32>(start, kBand[b]); const u32 to = std::min<u32>(end, kBand[b + 1]); s32 x = psd[i++];
        for (; i < to; i++) { const s32 d = x - psd[i]; x = std::max(x, psd[i]) + kLogAdd[std::min(std::abs(d) >> 1, 255)]; }
        band[b] = x;
    }
    band[b1] = 0;
    const s32 fgain = s.fast_gain[k]; s32 fast, slow; u32 b;
    if (k == CPL) { b = b0; fast = (s.fast_leak << 8) + 768; slow = (s.slow_leak << 8) + 768; }
    else {                                              /* starts at 0; LFE ends with band 6, the others with band 28 or higher */
        s32 low = 0;
        auto compensate = [&](u32 b) {                  /* more room where the bass falls off steeply; the last LFE band has no neighbour to compare with */
            if (k == LOW && b == 6) return;
            const s32 x = band[b], y = band[b + 1];
            if (b < 7) { if (x + 256 == y) low = 384; else if (x > y) low = std::max(0, low - 64); }
            else if (b < 20) { if (x + 256 == y) low = 320; else if (x > y) low = std::max(0, low - 64); }
            else low = std::max(0, low - 128);
        };
        fast = slow = 0;
        for (b = 0; b < 2; b++) { compensate(b); excite[b] = band[b] - fgain - low; }
        for (bool more = true; b < 7 && more; b++) {
            compensate(b); fast = band[b] - fgain; slow = band[b] - s.slow_gain; excite[b] = fast - low;
            if (!(k == LOW && b == 6) && band[b] <= band[b + 1]) more = false;
        }
        for (; b < std::min(b1, 22u); b++) {
            compensate(b); fast = std::max(fast - s.fast_decay, band[b] - fgain); slow = std::max(slow - s.slow_decay, band[b] - s.slow_gain);
            excite[b] = std::max(fast - low, slow);
        }
    }
    for (; b < b1; b++) { fast = std::max(fast - s.fast_decay, band[b] - fgain); slow = std::max(slow - s.slow_decay, band[b] - s.slow_gain); excite[b] = std::max(fast, slow); }
    for (b = b0; b < b1; b++) { if (band[b] < s.knee) excite[b] += (s.knee - band[b]) >> 2; mask[b] = std::max(excite[b], kThreshold[b]); }
    const s32 snr = (((s.coarse - 15) * 16) + s.fine[k]) * 4;
    for (b = b0; b < b1; b++) {
        const s32 x = (std::max(mask[b] - snr - s.floor, 0) & 0x1FE0) + s.floor;
        for (u32 i = std::max<u32>(start, kBand[b]), to = std::min<u32>(end, kBand[b + 1]); i < to; i++) bap[i] = kPointer[std::clamp((psd[i] - x) >> 5, 0, 63)];
    }
}

/* Exponents come as differences, three in seven bits, each for 1, 2 or 4 coefficients (7.1.3). Writes groups * 3 * repeat of them. */
bool exponents(Bits& b, u32 first, u32 groups, u32 repeat, u8* out)
{
    s32 x = (s32)first;
    for (u32 g = 0; g < groups; g++) {
        const u32 v = b.get(7); if (v >= 125) return false;
        const u32 d[3] = { v / 25, v / 5 % 5, v % 5 };
        for (u32 k : d) { x += (s32)k - 2; if (x < 0 || x > 24) return false; for (u32 i = 0; i < repeat; i++) *out++ = (u8)x; }
    }
    return !b.bad;
}

/* ---- back to samples (7.9.4) */
void fft(Complex* z, u32 n)                             /* e^(+j...), n = 64 or 128, not scaled */
{
    for (u32 i = 1, j = 0; i < n; i++) { u32 b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(z[i], z[j]); }
    for (u32 h = 1; h < n; h *= 2) for (u32 k = 0; k < h; k++) {
        const Complex w = T().fft[k * (64 / h)];
        for (u32 i = k; i < n; i += 2 * h) {
            const Complex a = z[i], t = z[i + h], u{ t.re * w.re - t.im * w.im, t.re * w.im + t.im * w.re };
            z[i] = { a.re + u.re, a.im + u.im }; z[i + h] = { a.re - u.re, a.im - u.im };
        }
    }
}
}  // namespace

struct TmAc3 {
    float delay[TM_AC3_CHANNELS][BLOCK]; float pcm[TM_AC3_CHANNELS][TM_AC3_SAMPLES]; u32 noise; float dither;
    void block(Bits& b, u32 k, State& s);
    void transform(u32 ch, const float* X, bool two, float* out);
    int frame(const u8* p, u32 size);
};

void TmAc3::transform(u32 ch, const float* X, bool two, float* out)
{
    const Tables& t = T(); const float* w = t.window; float x[512];
    auto times = [](Complex a, Complex b) { return Complex{ a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re }; };
    if (!two) {
        Complex z[128]; for (u32 k = 0; k < 128; k++) z[k] = times({ X[255 - 2 * k], X[2 * k] }, t.turn512[k]);
        fft(z, 128); for (u32 n = 0; n < 128; n++) z[n] = times(z[n], t.turn512[n]);
        for (u32 n = 0; n < 64; n++) {
            x[2 * n] = -z[64 + n].im * w[2 * n];              x[2 * n + 1] = z[63 - n].re * w[2 * n + 1];
            x[128 + 2 * n] = -z[n].re * w[128 + 2 * n];       x[129 + 2 * n] = z[127 - n].im * w[129 + 2 * n];
            x[256 + 2 * n] = -z[64 + n].re * w[255 - 2 * n];  x[257 + 2 * n] = z[63 - n].im * w[254 - 2 * n];
            x[384 + 2 * n] = z[n].im * w[127 - 2 * n];        x[385 + 2 * n] = -z[127 - n].re * w[126 - 2 * n];
        }
    } else {                                            /* two short ones, their coefficients interleaved */
        Complex a[64], b[64];
        for (u32 k = 0; k < 64; k++) { a[k] = times({ X[2 * (127 - 2 * k)], X[4 * k] }, t.turn256[k]); b[k] = times({ X[2 * (127 - 2 * k) + 1], X[4 * k + 1] }, t.turn256[k]); }
        fft(a, 64); fft(b, 64); for (u32 n = 0; n < 64; n++) { a[n] = times(a[n], t.turn256[n]); b[n] = times(b[n], t.turn256[n]); }
        for (u32 n = 0; n < 64; n++) {
            x[2 * n] = -a[n].im * w[2 * n];                   x[2 * n + 1] = a[63 - n].re * w[2 * n + 1];
            x[128 + 2 * n] = -a[n].re * w[128 + 2 * n];       x[129 + 2 * n] = a[63 - n].im * w[129 + 2 * n];
            x[256 + 2 * n] = -b[n].re * w[255 - 2 * n];       x[257 + 2 * n] = b[63 - n].im * w[254 - 2 * n];
            x[384 + 2 * n] = b[n].im * w[127 - 2 * n];        x[385 + 2 * n] = -b[63 - n].re * w[126 - 2 * n];
        }
    }
    float* d = delay[ch]; for (u32 n = 0; n < BLOCK; n++) { out[n] = 2 * (x[n] + d[n]); d[n] = x[BLOCK + n]; }
}

/* One of the six blocks of 256 samples. b.bad: the frame is damaged. */
void TmAc3::block(Bits& b, u32 k, State& s)
{
    bool two[FULL], dithered[FULL]; for (bool& x : two) x = b.get(1); for (bool& x : dithered) x = b.get(1);
    if (b.get(1)) { const s32 x = b.sget(8); s.dynrng = std::ldexp((float)(32 + (x & 31)) / 64, (x >> 5) + 1); } else if (!k) s.dynrng = 1;   /* (7.7.1.2) */
    bool fresh[SETS]{};                                 /* a new allocation is needed */
    auto all = [&] { for (bool& x : fresh) x = true; };
    if (b.get(1)) {
        if ((s.coupling = b.get(1))) {
            for (bool& x : s.coupled) x = b.get(1);
            const u32 from = b.get(4), to = b.get(4) + 3; if (from >= to) { b.bad = true; return; }
            s.bands = 0; s.begin[CPL] = 37 + 12 * from; s.end[CPL] = 37 + 12 * to;                    /* 49 to 253 */
            s.size[s.bands++] = 12; for (u32 i = from + 1; i < to; i++) if (b.get(1)) s.size[s.bands - 1] += 12; else s.size[s.bands++] = 12;     /* 18 at most */
        } else for (bool& x : s.coupled) x = false;
        all();
    } else if (!k) { b.bad = true; return; }
    if (s.coupling) for (u32 c = 0; c < FULL; c++) if (s.coupled[c] && b.get(1)) {
        const u32 master = 3 * b.get(2);
        for (u32 i = 0; i < s.bands; i++) { const u32 e = b.get(4), x = b.get(4); s.share[c][i] = std::ldexp(e == 15 ? (float)x / 16 : (float)(x + 16) / 32, 3 - (int)(e + master)); }   /* 7.4.3, with the factor 8 of 7.4.2 */
    }
    /* exponents */
    u32 how[SETS]{}; if (s.coupling) how[CPL] = b.get(2); for (u32 c = 0; c < FULL; c++) how[c] = b.get(2); how[LOW] = b.get(1);
    for (u32 c = 0; c < FULL; c++) if (how[c]) {
        if (s.coupled[c]) s.end[c] = s.begin[CPL];
        else { const u32 wide = b.get(6); if (wide > 60) { b.bad = true; return; } s.end[c] = wide * 3 + 73; }
    }
    if (!k && ((s.coupling && !how[CPL]) || !how[0] || !how[1] || !how[2] || !how[3] || !how[4] || !how[LOW])) { b.bad = true; return; }
    if (how[CPL]) {
        const u32 r = 1u << (how[CPL] - 1), first = b.get(4) << 1;
        if (!exponents(b, first, (s.end[CPL] - s.begin[CPL]) / (3 * r), r, s.exponent[CPL] + s.begin[CPL])) { b.bad = true; return; }
        fresh[CPL] = true;
    }
    for (u32 c = 0; c < FULL; c++) if (how[c]) {
        const u32 r = 1u << (how[c] - 1), first = b.get(4); u8 e[256 + 12]{};
        if (!exponents(b, first, (s.end[c] - 1 + 3 * (r - 1)) / (3 * r), r, e)) { b.bad = true; return; }          /* 252 to 261 of them for the widest */
        s.exponent[c][0] = (u8)first; memcpy(s.exponent[c] + 1, e, s.end[c] - 1); b.get(2); fresh[c] = true;
    }
    if (how[LOW]) { const u32 first = b.get(4); s.exponent[LOW][0] = (u8)first; if (!exponents(b, first, 2, 1, s.exponent[LOW] + 1)) { b.bad = true; return; } fresh[LOW] = true; }
    for (u32 c = 0; c < FULL; c++) if (s.coupled[c] && s.end[c] != s.begin[CPL]) { b.bad = true; return; }         /* coupling moved without new exponents */
    /* parameters of the bit allocation */
    if (b.get(1)) {
        s.slow_decay = kSlowDecay[b.get(2)]; s.fast_decay = kFastDecay[b.get(2)]; s.slow_gain = kSlowGain[b.get(2)]; s.knee = kKnee[b.get(2)]; s.floor = kFloor[b.get(3)]; all();
    } else if (!k) { b.bad = true; return; }
    if (b.get(1)) {
        s.coarse = (s32)b.get(6); auto one = [&](u32 i) { s.fine[i] = (s32)b.get(4); s.fast_gain[i] = (s32)(b.get(3) + 1) * 128; };
        if (s.coupling) one(CPL); else s.fine[CPL] = 0;
        for (u32 c = 0; c < FULL; c++) one(c); one(LOW); all();
    } else if (!k) { b.bad = true; return; }
    if (s.coupling) {
        if (b.get(1)) { s.fast_leak = (s32)b.get(3); s.slow_leak = (s32)b.get(3); fresh[CPL] = true; } else if (!k) { b.bad = true; return; }
    }
    if (b.get(1)) for (u32 n = 0; n < FULL + (s.coupling ? 1u : 0u); n++) if (b.get(2) & 1) { b.bad = true; return; }     /* changes to the bit allocation (7.2.2.6): the films always say "none"; 3 is reserved */
    if (b.get(1)) b.skip(b.get(9) * 8);
    if (b.bad) return;
    for (u32 i = 0; i < SETS; i++) if (fresh[i] && (i != CPL || s.coupling)) allocate(s, i);
    /* mantissas (7.3): small ones are packed together across channels */
    const float* scale = T().scale; float x[SETS][256]{}; u32 left1 = 0, left2 = 0, left4 = 0, code1 = 0, code2 = 0, code4 = 0;
    auto unpack = [&](u32 i) {
        for (u32 n = s.begin[i]; n < s.end[i]; n++) {
            float v; const u32 p = s.bap[i][n];
            switch (p) {
            case 0: continue;
            case 1: if (!left1) { code1 = b.get(5); left1 = 3; if (code1 >= 27) b.bad = true; } left1--; v = (float)((s32)(code1 / 9) * 2 - 2) / 3; code1 = code1 % 9 * 3; break;
            case 2: if (!left2) { code2 = b.get(7); left2 = 3; if (code2 >= 125) b.bad = true; } left2--; v = (float)((s32)(code2 / 25) * 2 - 4) / 5; code2 = code2 % 25 * 5; break;
            case 3: { const u32 q = b.get(3); if (q == 7) b.bad = true; v = (float)((s32)q * 2 - 6) / 7; break; }
            case 4: if (!left4) { code4 = b.get(7); left4 = 2; if (code4 >= 121) b.bad = true; } left4--; v = (float)((s32)(code4 / 11) * 2 - 10) / 11; code4 = code4 % 11 * 11; break;
            case 5: { const u32 q = b.get(4); if (q == 15) b.bad = true; v = (float)((s32)q * 2 - 14) / 15; break; }
            default: v = std::ldexp((float)b.sget(kWide[p]), 1 - (int)kWide[p]);
            }
            if (b.bad) return;
            x[i][n] = v * scale[s.exponent[i][n]];
        }
    };
    bool done = false;
    for (u32 c = 0; c < FULL && !b.bad; c++) { unpack(c); if (s.coupled[c] && !done && !b.bad) { unpack(CPL); done = true; } }
    if (!b.bad) unpack(LOW);
    if (b.bad) return;
    /* noise where nothing was sent (7.3.4), and the coupled channels' upper part from the shared one (7.4) */
    auto random = [&] { noise = noise * 1664525u + 1013904223u; return (float)(s32)noise * (0.70710678f / 2147483648.0f) * dither; };
    for (u32 c = 0; c < FULL; c++) {
        if (dithered[c]) for (u32 n = 0; n < s.end[c]; n++) if (!s.bap[c][n]) x[c][n] = random() * scale[s.exponent[c][n]];
        if (s.coupled[c]) for (u32 i = 0, n = s.begin[CPL]; i < s.bands; i++) for (u32 e = n + s.size[i]; n < e; n++)
            x[c][n] = s.share[c][i] * (s.bap[CPL][n] || !dithered[c] ? x[CPL][n] : random() * scale[s.exponent[CPL][n]]);
    }
    for (u32 c = 0; c < TM_AC3_CHANNELS; c++) { const u32 i = c < FULL ? c : (u32)LOW; for (u32 n = 0; n < 253; n++) x[i][n] *= s.dynrng; transform(c, x[i], c < FULL && two[c], pcm[c] + k * BLOCK); }
}

int TmAc3::frame(const u8* p, u32 size)
{
    if (size < 8) return TM_AC3_SHORT; if (p[0] != 0x0B || p[1] != 0x77) return TM_AC3_NO_SYNC;
    const u32 fscod = p[4] >> 6, code = p[4] & 63; if (code > 37 || fscod == 3) return TM_AC3_NO_SYNC;
    if (fscod) return TM_AC3_OTHER;
    const u32 bytes = kRate[code >> 1] * 4;             /* 128 to 2560 */
    if (size < bytes) return TM_AC3_SHORT;
    const u32 most = ((bytes >> 2) + (bytes >> 4)) << 1;
    if (checksum(p + 2, most - 2) || checksum(p + 2, bytes - 2)) return TM_AC3_BAD_CRC;      /* over the first 5/8, and over all of it (7.10.1) */
    Bits b{ p, bytes * 8 - 18 }; b.at = 40;             /* the frame ends with two flags and the second check sum */
    const u32 version = b.get(5); b.get(3); const u32 mode = b.get(3); if (version > 8 || mode != 7) return TM_AC3_OTHER;
    b.get(2); b.get(2); if (!b.get(1)) return TM_AC3_OTHER;                                  /* the levels for a stereo mix: the title mixes itself; LFE is there */
    const u32 dialnorm = b.get(5); if (b.get(1)) b.get(8); if (b.get(1)) b.get(8); if (b.get(1)) b.get(7); b.get(2);     /* heavy compression, language and mixing level are not used */
    if (b.get(1)) b.get(14); if (b.get(1)) b.get(14); if (b.get(1)) b.skip((b.get(6) + 1) * 8);
    State s; memset(&s, 0, sizeof s); s.end[LOW] = 7;
    for (u32 k = 0; k < TM_AC3_SAMPLES / BLOCK && !b.bad; k++) block(b, k, s);
    if (b.bad) return TM_AC3_DAMAGED;
    const float gain = dialnorm ? std::pow(10.0f, (float)((int)dialnorm - 31) / 20) : 1.0f;  /* dialogue level (7.6), 0 is reserved and means 31 */
    if (gain != 1) for (auto& c : pcm) for (float& x : c) x *= gain;
    return TM_AC3_GOOD;
}

TmAc3* tm_ac3_new(void) { TmAc3* a = new (std::nothrow) TmAc3; if (a) { memset(a, 0, sizeof *a); a->noise = 1; a->dither = 1; } return a; }
void tm_ac3_free(TmAc3* a) { delete a; }
void tm_ac3_dither(TmAc3* a, float how_much) { a->dither = how_much; }
int tm_ac3_decode(TmAc3* a, const uint8_t* data, uint32_t size, float* out)
{
    float before[TM_AC3_CHANNELS][BLOCK]; memcpy(before, a->delay, sizeof before);           /* the second half of the last good block, already on its way down */
    const int r = a->frame(data, size);
    if (r != TM_AC3_GOOD) {
        memset(a->pcm, 0, sizeof a->pcm); memset(a->delay, 0, sizeof a->delay);
        for (u32 c = 0; c < TM_AC3_CHANNELS; c++) for (u32 n = 0; n < BLOCK; n++) a->pcm[c][n] = 2 * before[c][n];
    }
    for (u32 n = 0; n < TM_AC3_SAMPLES; n++) for (u32 c = 0; c < TM_AC3_CHANNELS; c++) *out++ = a->pcm[c][n];
    return r;
}
