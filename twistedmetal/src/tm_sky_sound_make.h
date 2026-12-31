// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * The sounds of the weathers, computed on the player's PC (tm_sky_sound.cpp plays them): rain, and the wind with snow. No file, no recording: noise, filters, drops.
 * Stereo, 48 kHz, 16 bit. What goes round has no seam: its noise is filtered twice round (the second time the filter begins as it ended), its drops fall over the end into the beginning, whatever swells does so a whole number of times.
 * The same numbers on every PC. Nothing of the game in here: tools/sky_sound/ makes WAV files of it and measures them.
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sky_make {
constexpr int RATE = 48000, STEP = 256; constexpr double PI2 = 6.283185307179586;
using Wave = std::vector<float>;                                  /* one ear */
struct Sound { std::vector<int16_t> pcm; size_t frames() const { return pcm.size() / 2; } };

struct Dice {
    uint64_t s; explicit Dice(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) { for (int i = 0; i < 8; i++) next(); }
    uint64_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s * 0x2545F4914F6CDD1Dull; }
    double one() { return (double)(next() >> 11) * (1.0 / 9007199254740992.0); }      /* 0..1 */
    double both() { return one() * 2 - 1; }
    double in(double a, double b) { return a + (b - a) * one(); }
    double steps(double a, double b) { return a * std::pow(b / a, one()); }           /* evenly in octaves */
    double bell() { double v = 0; for (int i = 0; i < 6; i++) v += both(); return v * 0.7071; }      /* about 1 wide */
};

