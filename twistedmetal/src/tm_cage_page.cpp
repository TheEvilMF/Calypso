// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ELECTRIC CAGE online: the type in the room's settings. BCUS98106 1.06.
 * The rows GAME TYPE (SETTINGS) and INITIAL GAME TYPE (CREATE GAME) have eight values each, and the eighth, COOPERATIVE STORY, has always been locked: that is ours. The title knows only 0 to 6 there, so while it looks at the rows
 * the value is 0, DEATH MATCH, which is what the type is on the wire (tm_cage_page_as_dm .. _back). Only the whole maps with areas can be chosen with it (tm_cage_map), and MAP VARIATION is not there. */
#include <cstdio>
#include "ppu_recomp.h"
#include "tm_guest.h"
#include "tm_cage.h"
#include "tm_cage_page.h"

namespace {
constexpr uint32_t MODE = 0x016519D5u, MAP = 0x016519D7u, VARIATION = 0x01651A0Eu, TELL = 0x01653B7Cu /* 1: the host tells the room again */;
constexpr uint32_t LIST = 0x23Cu /* the rows of SETTINGS */, KIND = 0x370u /* 0: not for points */, FIRST_TYPE = 0x380u, TYPE = 0x488u, MAPS = 0x528u, VARIATIONS = 0x530u /* choosers */, FIRST_TEXT = 0xE84u, TYPE_TEXT = 0xF4Cu /* what the lines of the picture say, 4 bytes each */, HEAD_TYPE = 0x1F14u, MAP_SEEN = 0x1F78u;
constexpr int CAGE = 7, VARIATION_ROW = 0x15, FIRST_MAP = 4 /* METRO SQUARE */; constexpr uint16_t LOCKED = 4;

uint32_t s_page; bool s_as_dm, s_rows /* the maps are ours at the moment */; uint32_t s_locked /* the maps the title had locked itself */;
struct { int map = -1, variation = 0; bool put = false; } s_before;      /* what the rows said when GAME TYPE was turned to ELECTRIC CAGE: they say it again when it is turned on without APPLY */

uint32_t box(uint32_t at) { return vm_read32(s_page + at); }
int value(uint32_t b) { return b ? (int8_t)vm_read8(b + 0x30u) : -1; }
uint32_t many(uint32_t b) { return vm_read8(b + 0x20u); }
uint32_t item(uint32_t b, uint32_t i) { return b && i < many(b) ? vm_read32(vm_read32(b + 0x1Cu) + 4u * i) : 0; }
void lock(uint32_t it, bool on) { if (!it) return; const uint16_t v = vm_read16(it + 2u), w = on ? v | LOCKED : v & ~LOCKED; if (v != w) vm_write16(it + 2u, w); }
bool locked(uint32_t it) { return !it || vm_read16(it + 2u) & LOCKED; }
void choose(Frame& f, uint32_t b, int v) { if (b && value(b) != v) f.call(0x005F1DB8u, b, (uint32_t)v); }
void name(uint32_t b, uint32_t line) { const uint32_t it = item(b, CAGE); if (!it) return; vm_write32(it + 0x24u, tm_cage_word(TM_CAGE_NAME)); vm_write32(it + 0x1Cu, 0); vm_write16(it + 0x20u, 0xFFFF); vm_write32(s_page + line, tm_cage_word(TM_CAGE_NAME)); lock(it, false); }
void whole_map(Frame& f) { if (!tm_cage_map((uint32_t)value(box(MAPS)))) choose(f, box(MAPS), FIRST_MAP); choose(f, box(VARIATIONS), 0); }
void rows(bool cage)      /* the maps to choose from */
{
    const uint32_t m = box(MAPS); if (!m) return;
    if (cage != s_rows) { s_rows = cage; if (cage) { s_locked = 0; for (uint32_t i = 0; i < many(m); i++) s_locked |= (uint32_t)locked(item(m, i)) << i; } for (uint32_t i = 0; i < many(m); i++) lock(item(m, i), s_locked >> i & 1u || (cage && !tm_cage_map(i)));
        if (!cage) lock(vm_read32(s_page + LIST) ? item(vm_read32(s_page + LIST), VARIATION_ROW) : 0, value(box(TYPE)) == 6 /* NUKE has none */); }
    if (cage) lock(item(vm_read32(s_page + LIST), VARIATION_ROW), true);      /* the title shows the row again with each map */
}
void turned_to_it() { s_before.map = value(box(MAPS)); s_before.variation = value(box(VARIATIONS)); s_before.put = false; }
void turned_away(Frame& f) { if (s_before.map < 0) return; choose(f, box(MAPS), s_before.map); s_before.put = true; }
void variation_back(Frame& f)      /* with another map the title begins its list of parts anew, once a frame: the part comes behind that */
{
    const int map = value(box(MAPS)); if (!s_before.put || (map == s_before.map && (int)vm_read32(s_page + MAP_SEEN) != map)) return;
    if (map == s_before.map && s_before.variation >= 0 && value(box(TYPE)) != 6 /* NUKE has none */ && !locked(item(box(VARIATIONS), (uint32_t)s_before.variation))) choose(f, box(VARIATIONS), s_before.variation); s_before = {};
}
}   // namespace

