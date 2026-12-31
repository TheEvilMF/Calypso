// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Shaders and pipelines that are there already: compiled code on disk (rsx_store.h), which text a program of the title gives, and the pipelines made so far by what
 * they are made of. Included by rsx_live_draw.c ahead of everything that compiles a shader; every D3DCompile of that file is an ld_compile. Any thread. */
#ifndef RSX_SHADERS_H
#define RSX_SHADERS_H
#include "rsx_store.h"
#include "rsx_wine.h"
#define LD_HASH_SEED 1469598103934665603ull

/* Kinds of records in the store: V, P = code of a vertex or pixel shader of the title, by its text; X = of one of our own passes; N = the name of the text that a
 * recipe gives; E = a pipeline met while playing that the list lacks, D = a graphics driver that has them all (rsx_prepare.h). */
static rsx_store g_ld_store;
static INIT_ONCE g_ld_store_once = INIT_ONCE_STATIC_INIT;
static volatile LONG g_ld_n_compiled, g_ld_n_kept;
/* The folder of what is kept about shaders and the graphics card (made when missing); 0 = nothing is kept. */
static int ld_store_dir(char* dir, size_t size)
{
    const char* const e = getenv("RSX_SHADER_CACHE_DIR"); if (getenv("RSX_NO_SHADER_DISK_CACHE")) return 0;
    if (e && *e) { snprintf(dir, size, "%s", e); CreateDirectoryA(dir, NULL); return 1; }
    /* beside the program, not in the current directory: every start has to find the same one */
    char exe[RSX_STORE_PATH - 64]; DWORD n = GetModuleFileNameA(NULL, exe, sizeof exe); while (n && exe[n - 1] != '\\' && exe[n - 1] != '/') n--;
    snprintf(dir, size, "%.*scache", (int)n, exe); CreateDirectoryA(dir, NULL);
    snprintf(dir, size, "%.*scache\\rsx_shader_cache_v2", (int)n, exe); CreateDirectoryA(dir, NULL);
    return 1;
}
static BOOL CALLBACK ld_store_first(PINIT_ONCE once, PVOID unused, PVOID* unused2)
{
    (void)once; (void)unused; (void)unused2;
    char dir[RSX_STORE_PATH - 32], path[RSX_STORE_PATH] = "";
    if (ld_store_dir(dir, sizeof dir)) snprintf(path, sizeof path, "%s\\shaders.store", dir);
    LARGE_INTEGER f, t0, t1; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    const int ok = rsx_store_open(&g_ld_store, path);
    QueryPerformanceCounter(&t1);
    fprintf(stderr, "[shaders] %s: %u records, %.1f MB, read in %.0f ms%s\n", path[0] ? path : "no file (RSX_NO_SHADER_DISK_CACHE)", g_ld_store.n, (double)g_ld_store.size / 1e6,
            1000.0 * (double)(t1.QuadPart - t0.QuadPart) / (double)f.QuadPart, ok || !path[0] ? "" : "; it cannot be written: what is made now is gone at the end");
    if (g_ld_store.damaged) fprintf(stderr, "[shaders] %u damaged places in it passed over, what was there is made again\n", g_ld_store.damaged);
    return TRUE;
}
static rsx_store* ld_store(void) { InitOnceExecuteOnce(&g_ld_store_once, ld_store_first, NULL, NULL); return &g_ld_store; }

/* A text's name in the store: its hash and its length. */
static u64 ld_text_key(u64 hash, u32 length) { return fnv1a(&length, sizeof length, hash); }
/* D3DCompile, with its arguments; the code comes from the store when this source has been compiled before. The title's own shaders are named xvs and xps.
 * out = NULL: only a question, S_OK = it is in the store, E_PENDING = it would have to be compiled. */
