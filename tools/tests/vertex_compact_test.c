// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The compact vertex fetch against an older version of itself: every output bit, random draws, then a timing of the
 * draws Twisted Metal's particles are made of. Build: tools\tests\vertex_compact_test.bat <old rsx_vertex_compact.c> */
#define rsx_vertex_decode_element o_decode_element
#define rsx_vertex_layout_plan_init o_layout_plan_init
#define rsx_vertex_fetch_default o_fetch_default
#define rsx_vertex_fetch_plan_init o_fetch_plan_init
#define rsx_vertex_inline_layout o_inline_layout
#define rsx_vertex_fetch_plan_set_inline o_fetch_plan_set_inline
#define rsx_vertex_fetch_plan_prepare o_fetch_plan_prepare
#define rsx_vertex_fetch_one o_fetch_one
#define rsx_vertex_fetch_many o_fetch_many
#define rsx_vertex_remap_build o_remap_build
#define rsx_vertex_remap_index o_remap_index
#define rsx_vertex_remap_destroy o_remap_destroy
#define rsx_vertex_topology_plan o_topology_plan
#include OLD_C
#undef rsx_vertex_decode_element
#undef rsx_vertex_layout_plan_init
#undef rsx_vertex_fetch_default
#undef rsx_vertex_fetch_plan_init
#undef rsx_vertex_inline_layout
#undef rsx_vertex_fetch_plan_set_inline
#undef rsx_vertex_fetch_plan_prepare
#undef rsx_vertex_fetch_one
#undef rsx_vertex_fetch_many
#undef rsx_vertex_remap_build
#undef rsx_vertex_remap_index
#undef rsx_vertex_remap_destroy
#undef rsx_vertex_topology_plan
#undef RSX_FETCH_LOOP
int rsx_vertex_fetch_many(const rsx_vertex_fetch_plan*, const rsx_vertex_ref*, u32, u8*);
void rsx_vertex_fetch_plan_prepare(rsx_vertex_fetch_plan*, const rsx_vertex_ref*, u32);
int rsx_vertex_remap_build(rsx_vertex_remap*, rsx_vertex_ref*, u32, u32*);
#include <stdio.h>
#include <windows.h>
static u32 rs = 12345;
static u32 rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
#define MEM (8u << 20)
static u8* mem;
static const u8* gp(void* u, u32 loc, u32 off, u32 n) { (void)u; (void)loc; return (u64)off + n <= MEM ? mem + off : NULL; }
static double now(void) { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return (double)t.QuadPart * 1e3 / (double)f.QuadPart; }
static void plan_of(rsx_vertex_fetch_plan* p, u32 natt, u32 freq_kind)
{
    memset(p, 0, sizeof *p);
    u32 mask = 0; for (u32 k = 0; k < natt; k++) mask |= 1u << (rnd() % 16u);
    o_layout_plan_init(&p->layout, mask | 1u);
    p->guest_ptr = gp; p->divider_mask = rnd() & 0xFFFFu;
    for (u32 a = 0; a < 16; a++) {
        rsx_vertex_fetch_attr* f = &p->attr[a];
        f->desc.type = rnd() % 9u; f->desc.size = rnd() % 5u;           /* 0 and 8: absent / no such type */
        if (f->desc.type >= 1 && f->desc.type <= 7) f->elem_size = rsx_vertex_attrib_size(f->desc.type, f->desc.size);
        f->stride = rnd() % 3u ? f->elem_size + rnd() % 40u : f->elem_size;
        f->desc.offset = rnd() % (MEM / 2u); if (rnd() % 40u == 0) f->desc.offset = MEM - rnd() % 4096u;
        static const u32 fr[] = { 0, 1, 2, 3, 4, 4, 4, 6, 63, 64, 65, 100, 1000 };
        f->desc.frequency = freq_kind == 0 ? 0 : fr[rnd() % 13u];
        for (u32 c = 0; c < 4; c++) f->default_value[c] = (float)(rnd() % 100u) / 7.0f;
    }
}
int main(void)
{
    mem = (u8*)VirtualAlloc(NULL, MEM + 4096u, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(mem, MEM, MEM_COMMIT, PAGE_READWRITE); /* reading past the end faults */
    for (u32 i = 0; i < MEM / 4u; i++) ((u32*)mem)[i] = rnd();
    static rsx_vertex_ref r0[70000], r1[70000], r2[70000]; static u8 idx[300000];
    u8* a = (u8*)malloc(70000u * 256u), *b = (u8*)malloc(70000u * 256u);
    static rsx_vertex_remap m0, m1; static rsx_vertex_fetch_plan p, q;
    unsigned long long runs = 0, bad = 0, verts = 0, failed = 0;
    for (u32 it = 0; it < 400000u; it++) {
        const u32 kind = rnd() % 6u; u32 n = 1u + rnd() % (rnd() % 50u ? 90u : 3000u), base = rnd() % 4u ? 0u : rnd() % 5000u, v0 = rnd() % 6000u;
        if (rnd() % 200u == 0) v0 = 0xFFFFFu - rnd() % 200u;
        if (rnd() % 400u == 0) v0 = 0xFFFFFFFFu - rnd() % 200u;
        for (u32 i = 0; i < n; i++) { r0[i].base_index = base; r0[i].vertex_id = kind < 3 ? v0 + i : kind == 3 ? v0 + rnd() % (n / 2u + 1u) : kind == 4 ? rnd() % 9000u : v0 + i / 2u; }
        if (rnd() % 50u == 0) r0[rnd() % n].base_index++;
        if (rnd() % 50u == 0) r0[rnd() % n].vertex_id = rnd() % 9000u;
        /* the index reader */
        const int w32 = rnd() & 1, ron = rnd() & 1; const u32 rv = rnd() % 3u ? 0xFFFFu : rnd() % 9000u;
        for (u32 i = 0; i < n; i++) { const u32 v = r0[i].vertex_id; if (w32) { idx[i * 4] = v >> 24; idx[i * 4 + 1] = v >> 16; idx[i * 4 + 2] = v >> 8; idx[i * 4 + 3] = v; } else { idx[i * 2] = v >> 8; idx[i * 2 + 1] = v; } }
        const u32 got = rsx_vertex_refs_indices(r1, idx, w32, n, base, ron, rv); u32 want = 0;
        for (; want < n; want++) { const u32 v = w32 ? r0[want].vertex_id : r0[want].vertex_id & 0xFFFFu; if (ron && v == rv) break; if (want < got && (r1[want].vertex_id != v || r1[want].base_index != base)) break; }
        if (want != got) { bad++; if (bad < 10) printf("indices: %u instead of %u\n", got, want); }
        memcpy(r1, r0, n * sizeof *r0); memcpy(r2, r0, n * sizeof *r0);
        u32 u0 = 0, u1 = 0; const int k0 = o_remap_build(&m0, r1, n, &u0), k1 = rsx_vertex_remap_build(&m1, r2, n, &u1);
        if (k0 != k1 || u0 != u1 || memcmp(r1, r2, u0 * sizeof *r1) || memcmp(m0.occurrence_to_unique, m1.occurrence_to_unique, n * 4u)) { bad++; if (bad < 10) printf("remap differs (kind %u, %u refs)\n", kind, n); }
        if (rnd() & 1) { memcpy(r0, r1, u0 * sizeof *r0); n = u0; }
        plan_of(&p, 1u + rnd() % 8u, rnd() % 3u); q = p;
        o_fetch_plan_prepare(&p, r0, n); rsx_vertex_fetch_plan_prepare(&q, r0, n);
        if (memcmp(&p, &q, sizeof p)) { bad++; if (bad < 10) printf("plan differs (kind %u, %u refs, first %u)\n", kind, n, r0[0].vertex_id); q = p; }
        const size_t bytes = (size_t)n * p.layout.stride; memset(a, 0xCD, bytes + 64u); memset(b, 0xCD, bytes + 64u);
        const int o0 = o_fetch_many(&p, r0, n, a), o1 = rsx_vertex_fetch_many(&q, r0, n, b);
        if (o0 != o1 || (o0 && memcmp(a, b, bytes + 64u))) { bad++; if (bad < 10) printf("vertices differ (kind %u, %u refs, first %u, results %d %d)\n", kind, n, r0[0].vertex_id, o0, o1); }
        runs++; verts += n; failed += !o0;
    }
    printf("%llu random draws, %llu vertices (%llu cannot be fetched, in both): %llu differences\n", runs, verts, failed, bad);
    /* particle quads: position corners by a table of 4, four values by one element for 4 vertices, one ordinary stream */
    for (int kind = 0; kind < 3; kind++) {
        rs = 777; plan_of(&p, 1, 1); o_layout_plan_init(&p.layout, 0x3F); p.divider_mask = 1;
        for (u32 at = 0; at < 6; at++) { rsx_vertex_fetch_attr* f = &p.attr[at]; f->desc.type = at == 0 ? RSX_VTX_TYPE_SINT16 : at == 1 ? RSX_VTX_TYPE_UNORM8 : at == 5 ? RSX_VTX_TYPE_FLOAT : RSX_VTX_TYPE_HALF; f->desc.size = 4;
            f->elem_size = rsx_vertex_attrib_size(f->desc.type, 4); f->stride = kind == 0 ? 32 : 32; f->desc.offset = 0x10000u * at; f->desc.frequency = kind == 0 ? 4 : 0; }
        const u32 n = 600, nq = 180;
        double t[2] = { 1e9, 1e9 };
        for (int rep = 0; rep < 40; rep++) for (int w = 0; w < 2; w++) {
            const double s = now();
            for (u32 d = 0; d < nq; d++) {
                u32 un = n;
                if (kind == 2) { for (u32 i = 0; i < n; i++) { const u32 v = i / 6u * 4u + "\0\1\2\2\3\0"[i % 6u]; idx[i * 2] = v >> 8; idx[i * 2 + 1] = v; } }
                if (w) { if (kind == 2) rsx_vertex_refs_indices(r1, idx, 0, n, 0, 1, 0xFFFF); else rsx_vertex_refs_run(r1, 0, n, 0);
                         if (kind == 2) rsx_vertex_remap_build(&m1, r1, n, &un); rsx_vertex_fetch_plan_prepare(&p, r1, un); rsx_vertex_fetch_many(&p, r1, un, b); }
                else   { for (u32 i = 0; i < n; i++) { r1[i].vertex_id = kind == 2 ? (u32)(idx[i * 2] << 8 | idx[i * 2 + 1]) : i; r1[i].base_index = 0; }
                         if (kind == 2) o_remap_build(&m0, r1, n, &un); o_fetch_plan_prepare(&p, r1, un); o_fetch_many(&p, r1, un, a); }
            }
            const double e = now() - s; if (e < t[w]) t[w] = e;
        }
        printf("%s, %u draws of %u: %.3f ms before, %.3f ms now\n", kind == 0 ? "particle quads (dividers)" : kind == 1 ? "plain runs" : "indexed lists", nq, n, t[0], t[1]);
    }
    return bad != 0;
}
