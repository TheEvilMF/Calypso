// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Minion (part of tm_newcars_special.cpp): his turret. our notes 4 and 8 ----
 * Three clips of his file, each only its own joints: 24 the turret, place 0..1 = -RANGE..RANGE degrees (+ = left), 227 the barrels, -5..25 degrees up, 228 their recoil, first half the upper barrel, second half the lower one
 * (the numbers stand in a tool of ours, too: RANGE, TILT, RECOIL). It looks at the nearest enemy he can see, on every PC for itself: nothing is sent. The exhausts stand behind it, so it never goes through the rear: who is there
 * finds it at the edge, and only when he is MORE than 20 degrees past straight back on the other side it goes there, the long way over the front.
 * Shots leave from the muzzles because their locators hang on these joints; nothing else has to know where it stands. */
constexpr float T_RANGE = 146, T_LOW = -5, T_HIGH = 25, T_SPEED = 180, T_SWAP = 340 /* the long way to the other side */, T_PUSH = 900 /* degrees a second, for each second */, T_LIFT = 45, T_OVER = 20, T_KICK = 13.f / 30, T_REACH = 280;
constexpr V3 mn_big(float x, float y, float z) { return { x * MINION_BIG, y * MINION_BIG, mn_height(z) }; }      /* a place on the tank as it was drawn once -> where it is now (tm_newcars_hatch.h) */
constexpr V3 T_PIN = mn_big(0, 3.87f, 4.68f);      /* the barrels' pin with the turret ahead, .05 behind the middle of the ring */
struct Turret { uint32_t v, asked, prey; float yaw, turns, up, side, look, alone, kick, sweep; int barrel; } s_turret[SLOTS];
Turret& turret_of(uint32_t v) { static uint32_t n; Turret* t = &s_turret[0]; for (auto& q : s_turret) if (q.v == v) { t = &q; break; } else if (q.asked < t->asked) t = &q; if (t->v != v) { *t = Turret{}; t->v = v; t->side = 1; t->kick = 9; } t->asked = ++n; return *t; }
/* 0 the upper, 1 the lower barrel kicks back now. For whoever builds the Four Horsemen. */
void barrel_shot(uint32_t v, int barrel) { Turret& t = turret_of(v); t.barrel = barrel & 1; t.kick = 0; }
/* TM_MINION_TEST=@<file>, read again each second: "<yaw> <up> <kick> [sweep]": the turret stands at these degrees, kick 0..1 = this place of the recoil clip, -1 = shot after shot for ever; sweep 1 = to and fro over the whole range. "auto" or empty = as in the match */
struct TurretTest { bool on, still /* the word "still": a test has the camera, the specials leave it alone */; float yaw, up, kick, sweep; };
const TurretTest& turret_test(float d)
{
    static TurretTest t{}; static const char* const env = tm_test_env("TM_MINION_TEST"); static float wait; if (!env || *env != '@' || (wait -= d) > 0) return t;
    char s[64] = {}; wait = .5f; if (FILE* f = fopen(env + 1, "rb")) { fread(s, 1, sizeof s - 1, f); fclose(f); }
    TurretTest n{}; n.on = sscanf(s, "%f %f %f %f", &n.yaw, &n.up, &n.kick, &n.sweep) >= 1; n.still = strstr(s, "still"); t = n; return t;
}
void mn_squeeze(Game& f, Special& s, float d);      /* tm_newcars_minion_semi.inc: he is too wide for the trailer of the Health Semi */
bool mn_aim(Game& f, Special& s, Turret& t, float d);      /* tm_newcars_minion_special.inc: a special has the turret */
void turret(ppu_context* ctx, Game& f, Special& s, float d)
{
    const TurretTest& z = turret_test(d); tm_newcar_middle(ctx, s.veh); Turret& t = turret_of(s.veh); mn_squeeze(f, s, d); if (!alive(s.veh)) return;
    if ((t.look -= d) <= 0) { t.look = .15f; const uint32_t e = nearest(f, s.veh, T_REACH); if (e) t.prey = handle(f, e), t.alone = 0; }
    float yaw = 0, up = 0; bool swap = false; t.alone += d; const uint32_t e = t.prey && t.alone < 1.2f ? object(f, t.prey) : 0;      /* whom he has lost he still looks at for a second */
    if (e && alive(e)) {
        const uint32_t o = body(s.veh); const V3 x = rv(o + 0x10), y = rv(o + 0x20), up_ = rv(o + 0x30), r = place(e) + V3{ 0, 0, 1 } - place(s.veh); const float a = dot(r, x), b = dot(r, y), h = dot(r, up_) - T_PIN.z, l = std::sqrt(a * a + b * b);
        yaw = std::atan2(-a, b) * 57.29578f; up = std::atan2(h, std::fmax(l - T_PIN.y, 1.f)) * 57.29578f;
        if (std::fabs(yaw) < 90 || (yaw > 0) == (t.side > 0)) t.side = yaw < 0 ? -1.f : 1.f; else if (180 - std::fabs(yaw) > T_OVER) t.side = -t.side;
        yaw = (yaw > 0) == (t.side > 0) ? lim(yaw, -T_RANGE, T_RANGE) : T_RANGE * t.side; }
    if (z.on) { yaw = lim(z.yaw, -T_RANGE, T_RANGE); up = z.up; if (z.sweep > 0) { t.sweep += d; yaw = T_RANGE * std::sin(t.sweep * .8f); } if (z.kick < 0 && t.kick > .55f) barrel_shot(s.veh, t.barrel ^ 1); }
    swap = std::fabs(yaw - t.yaw) > 150; const bool aims = !z.on && mn_aim(f, s, t, d); if (aims) up = t.up;
    if (!aims) for (float left = std::fmin(d, .1f); left > 0; left -= 1.f / 240) {      /* small steps: the same way at every frame rate */
        const float k = std::fmin(left, 1.f / 240), way = yaw - t.yaw, most = swap || std::fabs(t.turns) > T_SPEED ? T_SWAP : T_SPEED, want = std::copysign(std::fmin(most, std::sqrt(1.4f * T_PUSH * std::fabs(way))), way);
        t.turns += lim(want - t.turns, -T_PUSH * k, T_PUSH * k); t.yaw = lim(t.yaw + t.turns * k, -T_RANGE, T_RANGE); if (std::fabs(way) < .15f && std::fabs(t.turns) < 12) t.yaw = yaw, t.turns = 0; }
    t.up += lim(lim(up, T_LOW, T_HIGH) - t.up, -T_LIFT * d, T_LIFT * d); t.kick += d;
    const float back = z.on && z.kick > 0 ? z.kick : t.kick < T_KICK ? .5f * ((float)t.barrel + t.kick / T_KICK) : 0;
    const bool ok = tm_newcar_clip(ctx, s.veh, 24, (t.yaw + T_RANGE) / (2 * T_RANGE)) & tm_newcar_clip(ctx, s.veh, 227, (t.up - T_LOW) / (T_HIGH - T_LOW)) & tm_newcar_clip(ctx, s.veh, 228, back);
    static int said; if (said < 4 && vm_read32(s.veh + 0x8Cu) == 4u) { said++; tell("Minion of player %u: turret %s", player(s.veh), ok ? "turns" : "has no clips"); }
}
