// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The third recipe of the Evil HD pack: what the surfaces of the world and the cars get (the game's materials; HUD and menus keep recipe 2).
//   colour   4x where the original is small (evilhd_from_files.py, write_uses), else 2x. Real-ESRGAN says what lies inside each texel of the original, the original
//            keeps its value (down(new) = original), its own finest grain goes on in the new, finer octaves (only where it is the same all over: own_grain), what the
//            upscaler makes up stays as strong as what is there (tame), and what the normal map says lies deep
//            is a little darker, what stands out a little lighter (seen in shade too, where the game's light shows no relief)
//   gloss    (the colour picture's alpha) follows the new brightness as it follows the old one, place by place; a cut-out is upscaled as a picture
//   normal   the two slopes upscaled as pictures of their own where they are strong enough to be more than noise, the original's put back; then new fine relief out of the finer colour picture, 
//            where the makers' own relief follows the picture (most of their normal maps were made from it: bright = high) or where they have none; BC5; the smaller levels
//            keep part of the relief that averaging takes away (else far surfaces turn smooth like glass)
//   numbers  (what a material reads as numbers and is no normal map: gloss, dirt, glow, height): the original's, texel for texel, only its edges are finer
// Normal maps that keep x elsewhere, or are steeper than BC5 can say, stay in the original's own layout in BC7 (write_bc5, as).
// The game's shader takes N = x * tangent + y * bitangent + z * normal, x in alpha, y in green, z in blue (255 = 1 in most): so x/z and y/z are slopes.
#pragma once
#include <map>
struct Pl { int w = 0, h = 0; std::vector<float> v; Pl() {} Pl(int W, int H, float x = 0) : w(W), h(H), v((size_t)W * H, x) {} float& at(int x, int y) { return v[(size_t)y * w + x]; } float at(int x, int y) const { return v[(size_t)y * w + x]; } };
struct Edge { bool x = true, y = true; };                 // goes on at the other side (the ground, walls) or ends (signs, cars)
static int wrap(int i, int n, bool round) { if (i >= 0 && i < n) return i; if (!round) return i < 0 ? 0 : n - 1; i %= n; return i < 0 ? i + n : i; }

static std::map<std::string, float> g_set;                 // EVILHD_SET="grain=.5,cav=.2": other numbers, for tests
static float num(const char* n, float d) { auto i = g_set.find(n); return i == g_set.end() ? d : i->second; }
static void read_set() { if (const char* s = getenv("EVILHD_SET")) for (std::string t(s); !t.empty();) { const size_t c = t.find(','), e = t.find('='); if (e != std::string::npos) g_set[t.substr(0, e)] = (float)atof(t.c_str() + e + 1); t = c == std::string::npos ? "" : t.substr(c + 1); } }

static Pl conv(const Pl& a, const std::vector<float>& k, Edge e)
{
    const int R = (int)k.size() / 2; Pl t(a.w, a.h), o(a.w, a.h); std::vector<float> line(std::max(a.w, a.h) + 2 * R);
    for (int y = 0; y < a.h; y++) { for (int x = -R; x < a.w + R; x++) line[x + R] = a.at(wrap(x, a.w, e.x), y);
        for (int x = 0; x < a.w; x++) { float s = 0; for (int i = 0; i < (int)k.size(); i++) s += k[i] * line[x + i]; t.at(x, y) = s; } }
    std::vector<float> s(a.w);
    for (int y = 0; y < a.h; y++) { std::fill(s.begin(), s.end(), 0.f); for (int i = 0; i < (int)k.size(); i++) { const float* r = &t.v[(size_t)wrap(y + i - R, a.h, e.y) * a.w]; const float f = k[i]; for (int x = 0; x < a.w; x++) s[x] += f * r[x]; } memcpy(&o.v[(size_t)y * a.w], s.data(), a.w * 4); }
    return o;
}
static Pl gauss(const Pl& a, float s, Edge e) { const int R = std::max(1, (int)std::ceil(s * 2.6f)); std::vector<float> k(2 * R + 1); float n = 0; for (int i = -R; i <= R; i++) n += k[i + R] = std::exp(-.5f * i * i / (s * s)); for (float& x : k) x /= n; return conv(a, k, e); }
static Pl box(const Pl& a, int R, Edge e) { return conv(a, std::vector<float>(2 * R + 1, 1.f / (2 * R + 1)), e); }
static Pl down(const Pl& a, int k) { if (k == 1) return a; Pl o(a.w / k, a.h / k); const float f = 1.f / (k * k); for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { float s = 0; for (int j = 0; j < k; j++) { const float* r = &a.v[(size_t)(y * k + j) * a.w + x * k]; for (int i = 0; i < k; i++) s += r[i]; } o.at(x, y) = s * f; } return o; }
static Pl up(const Pl& a, int k, Edge e)                    // cubic (Catmull-Rom), texel centres kept
{
    if (k == 1) return a; Pl t(a.w * k, a.h), o(a.w * k, a.h * k); std::vector<float> c(k * 4); std::vector<int> b(k);
    for (int i = 0; i < k; i++) { const float p = (i + .5f) / k - .5f, fl = std::floor(p), f = p - fl; b[i] = (int)fl; float* q = &c[i * 4]; q[0] = ((-.5f * f + 1) * f - .5f) * f; q[1] = (1.5f * f - 2.5f) * f * f + 1; q[2] = ((-1.5f * f + 2) * f + .5f) * f; q[3] = (.5f * f - .5f) * f * f; }
    for (int y = 0; y < a.h; y++) for (int x = 0; x < a.w; x++) { float v[6]; for (int i = 0; i < 6; i++) v[i] = a.at(wrap(x + i - 2, a.w, e.x), y); for (int i = 0; i < k; i++) { const float* p = &v[1 + b[i]], *q = &c[i * 4]; t.at(x * k + i, y) = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3]; } }
    for (int y = 0; y < a.h; y++) for (int i = 0; i < k; i++) { const float* q = &c[i * 4]; const float* r[4]; for (int j = 0; j < 4; j++) r[j] = &t.v[(size_t)wrap(y + b[i] + j - 1, a.h, e.y) * t.w]; float* d = &o.v[(size_t)(y * k + i) * o.w]; for (int x = 0; x < o.w; x++) d[x] = r[0][x] * q[0] + r[1][x] * q[1] + r[2][x] * q[2] + r[3][x] * q[3]; }
    return o;
}
static Pl fit(const Pl& a, int w, int h, Edge e)            // to another size, powers of two apart
{
    if (a.w == w && a.h == h) return a; if (a.w > w && a.w / w == a.h / h && a.w % w == 0) return down(a, a.w / w); if (a.w < w && w / a.w == h / a.h && w % a.w == 0) return up(a, w / a.w, e); return Pl();
}
template <class F> static Pl map(const Pl& a, F f) { Pl o(a.w, a.h); for (size_t i = 0; i < a.v.size(); i++) o.v[i] = f(i); return o; }
static Pl channel(const Image& im, int c) { Pl p(im.w, im.h); for (size_t i = 0; i < p.v.size(); i++) p.v[i] = im.px[i * 4 + c]; return p; }
static Pl lum(const Image& im) { Pl p(im.w, im.h); for (size_t i = 0; i < p.v.size(); i++) { const uint8_t* q = &im.px[i * 4]; p.v[i] = .30f * q[0] + .59f * q[1] + .11f * q[2]; } return p; }
static Pl less(const Pl& a, const Pl& b) { return map(a, [&](size_t i) { return a.v[i] - b.v[i]; }); }

