// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The walk through the title's scene graph (from the ray tracing trial, sw/n2_rt): used by rsx_above.h. eye NULL: everything at its finest, wherever it stands. */
#ifndef RSX_LEVEL_WALK_H
#define RSX_LEVEL_WALK_H
/* The title's scene graph, read the way its own interpreter does (0x3BC248), but without its culling: what is behind the camera counts too.
 * Two roots: the classes of every loaded chunk (g_pWorld -> chunks -> classes, 0x3CE720: the level itself) and the list of render objects of this frame
 * (0x017296BC, 0x3B668C: cars, drivers, pickups, wrecks). Words are big-endian; `rel` words count from their own address. */
#include <math.h>
#include <string.h>
#include <windows.h>
#include <stdint.h>
enum { RT_STATIC = 1, RT_CUT = 2, RT_GLASS = 4, RT_BRIGHT = 8, RT_SKIN = 16, RT_CRUSH = 32, RT_DECAL = 64 };
typedef struct rt_inst { uint32_t mesh, part, mat, cs; uint8_t flags, num, lod, kind; uint32_t bones; float m[4][3]; } rt_inst;
typedef struct rt_world { rt_inst* i; uint32_t n, cap, n_level, nodes, lost; float eye[3], lod2; } rt_world;
typedef struct rt_part { uint32_t n_idx, n_vtx, idx, pos, uv, nrm, col; uint8_t pos_stride, pos_type, uv_stride, uv_type, nrm_stride, col_stride; } rt_part;
#define M lw_M
#define W lw_W
#define node lw_node
#define root lw_root
#define mul lw_mul
#define m44 lw_m44
#define r32 lw_r32
#define r16 lw_r16
#define rf lw_rf
#define rel lw_rel
#define there lw_there
#define place lw_place
#define mtx lw_mtx
#define lod_of lw_lod_of
#define g_cs lw_cs
#define g_frame lw_frame
#define g_num lw_num
#define g_lod lw_lod
static const u8* M; static rt_world* W; static u32 g_cs, g_frame; static u8 g_num, g_lod;
static inline u32 r32(u32 a) { u32 v; memcpy(&v, M + a, 4); return _byteswap_ulong(v); }
static inline u16 r16(u32 a) { u16 v; memcpy(&v, M + a, 2); return _byteswap_ushort(v); }
static inline float rf(u32 a) { const u32 v = r32(a); float f; memcpy(&f, &v, 4); return f; }
static inline u32 rel(u32 a) { return a + r32(a); }
static inline int there(u32 a) { return (a >= 0x10000u && a < 0x02000000u) || (a >= 0x40000000u && a < 0x60000000u); }
typedef struct { float m[4][3]; } mtx;
static void mul(mtx* o, const mtx* a, const mtx* b)
{
    mtx t;
    for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) t.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j] + (i == 3 ? b->m[3][j] : 0.0f);
    *o = t;
}
static void m44(mtx* o, u32 a) { for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) o->m[i][j] = rf(a + (u32)(i * 16 + j * 4)); }

