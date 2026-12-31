// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Every pipeline the title is going to ask for, made before it draws.
 *
 * A pipeline met for the first time costs a compile of its two shaders and one of the driver's: 20 to 450 ms, and its draws are left out meanwhile. Which ones the
 * title uses is known: the program carries a list of them (g_rsx_start.list, made by tools/shader_list) with nothing but recipes in it: hashes of the title's shader
 * programs, what a draw adds to them (rsx_texts.h), render states. The programs come out of the player's own files (g_rsx_start.programs). From both this file makes
 * the texts, the compiled code (kept in the store, rsx_shaders.h) and the pipelines (pso_share_*; the driver keeps its part of the work in a store of its own).
 *   first part   what the menus and a match ask for. The start is held until it is there, or until the player wants to go on (g_rsx_start.now)
 *   second part  what nobody has seen drawn yet but a level, a car or a weapon could ask for. Behind the title, on two threads that hold still during a match;
 *                these pipelines are given back again: the driver has them then
 * Everything is kept the moment it is made, so it goes on where it stopped. A pipeline that the list lacks is noted when it is drawn (record E) and belongs to the
 * first part from the next start on. LD_PSO_PREWARM=0: nothing is made in advance; =1: only the first part.
 * Included by rsx_live_draw.c behind rsx_texts.h. */
#ifndef RSX_PREPARE_H
#define RSX_PREPARE_H

#pragma pack(push, 1)
typedef struct { u8 rt[10], cull, ccw; s32 bias; float slope; u8 z[6], front[4], back[4], nrt, fmt, topo, clip, zero[2]; } ld_pso_state;     /* a pipeline's description without its shaders */
#pragma pack(pop)
/* The list: this, then ld_vs_recipe[nv], ld_ps_recipe[np], ld_pso_state[ns], ld_list_link[nl]. The first `slow` vertex recipes are programs with branches: they take
 * the compiler seven times as long as others. */
typedef struct { char magic[4]; u32 nv, np, ns, nl, slow; } ld_list_head;      /* "CPL2" */
typedef struct { u16 v, p, s, flags; } ld_list_link;
enum { LD_LINK_BOUNDS = 1, LD_LINK_FIRST = 2, LD_LINK_FRONT = 4 };             /* depth bounds test, whoever makes it here (the recipe's own mark stays 0 in a list); first part; the very first pictures */
typedef struct { ld_vs_recipe v; ld_ps_recipe p; ld_pso_state s; u32 flags, zero; } ld_list_extra;      /* record E */
_Static_assert(sizeof(ld_vs_recipe) == 24 && sizeof(ld_ps_recipe) == 120 && sizeof(ld_pso_state) == 40 && sizeof(ld_list_extra) == 192, "tools/shader_list writes them");