static HRESULT ld_compile(const void* src, size_t n, const char* name, const D3D_SHADER_MACRO* def, ID3DInclude* inc, const char* entry, const char* target,
                          UINT flags, UINT flags2, ID3DBlob** out, ID3DBlob** err)
{
    const u32 kind = !strcmp(name, "xvs") ? 'V' : !strcmp(name, "xps") ? 'P' : 'X'; u64 h = fnv1a(src, (u32)n, LD_HASH_SEED);
    if (kind == 'X') {
        for (const D3D_SHADER_MACRO* d = def; d && d->Name; d++) { h = fnv1a(d->Name, (u32)strlen(d->Name) + 1u, h); h = fnv1a(d->Definition, (u32)strlen(d->Definition) + 1u, h); }
        h = fnv1a(entry, (u32)strlen(entry) + 1u, h); h = fnv1a(target, (u32)strlen(target) + 1u, h); h = fnv1a(&flags, sizeof flags, h);
    }
    const u64 key = ld_text_key(h, (u32)n); u32 len; const void* const code = rsx_store_get(ld_store(), kind, key, &len);
    if (!out) return code && len ? S_OK : E_PENDING;
    if (code && len && SUCCEEDED(D3DCreateBlob(len, out))) { memcpy((*out)->lpVtbl->GetBufferPointer(*out), code, len); InterlockedIncrement(&g_ld_n_kept); return S_OK; }
    const HRESULT hr = ld_wine() ? ld_wine_compile(src, n, name, def, inc, entry, target, flags, flags2, out, err) : D3DCompile(src, n, name, def, inc, entry, target, flags, flags2, out, err);
    if (SUCCEEDED(hr) && *out) { InterlockedIncrement(&g_ld_n_compiled); rsx_store_put(ld_store(), kind, key, (*out)->lpVtbl->GetBufferPointer(*out), (u32)(*out)->lpVtbl->GetBufferSize(*out)); }
    return hr;
}

/* What a draw adds to a program of the title: from both rsx_texts.h makes the text of a shader. Compared and hashed as bytes: no hidden padding, unused bytes 0. */
typedef struct {
    u64 prog;                       /* fnv1a of the program's words */
    u32 branch_bits, start;         /* SET_TRANSFORM_BRANCH_BITS when the program tests it; the slot it was loaded to when it has flow control, else 0 */
    u16 inputs;                     /* vertex attributes of the layout */
    u8 vtex, over;                  /* vertex texture units; bit 0: squeezed towards the middle over a wide view (g_ld_over_view); from bit 1 on the planes it is cut at (ld_user_clip) */
    u32 zero;
} ld_vs_recipe;
typedef struct {
    u64 prog;                       /* rsx_fp_structural_hash: the program without its inline constants */
    u32 ctrl;                       /* 32-bit exports, depth export (ld_recipe_ctrl) */
    u16 cube, vol, x32, unnorm;     /* units: cube map; volume; float over an RGBA8 surface; coordinates in texels */
    u8 srgb, alpha, acc, bounds;    /* sRGB encode of the output; alpha test: function - 0x200 + 1, 0 = none; bit 0: a light's own part only (ld_acc_form), bit 1: only some pixels of every 2x2 (ld_fade_mask), bits 2, 3: a car with a player's own paint job in a match, in the menus (livery_form.h); on a card without the depth bounds test: the program makes it */
    u8 gamma[16], expand[16];       /* per unit: lanes decoded from sRGB, lanes re-centred */
    rsx_fp_shadow_desc shadow[16];  /* per unit: depth comparison */
} ld_ps_recipe;
/* The name of the text that a recipe gives, without making the text. Good for this build of the program only: the next one may write it differently. */
typedef struct { u64 hash; u32 length, zero; } ld_text_name;
static u64 ld_name_key(u32 stage, const void* recipe, u32 n)
{
    static u64 build;
    if (!build) {
        const u8* const m = (const u8*)GetModuleHandleA(NULL); const IMAGE_NT_HEADERS* const h = (const IMAGE_NT_HEADERS*)(m + ((const IMAGE_DOS_HEADER*)m)->e_lfanew);
        const u32 is[2] = { h->FileHeader.TimeDateStamp, h->OptionalHeader.SizeOfImage }; u64 b = fnv1a(is, sizeof is, LD_HASH_SEED);
        const char* const bias = getenv("LD_SHADOW_BIAS"); if (bias) b = fnv1a(bias, (u32)strlen(bias), b);      /* the translator writes it into the text */
        build = b ? b : 1u;
    }
    return fnv1a(recipe, n, build ^ stage);
}
static int ld_name_get(u32 stage, const void* recipe, u32 n, ld_text_name* out)
{
    u32 len; const void* const p = rsx_store_get(ld_store(), 'N', ld_name_key(stage, recipe, n), &len);
    if (!p || len != sizeof *out) return 0;
    memcpy(out, p, sizeof *out); return 1;
}
static void ld_name_put(u32 stage, const void* recipe, u32 n, const ld_text_name* name) { rsx_store_put(ld_store(), 'N', ld_name_key(stage, recipe, n), name, sizeof *name); }

