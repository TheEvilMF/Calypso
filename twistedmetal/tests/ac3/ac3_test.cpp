// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The films' sound decoder without the game (ac3_test.py builds and runs this).
 *   ac3_test compare <raw ac3> <frames>        ours against Windows' own decoder through tm_adec_*: level of every channel, difference, time a frame
 *   ac3_test break <raw ac3> <tries> <seed>    damaged frames, most with their check sums put right: no crash, all samples finite; built with -fsanitize=address */
#include "../../src/tm_ac3.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#define NOMINMAX
#include <windows.h>
extern "C" int tm_adec_open(int); extern "C" void tm_adec_close(int); extern "C" int tm_adec_decode(int, const uint8_t*, uint32_t, float*, int);
static std::vector<uint8_t> load(const char* p) { std::vector<uint8_t> v; FILE* f = fopen(p, "rb"); if (!f) return v; fseek(f, 0, SEEK_END); v.resize((size_t)ftell(f)); rewind(f); v.resize(fread(v.data(), 1, v.size(), f)); fclose(f); return v; }
static uint32_t crc(const uint8_t* p, uint32_t n) { uint32_t c = 0; while (n--) { c ^= (uint32_t)*p++ << 8; for (int k = 0; k < 8; k++) c = c & 0x8000 ? (c << 1 ^ 0x8005) & 0xFFFF : c << 1; } return c; }
static double now() { LARGE_INTEGER a, f; QueryPerformanceCounter(&a); QueryPerformanceFrequency(&f); return 1e6 * a.QuadPart / f.QuadPart; }
static uint32_t rnd() { static uint32_t x = 0; extern uint32_t g_seed; if (!x) x = g_seed | 1; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
uint32_t g_seed = 1;
static uint32_t length(const uint8_t* p) { static const int r[19] = { 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640 }; const int c = p[4] & 63; return c > 37 ? 0 : r[c >> 1] * 4; }
/* both check sums right again: the last two bytes for all of it, two bytes inside the first 5/8 (crc1) searched for */
static void seal(uint8_t* p, uint32_t n)
{
    const uint32_t most = ((n >> 2) + (n >> 4)) << 1; static uint16_t step[2561]; static uint32_t made;
    p[2] = p[3] = 0; const uint32_t want = crc(p + 2, most - 2);
    /* crc1 stands in front: the 16 bits whose remainder after the rest is `want`; linear, solved bit by bit */
    static uint32_t col[16]; if (made != most) { std::vector<uint8_t> z(most - 2); for (int b = 0; b < 16; b++) { std::fill(z.begin(), z.end(), 0); z[b >> 3] = (uint8_t)(0x80 >> (b & 7)); col[b] = crc(z.data(), most - 2); } made = most; } (void)step;
    uint32_t m[16], id[16]; for (int b = 0; b < 16; b++) { m[b] = col[b]; id[b] = 1u << b; }
    uint32_t w = want, take = 0;
    for (int bit = 15, row = 0; bit >= 0; bit--) { int q = row; while (q < 16 && !(m[q] >> bit & 1)) q++; if (q == 16) continue; std::swap(m[q], m[row]); std::swap(id[q], id[row]); for (int k = 0; k < 16; k++) if (k != row && m[k] >> bit & 1) { m[k] ^= m[row]; id[k] ^= id[row]; } if (w >> bit & 1) { w ^= m[row]; take ^= id[row]; } row++; }
    for (int b = 0; b < 16; b++) if (take >> b & 1) p[2 + (b >> 3)] ^= (uint8_t)(0x80 >> (b & 7));
    p[n - 2] = p[n - 1] = 0; const uint32_t c = crc(p + 2, n - 4); p[n - 2] = (uint8_t)(c >> 8); p[n - 1] = (uint8_t)c;
}
int main(int n, char** v)
{
    const auto d = load(v[2]); if (d.size() < 2000) { printf("cannot read %s\n", v[2]); return 2; }
    if (!strcmp(v[1], "compare")) {
        const int want = atoi(v[3]); std::vector<float> a, b; float got[1536 * 6]; double t[2] = {}; int bad = 0;
        for (int which = 0; which < 2; which++) {
            _putenv_s("TM_AC3", which ? "windows" : ""); if (!tm_adec_open(which)) { printf("RESULT no decoder of Windows here\n"); return 3; }
            size_t at = 0; auto& to = which ? b : a;
            for (int f = 0; f < want && at + 8 < d.size(); f++) { const uint32_t len = length(&d[at]); if (!len) { bad++; break; } if (at + len > d.size()) break; /* some tracks end in the middle of a frame */ const double s = now(); const int k = tm_adec_decode(which, &d[at], len, got, 1536); t[which] += now() - s; to.insert(to.end(), got, got + k * 6); at += len; }
            tm_adec_close(which);
        }
        const size_t frames = std::min(a.size(), b.size()) / 6; int best = 0; double least = 1e300;
        for (int s = 0; s <= 512; s += 32) { double e = 0; for (size_t i = 0; i + s < frames && i < 480000; i++) { const double x = a[i * 6] + a[i * 6 + 1] + a[i * 6 + 2] - b[(i + s) * 6] - b[(i + s) * 6 + 1] - b[(i + s) * 6 + 2]; e += x * x; } if (e < least) least = e, best = s; }
        printf("RESULT frames=%zu bad=%d shift=%d us=%.0f/%.0f", a.size() / 9216, bad, best, t[0] / (a.size() / 9216.0), t[1] / (a.size() / 9216.0)); double worst = 0, close = 1e9;
        for (int c = 0; c < 6; c++) { double x = 0, y = 0, e = 0; for (size_t i = 0; i + best < frames; i++) { const double p = a[i * 6 + c], q = b[(i + best) * 6 + c]; if (!std::isfinite(p)) bad++; x += p * p; y += q * q; e += (p - q) * (p - q); } const double quiet = 10 * log10(e / frames + 1e-30) < -75; /* only noise of the decoders' own */ const double lev = quiet ? 0 : x > 1e-9 && y > 1e-9 ? 10 * log10(x / y) : 0, dif0 = y > 1e-9 ? 10 * log10(y / (e + 1e-30)) : 99; double dif = dif0; if (quiet) dif = 99; printf(" %.3f/%.0f/%.0fdB", 10 * log10((x + 1e-20) / (y + 1e-20)), dif, 10 * log10(y / frames + 1e-30)); worst = std::max(worst, fabs(lev)); close = std::min(close, dif); }
        printf(" worst=%.3f close=%.1f\n", worst, close); return bad != 0;
    }
    g_seed = (uint32_t)atoi(v[4]); int count[8] = {}, wild = 0; TmAc3* a = tm_ac3_new(); float out[9216]; float loud = 0;
    std::vector<size_t> at; for (size_t i = 0; i + 8 < d.size();) { const uint32_t len = length(&d[i]); if (!len || i + len > d.size()) break; at.push_back(i); i += len; }
    for (int k = atoi(v[3]); k > 0; k--) {
        const uint8_t* f = &d[at[rnd() % at.size()]]; uint32_t len = length(f); const int how = rnd() % 8;
        uint8_t* p = (uint8_t*)malloc(len); memcpy(p, f, len);                   /* a block of its own: the address checker sees every byte behind it */
        if (how == 0) {}                                                        /* a good one in between */
        else if (how == 1) { const uint32_t cut = rnd() % len; p = (uint8_t*)realloc(p, cut ? cut : 1); len = cut; }
        else if (how == 2) { for (uint32_t i = 0; i < len; i++) if (i > 1) p[i] = (uint8_t)rnd(); }
        else { const int m = 1 + rnd() % (how == 3 ? 200 : 6); const uint32_t in = how < 6 ? 60 : len - 8; for (int i = 0; i < m; i++) p[5 + rnd() % (in - 5)] ^= (uint8_t)(1u << (rnd() & 7)); if (how == 7) p[4] = (uint8_t)(rnd() % 38); }
        if (how >= 2) { const uint32_t say = length(p); if (say && say <= len && !(p[4] >> 6)) seal(p, say); else if (how == 2) { p[4] = f[4]; seal(p, len); } }
        const int r = tm_ac3_decode(a, p, len, out); count[r]++; for (float x : out) { if (!std::isfinite(x)) wild++; else loud = std::max(loud, fabsf(x)); }
        free(p);
    }
    printf("RESULT good=%d short=%d nosync=%d crc=%d damaged=%d other=%d notfinite=%d loudest=%.1f\n", count[0], count[1], count[2], count[3], count[4], count[5], wild, loud);
    tm_ac3_free(a); return wild != 0;
}
