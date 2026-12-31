/* Metro Square (4) and Museum Massacre (19) without their snow (tm_sky.h, w.no_snow: CLEAR, RAIN or FOG). Looks only. BCUS98106 1.06.
 * The level is read from the disc anew for every match, so its own memory is changed once behind its start and nothing has to be put back: no picture of the renderer is swapped, nothing depends on Evil HD, a mod or the pack.
 *   heaps, icicles and blankets of snow over roofs: placed meshes of the level's scene (node type 6) become an empty group (type 9, no children). The title's walk and the Rust walk pass them by in every picture: depth and shadows too.
 *     Nine ridges of snow around the way down to the station stand on a slope the cars really climb (3.6 high, the only one of all heaps that is there for the wheels): these nine stay and are of gravel.
 *     Six more are no snow ON something but the only top a wall has (its rim is their rim; without them one looks into the hollow wall, and that is black): both low walls beside the museum's steps, which have a material of their own, become the stone of the
 *     walls' coping; four flat strips on the wall around the north end of the bridge become gravel like the ridges. The wall of the south end has its stone under the snow, and the split screen's file has no north end.
 *   snow over streets, pavements, roofs and grass: every such material mixes it in by the green of a mask. The three masks lose their green.
 *   pictures with snow that the makers also have without it: the material takes the clean one, which comes in by itself like any other (the full size too, and Evil HD's).
 *   snow painted into ten pictures (houses, firs, broken shops, gratings, grass): taken off by a recipe (rsx_sky_swap.h). A picture lies in two parts: the small levels are always there; the largest is read when somebody comes near (0x003CABFC), so
 *     it is worked on in the frame it has arrived in, before it is shown.
 *   rubble in the open (the wrecked station, both ends of the bridge, under the ramps; one picture of gravel in three layers, white dust over it) and the nine ridges: the makers made it pale, to be seen in the snow; by day on a bare street it was as white as snow.
 *     Its materials have a colour for each layer: gravel and dust get darker ones, between this town's asphalt and its pavement. The picture itself stays: in the tunnels and halls it lies, too, and is right there.
 *   falling snow: 0x005AA1B0, the title's own end of it.
 * Pictures are known by a mark (their bytes), not by their number: the two maps count differently.
 * In the .ngp: +10 pointer to {u16 programs, u16 materials, pointer to the programs, pointer to each material}; material {u16 passes, 0, pointer to each of 7}; pass {.., u16 +14 place of its data, 8 bytes a parameter {u16, u8 0 = picture, u8 0,
 * u16 place}}; a picture's data {pointer to its record, its line in the table of what comes in larger (0: none; what is DRAWN is taken from there), u32 how it is read}. All pointers are counted from their own place. */
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "tm_guest.h"
#include "tm_sky.h"
#include "rsx_sky_swap.h"
namespace {
constexpr uint32_t FLAKES_END = 0x005AA1B0u, WORLD = 0x00F522F4u /* +C list of what is loaded {next, .., +8 chunk}; a chunk begins with its name, +100 its files, 2C each {name, +14 kind, +1C place}, +104 how many */, STREAMS = 0x01768FA0u, SETS = STREAMS + 0x6A74u, SET = STREAMS + 4u, SET_SIZE = 0x160u /* +140 its pictures, +144 how many, 0x30 each */, LOCAL = 0xC0000000u, COLOUR = 0x00F00000u;
enum What : uint8_t { NOTHING, STONES, DUST, HEAP, SNOW, MASK, TWIN, PAINTED = 16 };
struct Mark { uint32_t mark; uint8_t what; uint32_t to; };
constexpr uint32_t GRASS = 0x6A24DCA3u /* 0F152F28: for the far hills across the water, which are nothing but snow */, GRAVEL = 0xDFBF7392u /* 5CDB562F */, GRAVEL_BUMPS = 0x3DA40870u /* 1C228555 */, SHEET = 0x2C3B893Du /* 94EB8DE6: roof sheet on the station and, under its snow, on the bank in front of it */, SHEET_BUMPS = 0x28452358u /* 3FC4AF5B */, SLABS = 0x2C214716u /* 3CC85C88: the pavement of this town */, SLABS_BUMPS = 0xB793B38Cu /* F82EAF7C */, DIRT = 0x8DF755E8u /* CF814D8D: the brightness the clean sisters of a material read there */, COPING = 0x219D81E1u /* 962D94E0 */, COPING_BUMPS = 0xB20E8132u /* B2ADD9C1 */;
constexpr Mark k_marks[] = {
    { 0xA836B646u, HEAP, 0 } /* 02691EB6 heaps */, { 0xC9D3A088u, HEAP, 0 } /* 6AD32EC1 icicles */, { 0xE30B5C40u, SNOW, 0 } /* ADEFD846 */,
    { 0x22F6D4BFu, MASK, 0 } /* 6F5513EA */, { 0xCBD87B61u, MASK, 0 } /* F07F6DD6 */, { 0x495C98C2u, MASK, 0 } /* B87FB1F6 */,
    { 0xA5E2E62Cu, TWIN, 0x6A24DCA3u } /* D13CD368 > 0F152F28 grass */, { 0x06E973F0u, TWIN, 0xC3EA008Fu } /* A59D5060 > E12A09C2 rails and gratings */, { 0xAB503329u, TWIN, 0x021DDA70u } /* 2549A601 > 05F1D824 riveted wall */,
    { 0x3341204Au, TWIN, 0x26994087u } /* 2E8B80B9 > F3791971: the bumps of the snow on one large roof */,
    { 0x8402028Au, TWIN, 0x50FEE96Fu } /* DA89C5DB > 34BF8555 shop window */, { 0x09FE95CDu, TWIN, 0x544B3F2Fu } /* F678BA03 > 9F90DB0D shop door */,
    { 0x1C744C24u, (uint8_t)(16 + (int)SKY_BRIDGE), 0 }, { 0xB6D7A6BFu, (uint8_t)(16 + (int)SKY_ROOF), 0 }, { 0x724E7FB0u, (uint8_t)(16 + (int)SKY_WINDOWS), 0 }, { 0x3A1DB5A0u, (uint8_t)(16 + (int)SKY_CORNICE), 0 },
    { 0x3ADE0E92u, (uint8_t)(16 + (int)SKY_FIR), 0 }, { 0xB13BE622u, (uint8_t)(16 + (int)SKY_TWIG), 0 }, { 0xC105CDFCu, (uint8_t)(16 + (int)SKY_SHOP), 0 }, { 0xEB1B4CC4u, (uint8_t)(16 + (int)SKY_DOOR), 0 }, { 0xF312D9FEu, (uint8_t)(16 + (int)SKY_GRATE), 0 }, { 0x6A24DCA3u, (uint8_t)(16 + (int)SKY_GRASS), 0 }, { GRAVEL, STONES, 0 }, { 0x8C14A545u, DUST, 0 } /* 2DD71027 nothing but white */ };

constexpr float k_stones[] = { .335f, .302f, .243f }, k_dust[] = { .11f, .102f, .085f }, k_ridge[] = { .184f, .166f, .134f } /* one layer in the full sun */;      /* light, not picture numbers */
struct Ridge { float x, y; }; constexpr Ridge k_ridges[] = { { 97.2f, 200.4f }, { 96.6f, 261.0f }, { 156.2f, 253.6f }, { 156.0f, 314.9f }, { 78.9f, 316.8f }, { 46.3f, 385.2f }, { 45.8f, 466.1f }, { 104.9f, 446.5f }, { 104.7f, 507.8f } };
constexpr Ridge k_tops[] = { { -1354.f, 2660.f }, { -1490.f, 3106.f }, { -2224.f, 3288.f }, { -2372.f, 3096.f } };      /* the strips of the north end, by the middle their corners are counted from */

uint32_t rel(uint32_t at) { const uint32_t v = vm_read32(at); return v ? at + v : 0; }
float real(uint32_t at) { const uint32_t v = vm_read32(at); float f; memcpy(&f, &v, 4); return f; }
uint8_t* mem(uint32_t at) { return (uint8_t*)vm_base + at; }
struct Tex { uint32_t at, w, h, block, levels; };
bool tex(uint32_t rec, Tex& t)      /* a DXT1 or DXT5 picture in the video memory */
{
    const uint32_t f = vm_read8(rec) & 0x9Fu; t = { LOCAL + vm_read32(rec + 0x14u), vm_read16(rec + 8u), vm_read16(rec + 10u), f == 0x86u ? 8u : 16u, vm_read8(rec + 1u) };
    return (f == 0x86u || f == 0x88u) && !vm_read8(rec + 0xEu) && t.w >= 4u && t.h >= 4u && t.w <= 4096u && t.h <= 4096u && t.at - LOCAL < 0x10000000u;
}
uint32_t mark(const Tex& t, uint32_t more = 0)
{
    const uint32_t n = (t.w / 4u) * (t.h / 4u) * t.block; uint32_t x = 2166136261u; for (uint32_t i = 0; i < 64u; i++) { const uint8_t* p = mem(t.at + (n / 64u * i & ~3u) + more); for (uint32_t b = 0; b < 4u; b++) x = (x ^ p[b]) * 16777619u; }
    return x == 0x1A10FBC5u && !more ? mark(t, (n / 128u & ~15u) + 8u) : x;      /* nothing but air at the left edge: nine pictures are alike there, the middle tells them apart */
}
int s_blocks;
void paint(uint8_t what, const Tex& t, uint32_t levels)      /* the first `levels` levels of what lies there */
{
    uint32_t at = t.at, w = t.w, h = t.h;
    for (uint32_t i = 0; i < levels && w >= 4u && h >= 4u; i++, w >>= 1, h >>= 1) {
        const uint32_t n = (w / 4u) * (h / 4u); uint8_t* p = mem(at);
        if (what == MASK) for (uint32_t k = 0; k < n; k++) memset(p + k * t.block + t.block - 8u, 0, 8); else s_blocks += sky_clean_dxt(what - PAINTED, p, w, h, t.block);
        at += n * t.block; }
}
uint32_t bytes(const Tex& t)      /* all its levels */
{
    uint32_t n = 0, w = t.w, h = t.h; for (uint32_t i = 0; i < t.levels; i++) { n += ((w + 3u) / 4u) * ((h + 3u) / 4u) * t.block; if (w == 1u && h == 1u) break; w = w > 1u ? w >> 1 : 1u; h = h > 1u ? h >> 1 : 1u; } return n;
}
struct Near { uint32_t entry, rec; uint8_t what; bool done; std::vector<uint8_t> clean; /* once made: the next time it comes it is only copied */ };      /* a painted picture whose largest level comes and goes */
std::vector<Near> s_near; uint32_t s_large, s_sets; std::unordered_map<uint32_t, uint8_t> s_worked; /* the small ones that were worked on */

int lay(uint32_t m)      /* a mesh that lay wholly under the snow somewhere: the makers never laid the stone out there, all of it would show one single point of its picture. It is laid out as the snow was */
{
    const uint32_t n = vm_read16(m + 0x28u), k = vm_read8(m + 0x2Au); if (vm_read8(m + 0x13u) != 1u || k > 16u) return 0;      /* {u32 indices, .., +8 u16 corners, u8 parts}, +10 each part 0xC: {u16 which, u16 kind, u8 step, u8 how many, u8 place, u8, u32 at} */
    uint32_t snow = 0, stone = 0, a = 0, b = 0; for (uint32_t i = 0; i < k; i++) { const uint32_t p = m + 0x30u + 0xCu * i; if (vm_read16(p + 2u) != 3u || vm_read8(p + 5u) != 2u || vm_read8(p + 6u)) continue; if (vm_read16(p) == 8u) { snow = vm_read32(p + 8u); a = vm_read8(p + 4u); } else if (vm_read16(p) == 9u) { stone = vm_read32(p + 8u); b = vm_read8(p + 4u); } }
    if (!a || !b || snow + (uint64_t)n * a > 0x10000000u || stone + (uint64_t)n * b > 0x10000000u) return 0;
    int bare = 0; for (uint32_t i = 0; i < n; i++) if (!vm_read32(LOCAL + stone + i * b)) bare++;
    if (bare < 40) return 0;
    for (uint32_t i = 0; i < n; i++) if (!vm_read32(LOCAL + stone + i * b)) vm_write32(LOCAL + stone + i * b, vm_read32(LOCAL + snow + i * a));
    return bare;
}
struct Scene {
    std::unordered_set<uint32_t> seen, stay /* what holds one of the nine ridges */; std::unordered_map<uint32_t, bool> gone; std::vector<uint32_t> snow, holders; std::unordered_set<uint32_t> masked /* materials */, meshes /* made of them */; bool gravel = false; int hidden = 0, kept = 0;
    static uint32_t held(uint32_t f) { const uint32_t q = rel(f + 0xCu), one = q && vm_read8(q) == 1u && vm_read8(q + 1u) ? rel(q + 0x18u) : 0, n = one ? rel(one + 12u) : 0; return n && vm_read8(n) == 6u ? n : 0; }      /* a mesh stands many times in the level: place (type 2, 14) > holder (15) > how near (1) > the mesh (6) that all of them share */
    void place(uint32_t at, uint32_t kid) { if (gravel) for (const Ridge& q : k_ridges) if (std::fabs(real(at) - q.x) < .5f && std::fabs(real(at + 4u) - q.y) < .5f && std::fabs(real(at + 8u) + .4f) < .5f) stay.insert(rel(kid)); }
    bool top(uint32_t mesh) const { return gravel && std::any_of(std::begin(k_tops), std::end(k_tops), [&](const Ridge& q) { return real(mesh) == q.x && real(mesh + 4u) == q.y; }) && vm_read16(mesh + 0x28u) <= 16u; }
    void empty(uint32_t n) { vm_write16(n, 0x0900u); hidden++; }
    std::unordered_set<uint32_t> finish()      /* the materials that become gravel */
    {
        std::unordered_set<uint32_t> ridges, materials; for (const uint32_t f : holders) if (stay.count(f)) if (const uint32_t n = held(f); n && std::count(snow.begin(), snow.end(), n)) { ridges.insert(n); kept++; materials.insert(rel(rel(n + 8u) + 0x14u)); }
        for (const uint32_t f : holders) if (!stay.count(f) && ridges.count(held(f))) empty(f);
        for (const uint32_t n : snow) if (!ridges.count(n)) empty(n);
        return materials;
    }
    void kids(uint32_t at, uint32_t n) { for (uint32_t i = 0; i < n; i++) go(rel(at + 4u * i)); }
    void go(uint32_t n)
    {
        if (!n || !seen.insert(n).second) return;
        const uint32_t k = vm_read8(n + 1u);
        switch (vm_read8(n)) {
        case 6: { const uint32_t mesh = rel(n + 8u), m = mesh ? rel(mesh + 0x14u) : 0; if (const auto i = gone.find(m); m && i != gone.end()) { if (!top(mesh)) snow.push_back(n); else kept++; } else if (m && masked.count(m)) meshes.insert(mesh); break; }
        case 1: for (uint32_t i = 0; i < k; i++) if (const uint32_t q = rel(n + 0x18u + 4u * i)) go(rel(q + 12u)); break;
        case 2: place(n + 8u, n + 0x18u); kids(n + 0x18u, k); break;
        case 3: case 5: case 0xD: kids(n + 0x10u, k); break;
        case 4: case 0x10: kids(n + 0xCu, 1); break;
        case 7: case 0xA: kids(n + 8u, 1); break;
        case 9: kids(n + 8u, k); break;
        case 0xB: case 0x1C: case 0x1A /* unbroken and broken: the station and what lies in front of it */: kids(n + 0xCu, k); break;
        case 0xE: place(n + 0x2Cu, n + 0x38u); kids(n + 0x38u, k); break;
        case 0xF: holders.push_back(n); kids(n + 0xCu, 1); break;
        case 0x11: kids(n + 0x28u, k); break;
        }
    }
};

void level(uint32_t g)      /* one .ngp */
{
    const uint32_t table = rel(g + 0x10u); if (!table) return;
    const uint32_t materials = vm_read16(table + 2u); struct Pic { uint32_t word, rec, read, line; };
    std::unordered_map<uint32_t, const Mark*> known; std::unordered_map<uint32_t, Pic> by_mark; std::vector<std::vector<Pic>> all; std::vector<std::vector<uint32_t>> colours; std::vector<uint32_t> which;
    for (uint32_t i = 0; i < materials; i++) {
        const uint32_t m = rel(table + 8u + 4u * i), passes = m ? vm_read16(m) : 0;
        for (uint32_t k = 0; k < 7u; k++) if (passes >> k & 1u) {
            const uint32_t p = rel(m + 4u + 4u * k); if (!p) continue;
            std::vector<Pic> pics; const uint32_t d = p + vm_read16(p + 14u); std::vector<uint32_t> numbers, four;      /* its numbers (u8 1): single ones, then four together for the colour of each picture that is one of colours, in the same order */
            for (uint32_t q = p + 16u; q < d && numbers.size() < 64u; q += 8u) if (vm_read16(q + 2u) == 0x0100u) numbers.push_back(d + vm_read16(q + 4u));
            for (size_t q = 0; q < numbers.size(); q++) if (q + 1u == numbers.size() || numbers[q + 1u] - numbers[q] == 16u) four.push_back(numbers[q]);
            for (uint32_t q = p + 16u; q < d && pics.size() < 32u; q += 8u) if (!vm_read16(q + 2u)) { const uint32_t w = d + vm_read16(q + 4u); if (const uint32_t r = rel(w)) pics.push_back({ w, r, vm_read32(w + 8u), vm_read32(w + 4u) }); }
            for (const Pic& c : pics) if (known.try_emplace(c.rec, nullptr).second) {
                Tex t; if (!tex(c.rec, t)) continue;
                const uint32_t x = mark(t); by_mark.emplace(x, c); for (const Mark& a : k_marks) if (a.mark == x) known[c.rec] = &a; }
            all.push_back(std::move(pics)); colours.push_back(std::move(four)); which.push_back(m);
        }
    }
    const auto what = [&](const Pic& p) { const Mark* a = known[p.rec]; return a ? a->what : (uint8_t)NOTHING; };
    int swaps = 0, lost = 0; Scene s;
    const auto take = [&](const Pic& p, const Pic& q) { vm_write32(p.word, q.rec - p.word); vm_write32(p.word + 4u, q.line); swaps++; };
    const auto put = [&](const Pic& p, uint32_t to) { const auto i = by_mark.find(to); if (i == by_mark.end()) lost++; else take(p, i->second); };
    for (size_t i = 0; i < all.size(); i++) {
        const std::vector<Pic>& v = all[i]; bool masked = false; const Pic* own = nullptr; for (const Pic& p : v) { if (what(p) == MASK) masked = true; if (!own && (p.read & COLOUR) && what(p) < HEAP) own = &p; }
        if (masked) s.masked.insert(which[i]);
        if (v.size() == 2 && what(v[0]) == SNOW && by_mark.count(COPING) && by_mark.count(COPING_BUMPS)) { put(v[0], COPING); put(v[1], COPING_BUMPS); continue; }      /* the tops of the two low walls: nothing else is made of this one */
        if (!v.empty() && (what(v[0]) == HEAP || (what(v[0]) == SNOW && !masked && v.size() > 1))) {      /* blankets of snow a foot above the real roofs, and on the ice of the rink */
             s.gone[which[i]] = true; continue; }
        for (const Pic& p : v) {
            const uint8_t w = what(p); if (w == TWIN) put(p, known[p.rec]->to);
            if (w == SNOW) { if (!(p.read & COLOUR)) put(p, DIRT); else if (masked) {} else if (own && v.size() > 4) take(p, *own); else put(p, GRASS); } }
    }
    if (!swaps && s.gone.empty()) return;
    std::unordered_set<uint32_t> dark; const auto darken = [&](size_t i, bool ridge) {      /* one pass of a material */
        std::vector<uint8_t> layers; for (const Pic& p : all[i]) if (p.read & COLOUR) layers.push_back(ridge ? (uint8_t)STONES : what(p));
        if (layers.size() != colours[i].size()) return;
        for (size_t k = 0; k < layers.size(); k++) if (layers[k] == STONES || layers[k] == DUST) if (const uint32_t at = colours[i][k]; dark.insert(at).second)
            for (uint32_t c = 0; c < 3u; c++) { const float f = real(at + 4u * c) * (ridge ? k_ridge : layers[k] == DUST ? k_dust : k_stones)[c]; uint32_t v; memcpy(&v, &f, 4); vm_write32(at + 4u * c, v); } };
    if (swaps) for (size_t i = 0; i < all.size(); i++) if (std::count_if(all[i].begin(), all[i].end(), [&](const Pic& p) { return what(p) == STONES; }) == 3) darken(i, false);
    s.gravel = by_mark.count(GRAVEL) && by_mark.count(GRAVEL_BUMPS); s.go(rel(g + 0x14u)); for (uint32_t i = 0, n = vm_read32(g + 0x1Cu); i < n && i < 4096u; i++) if (const uint32_t e = rel(g + 0x20u + 4u * i)) if (vm_read8(e) == 4u) s.go(e);
    const auto stones = s.finish(); for (size_t i = 0; i < all.size(); i++) if (stones.count(which[i])) { for (const Pic& p : all[i]) put(p, p.read & COLOUR ? GRAVEL : GRAVEL_BUMPS); darken(i, true); }
    int laid = 0; std::unordered_set<uint32_t> banks; for (const uint32_t m : s.meshes) if (const int n = lay(m)) { laid += n; banks.insert(rel(m + 0x14u)); }
    const auto sheet = by_mark.find(SHEET), bumps = by_mark.find(SHEET_BUMPS); if (sheet != by_mark.end() && by_mark.count(SLABS)) for (size_t i = 0; i < all.size(); i++) if (banks.count(which[i])) for (const Pic& p : all[i]) { if (p.rec == sheet->second.rec) put(p, SLABS); else if (bumps != by_mark.end() && p.rec == bumps->second.rec) put(p, SLABS_BUMPS); }
    int masks = 0, painted = 0; s_blocks = 0;
    for (const auto& [rec, a] : known) if (a && (a->what == MASK || a->what >= PAINTED)) { Tex t; if (tex(rec, t)) { s_worked[rec] = a->what; paint(a->what, t, t.levels); a->what == MASK ? masks++ : painted++; if (a->what >= PAINTED) rsx_live_draw_sky_clean(a->what - PAINTED, t.w, t.h, mem(t.at), bytes(t), nullptr, 0); } }
    fprintf(stderr, "[sky] snow off: %d heaps, icicles and blankets (%d ridges and tops of gravel stay), %d pictures of %u materials changed (%d without a clean one), %zu colours of rubble darker, %d corners laid out, %d masks, %d painted pictures (%d blocks)\n", s.hidden, s.kept, swaps, materials, lost, dark.size(), laid, masks, painted, s_blocks);
}
void sets()      /* the table of what comes in larger is made some time behind the level's start, and may change */
{
    const uint32_t n = std::min(vm_read32(SETS), 64u); uint32_t x = 2166136261u ^ n; for (uint32_t i = 0; i < n; i++) for (uint32_t k = 0x140u; k <= 0x144u; k += 4u) x = (x ^ vm_read32(SET + SET_SIZE * i + k)) * 16777619u;
    if (x == s_sets) return; s_sets = x; std::vector<Near> old; old.swap(s_near);
    for (uint32_t i = 0; i < n; i++) { const uint32_t e = vm_read32(SET + SET_SIZE * i + 0x140u), many = vm_read32(SET + SET_SIZE * i + 0x144u);
        for (uint32_t k = 0; e && k < many && many < 8192u; k++) { const uint32_t entry = e + 0x30u * k, rec = vm_read32(entry); const auto q = s_worked.find(rec); if (q == s_worked.end()) continue;
            const auto was = std::find_if(old.begin(), old.end(), [&](const Near& o) { return o.entry == entry && o.rec == rec; }); if (was != old.end()) s_near.push_back(std::move(*was)); else s_near.push_back({ entry, rec, q->second, false, {} });
            if (q->second == MASK) vm_write32(entry + 8u, 0xBF800000u); } }      /* nobody needs an empty mask larger: it is never near enough to be read (-1) */
    if (s_near.size() != old.size()) fprintf(stderr, "[sky] snow off: %zu of them come in larger\n", s_near.size());
}
}   // namespace