/* Finished pipelines by what they are made of (pso_disk_key_of). A draw-time key says more than the pipeline needs: some 17,000 of Twisted Metal's lead to 7,000
 * pipelines. Holds one reference to each. A key may be there without its pipeline: known, and not made yet or in the driver's own store only. */
#define PSO_SHARE_SLOTS 65536u                  /* a power of two */
#define PSO_SHARE_DB 0xD3B07384D113EDECull      /* xor on the key: with the depth bounds test it is another pipeline */
static struct { SRWLOCK lock; struct { u64 key; ID3D12PipelineState* pso; u8 used; } *slot; u32 n; } g_share = { SRWLOCK_INIT, NULL, 0 };
static u32 pso_share_find(u64 key, int add)     /* under the lock; ~0u = not there / no room */
{
    if (!g_share.slot && (!add || !(g_share.slot = calloc(PSO_SHARE_SLOTS, sizeof *g_share.slot)))) return ~0u;
    u32 i = (u32)((key * 0x9E3779B97F4A7C15ull) >> 40) & (PSO_SHARE_SLOTS - 1u);
    for (; g_share.slot[i].used; i = (i + 1u) & (PSO_SHARE_SLOTS - 1u)) if (g_share.slot[i].key == key) return i;
    if (!add || g_share.n >= PSO_SHARE_SLOTS / 4u * 3u) return ~0u;
    g_share.slot[i].key = key; g_share.slot[i].used = 1; g_share.n++;
    return i;
}
/* The pipeline, with a reference for the caller; NULL = not made yet. */
static ID3D12PipelineState* pso_share_get(u64 key)
{
    ID3D12PipelineState* pso = NULL;
    AcquireSRWLockShared(&g_share.lock);
    const u32 i = pso_share_find(key, 0);
    if (i != ~0u && g_share.slot[i].pso) { pso = g_share.slot[i].pso; pso->lpVtbl->AddRef(pso); }
    ReleaseSRWLockShared(&g_share.lock);
    return pso;
}
static void pso_share_put(u64 key, ID3D12PipelineState* pso)
{
    if (!pso) return;
    AcquireSRWLockExclusive(&g_share.lock);
    const u32 i = pso_share_find(key, 1);
    if (i != ~0u && !g_share.slot[i].pso) { g_share.slot[i].pso = pso; pso->lpVtbl->AddRef(pso); }
    ReleaseSRWLockExclusive(&g_share.lock);
}
/* 1: known already. Else it is from now on, if add. */
static int pso_share_known(u64 key, int add)
{
    AcquireSRWLockExclusive(&g_share.lock);
    const int is = pso_share_find(key, 0) != ~0u; if (!is && add) pso_share_find(key, 1);
    ReleaseSRWLockExclusive(&g_share.lock);
    return is;
}
#endif