static Edge edges(const Image& o)                         // does the left side go on at the right one, the top at the bottom?
{
    const Pl L = lum(o); double a[2] = {0, 0}, b[2] = {0, 0};
    for (int y = 0; y < L.h; y++) { a[0] += std::fabs(L.at(0, y) - L.at(L.w - 1, y)); b[0] += (std::fabs(L.at(0, y) - L.at(1, y)) + std::fabs(L.at(L.w - 1, y) - L.at(L.w - 2, y)) + std::fabs(L.at(0, y) - L.at(2, y))) / 3; }
    for (int x = 0; x < L.w; x++) { a[1] += std::fabs(L.at(x, 0) - L.at(x, L.h - 1)); b[1] += (std::fabs(L.at(x, 0) - L.at(x, 1)) + std::fabs(L.at(x, L.h - 1) - L.at(x, L.h - 2)) + std::fabs(L.at(x, 0) - L.at(x, 2))) / 3; }
    Edge e; e.x = a[0] < 2.2 * b[0] + 2.0 * L.h; e.y = a[1] < 2.2 * b[1] + 2.0 * L.w; return e;
}
// A rim of 8 texels around what goes to the upscaler: what lies behind the edge belongs to the picture too (no seams on the ground).
enum { RIM = 8 };
static Image rim(const Image& o, Edge e) { Image r; r.w = o.w + 2 * RIM; r.h = o.h + 2 * RIM; r.px.resize((size_t)r.w * r.h * 4); for (int y = 0; y < (int)r.h; y++) for (int x = 0; x < (int)r.w; x++) memcpy(&r.px[((size_t)y * r.w + x) * 4], &o.px[((size_t)wrap(y - RIM, o.h, e.y) * o.w + wrap(x - RIM, o.w, e.x)) * 4], 4); return r; }
static Image unrim(const Image& x4, uint32_t w, uint32_t h) { Image r; if (x4.w != (w + 2 * RIM) * 4 || x4.h != (h + 2 * RIM) * 4) return r; r.w = w * 4; r.h = h * 4; r.px.resize((size_t)r.w * r.h * 4); for (uint32_t y = 0; y < r.h; y++) memcpy(&r.px[(size_t)y * r.w * 4], &x4.px[((size_t)(y + RIM * 4) * x4.w + RIM * 4) * 4], r.w * 4); return r; }
static Image grey(const Pl& p) { Image r; r.w = p.w; r.h = p.h; r.px.resize((size_t)p.w * p.h * 4); for (size_t i = 0; i < p.v.size(); i++) { r.px[i * 4] = r.px[i * 4 + 1] = r.px[i * 4 + 2] = (uint8_t)std::max(0.f, std::min(255.f, std::round(p.v[i]))); r.px[i * 4 + 3] = 255; } return r; }

