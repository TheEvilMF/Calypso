// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The geometry job's triangle sorter, written for this processor.
 *
 * Every visible model goes through one SPU job (binary 0x00D6AD00, lifted as job_36DBDE8DC251D8C4). For each piece
 * of a model it moves the vertices to the screen, throws away the triangles that cannot be seen (facing away, off
 * the screen, between two pixels) and writes the remaining index list and its draw commands. In a busy view that
 * was 60 to 86 ms of processor time per frame, nearly all of it in one function, 0xB240: vertices one at a time in
 * 128-bit steps, because that is what an SPU has. This is that function with 256-bit steps, reading the model where
 * it is instead of copying it into the SPU's local store first.
 *
 * What it takes over, exactly (the lifted code's addresses, all in the job's local store):
 *   0xFFD0 vertices (guest address)  0xFFE0 how many  0xFFF0 bytes from one to the next
 *   0x10000 nonzero: three 16-bit integers a vertex, zero: three floats
 *   0x10010 index list (guest address)  0x10020 how many indices
 *   0xFF90 0xFFA0 0xFFB0 0xFFC0 the matrix, a row per input coordinate and the translation
 *   0x10030 nonzero: both sides are visible   0x10040 +1 or -1: which way round the front is
 *   0xFB20 0xFB30 from -1..1 to pixels        0xFC30 how far to move between a model's two shapes (12-byte integers)
 * and the job's own helpers, still lifted: 0x7928 writes a piece's drawing state before its first triangles,
 * 0x24A0 reserves room in the frame's output ring, 0xFAB0 is the command list {start, end, next, when full}.
 *
 * The original asks "does this triangle cover a pixel" for the PS3's 1280x704. Drawn at twice that, small triangles
 * it threw away are visible, so the question is asked here for the pixels that are drawn (tm_edge_grid.h).
 *
 * TM_EDGE_NATIVE: 0 the lifted code, 1 this, 2 both, compared (the lifted result is used), 3 no sorting at all: the
 * graphics card gets the model's own index list. Unset: bits 8 and 9 of the renderer's optimization mask.
 */
#include "spu_region.h"
#include "spu_dma.h"
#include "tm_edge_grid.h"
#include <immintrin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void job_36DBDE8DC251D8C4_spu_func_00007928(spu_context* ctx);
void job_36DBDE8DC251D8C4_spu_func_000024A0(spu_context* ctx);
extern volatile uint32_t g_ld_opt_mask;
extern volatile int g_ups_edge_q, g_ups_edge_phases;      /* rsx_upscale.h */
extern int rsx_live_draw_across(void);                    /* rsx_live_draw.h */
extern unsigned long long ps3_ms_now(void);

enum { FLUSH_INDICES = 4608, VERTS_MAX = 65536 };

typedef struct edge_in {
    uint32_t pos_ea, nverts, stride, shorts, idx_ea, nidx, two_sided;
    __m128 mx, my, mz, mw;
    float sign, morph;
    float sx, sy, ox, oy;          /* -1..1 to pixels */
} edge_in;

static _Thread_local float* t_verts;            /* x, y, z, w of each vertex, divided by |w| */
static _Thread_local uint8_t* t_out;            /* the indices kept so far, as the graphics chip reads them */
static _Thread_local uint8_t* t_keep;           /* mode 2: one byte a triangle */
static _Thread_local uint32_t t_keep_n, t_cmd0, t_cmdbuf0;
static _Thread_local edge_in t_in;

static volatile long long s_tris, s_kept, s_calls, s_cmp, s_extra, s_missing, s_skipped;

static inline uint32_t ls_u32(const uint8_t* ls, uint32_t a) { uint32_t v; memcpy(&v, ls + (a & 0x3FFFFu), 4); return _byteswap_ulong(v); }
static inline void ls_put32(uint8_t* ls, uint32_t a, uint32_t v) { v = _byteswap_ulong(v); memcpy(ls + (a & 0x3FFFFu), &v, 4); }
static inline float ls_f32(const uint8_t* ls, uint32_t a) { const uint32_t v = ls_u32(ls, a); float f; memcpy(&f, &v, 4); return f; }
static inline __m128 ls_vec(const uint8_t* ls, uint32_t a)
{
    const __m128i sw = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
    return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(ls + a)), sw));
}

