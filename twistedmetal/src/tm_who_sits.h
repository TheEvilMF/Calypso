// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* Message 0x14 (who sits on a place): the session master tells it of each computer driver when somebody comes in, with seat FF, and the title writes the SENDER down as the place's player. Where the host is another PC than the session
 * master, he had 15 people more from then on: 17 of 18 in the list, no place free, the bots without a side. A place of the computer has no player, as on every PC where both are one.
 * The word can be late: whoever comes in may have got the place of that very bot already. His place is his: taken for a bot's, the host's next word (message 05) hooked him up a second time, his record was made anew from the empty
 * one, and he drove on no side, everybody an enemy, until the end of the match (12-30, three PCs). So where a person sits nothing is changed by it. Who has left is taken off his place by the title and by message 05, not by this one. */
inline void tm_who_sits(ppu_context* ctx, void (*title)(ppu_context*))
{
    constexpr uint32_t READS_AT = 0x6354Cu, LENGTH = 0x34u; const uint32_t net = (uint32_t)ctx->gpr[3], at = vm_read32(net + READS_AT), i = vm_read8(at + 2u) >> 3; const bool bot = vm_read8(at + 1u) == 0xFFu && i < TM_DRIVERS;
    if (bot && (int8_t)vm_read8(TM_AT_OWNER + i) >= 0) {
        static int said; if (said < 16) { said++; fprintf(stderr, "[bots] place %u: called a bot's too late, a person is there\n", i); fflush(stderr); }
        vm_write32(net + READS_AT, at + LENGTH); return; }
    title(ctx); if (bot) { drain(ctx); vm_write8(TM_AT_OWNER + i, 0xFF); }
}