// ---- normal maps: slopes --------------------------------------------------------------------------------------------
struct Slopes { Pl x, y; };
static Slopes slopes(const Image& n) { Slopes s{Pl(n.w, n.h), Pl(n.w, n.h)}; for (size_t i = 0; i < s.x.v.size(); i++) { const uint8_t* q = &n.px[i * 4]; const float z = std::max(.25f, q[2] / 127.5f - 1); s.x.v[i] = (q[3] / 127.5f - 1) / z; s.y.v[i] = (q[1] / 127.5f - 1) / z; } return s; }
// Where a normal map keeps its x: 3 = in alpha, red empty (white in most of theirs, black in some), 0 = in red (alpha the same once more, or something of its own;
// red lies around 127 then: 125 to 131 in all of theirs, 93 in a picture of blue water), -1: no normal map.
static int normal_x(const Image& im)
{
    double m[4] = {}, q[4] = {}, twin = 0; const size_t n = (size_t)im.w * im.h; for (size_t i = 0; i < n; i++) { const uint8_t* p = &im.px[i * 4]; for (int c = 0; c < 4; c++) { m[c] += p[c]; q[c] += (double)p[c] * p[c]; } twin += std::abs(p[3] - p[0]); }
    for (int c = 0; c < 4; c++) { m[c] /= n; q[c] = std::sqrt(std::max(0., q[c] / n - m[c] * m[c])); } auto mid = [&](int c) { return m[c] > 90 && m[c] < 165; };
    if (m[2] < 190 || !mid(1)) return -1; if (mid(3) && q[0] < 4 && (m[0] > 240 || m[0] < 15)) return 3; return m[0] > 112 && m[0] < 142 && q[0] < 80 && q[1] < 80 && (m[3] > 250 || twin / n < 6 || q[3] > 3) ? 0 : -1;
}
static float steep(const Slopes& s) { size_t n = 0; for (size_t i = 0; i < s.x.v.size(); i++) n += std::max(std::fabs(s.x.v[i]), std::fabs(s.y.v[i])) > 1.02f; return (float)n / s.x.v.size(); }      // how much of it is steeper than 45 degrees
static float slope_range(const Slopes& s) { std::vector<float> a; for (const Pl* p : {&s.x, &s.y}) for (float v : p->v) a.push_back(std::fabs(v)); const size_t k = (size_t)(a.size() * .997); std::nth_element(a.begin(), a.begin() + k, a.end()); return 112.f / std::max(.08f, a[k]); }
// Where the upscaler may say how it goes on between two texels: only where the slopes are more than the steps of their compression (a level is .008). In all but
// even places it makes up combs and rows of dots, and the light shows them.
static Pl trust(const Slopes& s, Edge e)
{
    const Pl a = less(s.x, gauss(s.x, 1.5f, e)), b = less(s.y, gauss(s.y, 1.5f, e)), q = gauss(map(a, [&](size_t i) { return a.v[i] * a.v[i] + b.v[i] * b.v[i]; }), 2.f, e); const float lo = num("trustlo", .035f), hi = num("trusthi", .09f);
    return map(q, [&](size_t i) { return std::max(0.f, std::min(1.f, (std::sqrt(q.v[i]) - lo) / (hi - lo))); });
}
static bool trusted(const Pl& t) { double n = 0; for (float v : t.v) n += v; return n > .01 * t.v.size(); }
static void fft(std::vector<float>& re, std::vector<float>& im, int n, bool back)
{
    for (int i = 1, j = 0; i < n; i++) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
    for (int l = 2; l <= n; l <<= 1) { const double a = (back ? 2 : -2) * 3.14159265358979 / l; for (int k = 0; k < l / 2; k++) { const float c = (float)std::cos(a * k), s = (float)std::sin(a * k); for (int i = k; i < n; i += l) { const int j = i + l / 2; const float x = re[j] * c - im[j] * s, y = re[j] * s + im[j] * c; re[j] = re[i] - x; im[j] = im[i] - y; re[i] += x; im[i] += y; } } }
}
static void fft2(Pl& re, Pl& im, bool back)
{
    std::vector<float> a(re.w), b(re.w); for (int y = 0; y < re.h; y++) { memcpy(a.data(), &re.at(0, y), re.w * 4); memcpy(b.data(), &im.at(0, y), re.w * 4); fft(a, b, re.w, back); memcpy(&re.at(0, y), a.data(), re.w * 4); memcpy(&im.at(0, y), b.data(), re.w * 4); }
    a.resize(re.h); b.resize(re.h); for (int x = 0; x < re.w; x++) { for (int y = 0; y < re.h; y++) { a[y] = re.at(x, y); b[y] = im.at(x, y); } fft(a, b, re.h, back); for (int y = 0; y < re.h; y++) { re.at(x, y) = a[y]; im.at(x, y) = b[y]; } }
    if (back) { const float n = 1.f / ((float)re.w * re.h); for (float& v : re.v) v *= n; for (float& v : im.v) v *= n; }
}
// The height these slopes belong to, in texels, without its long waves. Sizes are powers of two.
static Pl height(const Slopes& s)
{
    const int w = s.x.w, h = s.x.h; Pl a = s.x, b(w, h), c = s.y, d(w, h); fft2(a, b, false); fft2(c, d, false);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const float fx = (x < w / 2 ? x : x - w) / (float)w, fy = (y < h / 2 ? y : y - h) / (float)h, u = 6.2831853f * fx, v = 6.2831853f * fy, q = u * u + v * v, nyq = std::cos(3.1415927f * fx) * std::cos(3.1415927f * fy), f = q < 1e-6f ? 0.f : -nyq * nyq / (q + 4e-4f); const size_t i = (size_t)y * w + x;      // conj(i u) * X + conj(i v) * Y, slopes = -gradient
        const float re = f * (u * b.v[i] + v * d.v[i]), im = f * (-u * a.v[i] - v * c.v[i]); a.v[i] = re; b.v[i] = im; }
    fft2(a, b, true); return a;
}
static bool pow2(uint32_t v) { return v && !(v & (v - 1)); }
// -1 deep .. 1 high, out of a normal map; its mean is 0
// (strong: how much there is of it; ragged rock has so much that it would paint its own spots over the picture)
static Pl cavity(const Image& n, Edge e, float* strong)
{
    const Pl h = height(slopes(n)), a = gauss(h, 2.5f, e), b = gauss(h, 1.5f, e), c = gauss(h, 8.f, e); const float g = 1.f / num("cavscale", .9f); double m = 0, q = 0; for (size_t i = 0; i < h.v.size(); i++) { const float v = h.v[i] - a.v[i] + .5f * (b.v[i] - c.v[i]); q += v * v; } *strong = (float)std::sqrt(q / h.v.size());
    Pl r = map(h, [&](size_t i) { const float v = (h.v[i] - a.v[i] + .5f * (b.v[i] - c.v[i])) * g; return v / std::sqrt(1 + v * v); });
    for (float v : r.v) m += v; m /= r.v.size(); for (float& v : r.v) v -= (float)m; return r;
}