static int edge_mode(void)
{
    static int s_env = -2;
    int e = __atomic_load_n(&s_env, __ATOMIC_RELAXED);
    if (e == -2) { const char* v = getenv("TM_EDGE_NATIVE"); e = v && *v ? atoi(v) : -1; __atomic_store_n(&s_env, e, __ATOMIC_RELAXED); }
    if (e >= 0) return e;
    return (g_ld_opt_mask & 0x200u) ? 3 : (g_ld_opt_mask & 0x100u) ? 1 : 0;
}

static edge_grid edge_cells(const edge_in* in)
{
    static int s_env = 0;                                   /* the renderer's two settings, read as it reads them: quarters, whole times << 8 */
    int e = __atomic_load_n(&s_env, __ATOMIC_RELAXED);
    if (!e) {
        const char* a = getenv("LD_SCALE"); const char* b = getenv("LD_SHADOW_SCALE"); const double v = a ? atof(a) : 1.0; const int w = b ? atoi(b) : 1;
        e = (v >= 0.5 && v <= 6.0 ? (int)(v * 4.0 + 0.5) : 4) | (w >= 1 && w <= 4 ? w : 1) << 8;
        __atomic_store_n(&s_env, e, __ATOMIC_RELAXED);
    }
    const int q = g_ups_edge_q & 0xFF;
    return edge_grid_of(in->sx, in->sy, in->ox, in->oy, (float)(q ? q : e & 0xFF) * 0.25f, (float)rsx_live_draw_across() / 1280.0f, (float)(e >> 8), g_ups_edge_phases);
}

/* ---- vertices to the screen ---- */
typedef struct xf { __m256 x, y, z, w, sign, tiny, k0, k1; __m256i sel, sel2; int kind; } xf;   /* kind 0 floats, 1 shorts, 2 shorts, two shapes */

static inline __m256 xf_two(const xf* f, const uint8_t* a, const uint8_t* b)
{
    const __m256i raw = _mm256_inserti128_si256(_mm256_castsi128_si256(_mm_loadu_si128((const __m128i*)a)), _mm_loadu_si128((const __m128i*)b), 1);
    __m256 v;
    if (f->kind == 0) v = _mm256_castsi256_ps(_mm256_shuffle_epi8(raw, f->sel));
    else {
        v = _mm256_cvtepi32_ps(_mm256_srai_epi32(_mm256_shuffle_epi8(raw, f->sel), 16));
        if (f->kind == 2) {
            const __m256 q = _mm256_cvtepi32_ps(_mm256_srai_epi32(_mm256_shuffle_epi8(raw, f->sel2), 16));
            v = _mm256_fmadd_ps(v, f->k0, _mm256_mul_ps(q, f->k1));
        }
    }
    __m256 r = _mm256_fmadd_ps(_mm256_permute_ps(v, 0x00), f->x, f->w);
    r = _mm256_fmadd_ps(_mm256_permute_ps(v, 0x55), f->y, r);
    r = _mm256_fmadd_ps(_mm256_permute_ps(v, 0xAA), f->z, r);
    /* |w| of zero: the smallest number instead, which leaves w itself at zero (such a triangle is always kept) */
    return _mm256_div_ps(r, _mm256_max_ps(_mm256_andnot_ps(f->sign, _mm256_permute_ps(r, 0xFF)), f->tiny));
}

