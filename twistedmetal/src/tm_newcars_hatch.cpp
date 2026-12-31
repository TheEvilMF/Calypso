// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Minion in the menus: his driver stands in the open hatch. BCUS98106 1.06.
 *
 * The menus' four people have clips for sitting (1, 2: hands on a wheel), and for the cars that are driven otherwise: 4 is Axel's, he STANDS upright, arms stretched out to his wheels; 33 the same with a side arm in the left hand.
 * So Minion's drivers play 4 (33 comes by itself, from the byte of his row in 0xF52384), but out of a copy of the clip in which the arms are ours: both hands lie on the ring of the hatch, and the iron fists of Axel are off.
 * The arms come from a tool of ours for each of the four, 26 pictures over the length of the game's clip; body, head and fingers stay the game's own, so the hands stay where they are while he breathes.
 * A clip: +0 number, +2 pictures | +4 bytes from the list to the pictures (an SPU gets them in one piece), +6 bytes of one picture | +0xC pictures a tick, +0x10 length | three offsets from their own place: list, constants, pictures.
 * The list: how many floats and angles stand still, how many move, and where each lies in the pose; then the still ones, then picture for picture the moving ones.
 */
#include <algorithm>
#include <cstdio>
#include <vector>
#include "tm_newcars.h"
#include "tm_newcars_hatch.h"

namespace {
#include "tm_newcars_minion_crew.inc"
constexpr uint32_t UI = 0x00F52408u, SKELETON = 0x017B9BE4u /* 4 players x 4 people */, GAMES = 0x017BB4B0u /* the players of their clips: 4 people x 4 players, 0x14 each; +4 the clip */, PLAYS = 0x017BB9D0u /* the clip a player's people were given */;
constexpr uint32_t STANDS = 4, WITH_ARM = 33;
constexpr uint32_t ROOM = 0x7F900000u /* ..7FA3FFFF; it was 7F300000 and its last two copies would lie in the tables of tm_eighteen.h (7F400000..7F7FFFFF). No block of the program and no window of the runtime lies here (tm_newcars.h); a page is there as soon as somebody touches it */, CLIP = 0x28000u; static_assert(ROOM >= 0x7F800000u && ROOM + 8u * CLIP <= 0x7FE00000u);
uint32_t s_from[4][2];      /* the game's clip that each of our eight copies was made of; 0 = none yet */
uint32_t games(uint32_t i, uint32_t p) { return GAMES + 0xA0u * i + 0x14u * p; }
uint32_t copy_of(uint32_t rig, uint32_t what) { return ROOM + CLIP * (2u * rig + what); }      /* 0 hands on the ring, 1 with the side arm */
uint32_t rel(uint32_t at) { return at + vm_read32(at); }
uint32_t up(uint32_t v, uint32_t to) { return (v + to - 1u) & ~(to - 1u); }

bool make(uint32_t at, uint32_t from, const CrewArms& c, const int16_t* turn, uint32_t arms, uint32_t first)
{
    struct Channel { uint16_t at; uint32_t was; int ours; };      /* place in the pose; which one of the game's (its bytes from the start of the constants or of a picture); which one of ours, or -1 */
    const uint32_t pictures = vm_read16(from + 2u), stride = vm_read16(from + 6u), list = rel(from + 0x14u), still = rel(from + 0x18u), moving = rel(from + 0x1Cu), angles = 16u * c.joints + 4u * c.numbers, n = 3u * arms;
    uint32_t count[4], q = list + 8u; for (uint32_t k = 0; k < 4; k++) count[k] = vm_read16(list + 2u * k);
    const auto ours = [&](uint32_t to) { for (const uint8_t s : c.cuffs) if (to == 16u * c.joints + 4u * s) return true; for (uint32_t j = 0; j < arms; j++) if (to >= angles + 6u * (c.arm[first + j] - 1u) && to < angles + 6u * c.arm[first + j]) return true; return false; };
    std::vector<Channel> set[4]; for (uint32_t k = 0, was = 0; k < 4; k++) { if (k == 2) was = 0; for (uint32_t i = 0; i < count[k]; i++, q += 2u, was += k & 1u ? 2u : 4u) if (const uint16_t to = vm_read16(q); !ours(to)) set[k].push_back({ to, was, -1 }); }
    for (const uint8_t s : c.cuffs) set[0].push_back({ (uint16_t)(16u * c.joints + 4u * s), 0, 0 });
    for (uint32_t i = 0; i < n; i++) set[3].push_back({ (uint16_t)(angles + 6u * (c.arm[first + i / 3u] - 1u) + 2u * (i % 3u)), 0, (int)i });
    for (auto& s : set) std::sort(s.begin(), s.end(), [](const Channel& a, const Channel& b) { return a.at < b.at; });
    const uint32_t wide = up(4u * (uint32_t)set[2].size() + 2u * (uint32_t)set[3].size(), 16), l = at + 0x20u, k0 = up(l + 8u + 2u * (uint32_t)(set[0].size() + set[1].size() + set[2].size() + set[3].size()), 4), p0 = up(k0 + 4u * (uint32_t)set[0].size() + 2u * (uint32_t)set[1].size(), 16);
    if (pictures < 2 || p0 + pictures * wide > at + CLIP) return false;
    for (uint32_t i = 0; i < 0x14u; i += 4) vm_write32(at + i, vm_read32(from + i));
    vm_write16(at + 4u, (uint16_t)(p0 - l)); vm_write16(at + 6u, (uint16_t)wide); vm_write32(at + 0x14u, l - (at + 0x14u)); vm_write32(at + 0x18u, k0 - (at + 0x18u)); vm_write32(at + 0x1Cu, p0 - (at + 0x1Cu));
    q = l; for (const auto& s : set) { vm_write16(q, (uint16_t)s.size()); q += 2u; } for (const auto& s : set) for (const Channel& x : s) { vm_write16(q, x.at); q += 2u; }
    q = k0; for (const Channel& x : set[0]) { vm_write32(q, x.ours < 0 ? vm_read32(still + x.was) : 0u); q += 4u; } for (const Channel& x : set[1]) { vm_write16(q, vm_read16(still + x.was)); q += 2u; }
    for (uint32_t i = 0; i < pictures; i++) {
        const float f = (float)(i * (CREW_KEYS - 1u)) / (float)(pictures - 1u); const uint32_t key = std::min((uint32_t)f, CREW_KEYS - 2u); q = p0 + i * wide;
        for (const Channel& x : set[2]) { vm_write32(q, vm_read32(moving + i * stride + x.was)); q += 4u; }
        for (const Channel& x : set[3]) { int16_t v = (int16_t)vm_read16(moving + i * stride + x.was); if (x.ours >= 0) { const int16_t a = turn[key * n + x.ours], b = turn[(key + 1u) * n + x.ours]; v = (int16_t)(a + (int)((float)(int16_t)(b - a) * (f - (float)key))); } vm_write16(q, (uint16_t)v); q += 2u; } }
    return true;
}
}   // namespace