// ---- colour ----------------------------------------------------------------------------------------------------------
// Stone, earth, rust, bark, grass: goes on on all sides, is about as rough one way as the other, and has no hard lines (writing, joints, the parts of a car).
static bool rough(const Pl& l, Edge e)
{
    if (!e.x || !e.y) return false; const Pl b = less(l, gauss(l, l.w > 600 ? 3.f : 1.5f, e)); double m2 = 0, m4 = 0, gx = 0, gy = 0; for (float v : b.v) { const double q = v * v; m2 += q; m4 += q * q; } m2 /= b.v.size(); m4 /= b.v.size();
    for (int y = 0; y + 1 < b.h; y++) for (int x = 0; x + 1 < b.w; x++) { const float h = b.at(x + 1, y) - b.at(x, y), v = b.at(x, y + 1) - b.at(x, y); gx += h * h; gy += v * v; }
    return m2 > .3 && m4 < num("kurt", 9.f) * m2 * m2 && gx < 3.5 * gy && gy < 3.5 * gx;
}
// Its finest grain may go on in the new only where it is the same all over: a frame, tiles, planks or a sign would come again as ghosts of their lines.
static bool own_grain(const Pl& L, Edge e)
{
    if (!rough(L, e)) return false; const Pl b = less(L, gauss(L, 1.f, e)); Pl s = gauss(map(b, [&](size_t i) { return b.v[i] * b.v[i]; }), 6.f, e); std::vector<float>& v = s.v; const size_t n = v.size(); double all = 0; std::vector<double> cx(L.w), cy(L.h); float line = 0;
    for (int y = 0; y < L.h; y++) for (int x = 0; x < L.w; x++) { const float q = b.at(x, y); cx[x] += q; cy[y] += q; all += q * q; } all = std::sqrt(all / n); for (double q : cx) line = std::max(line, (float)(std::fabs(q) / L.h / all)); for (double q : cy) line = std::max(line, (float)(std::fabs(q) / L.w / all));
    std::nth_element(v.begin(), v.begin() + n / 10, v.end()); const float lo = v[n / 10]; std::nth_element(v.begin(), v.begin() + n * 9 / 10, v.end()); return lo > num("even", .1225f) * v[n * 9 / 10] && line < num("lines", 1.1f);
}
static Pl noise(int w, int h, uint32_t seed) { Pl p(w, h); uint32_t s = seed; for (float& v : p.v) { float a = 0; for (int i = 0; i < 4; i++) { s = s * 1664525u + 1013904223u; a += (s >> 8) * (1.f / 16777216.f); } v = (a - 2) * 1.73f; } return p; }
// Grain finer than the original, at a half and at a quarter of its texels, about 1 strong; w x h times k. Rough things: their own finest grain once more, smaller
// (two copies from other places, now more of one, now of the other, so that nothing is seen to repeat). All else: plain noise (a joint or a letter must not come again).
static Pl grain_on(const Pl& L, bool own, int k, Edge e)
{
    Pl b, o(L.w * k, L.h * k); float amp = 1;
    if (own) { b = less(L, gauss(L, 1.f, e)); const Pl s = gauss(map(b, [&](size_t i) { return b.v[i] * b.v[i]; }), 6.f, e); for (size_t i = 0; i < b.v.size(); i++) b.v[i] = std::max(-2.2f, std::min(2.2f, b.v[i] / (std::sqrt(s.v[i]) + 1.f))); }
    for (int f = 2; f <= k; f *= 2, amp *= num("octave", .75f)) {
        Pl t = noise(L.w * f, L.h * f, 77u + f + L.w); if (own) { const float q = L.w / 14.f; Pl m = gauss(noise(L.w, L.h, 5u + f), q, Edge()); double v2 = 1e-12; for (float v : m.v) v2 += v * v; const float n = (float)(1.2 / std::sqrt(v2 / m.v.size()));
            for (int y = 0; y < t.h; y++) for (int x = 0; x < t.w; x++) { const float a = std::max(0.f, std::min(1.f, .5f + .5f * n * m.at(x / f, y / f))); t.at(x, y) = std::sqrt(a) * b.at((x + L.w / 3) % L.w, (y + L.h / 5) % L.h) + std::sqrt(1 - a) * b.at((x + L.w * 5 / 7) % L.w, (t.h - y + L.h / 2) % L.h); } }
        else t = less(t, gauss(t, 1.f, Edge()));
        const Pl u = up(t, k / f, e); for (size_t i = 0; i < o.v.size(); i++) o.v[i] += amp * u.v[i]; }
    return o;
}
static bool cut_out(const Image& o) { size_t lo = 0, hi = 0; const size_t n = (size_t)o.w * o.h; for (size_t i = 0; i < n; i++) { const uint8_t a = o.px[i * 4 + 3]; lo += a < 20; hi += a > 235; } return lo > n / 50 && hi > n / 12 && lo + hi > n * 4 / 5; }
static bool solid(const Image& o) { for (size_t i = 3; i < o.px.size(); i += 4) if (o.px[i] < 254) return false; return true; }

static float at_most(float own, float most) { return .7f + own + (most - 1) * std::max(0.f, own - 1.5f); }
// What the upscaler makes up between the texels has to do with the finest there is in the original: about as strong where it is faint, `most` times as strong at edges.
// Out of the faint stripes of a compressed wall, sky or door it knits a pullover else, in squares with hard edges.
static void tame(Pl* f, int channels, const Pl& L, int k, Edge e, float most)
{
    Pl lo[4]; for (int c = 0; c < channels; c++) lo[c] = up(down(f[c], k), k, e); const float w1[1] = {1}, w3[3] = {.30f, .59f, .11f}; const float* w = channels == 1 ? w1 : w3; Pl h(lo[0].w, lo[0].h); for (size_t i = 0; i < h.v.size(); i++) { float q = 0; for (int c = 0; c < channels; c++) q += w[c] * (f[c].v[i] - lo[c].v[i]); h.v[i] = q * q; }
    const Pl b = less(L, gauss(L, 1.f, e)), own = gauss(map(b, [&](size_t i) { return b.v[i] * b.v[i]; }), 2.f, e); Pl s = gauss(down(h, k), 2.f, e); bool any = false;
    for (size_t i = 0; i < s.v.size(); i++) { s.v[i] = std::min(1.f, at_most(std::sqrt(std::max(0.f, own.v[i])), most) / (std::sqrt(std::max(0.f, s.v[i])) + 1e-3f)); any |= s.v[i] < 1; }
    if (!any) return; const Pl m = up(s, k, e); for (int c = 0; c < channels; c++) for (size_t i = 0; i < m.v.size(); i++) f[c].v[i] = lo[c].v[i] + std::max(0.f, std::min(1.f, m.v[i])) * (f[c].v[i] - lo[c].v[i]);
}
// A picture that is read as numbers (gloss, dirt, glow, height ...): each of its four is the original's, texel for texel; the upscaler says only how it goes on between them.
static Image numbers(const Image& o, const Image& x4, int k)
{
    const Edge e = edges(o); const int W = (int)o.w * k, H = (int)o.h * k; Image r; r.w = W; r.h = H; r.px.resize((size_t)W * H * 4);
    for (int c = 0; c < 4; c++) { const Pl a = channel(o, c); Pl f = down(channel(x4, c), 4 / k); for (int t = 0; t < 2; t++) { const Pl u = up(less(a, down(f, k)), k, e); for (size_t i = 0; i < f.v.size(); i++) f.v[i] += .9f * u.v[i]; }
        tame(&f, 1, a, k, e, 1.5f); { const Pl u = up(less(a, down(f, k)), k, e); for (size_t i = 0; i < f.v.size(); i++) f.v[i] += .9f * u.v[i]; }
        for (int y = 0; y < (int)o.h; y++) for (int x = 0; x < (int)o.w; x++) { float lo = 255, hi = 0; for (int j = -1; j < 2; j++) for (int i = -1; i < 2; i++) { const float v = a.at(wrap(x + i, a.w, e.x), wrap(y + j, a.h, e.y)); lo = std::min(lo, v); hi = std::max(hi, v); } const float more = .12f * (hi - lo);
            for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) r.px[((size_t)(y * k + j) * W + x * k + i) * 4 + c] = (uint8_t)std::lround(std::max(0.f, std::min(255.f, std::max(lo - more, std::min(hi + more, f.at(x * k + i, y * k + j)))))); } }
    return r;
}