/* The usual two-pole filters. */
struct Two {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    static Two of(char kind, double f, double q, double db = 0)
    {
        Two t; const double w = PI2 * std::min(f, RATE * 0.49) / RATE, c = std::cos(w), al = std::sin(w) / (2 * q), A = std::pow(10, db / 40); double a0 = 1 + al;
        if (kind == 'l') { t.b0 = t.b2 = (1 - c) / 2; t.b1 = 1 - c; } else if (kind == 'h') { t.b0 = t.b2 = (1 + c) / 2; t.b1 = -1 - c; } else if (kind == 'b') { t.b0 = al; t.b1 = 0; t.b2 = -al; }
        t.a1 = -2 * c; t.a2 = 1 - al; if (kind == 'p') { t.b0 = 1 + al * A; t.b1 = -2 * c; t.b2 = 1 - al * A; a0 = 1 + al / A; t.a2 = 1 - al / A; }
        t.b0 /= a0; t.b1 /= a0; t.b2 /= a0; t.a1 /= a0; t.a2 /= a0; return t;
    }
    double go(double x) { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
};
inline void round_twice(Wave& w, Two f) { for (float v : w) f.go(v); for (float& v : w) v = (float)f.go(v); }      /* a loop stays a loop */
inline Wave noise(size_t n, Dice& d) { Wave w(n); for (float& v : w) v = (float)d.both(); return w; }
inline void pink(Wave& w)      /* white noise falls 3 dB an octave from here on (Kellet's six poles) */
{
    double b[6] = {}; for (int turn = 0; turn < 2; turn++) for (float& v : w) {
        const double x = v; b[0] = 0.99886 * b[0] + x * 0.0555179; b[1] = 0.99332 * b[1] + x * 0.0750759; b[2] = 0.96900 * b[2] + x * 0.1538520; b[3] = 0.86650 * b[3] + x * 0.3104856; b[4] = 0.55000 * b[4] + x * 0.5329522; b[5] = -0.7616 * b[5] - x * 0.0168980;
        if (turn) v = (float)((b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + x * 0.5362) * 0.2); }
}
inline double loud(const Wave& a, const Wave& b) { double s = 0; for (size_t i = 0; i < a.size(); i++) s += (double)a[i] * a[i] + (double)b[i] * b[i]; return std::sqrt(s / (2.0 * (double)a.size()) + 1e-20); }
inline void add(Wave& to, const Wave& w, double k) { for (size_t i = 0; i < to.size(); i++) to[i] += (float)(w[i] * k); }

/* Slow ups and downs that end where they began: whole numbers of turns, the middle 0, about 1 wide. */
struct Slow {
    struct One { double turns, at, high; }; std::vector<One> l;
    Slow(Dice& d, double seconds, double shortest, double longest, int n) { double p = 0; for (int i = 0; i < n; i++) { One o{ std::max(1.0, std::floor(seconds / d.steps(shortest, longest) + 0.5)), d.one(), d.in(0.6, 1) }; p += o.high * o.high / 2; l.push_back(o); } for (One& o : l) o.high /= std::sqrt(p); }
    double at(double part) const { double v = 0; for (const One& o : l) v += o.high * std::sin(PI2 * (o.turns * part + o.at)); return v; }
};

inline Sound pack(const Wave& a, const Wave& b, double rms)      /* rms > 0: as loud as that; what sticks out is bent, not cut */
{
    const double k = rms > 0 ? rms / loud(a, b) : 1; Sound s; s.pcm.resize(a.size() * 2);
    const auto bend = [](double v) { const double m = std::fabs(v); return m <= 0.7 ? v : (v < 0 ? -1 : 1) * (0.7 + 0.28 * std::tanh((m - 0.7) / 0.28)); };
    for (size_t i = 0; i < a.size(); i++) { s.pcm[2 * i] = (int16_t)std::lrint(bend(a[i] * k) * 32767); s.pcm[2 * i + 1] = (int16_t)std::lrint(bend(b[i] * k) * 32767); }
    return s;
}

/* One drop: a few short tones that die at once, somewhere between the ears; over the end into the beginning. */
inline void ring(Wave& a, Wave& b, size_t at, double f, double tau /* s */, double high, double side /* -1..1 */, double turn, double bends = 0 /* octaves it rises */)
{
    const size_t n = a.size(); const int len = (int)(tau * 7 * RATE) + 2; const double r = std::exp(-1 / (tau * RATE)), l = std::cos((side + 1) * PI2 / 8), g = std::sin((side + 1) * PI2 / 8);
    const size_t late = (size_t)(std::fabs(side) * 0.0005 * RATE); double e = high, p = turn, w = PI2 * f / RATE; const double up = bends ? std::pow(2.0, bends / (tau * 3 * RATE)) : 1;
    for (int i = 0; i < len; i++) { const double in = i < 6 ? (i + 1) / 7.0 : 1, v = e * in * std::sin(p); p += w; w *= up; e *= r; a[(at + (side > 0 ? late : 0) + i) % n] += (float)(v * l); b[(at + (side < 0 ? late : 0) + i) % n] += (float)(v * g); }
}

struct RainKind { uint64_t seed; double seconds, body /* the deep part of the many far drops, dB */, top /* their highs, dB */; double drops, near_, puddle /* each a second */; double drops_loud, near_loud, puddle_loud /* against the far ones */; double swells; };
inline Sound rain(const RainKind& k)
{
    Dice d(k.seed); const size_t n = (size_t)(k.seconds * RATE); Wave out[2];
    for (int e = 0; e < 2; e++) {      /* the far drops, too many to hear one: noise of its own for each ear, and a common part so that it stands in the middle too */
        out[e] = noise(n, d); pink(out[e]); }
    { const Wave c = out[0]; for (size_t i = 0; i < n; i++) { const float m = out[0][i], o = out[1][i]; out[0][i] = m * 0.92f + o * 0.39f; out[1][i] = o * 0.92f + c[i] * 0.39f; } }
    for (auto& w : out) { round_twice(w, Two::of('h', 160, 0.6)); round_twice(w, Two::of('p', 420, 0.6, k.body)); round_twice(w, Two::of('p', 3400, 0.5, 3)); round_twice(w, Two::of('p', 9000, 0.6, k.top)); round_twice(w, Two::of('l', 15500, 0.6)); }
    const Slow s1(d, k.seconds, 1.5, 9, 6), s2(d, k.seconds, 1.5, 9, 6); for (size_t i = 0; i < n; i++) { const double t = (double)i / (double)n; out[0][i] *= (float)std::pow(10, k.swells * s1.at(t) / 20); out[1][i] *= (float)std::pow(10, k.swells * s2.at(t) / 20); }
    const double far_ = loud(out[0], out[1]);
    Wave a(n), b(n); const auto put = [&](double loudness) { const double l = loud(a, b); for (int e = 0; e < 2; e++) { Wave& w = e ? b : a; add(out[e], w, far_ * loudness / l); std::fill(w.begin(), w.end(), 0.0f); } };
    for (int i = 0, m = (int)(k.drops * k.seconds); i < m; i++) { const size_t at = d.next() % n; const double h = std::pow(d.one(), 2.5), side = d.both(); for (int j = 0; j < 2; j++) ring(a, b, at + (size_t)(j * d.in(0, 60)), d.steps(1300, 8200), d.steps(0.0004, 0.0022), h * d.in(0.4, 1), side, d.in(0, PI2)); }
    if (k.drops > 0) put(k.drops_loud);
    for (int i = 0, m = (int)(k.near_ * k.seconds); i < m; i++) {      /* close to the ear: a tick and the slap of the water on the ground */
        const size_t at = d.next() % n; const double h = 0.15 + 0.85 * std::pow(d.one(), 3), side = d.both() * 0.95; for (int j = 0; j < 4; j++) ring(a, b, at + (size_t)d.in(0, 90), d.steps(2200, 10500), d.steps(0.0003, 0.0012), h * d.in(0.3, 1), side, d.in(0, PI2));
        ring(a, b, at + 20, d.steps(350, 1500), d.steps(0.002, 0.006), h * d.in(0.25, 0.7), side, d.in(0, PI2)); }
    if (k.near_ > 0) put(k.near_loud);
    for (int i = 0, m = (int)(k.puddle * k.seconds); i < m; i++) {      /* into standing water: a bubble that sings and rises */
        const size_t at = d.next() % n; const double h = 0.2 + 0.8 * std::pow(d.one(), 2), side = d.both() * 0.9, f = d.steps(750, 2900); ring(a, b, at, d.steps(3000, 7000), 0.0006, h * 0.7, side, 0); ring(a, b, at + (size_t)d.in(300, 1100), f, d.steps(0.006, 0.017), h, side, 0, d.in(0.08, 0.35)); }
    if (k.puddle > 0) put(k.puddle_loud);
    return pack(out[0], out[1], 0.11);
}
inline Sound rain_steady() { return rain({ 11, 17, -2, -1, 2600, 90, 26, 0.62, 0.55, 0.30, 0.5 }); }

/* A filter that moves while it runs. */
struct Moving { double lo = 0, ba = 0, hi = 0; void go(double x, double f, double damp) { const double g = 2 * std::sin(PI2 / 2 * std::min(f, 7000.0) / RATE); lo += g * ba; hi = x - lo - damp * ba; ba += g * hi; } };

struct WindKind { uint64_t seed; double seconds, low, high /* where its roar ends when it is calm and in a gust, Hz */, howl /* the singing round edges and wires */, f0, f1 /* its height */, hiss, calm /* what is left between two gusts */, shortest, longest /* gusts, s */; };
inline Sound wind(const WindKind& k)
{
    Dice d(k.seed); const size_t n = (size_t)(k.seconds * RATE) / STEP * STEP; Wave out[2]; Sound s; const Slow gust(d, k.seconds, k.shortest, k.longest, 7), flutter(d, k.seconds, 0.25, 0.9, 6);
    const auto force = [&](double t) { t -= std::floor(t); const double v = gust.at(t) * 0.42 + flutter.at(t) * 0.06; return k.calm + (1 - k.calm) / (1 + std::exp(-3.2 * (v - 0.12))); };
    const Slow way[3] = { Slow(d, k.seconds, 2.5, 8, 4), Slow(d, k.seconds, 2.5, 8, 4), Slow(d, k.seconds, 2.5, 8, 4) };
    for (int e = 0; e < 2; e++) {
        Wave w = noise(n, d), h = noise(n, d), z = noise(n, d); pink(w); out[e].assign(n, 0.0f); Moving roar, roar2, sing[3], air; const double late = e ? 0.33 / k.seconds : 0;      /* a gust comes from the left and goes on to the right */
        for (int turn = 0; turn < 2; turn++) { double g = 0, f[3] = {}, q[3] = {}; for (size_t i = 0; i < n; i++) {
            if (i % 32 == 0) { const double t = (double)i / (double)n - late; g = force(t); for (int j = 0; j < 3; j++) { const double m = force(t - 0.05 * j / k.seconds); f[j] = k.f0 * std::pow(k.f1 / k.f0, (0.25 + 0.30 * j) * 0.6 + 0.4 * m) * std::pow(2.0, 0.16 * way[j].at(t)); q[j] = std::pow(m, 2.4) * (0.55 + 0.45 * std::sin(PI2 * way[j].at(t) * 0.25)); } }
            roar.go(w[i], k.low * std::pow(k.high / k.low, g), 1.1); roar2.go(roar.lo, k.low * 1.6 * std::pow(k.high / k.low, g), 1.2); double v = roar2.lo * (0.25 + 1.5 * g * g);
            for (int j = 0; j < 3; j++) { sing[j].go(h[i], f[j], 0.045 + 0.02 * j); v += sing[j].ba * 0.17 * k.howl * q[j]; }
            air.go(z[i], 1700 + 2600 * g, 1.3); v += air.ba * 0.34 * k.hiss * g * g;
            if (turn) out[e][i] = (float)v; } } }
    for (auto& w : out) { round_twice(w, Two::of('h', 70, 0.7)); round_twice(w, Two::of('p', 330, 0.6, 3)); }      /* small loudspeakers have nothing below; what they can do is there */
    s = pack(out[0], out[1], 0.11);
    return s;
}
inline Sound wind_snow() { return wind({ 41, 31, 170, 680, 2.4, 380, 1300, 1.9, 0.30, 4, 13 }); }

}   // namespace sky_make
