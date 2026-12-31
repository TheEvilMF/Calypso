// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* An assertion in one of the five sound programs ends one packet of sound and not the sound (landing_test.py builds and
 * runs this). The jobs are called as the title's job manager calls them (policy module LS 0x3210: bisle with link 0x3218),
 * through the table in src/gen/spu_workloads.c, with the program's own lifted code:
 *   crt      the program is started with r4 = 1: its start code stops the SPU itself (LS 0x4124)
 *   deep     its assertion function (text, then stopd) three calls deep, stack and registers in use
 *   halt     the program runs into memory without code
 *   refused  the MFC refuses a transfer of the program
 *   finish   no assertion: the program with an empty packet, or the test's own drop (SPU_LANDING_DROP)
 * After every job: back at the link, stack, kept registers, depth, rounding mode and interrupt state as a job leaves them. */
#include "spu_helpers.h"
#include "spu_workload.h"
#include "win32_compat.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t* vm_base; uint32_t ppu_vm_size;
extern int spu_run_with_halt(void (*)(spu_context*), spu_context*); extern void spu_halt(spu_context*);
extern void spu_register_function(uint32_t, void (*)(spu_context*)); extern void spu_begin_image(int);
extern void spu_wrch(spu_context*, uint32_t, u128); extern int (*g_spu_user_event_hook)(spu_context*, uint32_t);

static spu_context* c; static volatile int s_done; static int s_image, s_n; static uint32_t s_assert; static const char* s_what;
static int s_jobs, s_texts, s_bad, s_same;

/* lv2's answer to spu_printf, as lv2_register.c gives it: nobody has bound that port */
static int hook(spu_context* s, uint32_t value)
{
    if (value >> 24 >= 64 || s->ls != s->ls_store || !s->ch_out_mbox.count) return 0;
    spu_channel_read(&s->ch_out_mbox); s_texts++; spu_channel_write(&s->ch_in_mbox, 0x80010016u); return 1;
}
static void put32(uint32_t a, uint32_t v) { for (int i = 0; i < 4; i++) c->ls[(a + i) & SPU_LS_MASK] = (uint8_t)(v >> (24 - 8 * i)); }
static void call(spu_context* x, uint32_t to, uint32_t link)       /* a lifted `brsl $r0, to` */
{
    x->gpr[0] = spu_link(link); int32_t si = x->image_id; uint32_t dr = x->drain_ret_pc; x->drain_ret_pc = link; x->pc = to;
    x->host_depth++; spu_indirect_branch(x); spu_drain_call(x, link); x->host_depth--; x->drain_ret_pc = dr; spu_img_restore(x, si);
}
static void frame(spu_context* x, uint32_t size)                  /* what a function does with the stack at its start */
{
    const uint32_t sp = x->gpr[1]._u32[0]; put32(sp + 16, x->gpr[0]._u32[0]); put32(sp - size, sp); x->gpr[1] = spu_splat_u32(sp - size);
}
static void deep3(spu_context* x)
{
    frame(x, 0x40); for (int i = 80; i < 128; i++) x->gpr[i] = spu_splat_u32(0xDEAD0000u + i);
    _mm_setcsr(_mm_getcsr() ^ 0x6000u); x->int_enable = 1;        /* a region's own rounding; interrupts as the manager left them */
    if (!strcmp(s_what, "refused")) {
        spu_wrch(x, MFC_LSA, spu_splat_u32(0x1102)); spu_wrch(x, MFC_EAH, spu_splat_u32(0)); spu_wrch(x, MFC_EAL, spu_splat_u32(0x10280));
        spu_wrch(x, MFC_Size, spu_splat_u32(384)); spu_wrch(x, MFC_TagID, spu_splat_u32(1)); spu_wrch(x, MFC_Cmd, spu_splat_u32(0x40));
        return;                                                   /* without a pad it goes on */
    }
    if (!strcmp(s_what, "halt")) { x->pc = 0x3A000; SPU_XFER(x, trampoline_fn) = spu_indirect_branch; return; }   /* zeros: `stop 0` */
    x->gpr[3] = spu_splat_u32(0); x->gpr[4] = spu_splat_u32(0x39000); x->gpr[5] = spu_splat_u32(0x39040); x->gpr[6] = spu_splat_u32(538);
    call(x, s_assert, 0x3F120);
}
static void deep2(spu_context* x) { frame(x, 0x60); call(x, 0x3F200, 0x3F110); }
static void deep1(spu_context* x)
{
    static u128 kept[48]; const uint32_t sp = x->gpr[1]._u32[0], lr = x->gpr[0]._u32[0]; memcpy(kept, x->gpr + 80, sizeof kept);
    frame(x, 0x200); call(x, 0x3F180, 0x3F100);
    memcpy(x->gpr + 80, kept, sizeof kept); x->gpr[1]._u32[0] = sp; x->pc = lr; x->int_enable = 0;   /* only without an assertion */
}
static void deep(spu_context* x) { spu_run_landed(x, deep1, "deep"); }