static void edge_vertices(const edge_in* in, float* out)
{
    xf f;
    f.x = _mm256_set_m128(in->mx, in->mx); f.y = _mm256_set_m128(in->my, in->my);
    f.z = _mm256_set_m128(in->mz, in->mz); f.w = _mm256_set_m128(in->mw, in->mw);
    f.sign = _mm256_set1_ps(-0.0f); f.tiny = _mm256_set1_ps(1.17549435e-38f);
    f.kind = in->shorts ? (in->stride == 12 && in->morph > 0.0f ? 2 : 1) : 0;
    const __m128i fl = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, -1, -1, -1, -1);
    const __m128i sh = _mm_setr_epi8(-1, -1, 1, 0, -1, -1, 3, 2, -1, -1, 5, 4, -1, -1, -1, -1);
    const __m128i s2 = _mm_setr_epi8(-1, -1, 7, 6, -1, -1, 9, 8, -1, -1, 11, 10, -1, -1, -1, -1);
    f.sel = _mm256_broadcastsi128_si256(f.kind ? sh : fl); f.sel2 = _mm256_broadcastsi128_si256(s2);
    f.k1 = _mm256_set1_ps(in->morph); f.k0 = _mm256_set1_ps(1.00000012f - in->morph);
    const uint32_t step = in->shorts ? in->stride & ~1u : in->stride & ~3u;
    const uint32_t bytes = f.kind == 1 ? 6u : 12u;
    const uint8_t* p = vm_base + in->pos_ea;
    uint32_t i = 0;
    for (; i + 3 <= in->nverts; i += 2, p += 2 * step) _mm256_store_ps(out + i * 4, xf_two(&f, p, p + step));
    for (; i < in->nverts; i++, p += step) {                 /* the last ones: not a byte past the model's end */
        uint8_t last[16] = { 0 }; memcpy(last, p, bytes);
        _mm_store_ps(out + i * 4, _mm256_castps256_ps128(xf_two(&f, last, last)));
    }
}

/* ---- eight triangles: which ones can be seen ---- */
typedef struct cull { __m256 lo, hi, zero, sign, sx, sy, ox, oy; __m256 both; } cull;

#define LOAD3(k, X, Y, W) do { \
        const __m256 a0 = _mm256_insertf128_ps(_mm256_castps128_ps256(_mm_load_ps(v + 4u * ix[k])), _mm_load_ps(v + 4u * ix[12 + (k)]), 1); \
        const __m256 a1 = _mm256_insertf128_ps(_mm256_castps128_ps256(_mm_load_ps(v + 4u * ix[3 + (k)])), _mm_load_ps(v + 4u * ix[15 + (k)]), 1); \
        const __m256 a2 = _mm256_insertf128_ps(_mm256_castps128_ps256(_mm_load_ps(v + 4u * ix[6 + (k)])), _mm_load_ps(v + 4u * ix[18 + (k)]), 1); \
        const __m256 a3 = _mm256_insertf128_ps(_mm256_castps128_ps256(_mm_load_ps(v + 4u * ix[9 + (k)])), _mm_load_ps(v + 4u * ix[21 + (k)]), 1); \
        const __m256d l0 = _mm256_castps_pd(_mm256_unpacklo_ps(a0, a1)), l1 = _mm256_castps_pd(_mm256_unpacklo_ps(a2, a3)); \
        const __m256d h0 = _mm256_castps_pd(_mm256_unpackhi_ps(a0, a1)), h1 = _mm256_castps_pd(_mm256_unpackhi_ps(a2, a3)); \
        X = _mm256_castpd_ps(_mm256_unpacklo_pd(l0, l1)); Y = _mm256_castpd_ps(_mm256_unpackhi_pd(l0, l1)); \
        W = _mm256_castpd_ps(_mm256_unpackhi_pd(h0, h1)); \
    } while (0)

