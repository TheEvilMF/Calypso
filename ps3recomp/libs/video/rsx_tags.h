// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#ifndef RSX_TAGS_H
#define RSX_TAGS_H
/* Names and bars of health over the cars and the marks on the map, for somebody who watches a match (tm_watch_draw.cpp): one draw of up to RSX_TAG_QUADS quads right over the frame and the map, under every other layer.
 * The title's thread works them out for each of its frames and hands the list over with the frame's number; the thread that presents takes the one that belongs to the
 * picture it shows (as rsx_storm.h), else the names would run ahead of the cars. The letters are one picture, made anew only when a name changes; a bar costs no upload.
 * Pipeline and letters come from a helper thread of the program. Nobody watches: one number is read a frame. Included once, by rsx_layers.h. */

#define TAG_SETS   8
#define TAG_BLOCK  ((u32)((sizeof(rsx_tag_quad) * RSX_TAG_QUADS + 255u) & ~255u))
#define TAG_BLOCKS 4u      /* used in turn; two frames are under way at most */

typedef struct { ID3D12Resource *tex, *up; u32 w, h, pitch, number; } tag_letters_t;
static volatile LONG g_tags_on;      /* there has been a list a moment ago */
static SRWLOCK g_tags_lock = SRWLOCK_INIT;
static struct {
    struct { u32 frame, letters; int n; rsx_tag_quad q[RSX_TAG_QUADS]; } set[TAG_SETS]; u32 put;      /* under the lock */
    tag_letters_t* volatile next; volatile LONG lost;                                                  /* letters on their way; they are gone from the card */
    ID3D12Resource* tex; u32 letters, turn; int n;                                                     /* the thread that presents */
    ID3D12RootSignature* rs; ID3D12PipelineState* pso[3]; ID3D12Resource* blocks; u8* mem;             /* the helper */
} g_tags;

static void ld_tags_again(void) { if (g_tags.tex) { g_tags.letters = 0; InterlockedExchange(&g_tags.lost, 1); } }
static int tags_ready(void)      /* the list of this picture goes into its block */
{
    if (g_tags.next) {
        tag_letters_t* const p = (tag_letters_t*)InterlockedExchangePointer((PVOID volatile*)&g_tags.next, NULL);
        if (p) {
            if (g_tags.tex) retire_texture(g_tags.tex);
            g_tags.tex = p->tex; g_tags.letters = p->number; srv_write(SRV_TAGS_SLOT, p->tex);
            lay_copy(p->tex, p->up, p->w, p->h, p->pitch, DXGI_FORMAT_R8G8_UNORM); free(p);
        }
    }
    g_tags.n = 0; if (!g_tags.pso[g_ld_hdr] || !g_tags.tex || !g_tags.mem) return 0;
    const u32 want = rsx_upscale_frame(); u32 old = TAG_SETS, k = TAG_SETS, turn = (g_tags.turn + 1u) % TAG_BLOCKS;
    AcquireSRWLockShared(&g_tags_lock);
    for (u32 i = 0; i < TAG_SETS; i++) if (want - g_tags.set[i].frame < old) { old = want - g_tags.set[i].frame; k = i; }
    if (k < TAG_SETS && g_tags.set[k].n > 0 && g_tags.set[k].letters == g_tags.letters) { g_tags.n = g_tags.set[k].n; memcpy(g_tags.mem + turn * TAG_BLOCK, g_tags.set[k].q, sizeof(rsx_tag_quad) * (size_t)g_tags.n); }
    ReleaseSRWLockShared(&g_tags_lock);
    if (g_tags.n) g_tags.turn = turn; return g_tags.n;
}
static void tags_draw(void)      /* the back buffer is the target, the heaps are set (ld_layers_draw) */
{
    const D3D12_GPU_DESCRIPTOR_HANDLE table = lay_table(SRV_TAGS_SLOT); if (!table.ptr) return;
    const float c[4] = { 2.0f / (float)g.bb_w, 2.0f / (float)g.bb_h, g_hdr_v.white, 0.0f };
    const D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)g.bb_w, (float)g.bb_h, 0.0f, 1.0f };
    g.list->lpVtbl->SetPipelineState(g.list, g_tags.pso[g_ld_hdr]); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_tags.rs);
    const int told = ld_numbers_set(0, c, 4);
    g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 1, g_tags.blocks->lpVtbl->GetGPUVirtualAddress(g_tags.blocks) + g_tags.turn * TAG_BLOCK);
    g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 2, table);
    g.list->lpVtbl->RSSetViewports(g.list, 1, &vp);
    g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    if (told) g.list->lpVtbl->DrawInstanced(g.list, 4, (UINT)g_tags.n, 0, 0);
}

