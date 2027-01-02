// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * A car made larger or smaller, in its own files: model (.ngp) and hulls (.hkx), in memory, place by place. No block changes its length, nothing is moved, no picture is touched.
 *
 * Car space: feet, x right, y forward, z up. He grows from the road up, about his own middle:  p' = k p + (0, 0, c),  c = road (1 - k); the road lies at -3.5, under Darkside's tyres at -7.  What lies under a node with a place of its own (matrix, move, scale) and the loose
 * pieces that fly off are measured from their own middle:  p' = k p.  A joint's matrix says how far it has moved from its rest, in car space; so things under joints stay in car space and the clips' places are only multiplied.
 * Formats: our notes, hkx.md, damage.md; the same descriptions as a tool of ours and hkx_car.py. A pointer in an .ngp is relative to where it stands, 0 = none.
 * Meshes: a place is s16 x scale + bias, both in the mesh's record, so only these four numbers change. k is a fraction with few bits (TM_CAR_SMALLER ..): then that sum is exact in 32 bits, and two meshes that meet still meet without a gap.
 * The same code runs in the game (tm_carsize.cpp: the title's own Darkside, whose files lie on the player's disc) and as a tool for the archives of the added cars (tests/carsize).
 * No number in a file is trusted: every place is checked against the length; what does not fit ends the work, and the caller takes the file as it was.
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

constexpr float TM_CAR_SMALLER = 115.f / 128.f /* .898: about 10 % smaller */, TM_CAR_LARGER = 147.f / 128.f /* 1.148: 15 % larger */, TM_CAR_ROAD = -3.5f, TM_DARKSIDE_ROAD = -7.f;

namespace tm_carsize {
struct Fail { const char* why; uint32_t at; };
inline uint32_t b16(const uint8_t* p) { return (uint32_t)p[0] << 8 | p[1]; }
inline uint32_t b32(const uint8_t* p) { return b16(p) << 16 | b16(p + 2); }
inline void p16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
inline void p32(uint8_t* p, uint32_t v) { p16(p, v >> 16); p16(p + 2, v); }

struct Bytes {
    uint8_t* d; uint32_t n;
    uint8_t* at(uint32_t o, uint32_t len) const { if (o > n || len > n - o) throw Fail{ "a place outside the file", o }; return d + o; }
    uint32_t u8(uint32_t o) const { return *at(o, 1); }
    uint32_t u16(uint32_t o) const { return b16(at(o, 2)); }
    uint32_t u32(uint32_t o) const { return b32(at(o, 4)); }
    float f(uint32_t o) const { const uint32_t u = u32(o); float v; memcpy(&v, &u, 4); return v; }
    void f(uint32_t o, float v) const { if (!std::isfinite(v)) throw Fail{ "a number that is none", o }; uint32_t u; memcpy(&u, &v, 4); p32(at(o, 4), u); }
    uint32_t rel(uint32_t o) const { const uint32_t v = u32(o); if (!v) return 0; const uint32_t to = o + v; at(to, 1); return to; }
};

struct Size { float k = 1, c = 0; Size(float k_, float road) : k(k_), c(road * (1 - k_)) {} float z(float v) const { return k * v + c; } };

/* ---- the model ---- */
struct Model : Bytes {
    const Size s; std::unordered_map<uint32_t, int> seen; uint32_t meshes = 0, clips = 0, conflicts = 0;      /* seen: place -> the space it was done in (1 car, 2 its own) */
    Model(uint8_t* d_, uint32_t n_, float k, float road) : Bytes{ d_, n_ }, s(k, road) {}
    bool once(uint32_t o, int space = 1) { const auto [it, is] = seen.emplace(o, space); if (!is && it->second != space) conflicts++; return is; }
    void times(uint32_t o, int n) { for (int i = 0; i < n; i++) f(o + 4u * (uint32_t)i, f(o + 4u * (uint32_t)i) * s.k); }
    void place(uint32_t o, bool car) { times(o, 3); if (car) f(o + 8, f(o + 8) + s.c); }
    void sphere(uint32_t o, bool car) { times(o, 4); if (car) f(o + 8, f(o + 8) + s.c); }
    void box(uint32_t o, bool car) { for (uint32_t r = 0; r < 3; r++) times(o + 16 * r, 3); place(o + 48, car); }      /* three half axes, the middle */
    void inside(uint32_t o)      /* a matrix from car space to car space (a joint's): t' = k t + c - c R */
    { float r[3]; for (uint32_t i = 0; i < 3; i++) r[i] = f(o + 32 + 4 * i); times(o + 48, 3); for (uint32_t i = 0; i < 3; i++) f(o + 48 + 4 * i, f(o + 48 + 4 * i) - s.c * r[i]); f(o + 56, f(o + 56) + s.c); }