static inline uint32_t cull8(const cull* c, const float* v, const uint16_t* ix)
{
    __m256 ax, ay, aw, bx, by, bw, cx, cy, cw;
    LOAD3(0, ax, ay, aw); LOAD3(1, bx, by, bw); LOAD3(2, cx, cy, cw);
    const __m256 maxx = _mm256_max_ps(_mm256_max_ps(ax, bx), cx), maxy = _mm256_max_ps(_mm256_max_ps(ay, by), cy);
    const __m256 minx = _mm256_min_ps(_mm256_min_ps(ax, bx), cx), miny = _mm256_min_ps(_mm256_min_ps(ay, by), cy);
    const __m256 minw = _mm256_min_ps(_mm256_min_ps(aw, bw), cw), maxw = _mm256_max_ps(_mm256_max_ps(aw, bw), cw);
    /* on the screen */
    __m256 see = _mm256_and_ps(_mm256_cmp_ps(_mm256_min_ps(maxx, maxy), c->lo, _CMP_GT_OQ), _mm256_cmp_ps(_mm256_max_ps(minx, miny), c->hi, _CMP_LE_OQ));
    /* facing the camera */
    const __m256 area = _mm256_sub_ps(_mm256_mul_ps(_mm256_sub_ps(bx, ax), _mm256_sub_ps(cy, ay)), _mm256_mul_ps(_mm256_sub_ps(by, ay), _mm256_sub_ps(cx, ax)));
    see = _mm256_and_ps(see, _mm256_or_ps(c->both, _mm256_cmp_ps(_mm256_mul_ps(area, c->sign), c->zero, _CMP_GT_OQ)));
    /* not between two rows or two columns of pixels */
    const __m256i pax = _mm256_cvttps_epi32(_mm256_fmadd_ps(ax, c->sx, c->ox)), pay = _mm256_cvttps_epi32(_mm256_fmadd_ps(ay, c->sy, c->oy));
    const __m256i pbx = _mm256_cvttps_epi32(_mm256_fmadd_ps(bx, c->sx, c->ox)), pby = _mm256_cvttps_epi32(_mm256_fmadd_ps(by, c->sy, c->oy));
    const __m256i pcx = _mm256_cvttps_epi32(_mm256_fmadd_ps(cx, c->sx, c->ox)), pcy = _mm256_cvttps_epi32(_mm256_fmadd_ps(cy, c->sy, c->oy));
    const __m256i flat = _mm256_or_si256(_mm256_and_si256(_mm256_cmpeq_epi32(pax, pbx), _mm256_cmpeq_epi32(pax, pcx)),
                                         _mm256_and_si256(_mm256_cmpeq_epi32(pay, pby), _mm256_cmpeq_epi32(pay, pcy)));
    see = _mm256_andnot_ps(_mm256_castsi256_ps(flat), see);
    /* part of it behind the camera: cannot tell, keep it; all of it behind: gone */
    see = _mm256_or_ps(see, _mm256_cmp_ps(minw, c->zero, _CMP_NGT_UQ));
    return (uint32_t)_mm256_movemask_ps(_mm256_and_ps(see, _mm256_cmp_ps(maxw, c->zero, _CMP_GT_OQ)));
}

/* ---- the job's own helpers ---- */
static void call_at(spu_context* ctx, void (*fn)(spu_context*), uint32_t target, uint32_t link)
{
    ctx->gpr[0] = spu_link(link);
    const int32_t img = (int32_t)ctx->image_id; const uint32_t drain = ctx->drain_ret_pc;
    ctx->drain_ret_pc = link; ctx->host_depth++;
    if (!fn) { ctx->pc = target; spu_indirect_branch(ctx); } else fn(ctx);
    spu_drain_call(ctx, link);
    ctx->host_depth--; ctx->drain_ret_pc = drain; spu_img_restore(ctx, img);
}

/* One index list and the commands that draw it. bytes 0: the list stays where it is, at ea. */
static void edge_emit(spu_context* ctx, u128 piece, const uint8_t* data, uint32_t ea, uint32_t nidx)
{
    uint8_t* ls = ctx->ls;
    ctx->gpr[3] = piece;
    call_at(ctx, job_36DBDE8DC251D8C4_spu_func_00007928, 0, 0xC108u);
    const uint32_t bytes = data ? (nidx * 2u + 15u) & ~15u : 0u, chunks = (nidx + 255u) >> 8;
    const uint32_t words = 5u + 2u + 1u + chunks + 2u;
    ctx->gpr[3] = spu_splat_u32(0xFA30u); ctx->gpr[4] = spu_splat_u32(words); ctx->gpr[5] = spu_splat_u32(bytes);
    call_at(ctx, job_36DBDE8DC251D8C4_spu_func_000024A0, 0, 0xC160u);
    if (data) {
        ea = ctx->gpr[3]._u32[0] & ~15u;
        const uint32_t lsa = ls_u32(ls, 0x100A0u) & 0x3FFF0u;             /* the job's own output buffer: 9,216 bytes */
        memcpy(ls + lsa, data, nidx * 2u);
        memset(ls + lsa + nidx * 2u, 0, bytes - nidx * 2u);
        (void)mfc_do_transfer(ctx, lsa, ea, bytes, 0x20u);
    }
    uint32_t cur = ls_u32(ls, 0xFAB8u);
    if (cur + words * 4u > ls_u32(ls, 0xFAB4u)) {                         /* the command list is full: the job's own way out */
        ctx->gpr[3] = spu_splat_u32(0xFAB0u); ctx->gpr[4] = spu_splat_u32(words);
        call_at(ctx, NULL, ls_u32(ls, 0xFABCu), 0xC908u);
        cur = ls_u32(ls, 0xFAB8u);
    }
    ls_put32(ls, cur, 0x00041714u); ls_put32(ls, cur + 4, 0);             /* forget the transformed vertices */
    ls_put32(ls, cur + 8, 0x0008181Cu); ls_put32(ls, cur + 12, (ea - ls_u32(ls, 0xFA90u)) & 0x1FFFFFFFu);
    ls_put32(ls, cur + 16, 0x11u);                                        /* 16-bit indices in main memory */
    ls_put32(ls, cur + 20, 0x00041808u); ls_put32(ls, cur + 24, 5u);      /* triangles */
    ls_put32(ls, cur + 28, 0x40001824u | chunks << 18);
    cur += 32;
    for (uint32_t first = 0; first < nidx; first += 256u, cur += 4) {
        const uint32_t n = nidx - first < 256u ? nidx - first : 256u;
        ls_put32(ls, cur, (n - 1u) << 24 | first);
    }
    ls_put32(ls, cur, 0x00041808u); ls_put32(ls, cur + 4, 0);
    ls_put32(ls, 0xFAB8u, cur + 8);
}

