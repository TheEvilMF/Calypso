// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What a DualSense does while a car drives, shoots, is hit and is wrecked (tm_pad_feel.h), without the game: every state gives a report the pad understands.
 *   clang-cl /nologo /std:c++20 /EHsc -I ..\..\..\ps3recomp\include feel_test.cpp ..\..\..\ps3recomp\libs\input\pad_ps.c && feel_test.exe */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include "../../src/tm_pad_feel.h"
using namespace tmfeel;
static int bad; static void is(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "BAD ", what); bad += !ok; }
static std::string words(const pad_feel& f, int percent = 100)
{
    pad_ps_state s{}; s.triggers = 1; pad_ps_trigger(&f.lt, percent, s.lt); pad_ps_trigger(&f.rt, percent, s.rt); s.light = f.light; s.r = f.r; s.g = f.g; s.b = f.b;
    u8 r[78]; char t[400]; const u32 n = pad_ps_report(3, 0, &s, 0, r); if (!pad_ps_say(r, n, t, sizeof t)) { printf("BAD  a report the pad does not understand: %s\n", t); exit(1); } return t;
}
static bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }
int main()
{
    { Player p; Now n; n.car = 905; n.left = SIDEARM; n.right = FIRE; n.ammo = 4;      /* the classic layout: L2 the gun, R2 the weapon */
      std::string s = words(p.step(n)); is(has(s, "L2 pushes from 2, 2 to 2; R2 breaks at 3 to 5, 6; light 0 255 0"), "a gun at rest is light, a missile has a point, full health is green");
      for (int i = 0; i < 20; i++) { n.t += 1 / 120.; n.gun_shot = i % 12 == 0; n.gun_gap = .1; s = words(p.step(n)); } is(has(s, "L2 shakes 10 Hz from 2, 6"), "the machine gun shakes as often as it fires"); n.gun_shot = false;
      n.t += .1; is(has(words(p.step(n)), "shakes"), "between two shots it goes on"); n.t += .1; is(has(words(p.step(n)), "L2 pushes"), "let go: still again");
      n.shot = true; n.ammo = 3; n.t += .01; is(has(words(p.step(n)), "R2 shakes 25 Hz from 0, 5"), "a missile kicks"); n.shot = false; n.t += .2; is(has(words(p.step(n)), "R2 breaks at 3 to 5"), "and is ready for the next");
      n.ammo = 0; n.t += .01; is(has(words(p.step(n)), "R2 free"), "empty: loose"); n.weapon = W_SPECIAL; n.ammo = 1; is(has(words(p.step(n)), "R2 breaks at 2 to 7, 8"), "the special is a long hard pull");
      n.shot = true; n.ammo = 0; n.t += .01; s = words(p.step(n)); is(has(s, "R2 shakes 12 Hz") && has(s, "light 255 "), "Sweet Tooth's special shakes slowly and burns"); n.shot = false; n.t += .8; is(has(words(p.step(n)), "R2 free"), "recharging: loose");
      n.plays = false; is(has(words(p.step(n)), "L2 free; R2 free"), "a page before him: loose"); n.plays = true; n.t += 2;
      n.gun_shot = true; n.gun_gap = .8; p.step(n); n.gun_shot = false; n.t += .3; is(has(words(p.step(n)), "L2 breaks"), "a slow side arm has a point for each shot"); }
    { Player p; Now n; n.left = REVERSE; n.right = GAS; is(has(words(p.step(n)), "L2 pushes from 1, 2 to 5; R2 pushes from 1, 1 to 3"), "race: the gas soft, the reverse stiffer"); n.turbo = true; is(has(words(p.step(n)), "R2 shakes 35 Hz from 3, 2"), "turbo trembles");
      is(has(words(p.step(n), 0), "L2 free; R2 free"), "TRIGGER EFFECTS off"); }
    { Player p; Now n; n.t = 10; p.step(n); int flashes = 0; bool was = false; for (int i = 0; i < 1200; i++) { n.t += 1 / 120.; n.health = std::max(0.0, 100 - i * .07); const pad_feel f = p.step(n); const bool w = f.r == 255 && f.g == 255 && f.b == 255; flashes += w && !was; was = w; } printf("     %d flashes in 10 s of steady hits\n", flashes); is(flashes >= 8 && flashes <= 20, "steady hits: never more than two flashes a second"); }
    { Player p; Now n; n.t = 5; n.health = 50; std::string s = words(p.step(n)); is(has(s, "light 255 175 0"), "half: yellow"); n.health = 10; n.t += 1; p.step(n); int red = 0, dark = 0; for (int i = 0; i < 240; i++) { n.t += 1 / 120.; const pad_feel f = p.step(n); red += f.r == 255 && !f.g; dark += f.r == 60; } is(red > 60 && dark > 60, "nearly gone: red, on and off");
      n.wrecked = true; n.health = 0; s = words(p.step(n)); is(has(s, "L2 free; R2 free; light 40 0 0"), "wrecked: loose and dark"); n.wrecked = false; n.health = 100; n.t += 4; is(has(words(p.step(n)), "light 0 255 0"), "back in the match: green");
      n.side = 0; is(has(words(p.step(n)), "light 0 50 255"), "one side is blue"); n.side = 1; is(has(words(p.step(n)), "light 255 90 0"), "the other orange"); }
    { Player p; Now n; n.t = 5; n.car = 912; n.weapon = W_SPECIAL; n.right = FIRE; n.shot = true; n.ammo = 1; p.step(n); n.shot = false; int blue = 0, red = 0; for (int i = 0; i < 180; i++) { n.t += 1 / 120.; const pad_feel f = p.step(n); blue += f.b == 255 && !f.r; red += f.r == 255 && !f.b; } is(blue > 60 && red > 60, "Outlaw's special: the lights of the police"); }
    { std::mt19937 g(7); Player p; for (int i = 0; i < 300000; i++) { Now n; n.t = i * .01; n.left = (Role)(g() % 7); n.right = (Role)(g() % 7); n.car = 898 + g() % 32; n.health = (int)(g() % 140) - 20; n.wrecked = g() % 9 == 0; n.turbo = g() % 3 == 0; n.gun_shot = g() % 3 == 0; n.gun_gap = (g() % 1000 - 100) / 150.; n.weapon = g() % 90; n.ammo = (int)(g() % 5) - 1; n.shot = g() % 7 == 0; n.side = (int)(g() % 3) - 1; words(p.step(n), g() % 201); } is(true, "300000 states at random: every report is a good one"); }
    printf(bad ? "%d WRONG\n" : "feel_test: all right\n", bad); return bad != 0;
}