static void ld_state_of(ld_pso_state* s, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* pd, u32 topo)
{
    memset(s, 0, sizeof *s);
    const D3D12_RENDER_TARGET_BLEND_DESC* const r = &pd->BlendState.RenderTarget[0]; const D3D12_DEPTH_STENCIL_DESC* const d = &pd->DepthStencilState;
    const u8 rt[10] = { (u8)r->BlendEnable, (u8)r->LogicOpEnable, (u8)r->SrcBlend, (u8)r->DestBlend, (u8)r->BlendOp, (u8)r->SrcBlendAlpha, (u8)r->DestBlendAlpha, (u8)r->BlendOpAlpha, (u8)r->LogicOp, r->RenderTargetWriteMask };
    const u8 z[6] = { (u8)d->DepthEnable, (u8)d->DepthWriteMask, (u8)d->DepthFunc, (u8)d->StencilEnable, d->StencilReadMask, d->StencilWriteMask };
    memcpy(s->rt, rt, sizeof rt); memcpy(s->z, z, sizeof z);
    for (u32 b = 0; b < 2u; b++) {
        const D3D12_DEPTH_STENCILOP_DESC* const o = b ? &d->BackFace : &d->FrontFace; u8* const t = b ? s->back : s->front;
        t[0] = (u8)o->StencilFailOp; t[1] = (u8)o->StencilDepthFailOp; t[2] = (u8)o->StencilPassOp; t[3] = (u8)o->StencilFunc;
    }
    s->cull = (u8)pd->RasterizerState.CullMode; s->ccw = (u8)pd->RasterizerState.FrontCounterClockwise; s->bias = pd->RasterizerState.DepthBias; s->slope = pd->RasterizerState.SlopeScaledDepthBias;
    s->clip = pd->RasterizerState.DepthClipEnable != 0;
    s->nrt = (u8)pd->NumRenderTargets; s->fmt = (u8)pd->RTVFormats[0]; s->topo = (u8)topo;
}
/* As ld_pso_describe makes it from the registers of a draw, to the last bit: the pipeline's name is a hash of it. */
static void ld_state_to(const ld_pso_state* s, u32 inputs, D3D12_GRAPHICS_PIPELINE_STATE_DESC* pd, D3D12_INPUT_ELEMENT_DESC il[16], u32* n_in)
{
    memset(pd, 0, sizeof *pd); memset(il, 0, 16u * sizeof *il); u32 n = 0;
    for (u32 a = 0; a < 16u; a++) if (inputs >> a & 1u) {
        const D3D12_INPUT_ELEMENT_DESC e = { "ATTR", a, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, n * 16u, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
        il[n++] = e;
    }
    *n_in = n;
    D3D12_RENDER_TARGET_BLEND_DESC* const r = &pd->BlendState.RenderTarget[0]; D3D12_DEPTH_STENCIL_DESC* const d = &pd->DepthStencilState;
    r->BlendEnable = s->rt[0]; r->LogicOpEnable = s->rt[1]; r->SrcBlend = s->rt[2]; r->DestBlend = s->rt[3]; r->BlendOp = s->rt[4];
    r->SrcBlendAlpha = s->rt[5]; r->DestBlendAlpha = s->rt[6]; r->BlendOpAlpha = s->rt[7]; r->LogicOp = s->rt[8]; r->RenderTargetWriteMask = s->rt[9];
    d->DepthEnable = s->z[0]; d->DepthWriteMask = s->z[1]; d->DepthFunc = s->z[2]; d->StencilEnable = s->z[3]; d->StencilReadMask = s->z[4]; d->StencilWriteMask = s->z[5];
    for (u32 b = 0; b < 2u; b++) {
        D3D12_DEPTH_STENCILOP_DESC* const o = b ? &d->BackFace : &d->FrontFace; const u8* const t = b ? s->back : s->front;
        o->StencilFailOp = t[0]; o->StencilDepthFailOp = t[1]; o->StencilPassOp = t[2]; o->StencilFunc = t[3];
    }
    pd->pRootSignature = g.rootsig_x; pd->SampleMask = 0xFFFFFFFFu; pd->SampleDesc.Count = 1;
    pd->RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd->RasterizerState.CullMode = s->cull; pd->RasterizerState.FrontCounterClockwise = s->ccw;
    pd->RasterizerState.DepthBias = s->bias; pd->RasterizerState.SlopeScaledDepthBias = s->slope; pd->RasterizerState.DepthClipEnable = s->clip;
    pd->NumRenderTargets = s->nrt < 8u ? s->nrt : 8u; for (u32 i = 0; i < pd->NumRenderTargets; i++) pd->RTVFormats[i] = s->fmt;
    pd->DSVFormat = DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
    ld_topology_apply(pd, s->topo);
}

enum { PREP_WAITS, PREP_TEXT, PREP_THERE, PREP_FAILED };      /* a shader: no text yet; for the compiler; compiled; cannot be made */
typedef struct { ld_text_name name; char* text; const void* code; u32 size; u8 stage, cost, state, extra; } prep_shader;      /* extra: only what was met while playing asks for it; 2: and its program is not there now */
typedef struct { u64 hash; const u8* code; u32 size, stage; } prep_program;
enum { PREP_MOST_EXTRA = 4096, PREP_PIPE_COST = 3, PREP_SHADER_COST = 10, PREP_OWN = 0x40000000 };
static struct {
    SRWLOCK lock; CONDITION_VARIABLE cv;                    /* what the threads share */
    ld_vs_recipe* v; ld_ps_recipe* p; ld_pso_state* s; ld_list_link* l; u32 nv, np, ns, nl, own_nl, slow;      /* own_nl: of them from the list, the rest are extras */
    u32 cap_v, cap_p, cap_l; u32* seen;                     /* loading: recipes by their hash */
    prep_shader* sh;                                        /* nv vertex shaders, then np pixel shaders */
    u32* job; u8* taken; u32 nj, next, end[3];              /* what to make, in this order: shader j, pipeline j - nv - np, or from PREP_OWN on one of our own passes' shaders; where front, first and second part end */
    u32 limit;                                              /* of the jobs, those before this one may be made now */
    u32 finished, failed, missing, left[3]; u64 weight, weight_done; double read;      /* left: jobs not finished of each part; weight: of the first part; read: how much of the title's files has been read */
    u64 pipe_cycles, tsc0; u32 pipe_n;                      /* processor time of the first part's pipelines: is the driver's own store warm? tsc0: the counter at t0 */
    int threads, running, holding, want, second, stop, named, reads, only, cold; u32 noted;      /* want: 0 nothing, 1 the first part, 2 both; only: no title behind; stop: the program ends, or 2: the graphics card is gone */
    double t0; volatile LONG reading;                       /* the thread that makes the texts */
    prep_program* prog; u32 n_prog, cap_prog;
} g_prep = { .lock = SRWLOCK_INIT, .cv = CONDITION_VARIABLE_INIT };
static u64 prep_cycles(void) { ULONG64 c = 0; QueryThreadCycleTime(GetCurrentThread(), &c); return c; }
static double prep_ms(void) { static double f; LARGE_INTEGER q; if (!f) { QueryPerformanceFrequency(&q); f = 1000.0 / (double)q.QuadPart; } QueryPerformanceCounter(&q); return (double)q.QuadPart * f; }

/* ---- the list ---- */
static u32 prep_recipe(u32 stage, const void* r, u32 size)      /* its place, the one of an equal recipe if there is one; ~0u = no room */
{
    u32 i = (u32)(fnv1a(r, size, LD_HASH_SEED ^ stage) >> 20) & 0x7FFFu; const u32 off = stage == 'P' ? 0x8000u : 0u;
    for (; g_prep.seen[off + i]; i = (i + 1u) & 0x7FFFu) { const u32 k = g_prep.seen[off + i] - 1u; if (!memcmp(stage == 'P' ? (const void*)&g_prep.p[k] : &g_prep.v[k], r, size)) return k; }
    u32* const n = stage == 'P' ? &g_prep.np : &g_prep.nv; if (*n >= (stage == 'P' ? g_prep.cap_p : g_prep.cap_v)) return ~0u;
    if (stage == 'P') memcpy(&g_prep.p[*n], r, size); else memcpy(&g_prep.v[*n], r, size);
    g_prep.seen[off + i] = ++*n; return *n - 1u;
}
static void prep_count_extra(void* u, u64 key, const void* data, u32 length) { (void)key; (void)data; if (length == sizeof(ld_list_extra)) ++*(u32*)u; }
static void prep_add_extra(void* u, u64 key, const void* data, u32 length)
{
    (void)u; (void)key; ld_list_extra e; if (length != sizeof e || g_prep.nl >= g_prep.cap_l) return;
    memcpy(&e, data, sizeof e); e.p.bounds = g_ld_db == LD_DB_PROGRAM && (e.flags & LD_LINK_BOUNDS); const u32 v = prep_recipe('V', &e.v, sizeof e.v), p = prep_recipe('P', &e.p, sizeof e.p); if (v == ~0u || p == ~0u || e.s.topo > LD_TOPO_POINTS) return;
    const ld_list_link l = { (u16)v, (u16)p, (u16)g_prep.ns, (u16)((e.flags & LD_LINK_BOUNDS) | LD_LINK_FIRST) }; g_prep.s[g_prep.ns++] = e.s; g_prep.l[g_prep.nl++] = l;
}
static int prep_load(void)
{
    const u8* const b = (const u8*)g_rsx_start.list; const u64 size = g_rsx_start.list_size; ld_list_head h; memset(&h, 0, sizeof h); if (b && size >= sizeof h) memcpy(&h, b, sizeof h);
    const u64 at_p = sizeof h + (u64)h.nv * sizeof(ld_vs_recipe), at_s = at_p + (u64)h.np * sizeof(ld_ps_recipe), at_l = at_s + (u64)h.ns * sizeof(ld_pso_state);
    if (b && (memcmp(h.magic, "CPL2", 4) || at_l + (u64)h.nl * sizeof(ld_list_link) != size || h.nv > 0x3000u || h.np > 0x3000u || h.ns > 0x8000u)) { fprintf(stderr, "[prepare] the program's own list of pipelines is damaged: they are made when they are needed\n"); memset(&h, 0, sizeof h); }
    u32 nx = 0; rsx_store_each(ld_store(), 'E', prep_count_extra, &nx); if (nx > PREP_MOST_EXTRA) nx = PREP_MOST_EXTRA;
    const int by_program = g_ld_db == LD_DB_PROGRAM;      /* the depth bounds test: another text for the programs that need it */
    g_prep.cap_v = h.nv + nx; g_prep.cap_p = h.np * (by_program ? 2u : 1u) + nx; g_prep.cap_l = h.nl + nx;
    g_prep.v = calloc(g_prep.cap_v + 1u, sizeof *g_prep.v); g_prep.p = calloc(g_prep.cap_p + 1u, sizeof *g_prep.p); g_prep.s = calloc((size_t)h.ns + nx + 1u, sizeof *g_prep.s); g_prep.l = calloc(g_prep.cap_l + 1u, sizeof *g_prep.l); g_prep.seen = calloc(0x10000u, sizeof *g_prep.seen);
    if (!g_prep.v || !g_prep.p || !g_prep.s || !g_prep.l || !g_prep.seen) return 0;
    if (h.nl) {
        ld_vs_recipe v; ld_ps_recipe p; u16* const to = calloc((size_t)h.nv + 1u, sizeof *to); if (!to) return 0;
        for (u32 i = 0; i < h.nv; i++) { memcpy(&v, b + sizeof h + (size_t)i * sizeof v, sizeof v); to[i] = (u16)prep_recipe('V', &v, sizeof v); }
        memcpy(g_prep.s, b + at_s, (size_t)h.ns * sizeof(ld_pso_state)); g_prep.ns = h.ns; g_prep.slow = h.slow;
        for (u32 i = 0; i < h.nl; i++) {
            ld_list_link l; memcpy(&l, b + at_l + (size_t)i * sizeof l, sizeof l); if (l.v >= h.nv || l.p >= h.np || l.s >= h.ns || g_prep.s[l.s].topo > LD_TOPO_POINTS) continue;
            memcpy(&p, b + at_p + (size_t)l.p * sizeof p, sizeof p); p.bounds = by_program && (l.flags & LD_LINK_BOUNDS);
            l.v = to[l.v]; l.p = (u16)prep_recipe('P', &p, sizeof p); g_prep.l[g_prep.nl++] = l;
        }
        free(to);
    }
    g_prep.own_nl = g_prep.nl; const u32 own_v = g_prep.nv, own_p = g_prep.np;
    if (nx) rsx_store_each(ld_store(), 'E', prep_add_extra, NULL);
    free(g_prep.seen); g_prep.seen = NULL;
    const u32 n = g_prep.nv + g_prep.np; g_prep.sh = calloc((size_t)n + 1u, sizeof *g_prep.sh); g_prep.job = calloc((size_t)n + g_prep.nl + 208u, sizeof *g_prep.job); g_prep.taken = calloc((size_t)n + g_prep.nl + 208u, 1);
    if (!g_prep.sh || !g_prep.job || !g_prep.taken) return 0;
    g_prep.named = 1;
    for (u32 i = 0; i < n; i++) {
        prep_shader* const s = &g_prep.sh[i]; const u32 k = i < g_prep.nv ? i : i - g_prep.nv; s->stage = i < g_prep.nv ? 'V' : 'P'; s->cost = i < g_prep.slow ? 7 : 1; s->extra = k >= (s->stage == 'V' ? own_v : own_p);
        if (!(s->stage == 'V' ? ld_name_get('V', &g_prep.v[k], sizeof g_prep.v[k], &s->name) : ld_name_get('P', &g_prep.p[k], sizeof g_prep.p[k], &s->name))) { g_prep.named = 0; continue; }
        s->code = rsx_store_get(ld_store(), s->stage, ld_text_key(s->name.hash, s->name.length), &s->size); if (s->code) s->state = PREP_THERE;
    }
    return 1;
}
/* The pipeline of link i: its description and its name. The names of its two texts are known. */
static u64 prep_describe(u32 i, D3D12_GRAPHICS_PIPELINE_STATE_DESC* pd, D3D12_INPUT_ELEMENT_DESC il[16], u32* n_in)
{
    const ld_list_link* const l = &g_prep.l[i]; const ld_text_name *const v = &g_prep.sh[l->v].name, *const p = &g_prep.sh[g_prep.nv + l->p].name; const ld_pso_state* const s = &g_prep.s[l->s];
    ld_state_to(s, g_prep.v[l->v].inputs, pd, il, n_in);
    return pso_disk_key_of(v->hash, v->length, p->hash, p->length, s->topo, il, *n_in, pd) ^ (l->flags & LD_LINK_BOUNDS && g.dev2 ? PSO_SHARE_DB : 0ull);
}
/* From now on a draw can tell whether its pipeline is one of the list. */
static void prep_all_known(void)
{
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd; D3D12_INPUT_ELEMENT_DESC il[16]; u32 n;
    for (u32 i = 0; i < g_prep.nl; i++) if (g_prep.sh[g_prep.l[i].v].name.length && g_prep.sh[g_prep.nv + g_prep.l[i].p].name.length) pso_share_known(prep_describe(i, &pd, il, &n), 1);
    AcquireSRWLockExclusive(&g_prep.lock); g_prep.named = 1; ReleaseSRWLockExclusive(&g_prep.lock);
}
static void prep_order(void)
{
    const u32 n = g_prep.nv + g_prep.np; u8* const queued = calloc((size_t)n + 1u, 1); if (!queued) return;
    for (u32 part = 0; part < 3u; part++) {
        const u32 from = g_prep.nj;
        if (!part) for (u32 i = 0; i < 200u; i++) {      /* they need nothing of the title's files: while those are being read */
            const HRESULT hr = ld_own_shader((int)i, NULL, NULL); if (hr == S_FALSE) break;
            if (hr == E_PENDING) { g_prep.job[g_prep.nj++] = PREP_OWN + i; g_prep.weight += PREP_SHADER_COST; }
        }
#define PREP_PART(l) ((l).flags & LD_LINK_FRONT ? 0u : (l).flags & LD_LINK_FIRST ? 1u : 2u)
        for (int slow = 1; slow >= 0; slow--) for (u32 i = 0; i < g_prep.nl; i++) if (PREP_PART(g_prep.l[i]) == part)
            for (u32 k = 0; k < 2u; k++) {
                const u32 j = k ? g_prep.nv + g_prep.l[i].p : g_prep.l[i].v; const prep_shader* const s = &g_prep.sh[j]; if (queued[j] || (s->cost > 1) != slow) continue;
                queued[j] = 1; if (s->state != PREP_THERE) { g_prep.job[g_prep.nj++] = j; if (part < 2u) g_prep.weight += s->cost * PREP_SHADER_COST; }
            }
        for (u32 i = 0; i < g_prep.nl; i++) if (PREP_PART(g_prep.l[i]) == part) { g_prep.job[g_prep.nj++] = n + i; if (part < 2u) g_prep.weight += PREP_PIPE_COST; }
#undef PREP_PART
        g_prep.end[part] = g_prep.nj; g_prep.left[part] = g_prep.nj - from;
    }
    free(queued);
}

/* ---- the title's programs and their texts, one after the other: the translators keep static state ---- */
static void prep_add_program(void* u, int vertex, const void* code, unsigned size)
{
    (void)u; if (!size || size > 0x10000u) return;
    if (g_prep.n_prog == g_prep.cap_prog) { const u32 c = g_prep.cap_prog ? g_prep.cap_prog * 2u : 1024u; prep_program* const t = realloc(g_prep.prog, c * sizeof *t); if (!t) return; g_prep.prog = t; g_prep.cap_prog = c; }
    u8* const c = malloc(size); if (!c) return; memcpy(c, code, size);
    const prep_program p = { vertex ? fnv1a(c, size, LD_HASH_SEED) : rsx_fp_structural_hash(c, size, LD_HASH_SEED), c, size, vertex ? 'V' : 'P' }; g_prep.prog[g_prep.n_prog++] = p;
}
static void prep_read_share(void* u, double done) { (void)u; g_prep.read = done < 0.0 ? 0.0 : done > 1.0 ? 1.0 : done; }
static int prep_program_cmp(const void* a, const void* b) { const prep_program *x = a, *y = b; return x->stage != y->stage ? (int)x->stage - (int)y->stage : x->hash < y->hash ? -1 : x->hash > y->hash; }
static void prep_part_done(u32 at, int ok, u32 weight)      /* under the lock */
{
    const u32 part = at < g_prep.end[0] ? 0u : at < g_prep.end[1] ? 1u : 2u; g_prep.left[part]--; g_prep.finished++; g_prep.failed += !ok; if (part < 2u) g_prep.weight_done += weight;
}
static DWORD WINAPI prep_text_thread(LPVOID unused)
{
    (void)unused; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);      /* all the others wait for it */
    const double t0 = prep_ms(); u32 made = 0, gone = 0, gone_extra = 0, bad = 0;
    const int read = g_rsx_start.programs ? g_rsx_start.programs(prep_add_program, prep_read_share, NULL) : -1; g_prep.read = 1.0;
    if (g_prep.n_prog) qsort(g_prep.prog, g_prep.n_prog, sizeof *g_prep.prog, prep_program_cmp);
    const double t1 = prep_ms(); u32 told = 0; char* const buf = malloc(LD_TEXT_CAP); static rsx_fp_constant_block fc;
    for (u32 q = 0; q < g_prep.nj; q++) {
        const u32 j = g_prep.job[q]; if (g_prep.stop) break; if (j >= g_prep.nv + g_prep.np || g_prep.sh[j].state != PREP_WAITS) continue;
        prep_shader* const s = &g_prep.sh[j]; const ld_vs_recipe* const v = &g_prep.v[s->stage == 'V' ? j : 0u]; const ld_ps_recipe* const p = &g_prep.p[s->stage == 'V' ? 0u : j - g_prep.nv];
        prep_program k; memset(&k, 0, sizeof k); k.stage = s->stage; k.hash = s->stage == 'V' ? v->prog : p->prog;
        const prep_program* const c = g_prep.n_prog ? bsearch(&k, g_prep.prog, g_prep.n_prog, sizeof k, prep_program_cmp) : NULL; int n = 0;
        if (!c || !buf) {
            if (s->extra) gone_extra++; else { gone++; if (!c && read == 0 && told++ < 8) fprintf(stderr, "[prepare] the game's files lack the %s program %016llx\n", s->stage == 'V' ? "vertex" : "fragment", (unsigned long long)k.hash); }
        }
        else {
            n = s->stage == 'V' ? ld_text_vs(c->code, c->size, v, buf, LD_TEXT_CAP) : rsx_fp_collect_constants(c->code, c->size, &fc) < 0 ? -1 : ld_text_ps(c->code, c->size, p, &fc, buf, LD_TEXT_CAP);
            if (n <= 0) { bad++; fprintf(stderr, "[prepare] %s program %016llx does not translate\n", s->stage == 'V' ? "vertex" : "fragment", (unsigned long long)k.hash); }
        }
        ld_text_name name = { 0, 0, 0 }; char* text = NULL; const void* code = NULL; u32 size = 0;
        if (n > 0) {
            made++; name.hash = fnv1a(buf, (u32)n, LD_HASH_SEED); name.length = (u32)n; code = rsx_store_get(ld_store(), s->stage, ld_text_key(name.hash, name.length), &size);
            if (s->stage == 'V') ld_name_put('V', v, sizeof *v, &name); else ld_name_put('P', p, sizeof *p, &name);
            if (!code && (text = malloc((size_t)n + 1u)) != NULL) memcpy(text, buf, (size_t)n + 1u);
        }
        AcquireSRWLockExclusive(&g_prep.lock);
        g_prep.missing = gone; s->name = name; s->text = text; s->code = code; s->size = size; s->state = code ? PREP_THERE : text ? PREP_TEXT : PREP_FAILED; if (s->extra && !c) s->extra = 2;
        if (!text) { g_prep.taken[q] = 1; prep_part_done(q, code != NULL || (s->extra && !c), s->cost * PREP_SHADER_COST); }
        ReleaseSRWLockExclusive(&g_prep.lock); WakeAllConditionVariable(&g_prep.cv);
    }
    for (u32 i = 0; i < g_prep.n_prog; i++) free((void*)g_prep.prog[i].code);
    fprintf(stderr, "[prepare] %u programs out of the game's files in %.0f ms%s, %u texts in %.0f ms; for %u of the list there is no program, %u do not translate%s\n", g_prep.n_prog, t1 - t0,
            read < 0 ? " (no files)" : read ? " (some files are missing or damaged)" : "", made, prep_ms() - t1, gone, bad, gone_extra ? "; some of what was met while playing belongs to files that are not there now" : "");
    free(g_prep.prog); g_prep.prog = NULL; free(buf); g_prep.missing = gone;
    prep_all_known(); InterlockedDecrement(&g_prep.reading); return 0;
}