static Image colour3(const Image& o, const Image& x4, const Image* x4a, const Image* nm, int k)
{
    const int W = (int)o.w * k, H = (int)o.h * k; const Edge e = edges(o); const size_t n = (size_t)W * H;
    Pl f[4]; const float back = num("back", .8f);
    for (int c = 0; c < 3; c++) {
        f[c] = down(channel(x4, c), 4 / k); Pl d = less(channel(o, c), down(f[c], k)); const Pl lo = box(d, 2, e);
        for (size_t i = 0; i < d.v.size(); i++) d.v[i] = back * (d.v[i] - lo.v[i]) + lo.v[i];
        const Pl u = up(d, k, e); for (size_t i = 0; i < n; i++) f[c].v[i] += u.v[i]; }
    const Pl L = lum(o); tame(f, 3, L, k, e, num("tame", 2.6f)); { const Pl g = gauss(L, 1.f, e); Pl b = less(L, g); const bool own = own_grain(L, e); const float gr = num("grain", .9f), most = num("grainmost", 14.f);
        Pl s = own ? gauss(map(b, [&](size_t i) { return b.v[i] * b.v[i]; }), 3.f, e) : gauss(map(b, [&](size_t i) { return std::log(std::fabs(b.v[i]) + .4f); }), 3.f, e);      // (the middle one of the logarithms: a line in even paint does not count)
        for (float& v : s.v) v = gr * std::min(most, own ? std::sqrt(v) : num("plain", 1.1f) * std::max(0.f, std::exp(v) - .4f)); const Pl a = up(s, k, e), g2 = grain_on(L, own, k, e);
        for (size_t i = 0; i < n; i++) { const float l = .30f * f[0].v[i] + .59f * f[1].v[i] + .11f * f[2].v[i], m = 1 + std::max(-.35f, std::min(.35f, a.v[i] * g2.v[i] / std::max(24.f, l))); for (int c = 0; c < 3; c++) f[c].v[i] *= m; } }
    if (nm && pow2(nm->w) && pow2(nm->h)) { float cv = num("cav", .38f), strong = 0; const Pl c = cv > 0 ? fit(cavity(*nm, e, &strong), W, H, e) : Pl(); cv *= std::min(1.f, .9f / std::max(.9f, strong)); if (!c.v.empty()) for (size_t i = 0; i < n; i++) { const float m = 1 + cv * c.v[i]; for (int q = 0; q < 3; q++) f[q].v[i] *= m; } }
    for (int c = 0; c < 3; c++) { for (float& v : f[c].v) v = std::max(0.f, std::min(255.f, v)); const Pl u = up(box(less(channel(o, c), down(f[c], k)), 4, e), k, e); for (size_t i = 0; i < n; i++) f[c].v[i] += u.v[i]; }      // the colours stay the original's
    if (solid(o)) f[3] = Pl(W, H, 255);
    else { const Pl a = channel(o, 3);
        if (cut_out(o)) { if (x4a) { f[3] = down(channel(*x4a, 0), 4 / k); const Pl u = up(box(less(a, down(f[3], k)), 1, e), k, e); for (size_t i = 0; i < n; i++) f[3].v[i] += u.v[i]; } else f[3] = up(a, k, e); }
        else { Pl hd(W, H); for (size_t i = 0; i < n; i++) hd.v[i] = .30f * f[0].v[i] + .59f * f[1].v[i] + .11f * f[2].v[i]; const Pl lo = down(hd, k), ma = box(a, 3, e), ml = box(lo, 3, e), al = box(map(a, [&](size_t i) { return a.v[i] * lo.v[i]; }), 3, e), ll = box(map(a, [&](size_t i) { return lo.v[i] * lo.v[i]; }), 3, e);
            const Pl q = up(map(a, [&](size_t i) { return std::max(-3.f, std::min(3.f, (al.v[i] - ma.v[i] * ml.v[i]) / (ll.v[i] - ml.v[i] * ml.v[i] + 6.f))); }), k, e), ua = up(a, k, e), ul = up(lo, k, e); f[3] = map(hd, [&](size_t i) { return ua.v[i] + q.v[i] * (hd.v[i] - ul.v[i]); }); } }
    Image r; r.w = W; r.h = H; r.px.resize(n * 4); for (int c = 0; c < 4; c++) for (size_t i = 0; i < n; i++) r.px[i * 4 + c] = (uint8_t)std::max(0.f, std::min(255.f, std::round(f[c].v[i]))); return r;
}