    void kids(uint32_t o, uint32_t n, bool car) { for (uint32_t i = 0; i < n; i++) if (const uint32_t k = rel(o + 4 * i)) node(k, car); }
    void node(uint32_t o, bool car)
    {
        const uint32_t t = u8(o), n = u8(o + 1); if (t == 4) { entry(o, u16(o + 4) != 0); return; }
        if (!once(o, car ? 1 : 2)) return;
        switch (t) {
        case 1: place(o + 8, car); for (uint32_t i = 0; i < n; i++) if (const uint32_t l = rel(o + 0x18 + 4 * i)) if (const uint32_t k = rel(l + 12)) node(k, car); break;
        case 2: place(o + 8, car); kids(o + 0x18, n, false); break;
        case 3: if (!car) conflicts++; kids(o + 0x10, n, car); break;
        case 5: kids(o + 0x10, n, car); break;
        case 6: if (const uint32_t m = rel(o + 8)) mesh(m, car); sphere(o + 0x10, car); box(o + 0x20, car); break;
        case 7: kids(o + 8, 1, car); break;
        case 9: kids(o + 8, n, car); break;
        case 0xA: throw Fail{ "a volume (no car has one)", o };
        case 0xB: case 0xF: case 0x1C: kids(o + 0xC, n, car); break;
        case 0xD: if (const uint32_t i = rel(o + 0xC)) destruct(i, n); kids(o + 0x10, n, car); break;
        case 0xE: place(o + 0x2C, car); kids(o + 0x38, n, false); break;
        case 0x10: kids(o + 0xC, 1, car); sphere(o + 0x10, car); break;
        case 0x11: place(o + 0x18, car); kids(o + 0x28, n, false); break;
        case 0x12: case 0x19: break;
        default: throw Fail{ "a node of an unknown kind", o };
        }
    }
    void mesh(uint32_t o, bool car) { if (!once(o, car ? 1 : 2)) return; if ((u32(o + 16) & 0xFF) == 2) throw Fail{ "a mesh with bones", o }; place(o, car); times(o + 12, 1); meshes++; }
    void entry(uint32_t o, bool car)      /* a thing that can stand in the world: the car, its wreck, the shape of it while it is crushed (they have numbers), or a loose piece */
    {
        if (!once(o, car ? 1 : 2)) return;
        sphere(o + 0x10, car); if (const uint32_t c = rel(o + 8)) shots(c, car); kids(o + 0xC, 1, car);
        const uint32_t list = rel(o + 0x28), tmpl = rel(o + 0x2C);
        if (list && tmpl) for (uint32_t i = 0, n = u16(list); i < n; i++) skeleton(tmpl + u32(list + 4 + 8 * i + 4));
    }
    void skeleton(uint32_t o)      /* in the numbers every copy of the entry gets for itself: +C its file part, +20 the matrices as they stand at the start */
    {
        const uint32_t h = rel(o + 0xC); if (!h) throw Fail{ "a skeleton without its head", o };
        const uint32_t joints = u16(h + 0xA) / 0x80, pose = rel(h + 0x10), bind = rel(h + 0x14), slots = rel(h + 0x1C); if (!pose || !bind || !slots) throw Fail{ "a skeleton that is not whole", h };
        for (uint32_t i = 0, n = u16(slots); i < n; i++) inside(o + 0x20 + 64 * i);
        if (!once(h)) return;
        for (uint32_t i = 0; i < joints; i++) times(pose + 16 * i, 3);
        for (uint32_t i = 0; i < joints; i++) {      /* from car space to the joint and back to its place */
            const uint32_t a = bind + 16 + 128 * i; float r[3]; for (uint32_t j = 0; j < 3; j++) r[j] = f(a + 32 + 4 * j);
            times(a + 48, 3); for (uint32_t j = 0; j < 3; j++) f(a + 48 + 4 * j, f(a + 48 + 4 * j) - s.c * r[j]);
            place(a + 64 + 48, true); }
        for (uint32_t i = 0, n = u16(h); i < n; i++) if (const uint32_t c = rel(h + 0x24 + 4 * i)) clip(c, 16 * joints);
    }
    bool is_place(uint32_t o, uint32_t end) const { return o < end && (o / 4) % 4 != 3; }
    void clip(uint32_t o, uint32_t end)
    {
        if (!once(o)) return; const uint32_t a = rel(o + 0x14), frames = u16(o + 2), step = u16(o + 6), events = u8(o + 9); clips++;
        for (uint32_t i = 0, p = o + 0x20 + ((2 * events + 3) & ~3u); i < events; i++, p += 4) if (const uint32_t e = rel(p)) if (once(e)) for (uint32_t j = 0, n = u16(e); j < n; j++) if (is_place(u16(e + 12 * j + 2), end)) times(e + 12 * j + 4, 1);
        if (!a || !once(a)) return;
        const uint32_t nf = u16(a), ns = u16(a + 2), mf = u16(a + 4), at = a + 8, f0 = rel(o + 0x18), fr = rel(o + 0x1C); if ((nf && !f0) || (mf && !fr)) throw Fail{ "a clip that is not whole", o };
        for (uint32_t i = 0; i < nf; i++) if (is_place(u16(at + 2 * i), end)) times(f0 + 4 * i, 1);
        for (uint32_t i = 0; i < mf; i++) if (is_place(u16(at + 2 * (nf + ns + i)), end)) for (uint32_t j = 0; j < frames; j++) times(fr + step * j + 4 * i, 1);
    }
    void destruct(uint32_t o, uint32_t states) { if (!once(o)) return; for (uint32_t i = 0; i < states; i++) if (const uint32_t a = rel(o + 16 + 8 * i + 4)) action(a); }
    void action(uint32_t o)
    {
        if (!once(o)) return; const uint32_t t = u16(o);
        if (t == 1) { for (uint32_t i = 0, n = u32(o + 8); i < n && i < 256; i++) if (const uint32_t a = rel(o + 12 + 4 * i)) action(a); }
        else if (t == 3) for (uint32_t i = 0, n = u8(o + 0x10); i < n; i++) {
            const uint32_t q = o + 0x30 + 20 * i; place(q + 4, true); const uint32_t p = rel(q + 16); if (!p || !once(p)) continue;
            if (const uint32_t e = rel(p)) entry(e, false); if (const uint32_t b = rel(p + 4)) if (once(b, 2)) box(b, false); }
        else throw Fail{ "a way to break that is unknown", o };
    }
    /* What shots meet: boxes in sixteenths of a foot, triangles with a tree of boxes over them, a byte a side. */
    void shots(uint32_t o, bool car)
    {
        if (!once(o)) return; const uint32_t t = u8(o);
        if (t == 3) { for (uint32_t i = 0, n = u8(o + 1) + u8(o + 2); i < n; i++) if (const uint32_t c = rel(o + 4 + 4 * i)) shots(c, car); return; }
        if (t != 4) throw Fail{ "a shape for shots that is unknown", o };
        uint32_t last = 0; const uint32_t n = u8(o + 7); bool here = car;
        for (uint32_t i = 0; i < n; i++) { last = rel(o + 0x1C + 4 * i); if (last && i + 1 < n) { const uint32_t k = u8(last); if (k == 2 || k == 0xE || k == 0x11) here = false; } }
        static const uint8_t HI[3] = { 1, 6, 0xA }, LO[3] = { 2, 4, 8 };
        for (int a = 0; a < 3; a++) {
            int32_t m = (int32_t)(u8(o + HI[a]) << 16 | u16(o + LO[a])); if (m & 0x800000) m -= 0x1000000; const int32_t h = (int32_t)u16(o + 0xE + 2 * (uint32_t)a); const float c = here && a == 2 ? 16 * s.c : 0;
            int32_t lo = (int32_t)std::floor((float)(m - h) * s.k + c), hi = (int32_t)std::ceil((float)(m + h) * s.k + c); if ((hi - lo) & 1) hi++;
            m = (lo + hi) / 2; *at(o + HI[a], 1) = (uint8_t)((uint32_t)m >> 16); p16(at(o + LO[a], 2), (uint32_t)m); p16(at(o + 0xE + 2 * (uint32_t)a, 2), (uint32_t)(hi - lo) / 2); }
        if (last && u8(last) == 1) triangles(last, here);
    }
    void triangles(uint32_t o, bool car)
    {
        if (!once(o, car ? 1 : 2)) return; const uint32_t fl = u8(o + 3), stride = fl >> 4, nt = u16(o + 4), pv = rel(o + 0x10), pt = rel(o + 0x18); if (stride < 12 || !pv || !pt) throw Fail{ "triangles of an unknown kind", o };
        uint32_t nv = 0; for (uint32_t i = 0; i < nt; i++) for (uint32_t j = 0; j < 3; j++) nv = std::max(nv, u8(pt + 4 * i + j) + 1);
        float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
        for (uint32_t i = 0; i < nv; i++) { place(pv + stride * i, car); for (uint32_t a = 0; a < 3; a++) { const float v = f(pv + stride * i + 4 * a); lo[a] = std::min(lo[a], v); hi[a] = std::max(hi[a], v); } }
        if (!(fl & 3)) return;
        int e = (int)u8(o + 1); float q = 0; for (;; e++) { q = std::ldexp(1.f, 7 - e); if (std::max({ hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2] }) * q <= 250) break; if (e > 20) throw Fail{ "triangles too far apart", o }; }
        *at(o + 1, 1) = (uint8_t)e; int32_t bias[3]; for (uint32_t a = 0; a < 3; a++) { bias[a] = (int32_t)std::lround((lo[a] + hi[a]) * .5f * q); p32(at(o + 0x20 + 4 * a, 4), (uint32_t)bias[a]); }
        struct B { int lo[3], hi[3]; }; const auto make = [&](auto&& self, uint32_t i, int depth) -> B {
            if (depth > 64) throw Fail{ "a tree without an end", o }; B b{ { 127, 127, 127 }, { -128, -128, -128 } }; const uint32_t w = u16(o + 0x40 + 8 * i + 6), count = w >> 12, first = w & 0x7FF;
            for (uint32_t j = 0; j < count; j++) {
                if (w & 0x800) for (uint32_t c = 0; c < 3; c++) { const uint32_t v = u8(pt + 4 * (first + j) + c); for (uint32_t a = 0; a < 3; a++) { const float x = f(pv + stride * v + 4 * a) * q - (float)bias[a]; b.lo[a] = std::min(b.lo[a], (int)std::floor(x)); b.hi[a] = std::max(b.hi[a], (int)std::ceil(x)); } }
                else { const B k = self(self, first + j, depth + 1); for (int a = 0; a < 3; a++) b.lo[a] = std::min(b.lo[a], k.lo[a]), b.hi[a] = std::max(b.hi[a], k.hi[a]); } }
            uint8_t* to = at(o + 0x40 + 8 * i, 6); for (int a = 0; a < 3; a++) { if (b.lo[a] < -128 || b.hi[a] > 127) throw Fail{ "a box too large for its bytes", o }; to[a] = (uint8_t)(int8_t)b.lo[a]; to[3 + a] = (uint8_t)(int8_t)b.hi[a]; }
            return b; };
        make(make, 0, 0);
    }
    /* One entry out of a file that holds many (the menus' ui.ngp has every car of the title): true = made now, false = not there, or it has its new size already. */
    bool only(uint32_t number)
    {
        if (memcmp(at(0, 4), "ps3", 4)) throw Fail{ "no model", 0 };
        for (uint32_t i = 0, k = u32(0x1C); i < k && i < 4096; i++) if (const uint32_t e = rel(0x20 + 4 * i)) if (u8(e) == 4 && u16(e + 4) == number) { if (first_scale(e) != 1.f / 128) return false; entry(e, true); return true; }
        return false;
    }
    float first_scale(uint32_t o, int depth = 0) const      /* of the first mesh under a node */
    {
        if (depth > 40) return 0; const uint32_t t = u8(o), n = t == 4 || t == 7 || t == 0x10 ? 1 : u8(o + 1); if (t == 6) { const uint32_t m = rel(o + 8); return m ? f(m + 12) : 0; }
        uint32_t k = 0; switch (t) { case 1: case 2: k = 0x18; break; case 3: case 5: case 0xD: k = 0x10; break; case 4: case 0xB: case 0xF: case 0x10: case 0x1C: k = 0xC; break; case 7: case 9: k = 8; break; case 0xE: k = 0x38; break; case 0x11: k = 0x28; break; default: return 0; }
        for (uint32_t i = 0; i < n; i++) if (uint32_t c = rel(o + k + 4 * i)) { if (t == 1) c = rel(c + 12); if (c) if (const float v = first_scale(c, depth + 1)) return v; }
        return 0;
    }
    void all()      /* a whole .ngp */
    {
        if (memcmp(at(0, 4), "ps3", 4)) throw Fail{ "no model", 0 };
        if (const uint32_t r = rel(0x14)) node(r, true); for (uint32_t i = 0, n = u32(0x1C); i < n && i < 4096; i++) if (const uint32_t e = rel(0x20 + 4 * i)) node(e, true);
        if (!meshes) throw Fail{ "a model without meshes", 0 };
    }
};