/* ---- making ---- */
static void prep_done(u32 at, int ok, u32 weight) { AcquireSRWLockExclusive(&g_prep.lock); prep_part_done(at, ok, weight); ReleaseSRWLockExclusive(&g_prep.lock); WakeAllConditionVariable(&g_prep.cv); }
static void prep_make_shader(u32 at, prep_shader* s)
{
    ID3DBlob *b = NULL, *err = NULL; const HRESULT hr = ld_compile(s->text, s->name.length, s->stage == 'V' ? "xvs" : "xps", NULL, NULL, "main", s->stage == 'V' ? "vs_5_0" : "ps_5_0", 0, 0, &b, &err);
    u32 size = 0; const void* const code = SUCCEEDED(hr) ? rsx_store_get(ld_store(), s->stage, ld_text_key(s->name.hash, s->name.length), &size) : NULL;
    if (!code) fprintf(stderr, "[prepare] %s shader %016llx cannot be compiled: 0x%08lX %.300s\n", s->stage == 'V' ? "vertex" : "pixel", (unsigned long long)s->name.hash, (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
    if (b) b->lpVtbl->Release(b);
    if (err) err->lpVtbl->Release(err);
    AcquireSRWLockExclusive(&g_prep.lock); free(s->text); s->text = NULL; s->code = code; s->size = size; s->state = code ? PREP_THERE : PREP_FAILED; ReleaseSRWLockExclusive(&g_prep.lock);
    prep_done(at, code != NULL, s->cost * PREP_SHADER_COST);
}
static void prep_make_own(u32 at, u32 i)
{
    ID3DBlob *b = NULL, *err = NULL; const int ok = SUCCEEDED(ld_own_shader((int)i, &b, &err));
    if (!ok) fprintf(stderr, "[prepare] our own shader %u cannot be compiled: %.300s\n", i, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
    if (b) b->lpVtbl->Release(b);
    if (err) err->lpVtbl->Release(err);
    prep_done(at, ok, PREP_SHADER_COST);
}
static void prep_make_pipeline(u32 at, u32 i)
{
    const ld_list_link* const l = &g_prep.l[i]; const prep_shader *const v = &g_prep.sh[l->v], *const p = &g_prep.sh[g_prep.nv + l->p]; const int first = at < g_prep.end[1]; int ok = 0;
    if (v->state == PREP_THERE && p->state == PREP_THERE) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd; D3D12_INPUT_ELEMENT_DESC il[16]; u32 n; const u64 key = prep_describe(i, &pd, il, &n); ID3D12PipelineState* pso = pso_share_get(key);
        if (!pso) {      /* else a draw was faster */
            pd.VS.pShaderBytecode = v->code; pd.VS.BytecodeLength = v->size; pd.PS.pShaderBytecode = p->code; pd.PS.BytecodeLength = p->size; pd.InputLayout.pInputElementDescs = n ? il : NULL; pd.InputLayout.NumElements = n;
            const u64 t = prep_cycles(); const HRESULT hr = l->flags & LD_LINK_BOUNDS && g.dev2 ? ld_create_pso_depth_bounds(&pd, &pso) : ld_create_pso(&pd, &pso);
            const u64 took = prep_cycles() - t;
            if (FAILED(hr) || !pso) {
                pso = NULL; const HRESULT gone = g.dev->lpVtbl->GetDeviceRemovedReason(g.dev);
                fprintf(stderr, "[prepare] pipeline %016llx (vertex shader %016llx, pixel shader %016llx) cannot be made: 0x%08lX\n", (unsigned long long)key, (unsigned long long)v->name.hash, (unsigned long long)p->name.hash, (unsigned long)hr);
                if (gone != S_OK) { AcquireSRWLockExclusive(&g_prep.lock); if (!g_prep.stop) fprintf(stderr, "[prepare] the graphics card is gone (0x%08lX): stopped\n", (unsigned long)gone); g_prep.stop = 2; ReleaseSRWLockExclusive(&g_prep.lock); }
            } else if (first) { AcquireSRWLockExclusive(&g_prep.lock); g_prep.pipe_cycles += took; g_prep.pipe_n++; ReleaseSRWLockExclusive(&g_prep.lock); if (!g_prep.only) pso_share_put(key, pso); }
        }
        if (pso) { ok = 1; pso->lpVtbl->Release(pso); }
    } else ok = v->extra == 2 || p->extra == 2;      /* its files are not there any more */
    prep_done(at, ok, PREP_PIPE_COST);
}
/* The next thing that can be made now; ~0u = none. Under the lock. */
static u32 prep_next(void)
{
    const u32 n = g_prep.nv + g_prep.np;
    while (g_prep.next < g_prep.nj && g_prep.taken[g_prep.next]) g_prep.next++;
    for (u32 q = g_prep.next; q < g_prep.limit && q < g_prep.nj; q++) {
        if (g_prep.taken[q]) continue;
        const u32 j = g_prep.job[q];
        if (j >= PREP_OWN || (j < n ? g_prep.sh[j].state == PREP_TEXT : g_prep.sh[g_prep.l[j - n].v].state >= PREP_THERE && g_prep.sh[g_prep.nv + g_prep.l[j - n].p].state >= PREP_THERE)) { g_prep.taken[q] = 1; return q; }
    }
    return ~0u;
}
/* May this thread work? 1; 0 not now; -1 never again. While the start is held: all of them. Behind the title: half of them until the first part is there (two of
 * them also during a match, which asks for these very things), then two, and those hold still while a match runs. Under the lock. */
static int prep_may(int me)
{
    if (g_prep.holding) return 1;
    const int first = g_prep.left[0] + g_prep.left[1] != 0;
    if (me >= 2 && (!first || me >= g_prep.threads / 2)) return -1;
    return g_rsx_start.playing && g_rsx_start.playing() ? first && me < 2 : 1;
}
static DWORD WINAPI prep_thread(LPVOID me)
{
    for (int prio = THREAD_PRIORITY_NORMAL;;) {
        const int p = g_prep.holding ? THREAD_PRIORITY_NORMAL : g_prep.left[0] + g_prep.left[1] ? THREAD_PRIORITY_BELOW_NORMAL : THREAD_PRIORITY_LOWEST; if (p != prio) SetThreadPriority(GetCurrentThread(), prio = p);
        u32 q = ~0u; AcquireSRWLockExclusive(&g_prep.lock);
        while (!g_prep.stop && g_prep.finished < g_prep.nj && (g_prep.holding || g_prep.next < g_prep.limit)) {
            const int may = prep_may((int)(intptr_t)me); if (may < 0 || (may && (q = prep_next()) != ~0u)) break;
            SleepConditionVariableSRW(&g_prep.cv, &g_prep.lock, may ? 1000 : 200, 0);
        }
        ReleaseSRWLockExclusive(&g_prep.lock);
        if (q == ~0u) break;
        const u32 j = g_prep.job[q], n = g_prep.nv + g_prep.np; if (j >= PREP_OWN) prep_make_own(q, j - PREP_OWN); else if (j < n) prep_make_shader(q, &g_prep.sh[j]); else prep_make_pipeline(q, j - n);
    }
    AcquireSRWLockExclusive(&g_prep.lock); g_prep.running--; ReleaseSRWLockExclusive(&g_prep.lock); WakeAllConditionVariable(&g_prep.cv);
    return 0;
}
/* The renderer goes down while the program goes on (tests). */
static void ld_prepare_stop(void) { g_prep.stop = 1; WakeAllConditionVariable(&g_prep.cv); while (g_prep.running || g_prep.reading) Sleep(1); }

/* ---- which driver has them all? ---- */
typedef struct { u32 pipelines, cold; } prep_driver_rec;
static u64 prep_driver_key(void)
{
    char exe[RSX_STORE_PATH] = ""; GetModuleFileNameA(NULL, exe, sizeof exe); u64 k = fnv1a(exe, (u32)strlen(exe), ld_name_key('D', "", 0));      /* the driver keeps its store by the program's place */
    if (g_rsx_start.list) k = fnv1a(g_rsx_start.list, g_rsx_start.list_size, k);
    LUID id; g.dev->lpVtbl->GetAdapterLuid(g.dev, &id); IDXGIFactory4* f = NULL; IDXGIAdapter1* a = NULL; DXGI_ADAPTER_DESC1 d; LARGE_INTEGER v;
    if (SUCCEEDED(CreateDXGIFactory1(&IID_IDXGIFactory4, (void**)&f)) && f) {
        if (SUCCEEDED(f->lpVtbl->EnumAdapterByLuid(f, id, &IID_IDXGIAdapter1, (void**)&a)) && a) {
            if (SUCCEEDED(a->lpVtbl->GetDesc1(a, &d))) { const u32 c[4] = { d.VendorId, d.DeviceId, d.SubSysId, d.Revision }; k = fnv1a(c, sizeof c, k); }
            if (SUCCEEDED(a->lpVtbl->CheckInterfaceSupport(a, &IID_IDXGIDevice, &v))) k = fnv1a(&v.QuadPart, sizeof v.QuadPart, k);
            a->lpVtbl->Release(a);
        }
        f->lpVtbl->Release(f);
    }
    return k;
}
/* When the last pipeline is there: noted for the next start, which then leaves the second part alone. */
static DWORD WINAPI prep_end_thread(LPVOID unused)
{
    (void)unused; AcquireSRWLockExclusive(&g_prep.lock);
    while (!g_prep.stop && g_prep.finished < g_prep.limit && g_prep.running) SleepConditionVariableSRW(&g_prep.cv, &g_prep.lock, INFINITE, 0);
    const u32 done = g_prep.finished; const int all = !g_prep.stop && done >= g_prep.nj; ReleaseSRWLockExclusive(&g_prep.lock);
    if (all && !g_prep.missing) { const prep_driver_rec r = { g_prep.nj, (u32)g_prep.cold }; rsx_store_put(ld_store(), 'D', prep_driver_key(), &r, sizeof r); }
    fprintf(stderr, "[prepare] %s after %.1f s: %u of %u, %u could not be made; the store holds %.1f MB\n", done >= g_prep.limit ? "done" : "stopped", (prep_ms() - g_prep.t0) / 1000.0, done, g_prep.limit, g_prep.failed, (double)g_ld_store.size / 1e6);
    return 0;
}

/* ---- the start ---- */
static int prep_threads(void)      /* as many as this process may use, and memory for each: the compiler takes up to 100 MB */
{
    DWORD_PTR mine = 0, all = 0; int n = 0; GetProcessAffinityMask(GetCurrentProcess(), &mine, &all); for (; mine; mine &= mine - 1u) n++;
    MEMORYSTATUSEX m = { .dwLength = sizeof m }; GlobalMemoryStatusEx(&m); const int room = (int)((m.ullAvailPhys < m.ullAvailPageFile ? m.ullAvailPhys : m.ullAvailPageFile) / (150u << 20)) - 4;
    if (n > room) n = room;
    return n < 1 ? 1 : n > 32 ? 32 : n;
}
static int prep_begin(int only)      /* only: no title behind. 0 = nothing to do, -1 = no memory */
{
    g_prep.t0 = prep_ms(); g_prep.tsc0 = __rdtsc(); g_prep.holding = 1; g_prep.only = only;
    /* here, before any other thread asks for them (see ld_topology_gs) */
    ld_topology_gs(LD_TOPO_LINES); ld_topology_gs(LD_TOPO_POINTS);
    const char* const e = getenv("LD_PSO_PREWARM"); g_prep.want = e && !only ? atoi(e) : 2; if (!g_prep.want) return 0;
    if (!prep_load()) { fprintf(stderr, "[prepare] not enough memory\n"); g_prep.nl = 0; return -1; }
    u32 len; const prep_driver_rec* const d = rsx_store_get(ld_store(), 'D', prep_driver_key(), &len); const int had = d && len == sizeof *d; g_prep.cold = had ? (int)d->cold : 0;
    g_prep.second = g_prep.want > 1 && !had; prep_order(); g_prep.limit = g_prep.end[1];
    int texts = !g_prep.named; u32 n_sh = 0; for (u32 q = 0; q < g_prep.nj; q++) if (g_prep.job[q] < g_prep.nv + g_prep.np) { texts = 1; n_sh++; }
    fprintf(stderr, "[prepare] %u pipelines of the list and %u met while playing: %u to start with, %u more%s; %u shaders to be compiled first%s\n", g_prep.own_nl, g_prep.nl - g_prep.own_nl, g_prep.left[0] + g_prep.left[1], g_prep.left[2],
            had ? " (this driver has them)" : "", n_sh, texts ? "" : ", nothing to read");
    if (!g_prep.nj) return 0;
    if (g_prep.named) prep_all_known();
    g_prep.reads = texts; if (texts) { g_prep.reading = 1; const HANDLE h = CreateThread(NULL, 0, prep_text_thread, NULL, 0, NULL); if (!h) { g_prep.reading = 0; return -1; } CloseHandle(h); } else g_prep.read = 1.0;
    g_prep.threads = prep_threads();
    for (int t = 0; t < g_prep.threads; t++) {
        const HANDLE h = CreateThread(NULL, 1u << 20, prep_thread, (LPVOID)(intptr_t)t, CREATE_SUSPENDED, NULL); if (!h) break;
        AcquireSRWLockExclusive(&g_prep.lock); g_prep.running++; ReleaseSRWLockExclusive(&g_prep.lock);
        ResumeThread(h); CloseHandle(h);      /* as important as any other program while the start is held: on a PC with other work a second of it took half a minute at a lower priority */
    }
    return g_prep.running > 0;
}
/* Milliseconds of processor time a pipeline of the first part took: 1.2 to 2 when the driver has it, 18 when it has to make it (13700K; 2 to 4 times that on slower ones). */
static double prep_per(void)
{
    const double ms = prep_ms() - g_prep.t0, ticks = (double)(__rdtsc() - g_prep.tsc0); return g_prep.pipe_n && ticks > 0.0 ? (double)g_prep.pipe_cycles / g_prep.pipe_n * ms / ticks : 0.0;
}
/* The first part is there, or not waited for any longer: does the second one follow? Under the lock. */
static double prep_go_on(void)
{
    const double per = prep_per();
    if (!g_prep.second && g_prep.want > 1 && per > 9.0 && g_prep.cold < 2) { g_prep.second = 1; g_prep.cold++; }      /* the driver's store was emptied. One that never keeps anything is asked twice, not at every start */
    if (g_prep.second) g_prep.limit = g_prep.nj;
    return per;
}
/* How far the first part is, 0..1. The title's files are a tenth of it where they have to be read. */
static double prep_share(void) { const double w = g_prep.weight ? (double)g_prep.weight_done / (double)g_prep.weight : 1.0; return g_prep.reads ? 0.1 * g_prep.read + 0.9 * w : w; }
/* Once, when the device and the root signature exist, on the window's thread. */
static void ld_prepare_start(void* hwnd)
{
    if (prep_begin(0) <= 0) return;
    const char* const e = getenv("LD_PSO_PREWARM_WAIT"); const u32 all = g_prep.end[1]; int ask = 0, asked = 0;
    while (!e || atoi(e)) {
        AcquireSRWLockExclusive(&g_prep.lock); const u32 left = g_prep.left[0] + g_prep.left[1], front = g_prep.left[0]; const int over = g_prep.stop || !g_prep.running; const double share = prep_share(); ReleaseSRWLockExclusive(&g_prep.lock);
        if (g_rsx_start.pipelines) g_rsx_start.pipelines(all - left, all, share);
        if (!left || over) break;
        const double went = prep_ms() - g_prep.t0, rest = share > 0.02 ? went * (1.0 - share) / share : 1e9;
        if (!front && rest < 1200.0) break;      /* they are there before the title has its first picture */
        if (went > 700.0 && rest > 3000.0) ask = 1;
        if (g_rsx_start.now && g_rsx_start.now(ask)) { asked = 1; break; }
        MSG msg; while (hwnd && PeekMessageA(&msg, (HWND)hwnd, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        Sleep(10);
    }
    AcquireSRWLockExclusive(&g_prep.lock);
    const double per = prep_go_on(); const u32 left = g_prep.left[0] + g_prep.left[1]; g_prep.holding = 0;
    ReleaseSRWLockExclusive(&g_prep.lock); WakeAllConditionVariable(&g_prep.cv);
    fprintf(stderr, "[prepare] the start was held for %.0f ms: %u of %u%s, %.1f ms a pipeline%s\n", prep_ms() - g_prep.t0, all - left, all, asked ? ", the player goes on" : "", per, g_prep.second ? "; the second part is made behind the title" : "");
    const HANDLE h = g_prep.second || left ? CreateThread(NULL, 0, prep_end_thread, NULL, 0, NULL) : NULL; if (h) CloseHandle(h);
}
/* A draw's pipeline that nobody has made yet: noted for the next start, unless the list has it. Render thread. */
static void ld_prepare_note(const ld_vs_recipe* v, const ld_ps_recipe* p, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* pd, const D3D12_INPUT_ELEMENT_DESC* il, u32 n_in, u32 topo, int bounds, u64 key)
{
    if (!g_prep.named || g_prep.noted >= PREP_MOST_EXTRA || pso_share_known(key, 1)) return;
    ld_list_extra x; memset(&x, 0, sizeof x); x.v = *v; x.p = *p; x.p.bounds = 0; ld_state_of(&x.s, pd, topo); x.flags = bounds || p->bounds ? LD_LINK_BOUNDS : 0;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd2; D3D12_INPUT_ELEMENT_DESC il2[16]; u32 n2; ld_state_to(&x.s, v->inputs, &pd2, il2, &n2);
    if (pso_disk_key_of(0, 0, 0, 0, topo, il, n_in, pd) != pso_disk_key_of(0, 0, 0, 0, topo, il2, n2, &pd2)) return;      /* a vertex layout or state the record cannot say */
    g_prep.noted++; rsx_store_put(ld_store(), 'E', fnv1a(&x, sizeof x, LD_HASH_SEED), &x, sizeof x);
}

/* ---- the program that only prepares ---- */
static int ld_make_device(IDXGIFactory4** factory);      /* with the queue, the list and the depth bounds test */
static int make_root_signature(void);
/* Why the first part is not there although nothing of it is left to do (0: it is there). Under the lock. "ready" is what the setup of a player believes: when the title's files
 * could not be read, everything is "done" within a second, and what cannot be written is gone at the end. What is missing because a file of his disc is damaged is no reason. */
static int prep_empty(void)
{
    const u32 all = g_prep.end[1]; if (!ld_store()->ok) return g_ld_store.err == ERROR_DISK_FULL || g_ld_store.err == ERROR_HANDLE_DISK_FULL ? 4 : 6;
    return g_prep.missing > all / 2u ? 2 : g_prep.failed > all / 2u ? 1 : 0;
}
static int prep_keep(uint32_t kind) { return kind == 'X' || kind == 'E' || kind == 'D'; }
/* Everything, without a window. say(phase, done, all, share of the first part): "programs" "shaders" "ready" "more" "done", some four times a second.
 * No "ready" when the store cannot be written or more than half failed: then it ends at once, with the code that says why.
 * 0 all there; 1 some could not be made (stderr names them); 2 files of the title are missing or damaged; 3 no usable graphics card, or it went away; 4 no room to keep it;
 * 5 not enough memory; 6 the store cannot be written; 7 the program's own list is missing or damaged */
int rsx_live_draw_prepare(void (*say)(const char* phase, unsigned done, unsigned all, double share))
{
    IDXGIFactory4* f = NULL; if (ld_make_device(&f) != 0) return 3;
    if (f) f->lpVtbl->Release(f);
    if (make_root_signature() != 0) return 3;
    const int go = prep_begin(1); if (go < 0) return 5;
    if (!g_prep.own_nl) return 7;
    const u32 all = g_prep.end[1], more = g_prep.nj - all; int ready = 0, empty = !ld_store()->ok;
    while (!empty) {
        AcquireSRWLockExclusive(&g_prep.lock); const u32 left = g_prep.left[0] + g_prep.left[1], rest = g_prep.left[2]; const int over = g_prep.stop || !g_prep.running; const double share = prep_share(), read = g_prep.read; const u32 done = (u32)(all * (g_prep.weight ? (double)g_prep.weight_done / (double)g_prep.weight : 1.0)); ReleaseSRWLockExclusive(&g_prep.lock);
        if (left && !over) say(read < 1.0 ? "programs" : "shaders", read < 1.0 ? (unsigned)(read * 100.0) : done < all ? done : all - 1u, read < 1.0 ? 100u : all, share);      /* by the work in it: a shader is more than a pipeline */
        else if (left) break;
        else {
            if (!ready) {
                AcquireSRWLockExclusive(&g_prep.lock); empty = prep_empty(); ReleaseSRWLockExclusive(&g_prep.lock); if (empty) break;
                const char* const e = getenv("LD_TM_GPUFX"); if (e && atoi(e)) ld_tm_post_pipelines(DXGI_FORMAT_R8G8B8A8_UNORM);
                ready = 1; say("ready", all, all, 1.0); AcquireSRWLockExclusive(&g_prep.lock); prep_go_on(); ReleaseSRWLockExclusive(&g_prep.lock); WakeAllConditionVariable(&g_prep.cv);
            }
            if (!g_prep.second || !rest || over) break;
            say("more", more - rest, more, 1.0);
        }
        Sleep(ready ? 250 : 200);
    }
    const int gone = g_prep.stop; const u32 left = g_prep.left[0] + g_prep.left[1] + (g_prep.second ? g_prep.left[2] : 0u); g_prep.stop = g_prep.stop ? g_prep.stop : 1; WakeAllConditionVariable(&g_prep.cv); while (g_prep.running || g_prep.reading) Sleep(1);
    empty = empty ? prep_empty() : 0; if (empty) fprintf(stderr, "[prepare] NOT READY (%d): %u could not be made, for %u there is no program of the game%s\n", empty, g_prep.failed, g_prep.missing, g_ld_store.ok ? "" : "; the store cannot be written");
    if (!left && !g_prep.missing && g_prep.second) { const prep_driver_rec r = { g_prep.nj, 0 }; rsx_store_put(ld_store(), 'D', prep_driver_key(), &r, sizeof r); }
    if (!left && !g_prep.missing && !g_prep.failed && g_prep.second) rsx_store_sweep(ld_store(), prep_keep);      /* of older versions of this program */
    fprintf(stderr, "[prepare] %.1f s: %u of %u made, %u of them could not be; %.1f ms a pipeline; the store holds %.1f MB%s\n", (prep_ms() - g_prep.t0) / 1000.0, g_prep.finished, g_prep.limit, g_prep.failed,
            prep_per(), (double)g_ld_store.size / 1e6, g_ld_store.ok ? "" : " and cannot be written");
    if (!gone && !empty && !left) say("done", g_prep.limit, g_prep.limit, 1.0);
    /* given back in order: the driver writes its store when the device goes */
    IUnknown* const own[] = { (IUnknown*)g.rootsig_x, (IUnknown*)g.list1, (IUnknown*)g.dev2, (IUnknown*)g.list, (IUnknown*)g.alloc, (IUnknown*)g.queue, (IUnknown*)g.dev }; for (u32 i = 0; i < sizeof own / sizeof *own; i++) if (own[i]) own[i]->lpVtbl->Release(own[i]);
    return gone ? 3 : empty ? empty : left ? 5 : !g_ld_store.ok ? g_ld_store.err == ERROR_DISK_FULL || g_ld_store.err == ERROR_HANDLE_DISK_FULL ? 4 : 6 : g_prep.missing ? 2 : g_prep.failed ? 1 : 0;
}
#endif
