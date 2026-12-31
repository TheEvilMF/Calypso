// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The title's words at the end of a match of two sides are said to a driver: YOUR TEAM WINS! (2 to 0), OPPOSING TEAM WINS!, over the last picture (0x00472130), in the room (0x00443E1C) and on the page RESULTS (0x004B5990).
 * Who watches has no side. He reads which team has won, under the names the board gives them, over the last picture in that team's colour. It is the side with more points: the title compares the same two numbers.
 * DEATHMATCH, LAST MAN STANDING and HUNTED need nothing: there the title names the winner ("Kane won the game!"), which one who watches never is, and a tie is "Tie Game!" for everybody.
 */
#include "tm_newcars.h"
#include "tm_watch.h"
#include "tm_watch_in.h"
using namespace tm_watch_in;
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
namespace {
constexpr uint32_t OURS = 45000u /* + 2 * kind + side; the title's own numbers end at 0x4B00, tm_newcars.h's at 42280 */, END_COLOUR = 0x1A0u /* of the page with the last words, RGBA; set by the title right before it asks for the words */, COLOUR[2] = { 0xFF3232FFu /* the title's own red */, 0x5AB4F0FFu };
void (*s_end)(ppu_context*); uint32_t s_page;      /* that page, while it is drawn for one who watches */
void end_words(ppu_context* ctx) { s_page = tm_watching() ? (uint32_t)ctx->gpr[3] : 0; s_end(ctx); drain(ctx); s_page = 0; }
}   // namespace

uint32_t tm_watch_words(uint32_t id)
{
    uint32_t kind; switch (id) {
        case 0x4A53u: case 0x4A54u: case 0x515u: kind = 0; break;      /* YOUR TEAM WINS!   OPPOSING TEAM WINS   OPPONENTS WIN! */
        case 0x4A50u: case 0x4A52u: kind = 1; break;                   /* the same with (%d to %d): the winner's number first, always */
        case 0x4A4Fu: case 0x4A51u: kind = 2; break;                   /* .. and the mercy rule. YOUR TEAM LOSES! has the winner's first, too */
        default: return id; }
    if (!tm_watching()) return id; const int32_t one = (int32_t)vm_read32(SIDES), two = (int32_t)vm_read32(SIDES + 0x54u); if (one == two) return id; const uint32_t side = two > one;
    static const bool there = [] { static const char16_t* const w[6] = { u"TEAM 1 WINS!", u"TEAM 2 WINS!", u"TEAM 1 WINS! (%d to %d)", u"TEAM 2 WINS! (%d to %d)", u"TEAM 1 WINS! (%d to %d) Mercy Rule.", u"TEAM 2 WINS! (%d to %d) Mercy Rule." }; for (uint32_t i = 0; i < 6; i++) tm_text_add("trans", OURS + i, w[i]); return true; }(); (void)there;
    if (s_page) vm_write32(s_page + END_COLOUR, COLOUR[side]);
    const uint32_t ours = OURS + 2 * kind + side; static uint32_t said; if (said != ours) { said = ours; fprintf(stderr, "[watch] the end: team %u wins, %d to %d\n", side + 1, side ? two : one, side ? one : two); fflush(stderr); }
    return ours;
}
void tm_watch_words_hook(void) { s_end = (void (*)(ppu_context*))ppu_lookup_function(0x00472D50u); if (s_end) ppu_register_function(0x00472D50u, end_words); }      /* called through its class only */
