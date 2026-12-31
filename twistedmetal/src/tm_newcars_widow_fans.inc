// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- White Widow: the two fans at her back (part of tm_newcars_widow.inc) ---- tm_newcars_fans.h, our notes
 * They turn as long as she lives: slowly while she stands, faster the faster she goes, fastest on her turbo. A wreck's fans, and those of the block that flies off, run out. In the ice they stand. Every PC works it out for itself, from what it sees anyway. */
constexpr float WWD_IDLE = 1.f /* turns a second while she stands */, WWD_FULL = 150.f /* ft/s: all but the last fifth, which is the turbo's */;
struct WwdFans { uint32_t v; float again; int tries; TmFans f; } s_wwd_fans[SLOTS];
float s_wwd_pictures = 0;      /* a second, over two seconds */
/* Where her file lies: a clip of hers is in it, and the program has a list of all that is loaded (3B500C). */
bool wwd_file(Game& f, uint32_t v, uint32_t& lo, uint32_t& hi)
{
    const uint32_t a = rd(v + 0x5064u), skel = a ? rd(a + 8u) : 0; if (!skel) return false; const int32_t i = (int32_t)f.go(0x67CB30u, { skel, 0u }); const uint32_t clip = i < 0 ? 0 : f.go(0x67CC68u, { skel, (uint32_t)i }); if (!clip) return false;
    for (uint32_t k = 0, n = vm_read8(0x01729618u); k < n && k < 64; k++) { const uint32_t e = 0x01729318u + 12u * k; lo = rd(e + 4u); hi = rd(e + 8u); if (lo <= clip && clip < hi && hi - lo < 0x800000u) return true; }
    return false;
}
void wwd_fans(Game& f, float d)      /* once in a picture, for all of them, wrecks too */
{
    if (d <= 0) return; static float one; one += (std::fmin(d, one > 0 ? 2 * one : .05f) - one) * std::fmin(1.f, .5f * d + (one > 0 ? 0 : 1)); s_wwd_pictures = std::fmax(24.f, std::fmin((float)rsx_live_draw_target_fps(), 1.02f / one));
    for (const auto& s : s_all) {
        WwdFans& q = s_wwd_fans[&s - s_all]; const uint32_t v = s.veh && s.car == WIDOW ? s.veh : 0; if (q.v != v) q = WwdFans{}, q.v = v; if (!v) continue;
        if (!q.f.n) {
            if (q.tries > 20 || rd(v + 0x8Cu) != 4u || (q.again -= d) > 0) continue; q.again = .25f; q.tries++; uint32_t lo = 0, hi = 0; const bool ok = wwd_file(f, v, lo, hi); if (ok) q.f.find(lo, hi);
            if (ok || q.tries > 20) tell("White Widow of player %u: %d fans turn (file %08X..%08X, look %d)", player(v), q.f.n, lo, hi, q.tries); if (ok && !q.f.n) q.tries = 99; if (!q.f.n) continue; }
        if (!q.f.there()) { q.f.n = 0; q.tries = 0; q.again = .5f; continue; }      /* another file lies there by now */
        const float top = TmFans::most(s_wwd_pictures), idle = std::fmin(WWD_IDLE, .4f * top); float to = 0, t = .25f;
        if (!alive(v)) t = 1.3f; else if (!shocked(v)) { to = wwd_turbo(v) ? top : idle + (.8f * top - idle) * lim(len(speed(v)) / WWD_FULL, 0, 1); t = to > q.f.rate ? .5f : 1.1f; }
        q.f.rate += (to - q.f.rate) * (1 - std::exp(-d / t)); if (to <= 0 && q.f.rate < .03f) q.f.rate = 0; q.f.rate = std::fmin(q.f.rate, top); q.f.go(d);
        static const bool says = [] { const char* e = getenv("TM_NEWCAR_LOG"); return e && strstr(e, "fans"); }(); static float next; if (says && (next -= d) <= 0) next = .5f, tell("fans of player %u: %.2f turns a second, at %.3f %.3f, %.0f ft/s, turbo %d, alive %d, %.0f pictures a second", player(v), q.f.rate, q.f.turn[0], q.f.turn[1], len(speed(v)), (int)wwd_turbo(v), (int)alive(v), s_wwd_pictures); }
}
