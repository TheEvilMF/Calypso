/* Repairs of the game itself that belong to no other file. */
#include "tm_guest.h"

void func_007A4FF4_lifted(ppu_context* ctx);

/* The clock of the films: is the next picture due (1/24 s after the last one)? The game starts the next wait at the moment it woke
 * up, so every late wake-up stays in the film: it fell more and more behind its sound, whose store then ran empty and broke off for
 * 43 ms (11 times in the intro). The wait starts where the picture was due; four or more pictures late, the film stood still and
 * goes on from now. */
void func_007A4FF4(ppu_context* ctx)
{
    const uint32_t film = (uint32_t)ctx->gpr[3];
    const uint64_t last = vm_read64(film + 0x2B0), picture = vm_read64(film + 0x390);   /* ticks of the time base; last = -1: none shown yet */
    func_007A4FF4_lifted(ctx); drain(ctx);
    if (!(uint32_t)ctx->gpr[3] || last == UINT64_MAX) return;
    if (vm_read64(film + 0x2B0) - last < 5 * picture) vm_write64(film + 0x2B0, last + picture);
}

/* TM_OWN_STEREO=1, for comparing by ear: who has never chosen his speakers in the game's options (-1) gets the game's own stereo
 * mix (0) instead of 5.1 folded to stereo by us (cellAudio.c). Asked before the game looks at its option (0x6216B4). */
extern "C" void (*g_audio_out_asked_hook)(void);
static void own_stereo(void) { if (vm_read8(0x011F71E8) == 0xFF) { vm_write8(0x011F71E8, 0); fprintf(stderr, "[sound] the game's own stereo mix (TM_OWN_STEREO)\n"); } }

void tm_polish_install(void)      /* the program is loaded, nothing of it runs yet */
{
    { const char* e = getenv("TM_OWN_STEREO"); if (e && atoi(e)) g_audio_out_asked_hook = own_stereo; }
    /* The ranking server's number for this player, -1 = none. The game writes it when he signs in or leaves the network; until then it
     * is 0, which counts as signed in: after every won event it sent his score to nobody and opened a box about the error. */
    vm_write32(0x011F4128, 0xFFFFFFFF);
}