/* ---- the hulls (Havok 2010.1, as in hkx_car.py): points, planes, boxes. The rounding (radius .25) stays ---- */
inline uint32_t hulls(uint8_t* d, uint32_t n, float k, float road)
{
    const Bytes b{ d, n }; const Size s(k, road); if (b.u32(0) != 0x57E0E057u || b.u32(4) != 0x10C0C010u) throw Fail{ "no shapes", 0 };
    uint32_t names = 0, a = 0, lo = 0, gl = 0, vi = 0, ex = 0; for (uint32_t i = 0; i < 3; i++) { const uint32_t h = 0x40 + 0x30 * i; const char* t = (const char*)b.at(h, 0x30); if (!strncmp(t, "__classnames__", 14)) names = b.u32(h + 0x14); else if (!strncmp(t, "__data__", 8)) a = b.u32(h + 0x14), lo = b.u32(h + 0x18), gl = b.u32(h + 0x1C), vi = b.u32(h + 0x20), ex = b.u32(h + 0x24); }
    if (!a || !names) throw Fail{ "shapes of an unknown kind", 0 };
    std::map<uint32_t, uint32_t> to, far_, kind; for (uint32_t o = a + lo; o + 8 <= a + gl; o += 8) if (b.u32(o) != ~0u) to[b.u32(o)] = b.u32(o + 4);
    for (uint32_t o = a + gl; o + 12 <= a + vi; o += 12) if (b.u32(o) != ~0u) far_[b.u32(o)] = b.u32(o + 8);
    for (uint32_t o = a + vi; o + 12 <= a + ex; o += 12) if (b.u32(o) != ~0u) kind[b.u32(o)] = b.u32(o + 8);
    const auto is = [&](uint32_t o, const char* name) { const auto i = kind.find(o); if (i == kind.end()) return false; const uint32_t p = names + i->second; return !strncmp((const char*)b.at(p, (uint32_t)strlen(name) + 1), name, strlen(name) + 1); };
    const auto get3 = [&](uint32_t o, float* v) { for (uint32_t i = 0; i < 3; i++) v[i] = b.f(o + 4 * i); };
    uint32_t done = 0; std::map<uint32_t, float> reach;
    for (const auto& [o, unused] : kind) if (is(o, "hkpConvexVerticesShape")) {
        (void)unused; const uint32_t h = a + o, four = b.u32(h + 0x44), np = b.u32(h + 0x58); if (!to.count(o + 0x40) || !to.count(o + 0x54)) throw Fail{ "a hull without points", h };
        float l[3] = { 1e9f, 1e9f, 1e9f }, g[3] = { -1e9f, -1e9f, -1e9f };
        for (uint32_t i = 0; i < four; i++) for (uint32_t x = 0; x < 3; x++) for (uint32_t j = 0; j < 4; j++) { const uint32_t q = a + to[o + 0x40] + 0x30 * i + 16 * x + 4 * j; const float v = x == 2 ? s.z(b.f(q)) : b.f(q) * k; b.f(q, v); l[x] = std::min(l[x], v); g[x] = std::max(g[x], v); }
        for (uint32_t i = 0; i < np; i++) { const uint32_t q = a + to[o + 0x54] + 16 * i; b.f(q + 12, b.f(q + 12) * k - b.f(q + 8) * s.c); }
        for (uint32_t x = 0; x < 3; x++) b.f(h + 0x20 + 4 * x, (g[x] - l[x]) * .5f), b.f(h + 0x30 + 4 * x, (g[x] + l[x]) * .5f);
        done++; }
    for (const auto& [o, unused] : kind) if (is(o, "hkpListShape")) {
        (void)unused; const uint32_t h = a + o, count = b.u32(h + 0x1C), kids = to.count(o + 0x18) ? to[o + 0x18] : 0; float l[3] = { 1e9f, 1e9f, 1e9f }, g[3] = { -1e9f, -1e9f, -1e9f };
        for (uint32_t i = 0; i < count; i++) { const auto c = far_.find(kids + 16 * i); if (c == far_.end() || !is(c->second, "hkpConvexVerticesShape")) throw Fail{ "a list of something else than hulls", h };
            float m[3], e[3]; get3(a + c->second + 0x30, m); get3(a + c->second + 0x20, e); const float r = b.f(a + c->second + 0x10); for (int x = 0; x < 3; x++) l[x] = std::min(l[x], m[x] - e[x] - r), g[x] = std::max(g[x], m[x] + e[x] + r); }
        for (uint32_t x = 0; x < 3; x++) b.f(h + 0x30 + 4 * x, (g[x] - l[x]) * .5f), b.f(h + 0x40 + 4 * x, (g[x] + l[x]) * .5f); }
    /* Triangles under a tree of bytes (the turret on Darkside's roof). Their points are those in the .ngp; the tree says where they lie in its own steps: first place, steps in a foot. */
    for (const auto& [o, unused] : kind) if (is(o, "hkpMoppCode")) { (void)unused; const uint32_t q = a + o + 0x10; for (uint32_t x = 0; x < 2; x++) b.f(q + 4 * x, b.f(q + 4 * x) * k); b.f(q + 8, s.z(b.f(q + 8))); b.f(q + 12, b.f(q + 12) / k); }
    for (const auto& [o, unused] : kind) if (is(o, "hkpExtendedMeshShape")) { (void)unused; const uint32_t q = a + o + 0x90; for (uint32_t x = 0; x < 3; x++) b.f(q + 4 * x, b.f(q + 4 * x) * k), b.f(q + 16 + 4 * x, x == 2 ? s.z(b.f(q + 24)) : b.f(q + 16 + 4 * x) * k); }
    for (const auto& [o, unused] : kind) if (is(o, "hkpRigidBody")) {
        (void)unused; const auto sh = far_.find(o + 0x10); if (sh == far_.end()) continue; uint32_t w = sh->second, half = 0x30; if (is(w, "hkpMoppBvTreeShape")) { const auto in = far_.find(w + 0x34); if (in == far_.end() || !is(in->second, "hkpExtendedMeshShape")) throw Fail{ "a tree over something unknown", a + o }; w = in->second; half = 0x90; }
        const bool hull = is(w, "hkpConvexVerticesShape"); if (hull) half = 0x20; else if (half == 0x30 && !is(w, "hkpListShape")) throw Fail{ "a body with something else than hulls", a + o };
        float m[3], e[3]; get3(a + w + half + 16, m); get3(a + w + half, e); const float r = hull ? b.f(a + w + 0x10) : 0; float best = 0;
        for (const float side : { -1.f, 1.f }) { float q = 0; for (int x = 0; x < 3; x++) { const float v = m[x] + side * (e[x] + r); q += v * v; } best = std::max(best, std::sqrt(q)); }
        b.f(a + o + 0x190, best); }
    if (!done) throw Fail{ "no hulls", 0 };
    return done;
}