namespace { int s_wait;      /* the level was not there yet: looked for again in every frame */
void take()
{
    const auto from = std::chrono::steady_clock::now(); const uint32_t world = vm_read32(WORLD), end = world + 0xCu; int found = 0, guard = 0;
    if (world) for (uint32_t e = vm_read32(end); e && e != end && guard++ < 256; e = vm_read32(e)) {
        const uint32_t c = vm_read32(e + 8u); if (!c || !memchr(mem(c), 0, 64) || !strstr((const char*)mem(c), "levels/")) continue;
        const uint32_t files = vm_read32(c + 0x100u), n = vm_read32(c + 0x104u);
        for (uint32_t i = 0; files && i < n && n < 256u; i++) { const uint32_t f = files + 0x2Cu * i; if (!memcmp(mem(f + 0x14u), "ngp", 3)) if (const uint32_t g = vm_read32(f + 0x1Cu)) { level(g); found++; } }
    }
    if (!found) { if (s_wait && !--s_wait) fprintf(stderr, "[sky] snow off: THE LEVEL WAS NOT FOUND, its snow stays\n"); return; }
    s_wait = 0; { fprintf(stderr, "[sky] snow off: %d of the level's files changed, %.1f ms\n", found, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count()); fflush(stderr); }
} }
void tm_sky_snow_before(ppu_context*, uint32_t, const rsx_weather&) { s_near.clear(); s_worked.clear(); s_large = s_sets = 0; s_wait = 0; }
void tm_sky_snow_behind(ppu_context* ctx, uint32_t, const rsx_weather& w)
{
    if (!w.no_snow) return;
    s_wait = 3600; take(); { Frame f(ctx); f.call(FLAKES_END); }
}
void tm_sky_snow_frame(ppu_context*, const rsx_weather&)
{
    if (s_wait) take();
    if (!s_worked.empty()) sets();
    for (Near& n : s_near) {
        const uint32_t is = vm_read32(n.entry + 0x1Cu);      /* 0 not there, 3 it is being read, 1 there, 2 on its way out */
        if (is == 0u) { n.done = false; continue; } if (n.done || (is == 3u && !(vm_read32(STREAMS) && vm_read32(vm_read32(STREAMS) + 0x98u)))) continue;
        if (Tex t; tex(vm_read32(n.entry + 4u), t)) {
            const uint32_t size = t.w * t.h * t.block / 16u; if (n.clean.size() == size) { memcpy(mem(t.at), n.clean.data(), size); n.done = true; continue; }
            paint(n.what, t, 1); if (n.what >= PAINTED) n.clean.assign(mem(t.at), mem(t.at) + size);
            if (Tex s; n.what >= PAINTED && tex(vm_read32(n.entry), s)) rsx_live_draw_sky_clean(n.what - PAINTED, t.w, t.h, mem(t.at), size, mem(s.at), bytes(s));
            if (s_large++ < 8u) fprintf(stderr, "[sky] snow off: a larger picture came (%u, %ux%u)\n", n.what, t.w, t.h); } n.done = true;
    }
}
void tm_sky_snow_end(ppu_context*) { s_near.clear(); s_worked.clear(); s_wait = 0; }
