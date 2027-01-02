// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ELECTRIC CAGE online: what it is called. On the wire it is a DEATH MATCH with one bit (tm_cage.h), so the title says DEATH MATCH everywhere by itself. BCUS98106 1.06.
 * Its texts have numbers, and the same number is asked for on pages that mean something else (all types in a row of settings): so it is decided by the place that asks. */
#include <atomic>
#include "ppu_recomp.h"
#include "tm_cage.h"
#include "tm_cage_page.h"

uint32_t tm_cage_word(int which)
{
    static std::atomic<uint32_t> at[TM_CAGE_TEXTS];
    static const char16_t* const say[TM_CAGE_TEXTS] = { u"ELECTRIC CAGE", u"BEGIN\nELECTRIC CAGE!",
        u"Game Type: Electric Cage: Every driver for himself, inside an electric wall that moves through the map. Outside of it you have 30 seconds to get back in before you lose health." };
    uint32_t a = at[which].load(std::memory_order_acquire); if (!a) at[which].store(a = tm_text_own(say[which]), std::memory_order_release); return a;
}
uint32_t tm_cage_text(uint32_t from, uint32_t id)
{
    const int w = from == 0x0043A0C4u && id == 0x102u /* the head of the page GAME ROOM */ ? TM_CAGE_NAME : from == 0x0045C780u && id == 0x103u /* the settings in the menu of a match */ ? TM_CAGE_NAME : from == 0x0028C444u && id == 0x27Au /* the first words of a match */ ? TM_CAGE_BEGIN : -1;
    return w >= 0 && tm_cage_on() ? tm_cage_word(w) : 0;
}
bool tm_cage_game(uint32_t entry) { return !vm_read32(entry + 0x30u) /* DEATH MATCH */ && vm_read8(entry + 0x40u) & 8u; }