/* which of a node's degrees of detail: the first that reaches this far and whose streamed meshes are in memory (0x3BFEF0) */
static u32 lod_of(u32 pc, u32 n, const mtx* m)
{
    const float x = rf(pc + 8), y = rf(pc + 12), z = rf(pc + 16); float d2 = 0.0f; u32 k = 0;
    for (int c = 0; c < 3; c++) { const float v = x * m->m[0][c] + y * m->m[1][c] + z * m->m[2][c] + m->m[3][c] - W->eye[c]; d2 += v * v; }
    d2 *= W->lod2;
    for (; k < n; k++) { const float far_ = rf(rel(pc + 0x18 + 4 * k) + 4); if (d2 < far_ * far_) break; }
    for (; k < n; k++) {
        const u32 e = rel(pc + 0x18 + 4 * k), c = r32(e + 8); u32 i = 0;
        for (; i < c && i < 64u; i++) { const u32 ref = rel(e + 0x10 + 4 * i), me = rel(ref + 8); if (!there(me) || r32(me + 0x40) != 1u) break; }
        if (i == c || i == 64u) break;
    }
    return k;
}
static void node(u32 pc, const mtx* m, u32 inst, u32 skel, int depth)
{
    if (depth > 48 || !there(pc) || (pc & 3u) || W->nodes > 4000000u) { W->lost++; return; }
    const u32 t = M[pc], n = M[pc + 1]; mtx w; W->nodes++;
#define KIDS(at, mm) do { for (u32 i_ = 0; i_ < n; i_++) node(rel(pc + (at) + 4u * i_), mm, inst, skel, depth + 1); return; } while (0)
    switch (t) {
    case 1: { if (!n) return; const u32 k = lod_of(pc, n, m); if (k < n) { const u8 was = g_lod; g_lod = (u8)k; node(rel(rel(pc + 0x18 + 4 * k) + 0xC), m, inst, skel, depth + 1); g_lod = was; } return; }
    case 2: { const mtx a = {{{1,0,0},{0,1,0},{0,0,1},{rf(pc+8), rf(pc+12), rf(pc+16)}}}; mul(&w, &a, m); KIDS(0x18u, &w); }
    case 3: { if (M[pc + 2] & 1u) return;      /* a skeleton worked out for this very draw (0x67CF68): not kept anywhere */
              skel = inst + r16(pc + 8); KIDS(0x10u, m); }
    case 4: { if (!(r16(pc + 0x20) & 1u)) return; const u32 d = r32(pc + 0x2C); node(rel(pc + 0xC), m, d ? pc + 0x2C + d : 0u, skel, depth + 1); return; }
    case 5: { const u32 v = r16(pc + 0xA), j = r16(pc + 8); if (!n) return;
              if (v != 0xFFFFu && there(skel) && fabsf(rf(skel + v)) < 1.19e-7f) return;
              if (j == 0xFFFFu || !there(skel)) KIDS(0x10u, m);
              mtx a; m44(&a, skel + j); mul(&w, &a, m); KIDS(0x10u, &w); }
    case 6: {
        const u32 me = rel(pc + 8); if (!there(me)) { W->lost++; return; }
        const u32 mr = r32(me + 0x14); if (!mr || W->n >= W->cap) return;      /* no material: only the title's shadow maps know it */
        rt_inst* o = &W->i[W->n]; o->mesh = me; o->mat = me + 0x14 + mr; o->part = me + 0x18 + r32(me + 0x18); o->cs = g_cs; o->num = g_num; o->lod = g_lod; o->kind = M[me + 0x13]; o->bones = 0;
        if (o->kind == 4u && r32(me + 0x40) != 1u) return;                     /* streamed and not there */
        const u32 passes = r16(o->mat), solid = r32(o->mat + 4 + 4 * 3), fwd = r32(o->mat + 4);
        if (!(passes & 1u)) return;
        o->flags = (u8)((g_cs ? 0 : RT_STATIC) | (M[o->mat + 3] ? RT_CUT : 0) | (M[o->mat + 2] == 1u ? RT_GLASS : 0) | (!solid && fwd ? RT_BRIGHT : 0) | (o->kind == 2u ? RT_SKIN : 0) | (o->kind == 7u ? RT_CRUSH : 0) | (M[me + 0x12] ? RT_DECAL : 0));
        if (o->kind == 2u) o->bones = skel;
        memcpy(o->m, m->m, sizeof o->m);
        float b[3] = { rf(me), rf(me + 4), rf(me + 8) }, s = rf(me + 12);      /* the mesh's own grid: position = s16 * s + b */
        for (int c = 0; c < 3; c++) o->m[3][c] += b[0] * m->m[0][c] + b[1] * m->m[1][c] + b[2] * m->m[2][c];
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) o->m[r][c] *= s;
        W->n++; return; }
    case 7: if (r16(pc + 0xC) & 1u) node(rel(pc + 8), m, inst, skel, depth + 1); return;
    case 9: KIDS(8u, m);
    case 10: node(rel(pc + 8), m, inst, skel, depth + 1); return;
    case 11: { const u32 k = M[inst + r16(pc + 0xA)]; if (k < n) node(rel(pc + 0xC + 4 * k), m, inst, skel, depth + 1); return; }
    case 13: { const u32 k = M[inst + r32(pc + 8)]; if (k < n) node(rel(pc + 0x10 + 4 * k), m, inst, skel, depth + 1); return; }
    case 12: case 26: case 28: KIDS(0xCu, m);
    case 14: { mtx a; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) a.m[i][j] = rf(pc + 8 + (u32)(i * 3 + j) * 4); mul(&w, &a, m); KIDS(0x38u, &w); }
    case 15: node(rel(pc + 0xC), m, inst + r32(pc + 8), skel, depth + 1); return;
    case 16: node(rel(pc + 0xC), m, inst, skel, depth + 1); return;
    case 17: { const mtx a = {{{rf(pc+8),0,0},{0,rf(pc+12),0},{0,0,rf(pc+16)},{rf(pc+0x18), rf(pc+0x1C), rf(pc+0x20)}}}; mul(&w, &a, m); KIDS(0x28u, &w); }
    default: return;
    }
}
static void root(u32 cl, const mtx* m)
{
    if (!there(cl) || !(r16(cl + 0x20) & 1u)) return;
    const u32 d = r32(cl + 0x2C); node(rel(cl + 0xC), m, d ? cl + 0x2C + d : 0u, 0u, 0);
}
static int rt_world_walk(const uint8_t* mem, rt_world* w, const float eye[3])
{
    M = mem; W = w; w->n = w->n_level = w->nodes = w->lost = 0; g_cs = 0; g_num = 0; g_lod = 0; g_frame = r32(0x017DFE60u);
    if (eye) { memcpy(w->eye, eye, 12); w->lod2 = rf(0x00F51BF8u); if (!(w->lod2 > 0.0f && w->lod2 < 100.0f)) w->lod2 = 1.0f; } else { memset(w->eye, 0, 12); w->lod2 = 0.0f; }
    __try {
        const u32 world = r32(0x00F522F4u); if (!there(world)) return 0;
        const mtx id = {{{1,0,0},{0,1,0},{0,0,1},{0,0,0}}}; int guard = 0;
        for (u32 e = r32(world + 0xC); e != world + 0xC && there(e) && guard < 4096; e = r32(e)) {
            const u32 ch = r32(e + 8); if (!there(ch)) break;
            for (u32 k = r32(ch + 0x114); k != ch + 0x114 && there(k) && guard++ < 4096; k = r32(k)) root(r32(k + 8), &id);
        }
        w->n_level = w->n;
        const u32 n = r32(0x0172B7ECu);
        for (u32 i = 0; i < n && i < 2048u; i++) {
            const u32 cs = r32(0x017296BCu + 4 * i); if (!there(cs)) continue;
            const u32 cl = r32(cs); if (!(M[cs + 0xF] >> 7) || !cl || !(M[cs + 0xC] & 1u)) continue;
            mtx m; const float s = rf(cs + 0x5C); for (int a = 0; a < 4; a++) for (int b = 0; b < 3; b++) m.m[a][b] = rf(cs + 0x10 + (u32)(a * 16 + b * 4)) * (a < 3 ? s : 1.0f);
            g_cs = cs; g_num = M[cs + 0x6F]; root(cl, &m);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { w->lost += 1000000u; }
    return w->n != 0;
}
/* a part's streams: where the numbers lie. RSX offsets: location 0 = video memory, 1 = main memory */
static u32 place(u32 loc, u32 off) { return loc ? 0x40000000u + (off & 0x7FFFFFFFu) : 0xC0000000u + (off & 0x7FFFFFFFu); }
static int rt_part_read(const uint8_t* mem, uint32_t part, rt_part* p)
{
    M = mem; memset(p, 0, sizeof *p); if (!there(part)) return 0;
    p->n_idx = r32(part); p->n_vtx = r16(part + 8); const u32 ns = M[part + 10];
    if (!p->n_idx || p->n_idx % 3u || p->n_idx > 400000u || !p->n_vtx || !ns || ns > 16u) return 0;
    p->idx = place(M[part + 11], r32(part + 12));
    for (u32 i = 0; i < ns; i++) {
        const u32 s = part + 16 + 12 * i, at = r16(s), ty = r16(s + 2), a = place(M[s + 6], r32(s + 8));
        if (at == 0) { p->pos = a; p->pos_stride = M[s + 4]; p->pos_type = (u8)ty; }
        else if (at == 8) { p->uv = a; p->uv_stride = M[s + 4]; p->uv_type = (u8)ty; }
        else if (at == 2) { p->nrm = a; p->nrm_stride = M[s + 4]; }
        else if (at == 3) { p->col = a; p->col_stride = M[s + 4]; }
    }
    return p->pos != 0;
}
#undef M
#undef W
#undef node
#undef root
#undef mul
#undef m44
#undef r32
#undef r16
#undef rf
#undef rel
#undef there
#undef place
#undef mtx
#undef lod_of
#undef g_cs
#undef g_frame
#undef g_num
#undef g_lod
#endif
