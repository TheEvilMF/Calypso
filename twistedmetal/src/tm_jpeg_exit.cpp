/*
 * The emergency exit of the menu films' JPEG reader. BCUS98106 1.06.
 *
 * The library (libjpeg inside Scaleform) leaves a picture it cannot read with longjmp: its error exit 890600 calls 9863A8, and one of ten functions, each of
 * the form `if (setjmp(buffer)) { clean up; return 0; } work; return 1;`, goes on at its setjmp (986284). The lifted game has a stack on this PC beside its
 * own, and translated as ordinary functions the two lead nowhere: the exit RETURNED to the library, which took that for "goes on" and read behind its
 * tables. So each of the ten gets a landing here. After a jump its registers are put back and it runs once more with a setjmp that answers 1: the game's
 * own clean-up, and the picture stays empty. What a landing leaves behind (C33E84 makes its reader a second time): some KB for each damaged picture.
 *
 * Found by comparison with Simon SAR's port, which makes a real setjmp of the pair (our notes, exact-4). TM_JPEG_EXIT=0: as lifted.
 */
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "ppu_recomp.h"

void func_00986284_lifted(ppu_context* ctx); void func_009863A8_lifted(ppu_context* ctx);

namespace {
struct Landing {
    jmp_buf back;                       /* first: aligned as the system wants it */
    ppu_context regs;                   /* as the function was called */
    Landing* up;
    bool set;                           /* its setjmp has run: somebody may land here */
    bool again;                         /* it runs for the second time: the next setjmp answers 1 */
};
thread_local Landing* s_top;
int s_seen;

bool on() { static const bool v = [] { const char* e = getenv("TM_JPEG_EXIT"); return !e || atoi(e) != 0; }(); return v; }

void put_back(ppu_context* ctx, const ppu_context& was)       /* the registers; what belongs to the thread stays */
{
    memcpy(ctx->gpr, was.gpr, sizeof was.gpr); memcpy(ctx->fpr, was.fpr, sizeof was.fpr); memcpy(ctx->vr, was.vr, sizeof was.vr);
    ctx->cr = was.cr; ctx->lr = was.lr; ctx->ctr = was.ctr; ctx->xer = was.xer; ctx->fpscr = was.fpscr; ctx->vrsave = was.vrsave;
}

void run(ppu_context* ctx, void (*lifted)(ppu_context*))
{
    if (!on()) { lifted(ctx); return; }
    Landing l; l.regs = *ctx; l.up = s_top; l.set = l.again = false;
    s_top = &l;
    if (setjmp(l.back) == 0) lifted(ctx);
    else {
        put_back(ctx, l.regs);
        l.set = false; l.again = true;  /* whatever jumps from the clean-up itself goes to the landing above */
        lifted(ctx);
    }
    s_top = l.up;
}
}

void func_00986284(ppu_context* ctx)    /* setjmp(buffer) */
{
    Landing* const l = s_top;
    func_00986284_lifted(ctx);
    if (!l) return;
    if (l->again) { l->again = false; ctx->gpr[3] = 1; }
    else l->set = true;
}

void func_009863A8(ppu_context* ctx)    /* longjmp(buffer, value) */
{
    Landing* l = s_top;
    while (l && !l->set) l = l->up;
    if (!l) {
        static int said; if (said++ < 4) fprintf(stderr, "[jpeg] the library gave up on a picture, and nobody waits for it\n");
        func_009863A8_lifted(ctx); return;
    }
    if (s_seen++ < 16) fprintf(stderr, "[jpeg] a picture of a menu film is damaged and stays empty (%d so far)\n", s_seen);
    s_top = l;
    longjmp(l->back, 1);
}

#define LANDING(a) void func_##a##_lifted(ppu_context* ctx); void func_##a(ppu_context* ctx) { run(ctx, func_##a##_lifted); }
LANDING(0089058C)
LANDING(00890688)
LANDING(00C331A8)
LANDING(00C3324C)
LANDING(00C332EC)
LANDING(00C33398)
LANDING(00C33444)
LANDING(00C33E84)
LANDING(00C34018)
LANDING(00C34138)
