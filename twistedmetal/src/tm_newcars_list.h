// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * The added cars, one entry a car: THE place where a car is added. BCUS98106 1.06, a tool of ours.
 *
 * A new car: a new entry AT THE END (the order is the order in the menus and in the ring of the pages; numbers never change again: saves, messages and paint know a car by them), then, if he has them, his own numbers in
 * tm_newcars_rows.inc and his drawings, the text of his specials and his tips in tm_newcars_art.h; without these the lender's stay. Everything else goes by this list. What is left out has a default that works.
 * number: 925..1027 (a row of the menus is a signed byte: 0..127), or 906 and 916, which the game never used. Next free: 934.
 * A car that is not finished has .out = true: he stands in no list, nobody drives him, no computer driver gets him, and his number is one this program does not know. It is compiled in, so in a room, where all have the same version, it is the same for
 * everybody. In our own builds TM_NEWCARS_ALL=1 lets them all in (also without their files, in the lender's body); a player's program does not ask for it.
 */
#include <cstdint>
#include "tm_newcars_hatch.h"      /* where Minion and his driver stand in the menus */

struct TmNewCarFactory { uint32_t car, skin; uint8_t wheel; };      /* colours RRGGBB, wheel = number in the game's palette */
constexpr uint32_t TM_NEWCAR_WHITE = 0xFFFFFFu;
/* The rows of the game's car that is most like him: cameras, light. Then his own place, wheels on the road (z -4.4) and his middle where the other's is, and his driver's: on the seat of the match.
 * Numbers found with stand_view.py (our notes): the nine cameras drawn with the finished cars and the menus' driver.
 * arm: how he holds the side arm, 0x1E before his face, 0x1F out of the window. away: how much further away the cameras stand than for the car he is like (a long car would stick out of the picture).
 * cams: own places for the cameras, same directions: he is twice as high as the car he is like, no distance alone brings cab, lamps and bucket into the picture. 1 2 3 B 9 A 7 4 as in k_table (tm_newcars_menu.cpp) without FACE */
struct TmNewCarStand { uint32_t like; float place[3], driver[3], driver_size; uint8_t arm; float away = 1.f; const float (*cams)[3] = nullptr; };
/* engine: the car it is lent from, for the player's own car, split screen and everybody else's (bank and .xfx of rcars/ belong together). fold: whose folding launchers the car's file carries, 8 letters at most. semis: semitones, may have fractions.
 * Loudness needs no hand: measured over idle, gears, top, rev and air, all three stay inside the range of the game's sixteen (our notes).
 * without: what the donor's .xfx holds besides the engine and ours must not have. The Outlaw is a police car: his siren wails as long as another player or the computer drives him; a taxi has none. */
struct TmNewCarSound { const char *engine, *fold; float semis; const char* without; };
/* His special attacks. LENDERS: he has the lender's own ones. A kind of its own is built in tm_newcars_special.cpp; the first ones are numbered like the entries here. */
enum TmNewCarSpecial : int { TM_SPECIAL_LENDERS = -1, TM_SPECIAL_CRAZY8, TM_SPECIAL_YELLOW, TM_SPECIAL_TWISTER, TM_SPECIAL_DRAGULA, TM_SPECIAL_SLAM, TM_SPECIAL_MINION,
    TM_SPECIAL_DARKTOOTH, TM_SPECIAL_PIZZA, TM_SPECIAL_SPECTRE, TM_SPECIAL_THUMPER, TM_SPECIAL_WIDOW, TM_SPECIALS };
struct TmNewCarPad { double hz; uint8_t a[3], b[3]; };      /* how his special shakes in the hand, and the two colours of the pad's light (tm_pad_feel.h) */

struct TmNewCarEntry {
    uint32_t number;
    uint32_t show;                       /* no longer asked for: every car has his own model in the menus, ui/<file>.psarc, read when somebody looks at him (tm_newcars_show.cpp). It may carry any number; it needs .stand */
    uint32_t lender;                     /* the number in the car's files (vehicle+0x68): the SAME on every PC, messages go by it */
    const char *file, *pre;              /* name of the files (8 letters at most) and of the paint files */
    const char16_t* name;                /* 15 letters at most */
    const char *balance, *balance_small; /* in a mod's balance.csv: <balance>_INITIAL_HEALTH, "<balance_small> - HackTime" .. */
    TmNewCarSpecial special = TM_SPECIAL_LENDERS;
    bool out = false;                    /* not finished: kept out of the program, see above */
    TmNewCarFactory paint[5] = { { 0x151618, TM_NEWCAR_WHITE, 5 }, { 0x3A0A0C, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } };      /* the five factory looks: number = skin. The first car colour is that of the factory paint: paint_final.py KEY has the same */
    const char16_t* paints[2] = { u"Factory", u"Second Coat" };      /* the names of the first two; the other three are the game's own words */
    TmNewCarSound sound = { "muscle", "muscle", 0, nullptr };
    TmNewCarPad pad = { 20, { 255, 130, 0 }, { 255, 40, 0 } };
    bool one_seat = false, tiny_driver = false;      /* nobody beside the driver | the car is shut all round: his driver is .001 big and sits before the left slit, where his side arms start. He must be there: guns, voices and launchers ask for him */
    TmNewCarStand stand = {};            /* where he stands in the menus. Without it (driver_size 0) he stands where his lender does, on the lender's cameras */
};

/* Mr. Slam, 24.5 x 10.5 x 11.9 ft: as near as his boxes (cab with lamps, hood, bucket, wheels, guns) fit beside the words of the page: runs/j8s_u_fit.py. 7 looks at the front wheel, from 2.3 times as far for a wheel 2.3 times as large. 21:9 and wider show more at the sides, never less above */
/* B is the online room: its header covers the upper quarter of the picture */
constexpr float k_slam_cams[8][3] = { { 14.02f, 51.f, 10.22f }, { 2.9f, 57.22f, 5.88f }, { -45.73f, 44.45f, 27.72f }, { 18.8f, 55.9f, 16.78f }, { -15.73f, 59.25f, 6.61f }, { -15.77f, 62.29f, 6.52f }, { -7.6f, 34.1f, 2.1f }, { 20.12f, 13.26f, 1.24f } };

/* The cameras for the five below: a tool of ours, out of the finished bodies */
constexpr float k_dtooth_cams[8][3] = { { 39.56f, 78.55f, 25.48f }, { 20.74f, 92.44f, 17.13f }, { -72.64f, 66.84f, 61.97f }, { 48.88f, 79.16f, 34.75f }, { -17.72f, 87.86f, 16.28f }, { -17.86f, 95.38f, 16.69f }, { -1.29f, 36.70f, -0.03f }, { 56.50f, -1.25f, 9.70f } },
                k_pizzaboy_cams[8][3] = { { 3.80f, 42.86f, 4.68f }, { -4.28f, 45.64f, 1.39f }, { -34.69f, 36.39f, 13.90f }, { 3.89f, 39.93f, 6.61f }, { -16.94f, 47.06f, 1.60f }, { -16.95f, 49.12f, 1.68f }, { -10.61f, 28.97f, -2.82f }, { 4.14f, 16.07f, -1.75f } },
                k_spectre_cams[8][3] = { { 2.72f, 42.63f, 3.80f }, { -4.96f, 45.53f, 0.62f }, { -34.34f, 36.30f, 13.58f }, { 1.76f, 38.72f, 5.11f }, { -17.69f, 46.56f, 0.69f }, { -17.69f, 48.52f, 0.77f }, { -10.49f, 29.19f, -2.70f }, { 3.11f, 16.41f, -2.00f } },
                k_thumper_cams[8][3] = { { 6.09f, 46.06f, 4.65f }, { -3.48f, 49.22f, 0.79f }, { -39.26f, 40.34f, 18.15f }, { 4.83f, 41.24f, 6.51f }, { -17.96f, 51.16f, 1.44f }, { -17.98f, 53.47f, 1.50f }, { -10.05f, 28.51f, -2.98f }, { 5.55f, 16.11f, -1.93f } },
                k_wwidow_cams[8][3] = { { 3.16f, 46.04f, 6.26f }, { -7.02f, 46.49f, 1.80f }, { -38.22f, 38.50f, 17.26f }, { 6.00f, 45.54f, 10.17f }, { -18.68f, 47.10f, 1.71f }, { -18.72f, 49.23f, 1.81f }, { -10.88f, 29.38f, -3.03f }, { 8.66f, 11.68f, -0.22f } };
constexpr TmNewCarEntry k_newcar_list[] = {
    { .number = 925, .show = 3, .lender = 914, .file = "crazy8", .pre = "c8", .name = u"Crazy 8", .balance = "CRAZY8", .balance_small = "crazy8", .special = TM_SPECIAL_CRAZY8,
      .paint = { { 0xAE905A, TM_NEWCAR_WHITE, 5 }, { 0x12442C, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Old Number 8", u"Pool Hall" },      /* .., Union Jack, Flames, Camo */
      .sound = { "roadboat", "classic", 0.0f, nullptr },            /* lumpy old hot rod */
      .pad = { 50, { 120, 170, 255 }, { 255, 255, 255 } },          /* electricity */
      .stand = { 10, { -16.67f, 23.f, -2.02f }, { -17.01f, 22.71f, -1.32f }, .925f, 0x1F } },
    { .number = 926, .show = 11, .lender = 910, .file = "yjacket", .pre = "yj", .name = u"Yellow Jacket", .balance = "YELLOWJACKET", .balance_small = "yellowjacket", .special = TM_SPECIAL_YELLOW,
      .paint = { { 0x9E8F72, TM_NEWCAR_WHITE, 5 }, { 0xB89316, 0x121214, 1 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x6E6045, 0x4A3C2A, 1 } }, .paints = { u"City Cab", u"Wasp" },
      .sound = { "suv", "muscle", -2.5f, "siren_outlaw" },          /* big lazy V8 */
      .pad = { 18, { 255, 190, 0 }, { 255, 90, 0 } },
      .stand = { 10, { -16.35f, 23.f, -2.04f }, { -14.97f, 22.82f, -1.75f }, .9f, 0x1E } },
    { .number = 927, .show = 7, .lender = 901, .file = "twister", .pre = "twi", .name = u"Twister", .balance = "TWISTER", .balance_small = "twister", .special = TM_SPECIAL_TWISTER,
      .paint = { { 0x415CAA, TM_NEWCAR_WHITE, 5 }, { 0x1D222E, 0xE2E6EC, 0 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Sponsors", u"Whirlwind" },
      .sound = { "crimson", "crimson", 4.0f, nullptr },             /* racing engine */
      .pad = { 10, { 90, 140, 170 }, { 200, 220, 230 } },           /* the storm */
      .one_seat = true,
      .stand = { 1, { -17.93f, 23.f, -2.85f }, { -17.76f, 21.68f, -2.75f }, .725f, 0x1E } },
    { .number = 916, .show = 16, .lender = 910, .file = "dragula", .pre = "dra", .name = u"Dragula", .balance = "DRAGULA", .balance_small = "dragula", .special = TM_SPECIAL_DRAGULA,
      .paint = { { 0x151618, TM_NEWCAR_WHITE, 5 }, { 0x3A0A0C, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Black Lacquer", u"Hellfire" },
      .sound = { "muscle", "muscle", -3.0f, nullptr },              /* Death Warrant's V8 with the blower, three semitones bigger (loops and gear changes as clean as the donor's: our notes) */
      .pad = { 20, { 255, 70, 60 }, { 255, 150, 30 } },             /* the light red skull, the fire of the turbine */
      .stand = { 10, { -16.35f, 23.f, -.92f }, { -18.45f, 22.37f, -1.79f }, 1.f, 0x1E, 1.3f } },
    { .number = 906, .show = 6, .lender = 910, .file = "mrslam", .pre = "slm", .name = u"Mr. Slam", .balance = "MRSLAM", .balance_small = "mrslam", .special = TM_SPECIAL_SLAM,
      .paint = { { 0xA08552, TM_NEWCAR_WHITE, 5 }, { 0x3A3D40, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Site Yellow", u"Pig Iron" },
      .sound = { "cab", "muscle", -1.5f, nullptr },                 /* Darkside's big diesel, a semitone and a half lower. Beside Junkyard Dog's (louder when it stands, thin and hoarse at the top) it stays deep: 251 Hz in the middle of the sound at full speed against 334; as loud as Darkside. engine.py: loops and gear changes as clean as his */
      .pad = { 20, { 255, 190, 40 }, { 255, 190, 40 } },            /* the yellow of a building site */
      .stand = { 10, { -16.35f, 23.f, -.9f }, { -17.039f, 21.702f, 4.73f }, 1.148f, 0x1E, 1.f, k_slam_cams } },
    /* 923 in the trees that make him; 928 from here on. His menu model says 923 = place 23 */
    { .number = 928, .show = 23, .lender = 910, .file = "minion", .pre = "min", .name = u"Minion", .balance = "MINION", .balance_small = "minion", .special = TM_SPECIAL_MINION,
      .paint = { { 0x4A4434, TM_NEWCAR_WHITE, 5 }, { 0x201C1A, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Olive Drab", u"Scorched" },
      .sound = { "towtruck", "muscle", -4.0f, nullptr },            /* Junkyard Dog's old diesel, four semitones lower: a tank that stands and shakes (sound at 95 Hz when idle, 131 in first gear; Mr. Slam 140 and 286), another engine than the loader's; loops as clean as the donor's. engine.py: inside the range of the game's sixteen */
      .pad = { 20, { 255, 60, 20 }, { 255, 60, 20 } },              /* hellfire */
      .tiny_driver = true,
      .stand = { 10, { k_minion_place[0], k_minion_place[1], k_minion_place[2] }, { k_minion_driver[0], k_minion_driver[1], k_minion_driver[2] }, k_minion_driver_size, MINION_ARM, 1.f, k_minion_cams } },      /* tm_newcars_hatch.h */
    /* The five of our notes. The first colour of each is the mean of his own paint (OWN in a tool of ours): both must be the same number */
    { .number = 929, .show = 22, .lender = 910, .file = "dtooth", .pre = "dkt", .name = u"Dark Tooth", .balance = "DARKTOOTH", .balance_small = "darktooth", .special = TM_SPECIAL_DARKTOOTH,
      .paint = { { 0x110F12, TM_NEWCAR_WHITE, 5 }, { 0x2B0F0A, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Polka Dots", u"Burnt Sugar" },
      .sound = { "sweet", "muscle", -2.0f, nullptr },               /* Sweet Tooth's, two semitones lower. Nobody has listened to these five yet */
      .pad = { 20, { 255, 80, 160 }, { 255, 110, 20 } },            /* pink, fire */
      .stand = { 10, { -16.35f, 23.00f, -0.90f }, { -5.21f, 23.33f, 5.80f }, 1.45f, 0x1E, 1.f, k_dtooth_cams } },
    { .number = 930, .show = 0, .lender = 910, .file = "pizzaboy", .pre = "pzb", .name = u"Pizza Boy", .balance = "PIZZABOY", .balance_small = "pizzaboy", .special = TM_SPECIAL_PIZZA,
      .paint = { { 0x20214F, TM_NEWCAR_WHITE, 5 }, { 0x8E1E14, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Delivery Blue", u"Extra Sauce" },
      .sound = { "esport", "muscle", 2.0f, nullptr },
      .pad = { 20, { 255, 200, 60 }, { 255, 40, 20 } },             /* cheese, red */
      .stand = { 10, { -16.35f, 23.00f, -0.90f }, { -17.22f, 22.67f, -1.45f }, 0.88f, 0x1E, 1.f, k_pizzaboy_cams } },
    { .number = 931, .show = 0, .lender = 910, .file = "spectre", .pre = "spe", .name = u"Spectre", .balance = "SPECTRE", .balance_small = "spectre", .special = TM_SPECIAL_SPECTRE,
      .paint = { { 0x7F7C78, TM_NEWCAR_WHITE, 5 }, { 0x0E1324, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Ghost White", u"Midnight" },
      .sound = { "muscle", "muscle", 1.5f, nullptr },
      .pad = { 20, { 140, 200, 255 }, { 255, 255, 255 } },          /* ice blue, white */
      .stand = { 10, { -16.35f, 23.00f, -0.90f }, { -17.62f, 22.43f, -1.95f }, 0.88f, 0x1E, 1.f, k_spectre_cams } },
    { .number = 932, .show = 0, .lender = 910, .file = "thumper", .pre = "thm", .name = u"Thumper", .balance = "THUMPER", .balance_small = "thumper", .special = TM_SPECIAL_THUMPER,
      .paint = { { 0x6F0C32, TM_NEWCAR_WHITE, 5 }, { 0x7C5A1C, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Cruise Night", u"Gold Leaf" },
      .sound = { "classic", "muscle", -1.0f, nullptr },
      .pad = { 40, { 255, 90, 180 }, { 255, 190, 60 } },            /* pink, gold; the bass */
      .stand = { 10, { -16.35f, 23.00f, -0.90f }, { -17.65f, 22.59f, -2.15f }, 0.88f, 0x1E, 1.f, k_thumper_cams } },
    { .number = 933, .show = 0, .lender = 910, .file = "wwidow", .pre = "wwd", .name = u"White Widow", .balance = "WHITEWIDOW", .balance_small = "whitewidow", .special = TM_SPECIAL_WIDOW,
      .paint = { { 0x8B8D89, TM_NEWCAR_WHITE, 5 }, { 0x17171A, TM_NEWCAR_WHITE, 5 }, { 0x1C2549, TM_NEWCAR_WHITE, 2 }, { 0x151618, TM_NEWCAR_WHITE, 0 }, { 0x444728, 0x232C1B, 1 } }, .paints = { u"Bone White", u"Black Widow" },
      .sound = { "towtruck", "muscle", -2.0f, nullptr },
      .pad = { 20, { 255, 255, 255 }, { 255, 20, 20 } },            /* white, red */
      .stand = { 10, { -16.35f, 23.00f, -0.90f }, { -18.11f, 22.37f, -1.53f }, 0.93f, 0x1E, 1.f, k_wwidow_cams } },
};
constexpr uint32_t TM_MINION_K = 5, TM_MINION = k_newcar_list[TM_MINION_K].number; static_assert(k_newcar_list[TM_MINION_K].special == TM_SPECIAL_MINION);      /* his place in the running list, too: only cars behind him are ever out (newcar_list::good) */
constexpr uint32_t TM_NEWCARS = sizeof k_newcar_list / sizeof *k_newcar_list;      /* entries. In the running program there can be more: tm_newcars_n (tm_newcars.h) */

namespace newcar_list {
constexpr uint32_t length(const char* s) { uint32_t n = 0; while (s[n]) n++; return n; }
constexpr bool good()
{
    for (uint32_t k = 0; k < TM_NEWCARS; k++) {
        const TmNewCarEntry& c = k_newcar_list[k]; const uint32_t row = c.number - 900u; uint32_t letters = 0; while (c.name[letters]) letters++;
        if (!(row == 6u || row == 16u || (row >= 25u && row < 128u)) || c.lender < 900u || c.lender > 924u || c.lender == 924u || !letters || letters > 15u || !length(c.file) || length(c.file) > 8u || length(c.balance) > 24u) return false;
        if (!c.sound.engine || length(c.sound.engine) > 15u || !c.sound.fold || length(c.sound.fold) > 8u) return false;
        if ((c.out && k <= TM_MINION_K) || c.special >= TM_SPECIALS) return false;
        for (uint32_t i = 0; i < k; i++) if (k_newcar_list[i].number == c.number) return false; }
    return true;
}
static_assert(good(), "a number or a place in the menus twice, or a name too long");
}