/* The title's thread: the quads of its frame `frame` (0x0194B524), made with the letters of that number. n 0: nothing in this one. */
void rsx_live_draw_tags(u32 frame, const rsx_tag_quad* q, int n, u32 letters)
{
    if (n > RSX_TAG_QUADS) n = RSX_TAG_QUADS; if (n <= 0 && !g_tags_on) return;
    AcquireSRWLockExclusive(&g_tags_lock);
    u32 k = 0; while (k < TAG_SETS && g_tags.set[k].frame != frame) k++; if (k == TAG_SETS) k = g_tags.put++ % TAG_SETS;
    g_tags.set[k].frame = frame; g_tags.set[k].letters = letters; g_tags.set[k].n = n > 0 ? n : 0; if (n > 0) memcpy(g_tags.set[k].q, q, sizeof *q * (size_t)n);
    int any = 0; for (u32 i = 0; i < TAG_SETS; i++) any |= g_tags.set[i].n > 0; InterlockedExchange(&g_tags_on, any);
    ReleaseSRWLockExclusive(&g_tags_lock);
}
int rsx_live_draw_tags_letters(const u8* rg, u32 w, u32 h, u32 number)      /* a helper thread. 0 = no memory */
{
    tag_letters_t* p = g.ready ? (tag_letters_t*)calloc(1, sizeof *p) : NULL; if (!p) return 0;
    p->w = w; p->h = h; p->number = number;
    p->up = lay_staging(rg, w, h, 2u, &p->pitch); p->tex = p->up ? lay_texture(w, h, DXGI_FORMAT_R8G8_UNORM) : NULL;
    const int ok = p->tex != NULL;
    if (ok) { InterlockedExchange(&g_tags.lost, 0); p = (tag_letters_t*)InterlockedExchangePointer((PVOID volatile*)&g_tags.next, p); }
    if (p) { if (p->tex) p->tex->lpVtbl->Release(p->tex); if (p->up) p->up->lpVtbl->Release(p->up); free(p); }      /* these failed, or were never taken */
    return ok;
}
int rsx_live_draw_tags_lost(void) { return (int)g_tags.lost; }
int rsx_live_draw_tags_open(void)      /* a helper thread: the pipeline for the window as it is now. Nothing to do: at once */
{
    const int hdr = g_ld_hdr;
    static const char src[] =
        "#define PAPER paper\n"
        "cbuffer C : register(b0) { float2 px; float paper, spare; };\n"
        "cbuffer Q : register(b1) { float4 q[1152]; };\n"      /* for each: its corners, its place in the letters (below 0: a plain area or a shape), its colour */
        "Texture2D<float2> t0 : register(t0); SamplerState s0 : register(s0);\n"
        "struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; nointerpolation float4 r : R; nointerpolation float4 c : C; nointerpolation float3 s : S; };\n"
        "V vs(uint v : SV_VertexID, uint i : SV_InstanceID) {\n"
        "    const float4 r = q[3 * i], u = q[3 * i + 1]; const float2 k = float2(v & 1, v >> 1); const float rim = u.x < -1.5 ? 3 : u.x < 0;\n"
        "    const float2 at = lerp(r.xy - rim, r.zw + rim, k);\n"
        "    V o; o.p = float4(at.x * px.x - 1, 1 - at.y * px.y, 0, 1); o.uv = lerp(u.xy, u.zw, k); o.r = rim > 0 ? r : float4(-1e6, -1e6, 1e6, 1e6); o.c = q[3 * i + 2]; o.s = u.xyz; return o; }\n"
        LAY_HLSL
        /* how far p lies outside of the shape, in pixels; h: half its box */
        "float shape(float2 p, float2 h, float3 s) {\n"
        "    if (s.x > -2.5) { float2 a; sincos(s.y, a.x, a.y); const float r = h.x - s.z; p = float2(abs(p.x * a.y + p.y * a.x), p.x * a.x - p.y * a.y) / r; return max(dot(p - float2(0, 1), float2(0.9285, 0.3714)), dot(p - float2(0, -0.42), float2(-0.4668, -0.8845))) * r; }\n"
        "    if (s.x > -3.5) { const float r = h.x - s.z, w = 0.24 * r; const float2 a = float2(abs(p.x - p.y), abs(p.x + p.y)) * 0.7071; return min(max(a.x - w, a.y - r), max(a.y - w, a.x - r)); }\n"
        "    if (s.x > -4.5) return abs(length(p) - h.x + s.z * 0.5) - s.z * 0.5;\n"
        "    const float2 d = normalize(float2(h.x, s.y > 0.5 ? -h.y : h.y) + 1e-4); return max(abs(p.x * d.y - p.y * d.x) - s.z * 0.5, abs(dot(p, d)) - length(h)); }\n"
        "float4 ps(V i) : SV_Target {\n"
        "    if (i.s.x < -1.5) { const float d = shape(i.p.xy - (i.r.xy + i.r.zw) * 0.5, (i.r.zw - i.r.xy) * 0.5, i.s); const float a = saturate(0.5 - d) * i.c.a; return put(i.c.rgb * a, i.s.x > -3.5 ? max(a, saturate(0.5 - d + i.s.z) * 0.85 * i.c.a) : a); }\n"
        "    if (i.r.x > -1e5) { const float2 e = saturate(min(i.p.xy - i.r.xy, i.r.zw - i.p.xy) + 0.5); const float a = i.c.a * e.x * e.y; return put(i.c.rgb * a, a); }\n"      /* its edges may lie between pixels: it moves without steps */
        "    const float2 l = t0.SampleLevel(s0, i.uv, 0); return put(i.c.rgb * l.x * i.c.a, l.y * i.c.a); }\n";
    typedef char tag_quads[RSX_TAG_QUADS * 3 == 1152 && sizeof(rsx_tag_quad) == 48 ? 1 : -1];
    if (g_tags.pso[hdr]) return 1; if (!g.ready) return 0;
    if (!g_tags.rs) {
        D3D12_DESCRIPTOR_RANGE range = {0}; range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; range.NumDescriptors = 1;
        D3D12_ROOT_PARAMETER rp[3] = {0};
        ld_numbers_param(&rp[0], 0, 4, D3D12_SHADER_VISIBILITY_ALL);
        rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[1].Descriptor.ShaderRegister = 1;
        rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[2].DescriptorTable.NumDescriptorRanges = 1; rp[2].DescriptorTable.pDescriptorRanges = &range;
        rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC sm = {0}; sm.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; sm.AddressU = sm.AddressV = sm.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; sm.MaxLOD = D3D12_FLOAT32_MAX; sm.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 3; rd.pParameters = rp; rd.NumStaticSamplers = 1; rd.pStaticSamplers = &sm; ID3DBlob *sig = NULL, *err = NULL;
        if (SUCCEEDED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)))
            g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_tags.rs);
        if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err);
    }
    if (!g_tags.blocks) g_tags.blocks = ld_guest_buffer(D3D12_HEAP_TYPE_UPLOAD, TAG_BLOCK * TAG_BLOCKS);
    if (!g_tags.blocks || (!g_tags.mem && FAILED(g_tags.blocks->lpVtbl->Map(g_tags.blocks, 0, NULL, (void**)&g_tags.mem)))) return 0;
    g_tags.pso[hdr] = lay_pipeline(g_tags.rs, src, sizeof src - 1u, "tags", hdr);      /* last: from here on it is drawn */
    return g_tags.pso[hdr] != NULL;
}
#endif