void tm_newcar_hatch_new() { for (auto& r : s_from) r[0] = r[1] = 0; }

void tm_newcar_hatch(ppu_context* ctx, const bool (&stands)[4])
{
    const uint32_t ui = vm_read32(UI); if (!ui) return;
    for (uint32_t p = 0; p < 4; p++) {
        if (!vm_read32(games(0, p) + 4u)) continue;      /* nobody has given his people a clip yet */
        const uint32_t now = vm_read16(vm_read32(games(0, p) + 4u)), given = vm_read32(PLAYS + 4u * p);
        if (stands[p] ? now == 1u || now == 2u : now == STANDS && (given == 1u || given == 2u)) { Frame f(ctx); f.call(0x003D8C08u, ui, stands[p] ? STANDS : given, p); vm_write32(PLAYS + 4u * p, given); }
        for (uint32_t i = 0; i < 4; i++) {
            const uint32_t s = vm_read32(SKELETON + 0x10u * p + 4u * i), g = games(i, p), clip = vm_read32(g + 4u); if (!s || !clip) continue;
            const bool copy = clip >= ROOM && clip < ROOM + 8u * CLIP; if (copy != stands[p]) {
                if (copy) { const uint32_t k = (clip - ROOM) / CLIP; if (s_from[k / 2u][k % 2u]) vm_write32(g + 4u, s_from[k / 2u][k % 2u]); continue; }      /* he looks at another car whose driver stands */
                const uint32_t is = vm_read16(clip), what = is == WITH_ARM; if (is != STANDS && is != WITH_ARM) continue;
                const uint32_t h = rel(rel(s + 0xCu) + 0x18u), joints = vm_read16(h), numbers = vm_read16(h + 2u) - 4u * joints; int rig = -1; for (int r = 0; r < 4; r++) if (k_crew_arms[r].joints == joints && k_crew_arms[r].numbers == numbers) rig = r;
                static bool said; if (rig < 0) { if (!said) { said = true; fprintf(stderr, "[newcars] the hatch: person %u of the menus is unknown (%u joints)\n", i, joints); fflush(stderr); } continue; }
                const CrewArms& c = k_crew_arms[rig]; if (s_from[rig][what] != clip) { s_from[rig][what] = 0; if (!make(copy_of((uint32_t)rig, what), clip, c, what ? c.gun[0] : c.rim[0], what ? 5u : 10u, what ? 5u : 0u)) continue; s_from[rig][what] = clip; }
                vm_write32(g + 4u, copy_of((uint32_t)rig, what)); } } }
}