// ---- normal ----------------------------------------------------------------------------------------------------------
static void gradient(const Pl& L, Edge e, Pl& gx, Pl& gy) { gx = gy = Pl(L.w, L.h); for (int y = 0; y < L.h; y++) for (int x = 0; x < L.w; x++) { gx.at(x, y) = .5f * (L.at(wrap(x + 1, L.w, e.x), y) - L.at(wrap(x - 1, L.w, e.x), y)); gy.at(x, y) = .5f * (L.at(x, wrap(y + 1, L.h, e.y)) - L.at(x, wrap(y - 1, L.h, e.y))); } }
// How well the relief follows a picture: -1 = made from it (bright is high)
static float follows(const Slopes& s, const Pl& L, Edge e)
{
    Pl gx, gy; gradient(L, e, gx, gy); double sg = 0, gg = 0, ss = 0; const Pl a = less(s.x, gauss(s.x, 2.f, e)), b = less(s.y, gauss(s.y, 2.f, e)), c = less(gx, gauss(gx, 2.f, e)), d = less(gy, gauss(gy, 2.f, e));
    for (size_t i = 0; i < a.v.size(); i++) { sg += a.v[i] * c.v[i] + b.v[i] * d.v[i]; gg += c.v[i] * c.v[i] + d.v[i] * d.v[i]; ss += a.v[i] * a.v[i] + b.v[i] * b.v[i]; } return (float)(sg / std::sqrt(gg * ss + 1e-12));
}
struct Pic { Pl l; bool rough = false; };                   // the brightness (0..1) of a finished colour picture
static Pic pic(const Image& hd) { Pic r; r.l = lum(hd); r.rough = rough(r.l, edges(hd)); for (float& v : r.l.v) v /= 255; return r; }
// How strong relief is around a place: `finest` waves only (rms), or what most of it is, single edges not counted (`most`).
static Pl strength(const Pl& a, const Pl& b, float r, bool most, Edge e)
{
    Pl q = gauss(map(a, [&](size_t i) { const float v = a.v[i] * a.v[i] + b.v[i] * b.v[i]; return most ? std::log(std::sqrt(v) + .004f) : v; }), r, e);
    for (float& v : q.v) v = most ? 1.9f * std::max(0.f, std::exp(v) - .004f) : std::sqrt(std::max(0.f, v)); return q;
}
// adds x, y (finer than the original by k) to r, nowhere stronger than `limit` (a value for each texel of the original)
static void add(Slopes& r, const Pl& x, const Pl& y, const Pl& limit, int k, Edge e)
{
    Pl s = gauss(down(map(x, [&](size_t i) { return x.v[i] * x.v[i] + y.v[i] * y.v[i]; }), k), 2.f, e); for (size_t i = 0; i < s.v.size(); i++) s.v[i] = std::min(1.f, limit.v[i] / (std::sqrt(std::max(0.f, s.v[i])) + 1e-6f));
    const Pl m = up(s, k, e); for (size_t i = 0; i < m.v.size(); i++) { const float f = std::max(0.f, std::min(1.f, m.v[i])); r.x.v[i] += f * x.v[i]; r.y.v[i] += f * y.v[i]; }
}
// The part of two slopes that a surface can have (the slopes of ONE height). The upscaler sees each of them alone, so half of what it makes up is none.
static void one_surface(Pl& x, Pl& y)
{
    const int w = x.w, h = x.h; if (!pow2(w) || !pow2(h)) return; Pl a = x, b(w, h), c = y, d(w, h); fft2(a, b, false); fft2(c, d, false);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { const float u = (i < w / 2 ? i : i - w) / (float)w, v = (j < h / 2 ? j : j - h) / (float)h, q = u * u + v * v; if (q <= 0) continue; const size_t n = (size_t)j * w + i;
        const float re = (u * a.v[n] + v * c.v[n]) / q, im = (u * b.v[n] + v * d.v[n]) / q; a.v[n] = u * re; b.v[n] = u * im; c.v[n] = v * re; d.v[n] = v * im; }
    fft2(a, b, true); fft2(c, d, true); x = std::move(a); y = std::move(c);
}
static Slopes normal3(const Image& n, const Image* xx4, const Image* xy4, const std::vector<Pic>& pictures /* the finished colour pictures it is used with */, int k, Edge e, bool thing /* a car, a driver: what is even there is paint, glass, skin */, float* how, float steepest /* 1 = 45 degrees */)
{
    const int W = (int)n.w * k, H = (int)n.h * k; const Slopes s = slopes(n); const float g = slope_range(s); Slopes r{up(s.x, k, e), up(s.y, k, e)}; *how = 0;
    const Pl a = less(s.x, gauss(s.x, 1.5f, e)), b = less(s.y, gauss(s.y, 1.5f, e)), own = strength(a, b, 2.f, false, e);      // the makers' own finest relief
    if (xx4) {      // what the upscaler sees between the texels: edges as sharp as the new texels, but no more of it than the original has of its finest waves
        const Pl sure = up(trust(s, e), k, e); Pl f[2]; for (int c = 0; c < 2; c++) { f[c] = down(channel(c ? *xy4 : *xx4, 0), 4 / k); const Pl& o = c ? s.y : s.x; Pl& p = c ? r.y : r.x; for (float& v : f[c].v) v = (v - 128) / g;
            for (int t = 0; t < 2; t++) { const Pl u = up(less(o, down(f[c], k)), k, e); for (size_t i = 0; i < p.v.size(); i++) f[c].v[i] += .8f * u.v[i]; }
            for (size_t i = 0; i < p.v.size(); i++) f[c].v[i] = std::max(0.f, std::min(1.f, sure.v[i])) * (f[c].v[i] - p.v[i]); }
        one_surface(f[0], f[1]); const float most = num("sharp", .85f); add(r, f[0], f[1], map(own, [&](size_t i) { return most * own.v[i]; }), k, e); }
    const Pl calm = strength(a, b, 4.f, true, e), deep = strength(s.x, s.y, 8.f, false, e);
    double m2 = 1e-12, m4 = 0; for (const Pl* p : {&a, &b}) for (float v : p->v) { const double q = v * v; m2 += q; m4 += q * q; } const bool even = m4 * 2 * a.v.size() < num("evenrelief", 6.5f) * m2 * m2;      // as rough everywhere: stone, earth, asphalt, bark (3 to 5.5; everything with joints, rims, seams has 7 to 200)
    Pl best, any; bool stone = false; for (const Pic& p : pictures) { Pl b_ = fit(p.l, W, H, e); if (b_.v.empty()) continue; const float f = follows(s, down(b_, k), e); if (p.rough && !thing && any.v.empty() && e.x && e.y) any = b_; if (f < *how) { *how = f; best = std::move(b_); stone = p.rough; } }
    if (!best.v.empty()) {      // full for stone, earth, rust; little for what is made of parts (a tyre, a face, a machine): its edges are the upscaler's, and new grain on it looks like dirt in the paint
        Pl gx, gy; gradient(down(best, k), e, gx, gy); const Pl c = less(gx, gauss(gx, 1.5f, e)), d = less(gy, gauss(gy, 1.5f, e));
        const Pl sg = gauss(map(a, [&](size_t i) { return a.v[i] * c.v[i] + b.v[i] * d.v[i]; }), 10.f, e), gg = gauss(map(a, [&](size_t i) { return c.v[i] * c.v[i] + d.v[i] * d.v[i]; }), 10.f, e), ss = gauss(map(a, [&](size_t i) { return a.v[i] * a.v[i] + b.v[i] * b.v[i]; }), 10.f, e);
        const float fine = num("fine", 1.9f) * k * (even || stone ? 1.f : num("parts", .5f)); const Pl q = up(map(a, [&](size_t i) { const float rho = sg.v[i] / std::sqrt(gg.v[i] * ss.v[i] + 1e-9f); return rho < 0 ? std::max(-8.f, sg.v[i] / (gg.v[i] + 1e-5f)) * std::max(0.f, std::min(1.f, (-rho - .05f) / .25f)) * fine : 0.f; }), k, e);
        gradient(less(best, gauss(best, .62f * k, e)), e, gx, gy); for (size_t i = 0; i < q.v.size(); i++) { gx.v[i] *= q.v[i]; gy.v[i] *= q.v[i]; }
        const float most = even ? num("stonemost", 1.3f) : num("partsmost", .5f) * (stone ? 1.6f : 1.f), top = even ? num("stonetop", .19f) : num("partstop", .035f) * (stone ? 1.6f : 1.f); add(r, gx, gy, map(calm, [&](size_t i) { return std::min(top, most * calm.v[i]); }), k, e); }
    // Where their normal map says nothing (a concrete floor with only its joints), the colour picture says it: such floors and walls lay there like paper. As
    // steep as fine concrete is, however faint the picture.
    if (const float want = num("flat", .07f); !any.v.empty() && want > 0) {
        Pl gx, gy; gradient(less(any, gauss(any, 3.f * k, e)), e, gx, gy); double g2 = 1e-12; for (size_t i = 0; i < gx.v.size(); i++) g2 += gx.v[i] * gx.v[i] + gy.v[i] * gy.v[i];
        const float c = std::max(.8f * k, std::min(5.f * k, want / (float)std::sqrt(g2 / gx.v.size()))); const Pl p = less(s.x, gauss(s.x, 2.f, e)), o = less(s.y, gauss(s.y, 2.f, e)), ss = gauss(map(p, [&](size_t i) { return p.v[i] * p.v[i] + o.v[i] * o.v[i]; }), 5.f, e); double all = 0;
        const Pl q = up(map(p, [&](size_t i) { const float f = std::max(0.f, 1 - std::sqrt(ss.v[i]) / want); all += f; return -c * f; }), k, e); if (*how > -.12f) *how = (float)(all / p.v.size());
        for (size_t i = 0; i < q.v.size(); i++) { r.x.v[i] += q.v[i] * gx.v[i]; r.y.v[i] += q.v[i] * gy.v[i]; } }
    // Deeper where it is shallow; what is steep already (a tyre's tread, a rim) stays: more of it only turns it dark.
    const float gain = num("relief", 1.85f) - 1, much = num("much", .2f); const Pl more = up(map(deep, [&](size_t i) { const float q = deep.v[i] / much; return 1 + gain / (1 + q * q); }), k, e);
    for (size_t i = 0; i < r.x.v.size(); i++) { float& x = r.x.v[i], &y = r.y.v[i]; const float l = std::sqrt(x * x + y * y) + 1e-9f, t = std::max(1.f, more.v[i]) * l, c = t * t / (steepest * steepest), m = t / std::sqrt(std::sqrt(1 + c * c)) / l; x *= m; y *= m; }      // (BC5 has no third number, z is 1: 45 degrees is the steepest)
    return r;
}

