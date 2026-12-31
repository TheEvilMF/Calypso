// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- White Widow and the Health Semi (part of tm_newcars_widow.inc) ---- our notes
 * The semi's trailer is a ramp between two walls, 15.5 ft from one to the other. Her rear wheels stand on arms far out, so when she drives up to the open semi both arms swing back and in until the wheels stand side by side behind her tail;
 * so she goes up the ramp, and when she is out over the cab they swing back.
 * What really moves: the arms and wheels one sees (clips 41 and 42 of her file, one a side, 0 = out, 1 = in), the two wheels of the physics on the same arc, the feelers for walls behind, and her hard shape, which gets narrow and as much longer
 * as the wheels stick out behind. She drives as fast and holds the road as well as always.
 * NOTHING IS SENT. Every PC knows where the trailer stands, whether its flap is open (vehicle +0xCA51 comes with the semi's own message) and where she is and goes: every PC works it out from that, people and computer drivers alike.
 * Never in where it does not belong: what is wanted is asked anew in every picture, and without a living open semi before her or walls beside her the answer is "out". A wreck, a new life, a car that goes away: at once as it was made. */
struct WwdArm { V3 pivot, slide; float angle, half; };      /* the right side, feet in her own space; the left is its mirror picture. The wheel stands at pivot + slide f + R(angle f)(wheel - pivot); half: how wide her hard shape still is (half of it) */
constexpr WwdArm WWD_ARM{ { 3.48f, -6.24f, 0 }, { -2.45f, -2.42f, 0 }, -110, 5.88f };      /* STAND-IN until a tool of ours has "fold" */
constexpr float WWD_BEHIND = 2.9f /* a tyre and its air behind the axle */, WWD_SWING = .5f /* seconds */;
/* the trailer in its own space (hsemi.hkx, bodies 999 and 998): the walls from side to side and from behind to the front, the flap behind them */
constexpr float SEMI_WALL = 7.735f, SEMI_BACK = -27.1f, SEMI_FRONT = 27.2f, SEMI_FLAP = 11.7f, SEMI_TOP = 10.3f;
constexpr uint32_t WWD_ARM_POINT = WWD_MEM + 0x400u;      /* ..7F24C51F with 18 cars: a place for each of her, the noise of the arms follows it */ static_assert(WWD_ARM_POINT + 0x10u * SLOTS <= WWD_POINTS);
constexpr uint32_t WWD_S = 0x59F0u, WWD_WHEEL = WWD_S + 0x250u, WWD_FEEL = WWD_S + 0xD20u;
struct WwdFold {
    uint32_t v, body, shape; float in /* 0 out .. 1 in, by time alone */, still; bool want, kept, hums; int said;
    V3 wheel[2], feel[2], end[2];      /* as they were */
    int points, planes; float p[64][3], n[96][4], half[4], mid[4], radius; } s_wwd_fold[SLOTS];
float wwd_smooth(float x) { return x <= 0 ? 0 : x >= 1 ? 1 : x * x * (3 - 2 * x); }
WwdFold* wwd_fold_of(uint32_t v) { for (auto& q : s_wwd_fold) if (q.v == v) return &q; return nullptr; }
/* 0 .. 1: how far the arms are in now */
float wwd_folded(uint32_t v) { const WwdFold* q = v ? wwd_fold_of(v) : nullptr; return q ? wwd_smooth(q->in) : 0; }
V3 wwd_arc(V3 w, float side, float f)      /* where a wheel of this side (1 right, -1 left) stands when it stood at w */
{
    const V3 r{ w.x * side - WWD_ARM.pivot.x, w.y - WWD_ARM.pivot.y, w.z }; const float a = WWD_ARM.angle * .0174533f * f, c = std::cos(a), s = std::sin(a);
    return { (WWD_ARM.pivot.x + WWD_ARM.slide.x * f + c * r.x - s * r.y) * side, WWD_ARM.pivot.y + WWD_ARM.slide.y * f + s * r.x + c * r.y, w.z + WWD_ARM.slide.z * f };
}
/* ---- her hard shape: one convex body (class 0xEF92E8, its points four by four, its planes), read from her own file, so nobody else's changes with it ---- */
bool wwd_shape(uint32_t v, WwdFold& q)
{
    q.body = rigid(v); q.shape = q.body ? rd(q.body + 0x10u) : 0; q.points = q.planes = 0; if (!q.shape || rd(q.shape) != 0xEF92E8u) return false;
    const uint32_t a = rd(q.shape + 0x40u), b = rd(q.shape + 0x54u); const int n = (int)rd(q.shape + 0x4Cu), m = (int)rd(q.shape + 0x58u); if (!a || !b || n < 4 || n > 64 || m < 4 || m > 96) return false;
    for (int i = 0; i < (n + 3) / 4 * 4; i++) for (int k = 0; k < 3; k++) q.p[i][k] = rf(a + 0x30u * (uint32_t)(i / 4) + 0x10u * (uint32_t)k + 4u * (uint32_t)(i % 4));
    for (int i = 0; i < m; i++) for (int k = 0; k < 4; k++) q.n[i][k] = rf(b + 0x10u * (uint32_t)i + 4u * (uint32_t)k);
    for (int k = 0; k < 4; k++) q.half[k] = rf(q.shape + 0x20u + 4u * (uint32_t)k), q.mid[k] = rf(q.shape + 0x30u + 4u * (uint32_t)k); q.radius = rf(q.body + 0x190u); q.points = n; q.planes = m; return true;
}
void wwd_shape_so(Game& f, const WwdFold& q, float in, float tail)      /* tail: where it ends behind when the arms are in */
{
    if (!q.points || rd(q.body + 0x10u) != q.shape) return; const float x1 = std::fmin(1.f, WWD_ARM.half / q.half[0]), y0 = q.mid[1] - q.half[1], y1 = q.mid[1] + q.half[1], sx = 1 + (x1 - 1) * in, sy = 1 + ((y1 - std::fmin(tail, y0)) / (y1 - y0) - 1) * in, ty = y1 * (1 - sy); const bool out = in <= 0;
    const uint32_t a = rd(q.shape + 0x40u), b = rd(q.shape + 0x54u); f.go(0x115A74u, { 0x11C9264u });      /* the world of the physics is ours for a moment, as in every place of the program that changes a body */
    for (int i = 0; i < (q.points + 3) / 4 * 4; i++) for (int k = 0; k < 3; k++) wf(a + 0x30u * (uint32_t)(i / 4) + 0x10u * (uint32_t)k + 4u * (uint32_t)(i % 4), out ? q.p[i][k] : k == 0 ? q.p[i][0] * sx : k == 1 ? q.p[i][1] * sy + ty : q.p[i][2]);
    for (int i = 0; i < q.planes; i++) {
        const float* n = q.n[i]; float x = n[0] / sx, y = n[1] / sy, z = n[2], d = n[3] - ty * y; const float l = 1 / std::sqrt(x * x + y * y + z * z); if (out) x = n[0], y = n[1], z = n[2], d = n[3]; else x *= l, y *= l, z *= l, d *= l;
        const float w[4] = { x, y, z, d }; for (int k = 0; k < 4; k++) wf(b + 0x10u * (uint32_t)i + 4u * (uint32_t)k, w[k]); }
    float half[4] = { q.half[0], q.half[1], q.half[2], q.half[3] }, mid[4] = { q.mid[0], q.mid[1], q.mid[2], q.mid[3] }; if (!out) half[0] *= sx, mid[0] *= sx, half[1] *= sy, mid[1] = mid[1] * sy + ty;
    float r = 0; for (int k = 0; k < 3; k++) { const float e = half[k] + std::fabs(mid[k]) + .25f; r += e * e; }
    for (int k = 0; k < 4; k++) wf(q.shape + 0x20u + 4u * (uint32_t)k, half[k]), wf(q.shape + 0x30u + 4u * (uint32_t)k, mid[k]);
    wf(q.body + 0x190u, out ? q.radius : std::fmax(q.radius, std::sqrt(r))); f.go(0x115A60u, { 0x11C9264u });
}
/* ---- all that hangs on how far they are in ---- */
void wwd_fold_so(Game& f, uint32_t v, WwdFold& q, float in)
{
    if (!q.kept) {      /* as she was made */
        if (in <= 0) return; for (uint32_t i = 0; i < 2; i++) { q.wheel[i] = rv(v + WWD_WHEEL + 0x160u * (1 + 2 * i)); q.feel[i] = rv(v + WWD_FEEL + 0xC0u * (1 + 2 * i)); q.end[i] = rv(v + WWD_FEEL + 0x40u + 0xC0u * (1 + 2 * i)); }
        wwd_shape(v, q); q.kept = true; }
    const V3 back = wwd_arc(q.wheel[1], 1, 1); const float narrow = q.points ? std::fmin(1.f, WWD_ARM.half / q.half[0]) : 1.f;
    for (uint32_t i = 0; i < 2; i++) {      /* rear left, rear right */
        const float side = i ? 1.f : -1.f; const uint32_t w = v + WWD_WHEEL + 0x160u * (1 + 2 * i), p = v + WWD_FEEL + 0xC0u * (1 + 2 * i); const V3 at = in <= 0 ? q.wheel[i] : wwd_arc(q.wheel[i], side, in); wf(w, at.x); wf(w + 4, at.y); wf(w + 8, at.z);
        const float x = q.feel[i].x * (1 + (narrow - 1) * in), by = x - q.feel[i].x; wf(p, in <= 0 ? q.feel[i].x : x); wf(p + 0x40u, in <= 0 ? q.end[i].x : q.end[i].x + by); }
    wwd_shape_so(f, q, in, back.y - WWD_BEHIND); if (in <= 0) q.kept = false;
}
/* ---- where she is ---- */
struct WwdWay { uint32_t semi; bool open; V3 at, v; float along /* 1: she looks the way it drives */, up; };      /* in the trailer's own space, measured from it */
bool wwd_semi(uint32_t v, WwdWay& w)
{
    w.semi = 0; const uint32_t me = rigid(v); if (!me) return false; float near_ = 400; each_car([&](uint32_t c) {
        const uint32_t t = rd(c + V_TYPE) == 911 && c != v && alive(c) && vm_read8(c + 0xCA50u) ? rd(c + 0xAE90u) : 0; if (!t) return; const V3 r = rv(me + 0x120u) - rv(t + 0x120u); if (len(r) >= near_) return; near_ = len(r);
        const V3 x = rv(t + 0xF0u), y = rv(t + 0x100u), z = rv(t + 0x110u), u = rv(me + 0x1B0u) - rv(t + 0x1B0u); w = { c, vm_read8(c + 0xCA51u) != 0, { dot(r, x), dot(r, y), dot(r, z) }, { dot(u, x), dot(u, y), dot(u, z) }, dot(rv(me + 0x100u), y), dot(rv(me + 0x110u), z) }; });
    return w.semi != 0;
}
/* Are the arms to be in? front, tail: her ends in her own space, the tail with the arms in. */
bool wwd_wants(const WwdWay& w, float front_, float tail, bool now_, float& still, float d)
{
    const V3 p = w.at; const float back = SEMI_BACK - (w.open ? SEMI_FLAP : 0), x = std::fabs(p.x);
    if (x < SEMI_WALL + (now_ ? 1.5f : -1.f) && p.y > back - front_ && p.y < SEMI_FRONT - tail + 3 && p.z > -10 && p.z < SEMI_TOP + 4) { still = 0; return true; }      /* between the walls or on the flap: until her tail is out in front, or she is up over the walls */
    const float gap = SEMI_BACK - SEMI_FLAP - front_ - p.y;      /* from her nose to the end of the flap */
    if (!w.open || w.up < .5f || std::fabs(p.z) > 9 + .3f * std::fmax(gap, 0.f)) return false;
    if (now_) { still = w.v.y < 3 ? still + d : 0; return w.along > .5f && gap > -8 && gap < 190 && x < 11 + .4f * std::fmax(gap, 0.f) && still < 1.2f; }      /* she goes on after it; not when she lets it go, turns off, or stands about */
    still = 0; if (w.along < .8f || gap < -6 || gap > 150 || w.v.y < 2) return false; const float t = std::fmax(gap, 0.f) / std::fmax(w.v.y, 1.f), side = std::fabs(p.x + w.v.x * t);      /* so many seconds until she is there, and so far off the middle then */
    return (t < 1.3f && side < 9) || (gap < 18 && x < 8);
}
/* ---- the arms one sees: the two free places of the animator (+0x7B8), loaded as in tm_newcar_middle ---- */
bool wwd_arms(Game& f, uint32_t v, float in)
{
    const uint32_t a = rd(v + 0x5064u), skel = a ? rd(a + 8u) : 0; if (!skel || rd(v + 0x8Cu) != 4u) return false;
    for (uint32_t side = 0; side < 2; side++) {
        const uint32_t q = a + 0x7B8u + 0x10u * side; if (!rd(q + 4u)) { const int32_t i = (int32_t)f.go(0x67CB30u, { skel, 41u + side }); const uint32_t clip = i < 0 ? 0 : f.go(0x67CC68u, { skel, (uint32_t)i }); if (!clip) return false; f.go(0x6790B4u, { q, clip }); f.go(0x676ED4u, { skel, q, 0 }); }
        wf(q + 8u, in); }
    return true;
}
void wwd_fold_quiet(Game& f, WwdFold& q) { if (q.hums) hush(f, WWD_ARM_POINT + 0x10u * (uint32_t)(&q - s_wwd_fold)); q.hums = false; }
/* She goes away: her shape and her wheels are given back as they were, the next one may get the same. */
void wwd_fold_gone(Game& f, uint32_t v) { if (WwdFold* q = wwd_fold_of(v)) { wwd_fold_quiet(f, *q); if (q->kept) { if (rigid(v) == q->body) wwd_fold_so(f, v, *q, 0); } *q = WwdFold{}; } }
/* Every picture, a wreck too, before the physics. */
void wwd_fold(Game& f, uint32_t v, uint32_t slot, float d)
{
    WwdFold& q = s_wwd_fold[slot]; if (q.v != v) { if (q.v) wwd_fold_quiet(f, q); q = WwdFold{}; q.v = v; }
    if (q.kept && rigid(v) != q.body) q.kept = false, q.in = 0;      /* her body is another one: that is as it was made */
    if (!alive(v)) { if (q.in > 0 || q.kept) { tell("White Widow of player %u: arms out, she is a wreck", player(v)); q.in = 0; wwd_fold_so(f, v, q, 0); wwd_arms(f, v, 0); } wwd_fold_quiet(f, q); q.want = false; q.still = 0; return; }
    WwdWay w; float front_ = 5.2f, tail = -14.7f; if (q.points) front_ = q.mid[1] + q.half[1], tail = wwd_arc(q.wheel[1], 1, 1).y - WWD_BEHIND;
    const bool was = q.want; q.want = !hangs(v) && wwd_semi(v, w) && wwd_wants(w, front_, tail, was, q.still, d); if (!q.want) q.still = 0;
    if (was != q.want) tell("White Widow of player %u: arms %s; from the trailer %.1f %.1f %.1f, %.0f ft/s after it, %s", player(v), q.want ? "in" : "out", w.semi ? w.at.x : 0.f, w.semi ? w.at.y : 0.f, w.semi ? w.at.z : 0.f, w.semi ? w.v.y : 0.f, !w.semi ? "no semi" : w.open ? "open" : "shut");
    const float old = q.in; if (!shocked(v)) q.in = lim(q.in + (q.want ? d : -d) / WWD_SWING, 0, 1);      /* frozen: they stand still, too */
    if (old != q.in) {
        const uint32_t point = WWD_ARM_POINT + 0x10u * slot; wv(point, place(v), 1);
        if (!q.hums) { q.hums = true; loop_on(f, v, HYDRAULICS, point, 1.2f, q.want ? .6f : .2f); }
        wwd_fold_so(f, v, q, wwd_smooth(q.in)); if (q.in <= 0 || q.in >= 1) { wwd_fold_quiet(f, q); noise(f, v, CLANK, body(v) + 0x40, false); } }
    else if (q.hums) { if (shocked(v)) wwd_fold_quiet(f, q); else wv(WWD_ARM_POINT + 0x10u * slot, place(v), 1); }
    const bool ok = wwd_arms(f, v, wwd_smooth(q.in)); if (!q.said && rd(v + 0x8Cu) == 4u) { q.said = 1; tell("White Widow of player %u: her arms %s", player(v), ok ? "swing" : "have no clips (41, 42): only the wheels of the physics move"); }
}
