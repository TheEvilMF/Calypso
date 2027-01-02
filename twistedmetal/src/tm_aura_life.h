// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// tm_aura_life.h: the life of the aura of a tournament's winner, without the game's memory: how the smoke lies behind a car, how heads are born, ride along, scream and fray. Used by tm_aura.cpp and by the bench (tools/aura), so that both show the same.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include "rsx_aura.h"
namespace aura_life {
constexpr int PAST = 48, HEADS = RSX_AURA_GHOSTS;
constexpr float LASTS = 1.45f /* seconds the smoke lies behind him */, LONG_MOST = 62 /* ft, however fast he is */, GATHERS = .8f, TEARS = 1.4f, HEAD_LIFE = 2.9f, HEAD_EACH = .41f;
struct V3 { float x = 0, y = 0, z = 0; };
V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; } V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; } V3 operator*(V3 a, float f) { return { a.x * f, a.y * f, a.z * f }; } V3& operator+=(V3& a, V3 b) { return a = a + b; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; } float len(V3 a) { return std::sqrt(dot(a, a)); } V3 unit(V3 a) { return a * (1 / (len(a) + .001f)); }
V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
float lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; } float smooth(float a, float b, float x) { x = lim((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
bool sane(V3 v) { return std::fabs(v.x) < 2e5f && std::fabs(v.y) < 2e5f && std::fabs(v.z) < 2e5f; }      // false for what is no number, too
float num(uint32_t s) { s ^= s >> 15; s *= 0x2C1B3C6Du; s ^= s >> 12; s *= 0x297A2D39u; s ^= s >> 15; return (float)(s & 0xFFFFu) / 65536.f; }
void a3(float* o, V3 v) { o[0] = v.x; o[1] = v.y; o[2] = v.z; }
struct Box { V3 half, mid; float road; };      // road: how high the road lies in the car's own measure

/* What one sees of the cars, in their own measure: measured from the picture's depth in a match (tools/aura/measure.py). */
Box box_of(uint32_t car)
{
    switch (car) {
    case 900: case 909: return { { 6.3f, 20.8f, 6.1f }, { 0, 0, 2.6f }, -6.6f };      // Darkside, Juggernaut
    case 921: return { { 5.2f, 4.6f, 5.2f }, { 0, 0, .8f }, -4.3f };               // Axel
    case 929: return { { 8.2f, 21.5f, 12.8f }, { 0, 0, 9.8f }, -3.0f };           // Dark Tooth, his head counted in (from his wheels and DKT_PIN, not measured in a picture)
    case 928: return { { 11.2f, 24.2f, 11.8f }, { 0, 1.8f, 8.5f }, -3.55f };          // Minion
    default:  return { { 4.8f, 10.8f, 4.6f }, { 0, 0, 1.4f }, -3.3f };
    }
}
struct Head { bool on = false; float age = 0; uint32_t seed = 0; V3 tears; };
/* the vehicle page looks at a small car from close by: there its heads are smaller and stay near (as sz of rsx_aura_params.h) */
inline float close_by(const Box& b) { const float v = b.half.y / 17; return v < .42f ? .42f : v > 1 ? 1 : v; }
struct Him {
    bool on = false, was = false; uint32_t veh = 0, car = 0, seed = 1, heads_made = 0; int kind = 0, own = 0; bool menu = false; float there = 0, want = 0, gone = 0, age = 0, next = 0;
    V3 at, x, y, z, v, flow; Box box; struct { V3 p; float age; } past[PAST]; int n = 0; float since = 0; Head head[HEADS]; V3 head_at[HEADS];
};
void clear(Him& h) { const uint32_t seed = h.seed * 69069u + 1u; h = Him{}; h.seed = seed; }
V3 out_there(const Him& h, V3 l) { return h.at + h.x * l.x + h.y * l.y + h.z * l.z; }
V3 rear(const Him& h) { return out_there(h, { h.box.mid.x, h.box.mid.y - h.box.half.y * .55f, h.box.mid.z + h.box.half.z * .55f }); }
/* A point of the smoke so many seconds old */
V3 smoke_at(const Him& h, float age)
{
    V3 a = rear(h); float t = 0; for (int i = 0; i < h.n; i++) { if (h.past[i].age >= age) return mix(a, h.past[i].p, lim((age - t) / std::fmax(h.past[i].age - t, 1e-4f), 0, 1)); a = h.past[i].p; t = h.past[i].age; }
    return a;
}
void move(Him& h, V3 at, V3 x, V3 y, V3 z, V3 v, float dt)
{
    if (h.was && len(at - h.at) > 40 + 3 * len(v) * dt) { h.n = 0; for (Head& g : h.head) g.on = false; }      // set somewhere else: nothing is drawn out between the two places
    h.at = at; h.x = x; h.y = y; h.z = z; h.v = v; h.was = true; const float w = len(v);
    /* the air round him: a car that stands still has its smoke blown backwards and up, slowly, so that it never sinks into itself */
    const float still = 1 - smooth(8, 34, w); const V3 air = h.menu ? y * -25.f + V3{ 0, 0, 1.2f } : (y * -9.f + V3{ 0, 0, 3.4f }) * still + V3{ 0, 0, .8f }; h.flow.x = std::fmod(h.flow.x + len(v - air) * dt, 256.f);
    for (int i = 0; i < h.n; i++) { h.past[i].p += air * dt; h.past[i].age += dt; } while (h.n > 0 && h.past[h.n - 1].age > LASTS + .1f) h.n--;
    h.since += dt; if (h.since >= LASTS / (PAST - 6)) { h.since = 0; if (h.n == PAST) h.n--; memmove(&h.past[1], &h.past[0], sizeof h.past[0] * (size_t)h.n); h.past[0] = { rear(h), 0 }; h.n++; }
}
/* Where a head is: it rides so many feet behind him on his way, drifts to its side and up; round a car that stands still they circle */
V3 head_place(const Him& h, const Head& g, const V3* line, const float* far_, int n)
{
    const float r1 = num(g.seed), r2 = num(g.seed + 11), r3 = num(g.seed + 23), side = g.seed & 1u ? 1.f : -1.f, w = len(h.v), t = g.age; const Box& b = h.box;
    const float still = h.menu ? 0 : 1 - smooth(8, 34, w), behind = -b.half.y * (.55f - .9f * r1) + (h.menu ? 6.5f * close_by(b) : 4.6f + 4.2f * smooth(20, 90, w)) * t + .9f * t * t;
    V3 p, dir = h.y * -1.f; if (behind <= 0 || n < 2 || far_[n - 1] < .5f) p = rear(h) + h.y * -behind; else { int i = 0; while (i < n - 2 && far_[i + 1] < behind) i++; const float l = std::fmax(far_[i + 1] - far_[i], .01f); dir = unit(line[i + 1] - line[i]); p = line[i] + dir * lim(behind - far_[i], 0, l + 18); }
    const V3 up_ = { 0, 0, 1 }, right = unit(cross(dir, up_)); const float turn = 6.28f * (r2 + .55f * t), wide = h.own ? 1.9f : 1, spiral = .35f + .5f * t;
    const float off = side * (b.half.x * (.35f + .5f * r3) + (1.5f + 1.3f * r2) * t) * wide + std::cos(turn) * spiral, high = h.own ? .5f * b.half.z + .7f * t : b.half.z * (.25f + .7f * r2) + (1.3f + 2.3f * r3) * t; V3 q = p + right * off + up_ * (high + std::sin(turn) * spiral * .7f);
    if (still > 0) {      // round him, rising
        const float a = 6.28f * r1 + side * 1.05f * t, far2 = 1.18f + .10f * t; const V3 c = out_there(h, b.mid) + h.x * (std::cos(a) * (b.half.x + 3.2f) * far2) + h.y * (std::sin(a) * (b.half.y + 1.5f) * far2) + up_ * (-.2f * b.half.z + (2.2f + 1.2f * r3) * t); q = mix(q, c, still);
    }
    const float top = h.at.z + h.box.road + 15; if (q.z > top) q.z = top; return q + g.tears;
}
void live(Him& h, float dt)
{
    h.age += dt; const float goal = h.gone > 0 ? 0 : h.want; const float step = dt / GATHERS; if (h.there < goal) h.there = std::fmin(h.there + step, goal); else h.there = std::fmax(h.there - step * (h.gone > 0 ? .8f / TEARS : 1), goal);
    const float every = HEAD_EACH * (len(h.v) < 8 && !h.menu ? 1.35f : 1); h.next -= dt;
    for (Head& g : h.head) if (g.on) { g.age += dt * (h.gone > 0 ? .55f : 1); if (h.gone > 0) g.tears += V3{ 0, 0, 1 } * (dt * (9 + 16 * num(g.seed + 5))); if (g.age > HEAD_LIFE) g.on = false; }
    if (h.next <= 0 && h.gone <= 0 && h.there > .3f) { h.next = every * (.75f + .5f * num(h.seed + h.heads_made * 7u)); for (Head& g : h.head) if (!g.on) { g = Head{}; g.on = true; g.seed = (h.seed + ++h.heads_made * 2654435761u) ^ (h.heads_made & 1u) ; g.seed = (g.seed & ~1u) | (h.heads_made & 1u); break; } }
}
void hand_over(const Him& h, rsx_aura& o)
{
    memset(&o, 0, sizeof o); a3(o.at, h.at); a3(o.x, h.x); a3(o.y, h.y); a3(o.z, h.z); a3(o.half, h.box.half); a3(o.mid, h.box.mid); a3(o.v, h.menu ? h.y * 25.f : h.v); a3(o.ground, h.at + h.z * h.box.road); a3(o.up, h.z); a3(o.flow, h.flow);
    V3 line[16]; float far_[16], span = h.n ? std::fmin(h.past[h.n - 1].age, LASTS) : 0;
    { float l = 0; V3 a = rear(h); for (int i = 0; i < h.n; i++) { const float e = len(h.past[i].p - a); if (l + e > LONG_MOST) { span = std::fmin(span, h.past[i].age - (i ? (h.past[i].age - h.past[i - 1].age) * lim((l + e - LONG_MOST) / std::fmax(e, .01f), 0, 1) : 0)); break; } l += e; a = h.past[i].p; } }
    for (int i = 0; i < 16; i++) { line[i] = smoke_at(h, span * (float)i / 15); far_[i] = i ? far_[i - 1] + len(line[i] - line[i - 1]) : 0; a3(o.path[i], line[i]); } o.n = span > .05f ? 16 : 0;
    o.there = h.there; o.gone = h.gone; o.age = h.age; o.seed = h.seed; o.kind = h.kind; o.own = h.own; o.menu = h.menu; const V3 way = len(h.v) > 6 ? unit(h.v) : h.y;
    for (const Head& g : h.head) if (g.on) {
        rsx_aura_ghost& q = o.ghost[o.ghosts++]; const V3 p = head_place(h, g, line, far_, o.n); a3(q.at, p); const float size = .95f + 1.75f * smooth(.05f, 2.0f, g.age) * (.60f + .75f * num(g.seed + 3)); q.size = size * (h.box.half.y > 15 ? 1.45f : h.menu ? .45f + .55f * close_by(h.box) : 1) * (h.own ? .75f : 1);
        V3 look = way + V3{ 0, 0, .10f * std::sin(g.age * 2.1f + 6 * num(g.seed + 31)) } + h.x * (.22f * std::sin(g.age * 1.7f + 6 * num(g.seed + 41))); a3(q.look, unit(look));
        q.open = lim(smooth(.25f, .95f, g.age) * (.86f + .14f * std::sin(g.age * 7.3f)) + (h.gone > 0 ? 1.f : 0.f), 0, 1); q.there = smooth(0, .35f, g.age) * (1 - smooth(2.25f, HEAD_LIFE, g.age)); q.age = g.age; q.seed = g.seed;
    }
}
}      // namespace aura_life