static void edge_stat(void)
{
    static volatile long long next; const long long now = (long long)ps3_ms_now(), was = next;
    if (now < was || !__sync_bool_compare_and_swap(&next, was, now + 10000)) return;
    if (!was) return;
    fprintf(stderr, "[edge-cull] mode %d: %lld pieces, %lld triangles, %lld kept (%.1f%%)", edge_mode(), s_calls, s_tris, s_kept, s_tris ? 100.0 * s_kept / s_tris : 0.0);
    if (s_cmp) fprintf(stderr, " | compared %lld triangles: %lld only here, %lld only in the lifted code (%lld pieces not compared)", s_cmp, s_extra, s_missing, s_skipped);
    fprintf(stderr, "\n");
}

/* At 0xB2B8, the point the lifted function hands over to its region. 1: done; 0: the lifted code does it;
 * 2: the lifted code does it, then tm_edge_cull_check(). */
int tm_edge_cull_hook(spu_context* ctx)
{
    const int mode = edge_mode();
    if (!mode || !ctx->host_depth) return 0;
    uint8_t* ls = ctx->ls;
    edge_in* in = &t_in;
    in->pos_ea = ls_u32(ls, 0xFFD0u); in->nverts = ls_u32(ls, 0xFFE0u); in->stride = ls_u32(ls, 0xFFF0u);
    in->shorts = ls_u32(ls, 0x10000u); in->idx_ea = ls_u32(ls, 0x10010u); in->nidx = ls_u32(ls, 0x10020u) / 3u * 3u;
    in->two_sided = ls_u32(ls, 0x10030u); in->sign = ls_f32(ls, 0x10040u); in->morph = ls_f32(ls, 0xFC30u);
    in->mx = ls_vec(ls, 0xFF90u); in->my = ls_vec(ls, 0xFFA0u); in->mz = ls_vec(ls, 0xFFB0u); in->mw = ls_vec(ls, 0xFFC0u);
    in->sx = ls_f32(ls, 0xFB20u); in->sy = ls_f32(ls, 0xFB24u); in->ox = ls_f32(ls, 0xFB30u); in->oy = ls_f32(ls, 0xFB34u);
    if (in->nverts > VERTS_MAX || in->stride < 6 || in->stride > 255 || (!in->shorts && in->stride < 12)) return 0;
    if (in->nidx && (!in->nverts || !mfc_ea_range_committed(in->pos_ea, in->nverts * in->stride) || !mfc_ea_range_committed(in->idx_ea, in->nidx * 2u))) return 0;
    if (!t_verts) {
        t_verts = (float*)_aligned_malloc((size_t)VERTS_MAX * 16, 64);
        t_out = (uint8_t*)_aligned_malloc(FLUSH_INDICES * 2 + 64, 64);
        if (mode == 2) t_keep = (uint8_t*)malloc(65536);
        if (!t_verts || !t_out) return 0;
        memset(t_verts, 0, (size_t)VERTS_MAX * 16);
    }
    const u128 r0 = ctx->gpr[0], r1 = ctx->gpr[1], piece = ctx->gpr[3];
    const uint32_t sp = r1._u32[0], ntris = in->nidx / 3u;
    if (mode != 2 && ntris) {                                                   /* the frame the lifted function makes for itself */
        spu_ls_write128(ctx, sp - 0x330u, r1);
        for (int k = 0; k < 4; k++) ctx->gpr[1]._u32[k] -= 816u;
    }
    if (ntris && mode == 3) {
        for (uint32_t at = 0; at < in->nidx; at += 61440u)
            edge_emit(ctx, piece, NULL, in->idx_ea + at * 2u, in->nidx - at < 61440u ? in->nidx - at : 61440u);
    } else if (ntris) {
        const uint32_t csr = _mm_getcsr();
        spr_csr(SPR_CSR_RZ);
        edge_vertices(in, t_verts);
        const edge_grid g = mode == 2 ? (edge_grid){ in->sx, in->sy, in->ox, in->oy, 1.0f } : edge_cells(in);
        cull c;
        c.lo = _mm256_set1_ps(-g.edge); c.hi = _mm256_set1_ps(g.edge); c.zero = _mm256_setzero_ps(); c.sign = _mm256_set1_ps(in->sign);
        c.both = _mm256_castsi256_ps(_mm256_set1_epi32(in->two_sided ? -1 : 0));
        c.sx = _mm256_set1_ps(g.sx); c.sy = _mm256_set1_ps(g.sy); c.ox = _mm256_set1_ps(g.ox); c.oy = _mm256_set1_ps(g.oy);
        const uint8_t* src = vm_base + in->idx_ea;
        const __m256i sw = _mm256_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14, 1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
        uint8_t* o = t_out;
        uint32_t base = 0;                                                      /* mode 2: the lifted code's window of 2048 vertices */
        long long kept = 0;
        for (uint32_t t = 0; t < ntris; t += 8, src += 48) {
            _Alignas(32) uint16_t ix[24 + 8]; uint8_t tail[56]; const uint8_t* s = src;
            uint32_t live = 0xFFu;
            if (ntris - t <= 8) { memset(tail, 0, sizeof tail); memcpy(tail, src, (ntris - t) * 6u); s = tail; live = 0xFFu >> (8u - (ntris - t)); }
            _mm256_store_si256((__m256i*)ix, _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)s), sw));
            _mm_store_si128((__m128i*)(ix + 16), _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(s + 32)), _mm256_castsi256_si128(sw)));
            uint32_t m = cull8(&c, t_verts, ix);
            if (mode == 2) {
                uint32_t hi = 0; for (int k = 0; k < 24; k++) if (ix[k] > hi) hi = ix[k];
                if (hi >= base + 2048u) base += 1024u;
                for (int k = 0; k < 8; k++) if (ix[k * 3] < base || ix[k * 3 + 1] < base || ix[k * 3 + 2] < base) m |= 1u << k;
                m &= live;
                if (t_keep && t + 8 <= 65536) for (int k = 0; k < 8; k++) t_keep[t + k] = (uint8_t)(m >> k & 1u);
                kept += __builtin_popcount(m);
                continue;
            }
            m &= live;
            for (int k = 0; k < 8; k++) { memcpy(o, s + k * 6, 8); o += (m >> k & 1u) * 6u; }
            if (o - t_out > (FLUSH_INDICES - 24) * 2) {
                spr_csr(csr);
                kept += (o - t_out) / 6;
                edge_emit(ctx, piece, t_out, 0, (uint32_t)(o - t_out) / 2u);
                o = t_out; spr_csr(SPR_CSR_RZ);
            }
        }
        spr_csr(csr);
        if (mode != 2 && o != t_out) { kept += (o - t_out) / 6; edge_emit(ctx, piece, t_out, 0, (uint32_t)(o - t_out) / 2u); }
        static int s_stat = -1; if (s_stat < 0) s_stat = getenv("TM_EDGE_STAT") || mode == 2;
        if (s_stat) { __sync_fetch_and_add(&s_calls, 1); __sync_fetch_and_add(&s_tris, ntris); __sync_fetch_and_add(&s_kept, kept); edge_stat(); }
    }
    if (mode == 2) {
        t_keep_n = ntris; t_cmd0 = ls_u32(ls, 0xFAB8u); t_cmdbuf0 = ls_u32(ls, 0xFAC0u);
        return 2;
    }
    ctx->gpr[0] = r0; ctx->gpr[1] = r1; ctx->gpr[3] = spu_splat_u32(0);
    ctx->gpr[80] = spu_ls_read128(ctx, sp - 0x10u); ctx->gpr[81] = spu_ls_read128(ctx, sp - 0x20u); ctx->gpr[126] = spu_ls_read128(ctx, sp - 0x2F0u);
    ctx->pc = r0._u32[0];
    return 1;
}