/* ---- an archive: the same members, the two changed ones not packed, all others as they stand ---- */
using Inflate = int (*)(uint8_t* out, uint32_t cap, const uint8_t* src, uint32_t len);
inline std::string archive(std::vector<uint8_t>& in, std::vector<uint8_t>& out, float k, float road, Inflate inflate, std::string* said = nullptr)      /* "" = done */
{
    try {
        const Bytes b{ in.data(), (uint32_t)in.size() }; if (in.size() > 1u << 28 || memcmp(b.at(0, 32), "PSAR", 4) || b.u32(16) != 30 || b.u32(24) != 65536) return "no archive";
        const uint32_t head = b.u32(12), n = b.u32(20); if (!n || n > 64 || head < 32 + 30 * n) return "an archive of another kind"; b.at(0, head); const uint32_t blocks = (head - 32 - 30 * n) / 2; const uint8_t* const z = in.data() + 32 + 30 * n;
        struct Part { std::vector<uint8_t> data; std::vector<uint16_t> sizes; uint64_t whole; std::vector<uint8_t> open; }; std::vector<Part> parts(n); const auto b40 = [](const uint8_t* p) { return (uint64_t)p[0] << 32 | b32(p + 1); };
        for (uint32_t i = 0; i < n; i++) {
            const uint8_t* const e = in.data() + 32 + 30 * i; Part& p = parts[i]; p.whole = b40(e + 20); uint64_t from = b40(e + 25); const uint32_t first = b32(e + 16), count = (uint32_t)((p.whole + 65535) / 65536); if (p.whole > 1u << 28 || first > blocks || count > blocks - first || from > in.size()) return "an archive that is not whole";
            uint8_t sig[8] = {}; for (uint32_t j = 0; j < count; j++) {
                const uint32_t left = (uint32_t)std::min<uint64_t>(65536, p.whole - 65536ull * j); uint32_t len = b16(z + 2 * (first + j)); p.sizes.push_back((uint16_t)len); if (!len) len = 65536; const uint8_t* const src = b.at((uint32_t)from, len);
                if (!j) { std::vector<uint8_t> t(65536); if (len == left) memcpy(t.data(), src, std::min(len, 8u)), memcpy(sig, src, std::min(len, 8u)); else if (inflate(t.data(), 65536, src, len) == (int)left) memcpy(sig, t.data(), 8); else return "a part that does not unpack"; }
                if (!memcmp(sig, "ps3\0", 4) || (b32(sig) == 0x57E0E057u && b32(sig + 4) == 0x10C0C010u)) { const size_t at = p.open.size(); p.open.resize(at + left); if (len == left) memcpy(&p.open[at], src, len); else if (inflate(&p.open[at], left, src, len) != (int)left) return "a part that does not unpack"; }
                p.data.insert(p.data.end(), src, src + len); from += len; } }
        int models = 0, shapes = 0;
        for (Part& p : parts) if (!p.open.empty()) {
            if (!memcmp(p.open.data(), "ps3", 4)) { Model m(p.open.data(), (uint32_t)p.open.size(), k, road); m.all(); models++; if (said) { char t[128]; snprintf(t, sizeof t, "%u meshes, %u clips, %u in two spaces; ", m.meshes, m.clips, m.conflicts); *said += t; } }
            else { const uint32_t h = hulls(p.open.data(), (uint32_t)p.open.size(), k, road); shapes++; if (said) *said += std::to_string(h) + " hulls; "; }
            p.data = std::move(p.open); p.sizes.clear(); for (uint64_t at = 0; at < p.whole; at += 65536) p.sizes.push_back((uint16_t)std::min<uint64_t>(65536, p.whole - at)); }
        if (!models) return "an archive without a model"; (void)shapes;
        uint32_t total = 0; for (const Part& p : parts) total += (uint32_t)p.sizes.size(); const uint32_t toc = 32 + 30 * n + 2 * total; out.assign(toc, 0); memcpy(out.data(), in.data(), 32 + 30 * n); p32(&out[12], toc);
        uint32_t first = 0; for (uint32_t i = 0; i < n; i++) { uint8_t* const e = &out[32 + 30 * i]; p32(e + 16, first); const uint64_t at = out.size(); e[25] = (uint8_t)(at >> 32); p32(e + 26, (uint32_t)at); for (const uint16_t v : parts[i].sizes) p16(&out[32 + 30 * n + 2 * first++], v); out.insert(out.end(), parts[i].data.begin(), parts[i].data.end()); }
        return {};
    } catch (const Fail& f) { char t[96]; snprintf(t, sizeof t, "%s (%X)", f.why, f.at); return t; }
}
}   // namespace tm_carsize