void tm_cage_page_built(uint32_t page) { s_before = {}; s_page = page; s_as_dm = s_rows = false; s_locked = 0; name(box(FIRST_TYPE), FIRST_TEXT + 4u * CAGE); name(box(TYPE), TYPE_TEXT + 4u * CAGE); }
bool tm_cage_page_chosen(uint32_t page) { return page && page == s_page && (s_as_dm || value(box(TYPE)) == CAGE); }
void tm_cage_page_as_dm(uint32_t page) { if (page != s_page || value(box(TYPE)) != CAGE) return; vm_write8(box(TYPE) + 0x30u, 0); s_as_dm = true; }
void tm_cage_page_back(ppu_context* ctx, uint32_t page)      /* The buttons are asked while the row says 0: who turned it turned DEATH MATCH, to 1 or to 7, and meant what lies beside ELECTRIC CAGE: DEATH MATCH and NUKE. */
{
    if (page != s_page || !s_page) return;
    if (s_as_dm) { s_as_dm = false; const uint32_t b = box(TYPE); const int v = value(b); if (!v) vm_write8(b + 0x30u, CAGE); else if (v == 1 || v == CAGE) { Frame f(ctx); choose(f, b, v == 1 ? 0 : CAGE - 1); } }
    const bool cage = value(box(TYPE)) == CAGE, was = s_rows; if (cage && !was) turned_to_it(); rows(cage); if (cage || !(was || s_before.put)) return; Frame f(ctx); if (was) turned_away(f); variation_back(f);
}
void tm_cage_page_before(ppu_context* ctx, uint32_t page) { tm_cage_page_back(ctx, page); if (!tm_cage_page_chosen(page)) return; Frame f(ctx); whole_map(f); }

void tm_cage_page_filled(ppu_context* ctx, uint32_t page, uint32_t from)
{
    if (page != s_page || !s_page) return;
    const bool makes = from == 0x0043C3F8u || from == 0x0043C4D8u;      /* 0043C364: CREATE GAME, a type was chosen there; the room's settings are those of the type now */
    if (makes) { const bool cage = from == 0x0043C3F8u && value(box(FIRST_TYPE)) == CAGE; tm_cage_set(cage); if (cage) { if (!tm_cage_map(vm_read8(MAP))) vm_write8(MAP, FIRST_MAP); vm_write8(VARIATION, 0); } fprintf(stderr, "[cage] CREATE GAME: %s\n", cage ? "ELECTRIC CAGE" : "another type"); fflush(stderr); }
    s_as_dm = false; s_before = {}; const bool cage = tm_cage_on() && !vm_read8(MODE); Frame f(ctx); if (cage) { f.call(0x005F1DB8u, box(TYPE), (uint32_t)CAGE); choose(f, box(MAPS), vm_read8(MAP)); whole_map(f); vm_write32(page + MAP_SEEN, (uint32_t)value(box(MAPS))); } rows(cage);
}
void tm_cage_page_taken(ppu_context* ctx, uint32_t page, bool cage)
{
    if (page != s_page) return;
    tm_cage_set(cage); if (cage) vm_write8(VARIATION, 0); vm_write8(TELL, 1); tm_cage_page_back(ctx, page); s_before = {};      /* it is the room's now */
    fprintf(stderr, "[cage] the host chose %s, map %u\n", cage ? "ELECTRIC CAGE" : "another type", vm_read8(MAP)); fflush(stderr);
}
void tm_cage_page_head(uint32_t page) { static uint32_t of; static bool was; const bool is = tm_cage_on() && !vm_read8(MODE); if (page == of && is == was) return; of = page; was = is; vm_write32(page + HEAD_TYPE, ~0u); }
void tm_cage_page_host()
{
    if (!tm_cage_on()) return;
    if (vm_read8(MODE) || !tm_cage_map(vm_read8(MAP))) { fprintf(stderr, "[cage] type %u, map %u: no cage\n", vm_read8(MODE), vm_read8(MAP)); fflush(stderr); tm_cage_set(false); vm_write8(TELL, 1); }
    else if (vm_read8(VARIATION)) { vm_write8(VARIATION, 0); vm_write8(TELL, 1); }
}
