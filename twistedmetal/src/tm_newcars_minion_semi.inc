// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Minion in the trailer of the Health Semi (part of tm_newcars_special.cpp, behind White Widow, whose wwd_semi() says where a car is in it) ----
 * Its walls stand 7.7 ft from the middle, his tires 9.7. What is hard of him goes in (6.75, as Darkside's), so he is healed and thrown out over the cab like everybody else; the rest of him would go through two steel walls as if they were air.
 * So he forces himself through them: sparks fly off both walls wherever his flanks are in them, metal screams, the pad shakes. Nothing else changes: no speed, no push, no points. Every PC sees it for itself. */
constexpr float MN_OUT = 4.85f * MINION_BIG, MN_FRONT = 11.2f * MINION_BIG, MN_REAR = -10.2f * MINION_BIG; constexpr uint32_t MN_SQUEEZE = MN + 0x1C0; static_assert(0x1C0 + 0x10 * SLOTS <= 0x400);
struct MnSqueeze { uint32_t v, loop; float spark, loud, had; int said; } s_mn_squeeze[SLOTS];
void mn_squeeze(Game& f, Special& s, float d)
{
    if (MINION_BIG * 4.85f < SEMI_WALL) return; const uint32_t n = slot_of(s), v = s.veh; MnSqueeze& q = s_mn_squeeze[n]; if (q.v != v) { if (q.loop) hush(f, MN_SQUEEZE + 0x10 * n); q = MnSqueeze{}; q.v = v; }
    WwdWay w; float from = 0, to = 0, fast = 0; const bool there = wwd_semi(v, w); const V3 p = w.at; if (there) {
        from = std::fmax(p.y + MN_REAR, SEMI_BACK); to = std::fmin(p.y + MN_FRONT, SEMI_FRONT); fast = len(w.v); }
    const bool in = there && to > from && std::fabs(p.x) < MN_OUT - 1 && w.up > .5f && p.z > -8 && p.z - 1 < SEMI_TOP && fast > 4;      /* some of him lies in the walls, and he moves against them */
    q.loud = lim(q.loud + (in ? d / .05f : -d / .25f), 0, 1); const uint32_t point = MN_SQUEEZE + 0x10 * n;
    if (in) {
        const uint32_t t = rd(w.semi + 0xAE90u); const V3 o = rv(t + 0x120u), x = rv(t + 0xF0u), y = rv(t + 0x100u), z = rv(t + 0x110u); wv(point, place(v), 1);
        if (!q.loop && q.loud < .99f) { q.loop = loop_on(f, v, storm_sound(SCRAPE), point, 1.3f, .1f); noise(f, v, CLANK, body(v) + 0x40, true); shake(f, v, .35f); rumble(f, v); }
        if ((q.spark -= d) <= 0) { q.spark = .035f; for (int i = 0; i < 2; i++) { const float side_ = i ? 1.f : -1.f; if (std::fabs(p.x - side_ * SEMI_WALL) > MN_OUT) continue;
            for (int k = 0; k < 2; k++) { const float along = from + (to - from) * chance(), high = std::fmin(p.z + (k ? 3.2f + 3 * chance() : -2 + 5 * chance()), SEMI_TOP); puff(f, 0x15, o + x * (side_ * (SEMI_WALL + .3f)) + y * along + z * high, 1.1f); if (!k && chance() < .3f) puff(f, 0x14, o + x * (side_ * (SEMI_WALL + .3f)) + y * along + z * high, .6f); } } }
        if (now() - q.had > .3) { q.had = (float)now(); rumble(f, v); } }
    if (q.loop) { if (q.loud > 0) loop_set(f, q.loop, storm_sound(SCRAPE), 1.3f * q.loud, .1f); else { hush(f, point); q.loop = 0; } }
    if (in != (q.said == 1)) { tell("Minion of player %u %s the walls of the Health Semi: %.1f %.1f %.1f in it, %.0f ft/s against it", player(v), in ? "scrapes along" : "is out of", p.x, p.y, p.z, fast); q.said = in; }
}
