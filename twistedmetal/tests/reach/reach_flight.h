// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* One fall of Thumper, with the text of thm_flies that stands before this in the same namespace: reach.cpp */
constexpr float SHELL = .25f;      /* the engine keeps two bodies so far apart */
Fall fall(V3 at, float yaw, float fps, bool dives, float tilt = 0)
{
    Game f; Special s{}; s.veh = 1; s.st = THM_LEAP; Thm& q = s_thm[0]; q = Thm{}; q.v = 1; q.up = true; q.air = .5f; q.dived = dives; q.to = { at.x, at.y, 0 }; q.was = at; Car& me = s_car[1]; me = Car{}; me.half = { 3.57f, 9.64f, 1.17f }; me.mid = { 0, -.37f, -.38f };
    me.x = { std::cos(yaw), -std::sin(yaw), 0 }; me.y = { std::sin(yaw), std::cos(yaw), 0 }; me.z = { 0, 0, 1 }; me.at = at; me.v = { 0, 0, -10 }; s_landed = -1; s_air = true; Fall o{}; const float d = 1 / fps; float on_it = 0;
    for (float t = 0; t < 3 && s_landed < 0; t += d) {
        q.air += d; thm_flies(f, s, q, d); if (s_landed >= 0) break; me.v.z -= 185 * d; me.at = me.at + me.v * d;
        const float a = std::fmin(len(me.w), 7) * d; if (a > 1e-5f) { const V3 k = me.w * (1 / len(me.w)); const auto turn = [&](V3 p) { return p * std::cos(a) + cross(k, p) * std::sin(a) + k * (dot(k, p) * (1 - std::cos(a))); }; me.x = turn(me.x); me.y = turn(me.y); me.z = turn(me.z); }
        const float low = lowest(pose_of(1), hull(1)); float under_ = 0; int whose = 0; for (int c = 2; c < s_cars; c++) if (const float top = s_car[c].at.z + s_car[c].mid.z + s_car[c].half.z + SHELL; top > under_ && low < top && low > top - 12 && lies_over(c)) under_ = top, whose = c;      /* on a roof, or on the road */
        if (low < under_) { me.at.z += under_ - low; me.v = { 0, 0, 0 }; on_it += d; if (whose) o.stood = whose; if (on_it > .05f) s_air = false; } }
    o.on = s_landed; o.z = me.at.z; return o;
}
