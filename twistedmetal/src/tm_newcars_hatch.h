// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* Minion in the menus: where he and his driver stand, and from where one sees them. our notes 10 and 11: the hatch wide open, the chosen driver stands in it, hips up, 1 : 1, hands on its ring (which is twice as wide now: at its front edge).
 * The numbers: a tool of ours (STAND, driver = place + it) and a tool of ours (cameras 1 2 3 B 9 A 7 4: as near as car, both barrels, open lid, driver and the flame on his head fit beside the page's words). */
#include <cstdint>
#include "ppu_recomp.h"

/* HIS SIZE (12-30: "Minion needs to be twice his size"; 01-01: "can come down in size overall by about 10%", his finished files went through tests/carsize with 115/128): 1 is the tank of 1.1.7, 23 ft long. The one number of the program; the car's files and all numbers of his in tm_newcars_rows.inc and here come from the same one, BIG in
 * a tool of ours, and minion_program.py writes them. He grows from the road up, about his own middle; places in feet as they were on the small one go through mn_big(). Damage, reach, speed: as before. */
constexpr float MINION_BIG = 2 * 115 / 128.f /* 1.797 */, MINION_ROAD = -3.5f;
constexpr float mn_height(float z) { return (z - MINION_ROAD) * MINION_BIG + MINION_ROAD; }
constexpr float k_minion_driver_size = 1.348f;      /* his driver in the menus; in the match: "size of the people" of his row */
constexpr float k_minion_place[3] = { -16.35f, 23.f, -.9f }, k_minion_driver[3] = { -15.712f, 20.649f, 13.148f };
constexpr float k_minion_cams[8][3] = { { 44.51f, 89.19f, 27.75f }, { 18.83f, 110.70f, 18.55f }, { -75.89f, 65.16f, 59.58f }, { 54.21f, 84.33f, 37.07f }, { -28.77f, 111.64f, 19.07f }, { -28.36f, 118.17f, 19.18f }, { 1.15f, 45.20f, 8.60f }, { 51.95f, 0.88f, 7.11f } };
constexpr uint8_t MINION_ARM = 0x21;      /* how he holds a side arm: Axel's way, upright, clip 33 */
constexpr uint32_t MINION_FACE = 21;      /* camera 0, before the driver's face, as for the game's car of this row (Axel, who stands upright, too) */

void tm_newcar_hatch(ppu_context* ctx, const bool (&stands)[4]);      /* every frame of the menus, before their people are moved: does player n look at a car whose driver stands in the hatch? */
void tm_newcar_hatch_new();                                          /* the world of the menus is new */