// ---- BC5: two numbers a texel, each with eight steps between two ends of its block ------------------------------------
static void bc4(const float* v, uint8_t* o)
{
    float lo = 1e9f, hi = -1e9f; for (int i = 0; i < 16; i++) { lo = std::min(lo, v[i]); hi = std::max(hi, v[i]); }
    int best0 = 0, best1 = 0; uint64_t bits = 0; float err = 1e30f;
    for (int t = 0; t < 3; t++) { const float in = (hi - lo) * t * .03125f; int a = (int)std::lround(std::min(255.f, std::max(0.f, hi - in))), b = (int)std::lround(std::min(255.f, std::max(0.f, lo + in))); if (a <= b) { if (b < 255) a = b + 1; else b = a - 1; }
        float p[8] = {(float)a, (float)b}; for (int i = 1; i < 7; i++) p[i + 1] = ((7 - i) * a + i * b) / 7.f; uint64_t w = 0; float s = 0;
        for (int i = 0; i < 16; i++) { int k = 0; float d = 1e30f; for (int j = 0; j < 8; j++) { const float q = (v[i] - p[j]) * (v[i] - p[j]); if (q < d) { d = q; k = j; } } w |= (uint64_t)k << (3 * i); s += d; }
        if (s < err) { err = s; best0 = a; best1 = b; bits = w; } }
    o[0] = (uint8_t)best0; o[1] = (uint8_t)best1; for (int i = 0; i < 6; i++) o[2 + i] = (uint8_t)(bits >> (8 * i));
}
static std::vector<uint8_t> dds_head(uint32_t w, uint32_t h, uint32_t mips, uint32_t format)
{
    std::vector<uint8_t> out(148, 0); const uint32_t hdr[7] = {124, 0x1007 | 0x20000 | 0x80000, h, w, ((w + 3) / 4) * 16 * ((h + 3) / 4), 0, mips}, pf[3] = {32, 4, 0x30315844u}, caps = 0x1000 | 0x400000 | 0x8, dx10[5] = {format, 3, 0, 1, 0};
    memcpy(&out[0], "DDS ", 4); memcpy(&out[4], hdr, sizeof hdr); memcpy(&out[4 + 18 * 4], pf, sizeof pf); memcpy(&out[4 + 26 * 4], &caps, 4); memcpy(&out[128], dx10, sizeof dx10); return out;
}
// red = x, green = y, 127.5 = 0. Or (as) BC7 with the numbers where the original has them: x where normal_x says, z in blue, an arrow of length 1 like theirs, what is left of red and alpha as it was.
static bool write_bc5(const std::string& path, Slopes s, int k, const Image* as = nullptr, int x_in = 3)
{
    Pl rest; int rest_in = x_in ? 0 : 3; bool twin = false; if (as) { rest = channel(*as, rest_in); if (!x_in) { const Pl r = channel(*as, 0); double d = 0; for (size_t i = 0; i < r.v.size(); i++) d += std::fabs(r.v[i] - rest.v[i]); twin = d < 6. * r.v.size(); } rest = up(rest, k, Edge()); }
    uint32_t mips = 1; for (uint32_t m = std::max(s.x.w, s.x.h); m > 1; m >>= 1) mips++; std::vector<uint8_t> out = dds_head(s.x.w, s.x.h, mips, as ? 98 /* BC7_UNORM */ : 83 /* BC5_UNORM */);
    auto power = [](const Slopes& a) { double q = 0; for (size_t i = 0; i < a.x.v.size(); i++) q += a.x.v[i] * a.x.v[i] + a.y.v[i] * a.y.v[i]; return q / a.x.v.size(); }; const double all = power(s); const float keep = num("keep", .4f), most = num("keepmost", 1.7f);
    for (uint32_t m = 0; m < mips; m++) {
        const double now = power(s); float g = m && now > 1e-9 ? (float)std::min((double)most, std::pow(all / now, .5 * keep)) : 1.f;
        if (const int below = (int)m - (k == 4 ? 2 : 1); below > 0) g *= std::pow(num("far", .9f), (float)std::min(4, below));      // the far levels come back to the depth they had: a road deep into the distance must not glitter
        if (as) { Image q; q.w = s.x.w; q.h = s.x.h; q.px.resize((size_t)q.w * q.h * 4); auto n8 = [](float v) { return (uint8_t)std::lround(std::max(0.f, std::min(255.f, v))); }; for (size_t i = 0; i < s.x.v.size(); i++) { const float x = g * s.x.v[i], y = g * s.y.v[i], z = 1 / std::sqrt(1 + x * x + y * y); uint8_t* p = &q.px[i * 4]; p[x_in] = n8(127.5f + 127.5f * x * z); p[1] = n8(127.5f + 127.5f * y * z); p[2] = n8(127.5f + 127.5f * z); p[rest_in] = twin ? p[x_in] : n8(rest.v[i]); }
            std::vector<uint8_t> b((size_t)((q.w + 3) / 4) * ((q.h + 3) / 4) * 16); encode_rows(q.px.data(), q.w, q.h, q.w * 4, 0, (q.h + 3) / 4, b.data()); out.insert(out.end(), b.begin(), b.end());
            Pl r(std::max(1, rest.w / 2), std::max(1, rest.h / 2)); for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) { const int x1 = std::min(rest.w - 1, 2 * x + 1), y1 = std::min(rest.h - 1, 2 * y + 1), x0 = std::min(rest.w - 1, 2 * x), y0 = std::min(rest.h - 1, 2 * y); r.at(x, y) = .25f * (rest.at(x0, y0) + rest.at(x1, y0) + rest.at(x0, y1) + rest.at(x1, y1)); } rest = std::move(r); }
        else for (int by = 0; by < (s.x.h + 3) / 4; by++) for (int bx = 0; bx < (s.x.w + 3) / 4; bx++) { uint8_t b[16]; for (int c = 0; c < 2; c++) { const Pl& p = c ? s.y : s.x; float v[16]; for (int i = 0; i < 16; i++) v[i] = std::max(-1.f, std::min(1.f, g * p.at(std::min(p.w - 1, bx * 4 + i % 4), std::min(p.h - 1, by * 4 + i / 4)))) * 127.5f + 127.5f; bc4(v, b + 8 * c); } out.insert(out.end(), b, b + 16); }
        if (s.x.w == 1 && s.x.h == 1) break;
        Slopes n{Pl(std::max(1, s.x.w / 2), std::max(1, s.x.h / 2)), Pl()}; n.y = n.x; for (int c = 0; c < 2; c++) { const Pl& p = c ? s.y : s.x; Pl& q = c ? n.y : n.x; for (int y = 0; y < q.h; y++) for (int x = 0; x < q.w; x++) { const int x1 = std::min(p.w - 1, 2 * x + 1), y1 = std::min(p.h - 1, 2 * y + 1), x0 = std::min(p.w - 1, 2 * x), y0 = std::min(p.h - 1, 2 * y); q.at(x, y) = .25f * (p.at(x0, y0) + p.at(x1, y0) + p.at(x0, y1) + p.at(x1, y1)); } }
        s = std::move(n); }
    return write_file(path, out.data(), out.size());
}