/* Mode 2: read back what the lifted code drew and hold it against t_keep. */
void tm_edge_cull_check(spu_context* ctx)
{
    const uint8_t* ls = ctx->ls;
    const uint32_t end = ls_u32(ls, 0xFAB8u), base = ls_u32(ls, 0xFA90u);
    if (!t_keep_n) return;
    if (t_keep_n > 65528u || ls_u32(ls, 0xFAC0u) != t_cmdbuf0 || end < t_cmd0 || end > 0x40000u) { __sync_fetch_and_add(&s_skipped, 1); return; }
    const uint8_t* src = vm_base + t_in.idx_ea;
    uint32_t t = 0, ea = 0; long long extra = 0, missing = 0;
    for (uint32_t a = t_cmd0; a < end;) {
        const uint32_t h = ls_u32(ls, a); a += 4;
        const uint32_t n = h >> 18 & 0x7FFu, m = h & 0xFFFCu;
        for (uint32_t k = 0; k < n && a < end; k++, a += 4) {
            const uint32_t w = ls_u32(ls, a), mm = h & 0x40000000u ? m : m + k * 4u;
            if (mm == 0x181Cu) ea = w + base;
            if (mm != 0x1824u) continue;
            const uint8_t* q = vm_base + ea + (w & 0xFFFFFFu) * 2u; const uint32_t c = (w >> 24) + 1u;
            static _Thread_local uint8_t part[6]; static _Thread_local uint32_t have;
            if (!(w & 0xFFFFFFu)) have = 0;
            for (uint32_t i = 0; i < c; i++) {                                  /* 256 is not a multiple of 3: triangles cross the pieces */
                memcpy(part + have * 2, q + i * 2, 2);
                if (++have < 3) continue;
                have = 0;
                while (t < t_keep_n && memcmp(src + t * 6u, part, 6)) { extra += t_keep[t]; t++; }
                if (t < t_keep_n) {
                    if (!t_keep[t]) {
                        missing++;
                        static volatile long said;
                        if (__sync_fetch_and_add(&said, 1) < 24) {
                            uint16_t x[3]; for (int j = 0; j < 3; j++) x[j] = (uint16_t)(part[j * 2] << 8 | part[j * 2 + 1]);
                            fprintf(stderr, "[edge-cull] only lifted: tri %u of %u (%u verts, stride %u shorts %u two %u sign %g scale %g %g off %g %g) ", t, t_keep_n, t_in.nverts, t_in.stride, t_in.shorts, t_in.two_sided, t_in.sign, t_in.sx, t_in.sy, t_in.ox, t_in.oy);
                            for (int j = 0; j < 3; j++) fprintf(stderr, " v%u (%.7g %.7g %.7g)", x[j], t_verts[x[j] * 4], t_verts[x[j] * 4 + 1], t_verts[x[j] * 4 + 3]);
                            fprintf(stderr, "\n");
                        }
                    }
                    t++;
                } else missing++;
            }
        }
    }
    for (; t < t_keep_n; t++) extra += t_keep[t];
    if (extra) {
        static volatile long said;
        if (__sync_fetch_and_add(&said, 1) < 24)
            fprintf(stderr, "[edge-cull] %lld only here, %lld only lifted, of %u (%u verts, stride %u shorts %u morph %g)\n", extra, missing, t_keep_n, t_in.nverts, t_in.stride, t_in.shorts, t_in.morph);
    }
    __sync_fetch_and_add(&s_cmp, t_keep_n); __sync_fetch_and_add(&s_extra, extra); __sync_fetch_and_add(&s_missing, missing);
}