static void manager(spu_context* x)
{
    const int crt = !strcmp(s_what, "crt"), real = crt || !strcmp(s_what, "finish");
    for (int i = 80; i < 128; i++) x->gpr[i] = spu_splat_u32(0x1000u + i);
    x->gpr[1] = spu_splat_u32(0x3F000);
    for (int n = 0; n < s_n; n++) {
        u128 before[128]; const unsigned csr = _mm_getcsr();
        x->gpr[3] = spu_splat_u32(0x38000); x->gpr[4] = spu_splat_u32(crt && n % 3 != 2); x->gpr[5] = spu_splat_u32(real ? 0x4080 : 0x3F300);
        memcpy(before, x->gpr, sizeof before); x->int_enable = 1;
        call(x, x->gpr[5]._u32[0], 0x3218);
        s_jobs++;
        if ((x->pc & SPU_LS_MASK) != 0x3218 || memcmp(before + 80, x->gpr + 80, 48 * 16) || before[1]._u32[0] != x->gpr[1]._u32[0] || x->host_depth ||
            _mm_getcsr() != csr || x->int_enable || x->status != SPU_STATUS_RUNNING || SPU_XFER(x, trampoline_fn) || x->stop_request || x->ch_in_mbox.count) s_bad++;
        s_same += x->gpr[3]._u32[0] == 0;
        if (s_done) return;
    }
    spu_halt(x);
}
static DWORD WINAPI run(void* p) { (void)p; const int h = spu_run_with_halt(manager, c); if (s_jobs < s_n) printf("  the lane ended after %d jobs (halted %d)\n", s_jobs, h); s_done = 1; return 0; }

int main(int n, char** v)
{
    if (n != 6) { printf("landing_test <image 7-11> <its .elf> <assertion function> <what> <jobs>\n"); return 2; }
    setvbuf(stdout, 0, _IONBF, 0);
    s_image = atoi(v[1]); s_assert = (uint32_t)strtoul(v[3], 0, 16); s_what = v[4]; s_n = atoi(v[5]);
    vm_base = VirtualAlloc(0, 1ull << 32, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(vm_base, 1 << 20, MEM_COMMIT, PAGE_READWRITE);
    spu_begin_image(s_image); spu_register_function(0x3F300, deep); spu_register_function(0x3F180, deep2); spu_register_function(0x3F200, deep3); spu_begin_image(41);
    c = _aligned_malloc(sizeof *c, 64); memset(c, 0, sizeof *c); spu_context_init(c, 0); c->status = SPU_STATUS_RUNNING;
    static uint8_t elf[1 << 18]; FILE* f = fopen(v[2], "rb"); const size_t len = f ? fread(elf, 1, sizeof elf, f) : 0; if (f) fclose(f);
    if (len < 0x90) { printf("cannot read %s\n", v[2]); return 2; }
    const uint32_t ph = (uint32_t)elf[0x1E] << 8 | elf[0x1F], size = (uint32_t)elf[ph + 16] << 24 | elf[ph + 17] << 16 | elf[ph + 18] << 8 | elf[ph + 19];
    memcpy(c->ls + 0x4000, elf + 0x80, size); strcpy((char*)c->ls + 0x39000, "a made-up assertion"); strcpy((char*)c->ls + 0x39040, "landing_test.c");
    c->image_id = 41; c->resident_code[0].lsa = 0x4000; c->resident_code[0].size = 0x3C000; c->resident_code[0].image_id = s_image; g_spu_user_event_hook = hook;
    CreateThread(0, 1 << 26, run, 0, 0, 0);
    LARGE_INTEGER a, b, q; QueryPerformanceFrequency(&q); QueryPerformanceCounter(&a);
    for (int i = 0; i < 300 && !s_done; i++) Sleep(10);
    QueryPerformanceCounter(&b);
    printf("RESULT done=%d jobs=%d wrong=%d texts=%d ended=%d pc=%05X us=%.2f\n", s_done, s_jobs, s_bad, s_texts, s_same, (unsigned)c->pc & SPU_LS_MASK, 1e6 * (b.QuadPart - a.QuadPart) / q.QuadPart / (s_jobs ? s_jobs : 1));
    fflush(stdout); fflush(stderr); ExitProcess(0);
}
