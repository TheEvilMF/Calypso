// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - players' own paint jobs without the renderer: rsx_livery.c on a device of its own. No window, no title.
 *   test_livery_card [<colour.dds> <finish.dds>]      a baked design; without: a small one of noise, written into the temporary folder
 * 1. A design from its two files and the same design from memory: every byte of every level on the card is the file's, and the three descriptors show the same pixels as a picture uploaded
 *    in the plain way.
 * 2. What can go wrong: no file, half a file, lengths that do not fit, 24 places taken: a state below 0 or 1, the factory paint, and the next design is right again.
 * 3. 16 designs come and go while it draws: no frame longer than without, and the render thread's part is a few microseconds.
 */
#include "rsx_livery.c"
#include <d3dcompiler.h>

static int bad, all;
static void ok(int good, const char* what) { all++; if (!good) bad++; printf("%s %s\n", good ? "ok   " : "WRONG", what); fflush(stdout); }
#define MUST(x) do { const HRESULT h_ = (x); if (FAILED(h_)) { printf("FAILED line %d: %08lX, device %08lX\n", __LINE__, (long)h_, D ? (long)ID3D12Device_GetDeviceRemovedReason(D) : 0L); exit(2); } } while (0)
enum { W = 1280, H = 720, REF = LIVERY_SLOTS, FACTORY = LIVERY_SLOTS + 3, RING = 4096 };
static ID3D12Device* D; static ID3D12CommandQueue* Q; static ID3D12Fence* F; static u64 value, done[2]; static HANDLE ev; static ID3D12CommandAllocator* A[2]; static ID3D12GraphicsCommandList* L; static u32 n_frame, ring;
static ID3D12DescriptorHeap *cpu, *gpu, *rtv; static u32 step; static ID3D12RootSignature* R; static ID3D12PipelineState* P; static ID3D12Resource *target, *back;
static double t_view, t_view_max;

static D3D12_CPU_DESCRIPTOR_HANDLE at(u32 slot) { D3D12_CPU_DESCRIPTOR_HANDLE h; ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(cpu, &h); h.ptr += (SIZE_T)slot * step; return h; }
static ID3D12Resource* buffer(u64 n, D3D12_HEAP_TYPE type)
{
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = type; D3D12_RESOURCE_DESC d = {0}; ID3D12Resource* r = NULL;
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = n; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    MUST(ID3D12Device_CreateCommittedResource(D, &hp, D3D12_HEAP_FLAG_NONE, &d, type == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&r)); return r;
}
static void until(u64 v) { if (ID3D12Fence_GetCompletedValue(F) < v) { MUST(ID3D12Fence_SetEventOnCompletion(F, v, ev)); WaitForSingleObject(ev, INFINITE); } }
static void begin(void) { const u32 k = n_frame & 1u; until(done[k]); MUST(ID3D12CommandAllocator_Reset(A[k])); MUST(ID3D12GraphicsCommandList_Reset(L, A[k], NULL)); }
static void end(void)      /* as rsx_live_draw_present */
{
    const double t = ms(); rsx_livery_frame(value + 1u); t_view = ms() - t; if (t_view > t_view_max) t_view_max = t_view;
    MUST(ID3D12GraphicsCommandList_Close(L)); ID3D12CommandList* l[1] = { (ID3D12CommandList*)L }; ID3D12CommandQueue_ExecuteCommandLists(Q, 1, l); MUST(ID3D12CommandQueue_Signal(Q, F, ++value)); done[n_frame++ & 1u] = value;
}
static void flip(ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) { D3D12_RESOURCE_BARRIER x = {0}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.pResource = r; x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; x.Transition.StateBefore = a; x.Transition.StateAfter = b; ID3D12GraphicsCommandList_ResourceBarrier(L, 1, &x); }
static void setup(void)
{
    MUST(D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void**)&D)); D3D12_COMMAND_QUEUE_DESC q = {0}; MUST(ID3D12Device_CreateCommandQueue(D, &q, &IID_ID3D12CommandQueue, (void**)&Q));
    MUST(ID3D12Device_CreateFence(D, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void**)&F)); ev = CreateEventA(NULL, FALSE, FALSE, NULL);
    for (int i = 0; i < 2; i++) MUST(ID3D12Device_CreateCommandAllocator(D, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void**)&A[i]));
    MUST(ID3D12Device_CreateCommandList(D, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, A[0], NULL, &IID_ID3D12GraphicsCommandList, (void**)&L)); ID3D12GraphicsCommandList_Close(L);
    D3D12_DESCRIPTOR_HEAP_DESC h = {0}; h.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; h.NumDescriptors = LIVERY_SLOTS + 6; MUST(ID3D12Device_CreateDescriptorHeap(D, &h, &IID_ID3D12DescriptorHeap, (void**)&cpu));
    h.NumDescriptors = RING; h.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE; MUST(ID3D12Device_CreateDescriptorHeap(D, &h, &IID_ID3D12DescriptorHeap, (void**)&gpu)); step = ID3D12Device_GetDescriptorHandleIncrementSize(D, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    h.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; h.NumDescriptors = 1; h.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE; MUST(ID3D12Device_CreateDescriptorHeap(D, &h, &IID_ID3D12DescriptorHeap, (void**)&rtv));
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = W; d.Height = H; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    MUST(ID3D12Device_CreateCommittedResource(D, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_RENDER_TARGET, NULL, &IID_ID3D12Resource, (void**)&target)); back = buffer((u64)W * 4 * H, D3D12_HEAP_TYPE_READBACK);
    D3D12_CPU_DESCRIPTOR_HANDLE r; ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(rtv, &r); ID3D12Device_CreateRenderTargetView(D, target, NULL, r);
    static const char hlsl[] =
        "Texture2DArray c:register(t0);Texture2D a:register(t1);Texture2DArray f:register(t2);SamplerState s:register(s0);cbuffer b:register(b0){uint work,n,of;}"
        "void vs(uint i:SV_VertexID,out float4 p:SV_Position,out float2 u:U){u=float2(i&1,i>>1)*2;p=float4((n+u.x)/of*2-1,1-u.y*2,0,1);}"
        "float4 ps(float4 p:SV_Position,float2 u:U):SV_Target{float y=frac(u.y)*4;float2 v=float2(u.x,frac(y));uint q=(uint)y;float4 r=q==0?a.Sample(s,v):q==1?c.Sample(s,float3(v,1)):q==2?f.Sample(s,float3(v,0)):f.Sample(s,float3(v,1));"
        "float4 z=r;for(uint i=0;i<work;i++)z=frac(z*1.37+sin(z.yzwx));return work?r+z*1e-4:r;}";
    ID3DBlob *v = NULL, *p = NULL, *e = NULL; D3DCompile(hlsl, sizeof hlsl - 1, "t", NULL, NULL, "vs", "vs_5_0", 0, 0, &v, &e); if (e) printf("%s\n", (char*)ID3D10Blob_GetBufferPointer(e)); D3DCompile(hlsl, sizeof hlsl - 1, "t", NULL, NULL, "ps", "ps_5_0", 0, 0, &p, &e); if (!v || !p) { if (e) printf("%s\n", (char*)ID3D10Blob_GetBufferPointer(e)); exit(2); }
    D3D12_DESCRIPTOR_RANGE ra = {0}; ra.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; ra.NumDescriptors = 3; D3D12_ROOT_PARAMETER rp[2]; memset(rp, 0, sizeof rp); rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[0].DescriptorTable.NumDescriptorRanges = 1; rp[0].DescriptorTable.pDescriptorRanges = &ra; rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[1].Constants.Num32BitValues = 3;
    D3D12_STATIC_SAMPLER_DESC sd = {0}; sd.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; sd.AddressU = sd.AddressV = sd.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP; sd.MaxLOD = 1000.f;
    D3D12_ROOT_SIGNATURE_DESC rs = {0}; rs.NumParameters = 2; rs.pParameters = rp; rs.NumStaticSamplers = 1; rs.pStaticSamplers = &sd; ID3DBlob* sb = NULL; MUST(D3D12SerializeRootSignature(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &sb, &e)); MUST(ID3D12Device_CreateRootSignature(D, 0, ID3D10Blob_GetBufferPointer(sb), ID3D10Blob_GetBufferSize(sb), &IID_ID3D12RootSignature, (void**)&R));
    D3D12_GRAPHICS_PIPELINE_STATE_DESC g = {0}; g.pRootSignature = R; g.VS.pShaderBytecode = ID3D10Blob_GetBufferPointer(v); g.VS.BytecodeLength = ID3D10Blob_GetBufferSize(v); g.PS.pShaderBytecode = ID3D10Blob_GetBufferPointer(p); g.PS.BytecodeLength = ID3D10Blob_GetBufferSize(p); g.BlendState.RenderTarget[0].RenderTargetWriteMask = 15; g.SampleMask = ~0u;
    g.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; g.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; g.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; g.NumRenderTargets = 1; g.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; g.SampleDesc.Count = 1; MUST(ID3D12Device_CreateGraphicsPipelineState(D, &g, &IID_ID3D12PipelineState, (void**)&P));
}
static void draw(u32 slot, u32 work, u32 n, u32 of)      /* column n of `of`: the three descriptors from `slot` on, in four stripes */
{
    D3D12_CPU_DESCRIPTOR_HANDLE to, r; D3D12_GPU_DESCRIPTOR_HANDLE t; const u32 k = ring; ring = (ring + 3u) % (RING - 3u); const u32 c[3] = { work, n, of }; const D3D12_VIEWPORT vp = { 0, 0, W, H, 0, 1 }; const D3D12_RECT sc = { (LONG)(W * n / of), 0, (LONG)(W * (n + 1u) / of), H };
    ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(gpu, &to); to.ptr += (SIZE_T)k * step; ID3D12DescriptorHeap_GetGPUDescriptorHandleForHeapStart(gpu, &t); t.ptr += (u64)k * step; ID3D12Device_CopyDescriptorsSimple(D, 3, to, at(slot), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(rtv, &r); ID3D12GraphicsCommandList_SetDescriptorHeaps(L, 1, &gpu); ID3D12GraphicsCommandList_SetGraphicsRootSignature(L, R); ID3D12GraphicsCommandList_SetPipelineState(L, P); ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(L, 0, t); ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(L, 1, 3, c, 0);
    ID3D12GraphicsCommandList_RSSetViewports(L, 1, &vp); ID3D12GraphicsCommandList_RSSetScissorRects(L, 1, &sc); ID3D12GraphicsCommandList_OMSetRenderTargets(L, 1, &r, FALSE, NULL); ID3D12GraphicsCommandList_IASetPrimitiveTopology(L, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ID3D12GraphicsCommandList_DrawInstanced(L, 3, 1, 0, 0);
}
static u8* pixels(u32 slot)      /* what the three descriptors from `slot` on show */
{
    begin(); draw(slot, 0, 0, 1); flip(target, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE); D3D12_TEXTURE_COPY_LOCATION a = {0}, b = {0}; a.pResource = target; b.pResource = back; b.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    b.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM; b.PlacedFootprint.Footprint.Width = W; b.PlacedFootprint.Footprint.Height = H; b.PlacedFootprint.Footprint.Depth = 1; b.PlacedFootprint.Footprint.RowPitch = W * 4; ID3D12GraphicsCommandList_CopyTextureRegion(L, &b, 0, 0, 0, &a, NULL);
    flip(target, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); end(); until(value); u8 *m = NULL, *o = (u8*)malloc(W * 4 * H); MUST(ID3D12Resource_Map(back, 0, NULL, (void**)&m)); memcpy(o, m, W * 4 * H); ID3D12Resource_Unmap(back, 0, NULL); return o;
}
typedef struct { u8* file; u32 bytes, w, sheets, mips; } dds;
static dds read_dds(const char* p) { dds r = {0}; FILE* f = fopen(p, "rb"); if (!f) { printf("no %s\n", p); exit(2); } fseek(f, 0, SEEK_END); r.bytes = (u32)ftell(f) - HEAD; fseek(f, 0, SEEK_SET); r.file = (u8*)malloc(r.bytes + HEAD); if (fread(r.file, 1, r.bytes + HEAD, f) != r.bytes + HEAD) exit(2); fclose(f); r.w = ((u32*)r.file)[4]; r.mips = ((u32*)r.file)[7]; r.sheets = ((u32*)r.file)[35]; return r; }
static void footprints(ID3D12Resource* t, D3D12_PLACED_SUBRESOURCE_FOOTPRINT* fp, UINT* rows, UINT64* row, u32 n, UINT64* total) { D3D12_RESOURCE_DESC d; ID3D12Resource_GetDesc(t, &d); ID3D12Device_GetCopyableFootprints(D, &d, 0, n, 0, fp, rows, row, total); }
static int same_bytes(ID3D12Resource* t, const dds* f)      /* every level of every sheet against the file */
{
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[26]; UINT rows[26]; UINT64 row[26], total; const u32 n = f->mips * f->sheets; footprints(t, fp, rows, row, n, &total); ID3D12Resource* b = buffer(total, D3D12_HEAP_TYPE_READBACK); begin();
    for (u32 i = 0; i < n; i++) { D3D12_TEXTURE_COPY_LOCATION s = {0}, d = {0}; s.pResource = t; s.SubresourceIndex = i; d.pResource = b; d.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; d.PlacedFootprint = fp[i]; ID3D12GraphicsCommandList_CopyTextureRegion(L, &d, 0, 0, 0, &s, NULL); }
    end(); until(value); const u8 *m = NULL, *want = f->file + HEAD; int same = 1; MUST(ID3D12Resource_Map(b, 0, NULL, (void**)&m)); for (u32 i = 0; i < n; i++) for (u32 y = 0; y < rows[i]; y++, want += row[i]) same &= !memcmp(m + fp[i].Offset + (u64)y * fp[i].Footprint.RowPitch, want, row[i]);
    same &= want == f->file + HEAD + f->bytes; ID3D12Resource_Release(b); return same;
}
static void plain(const dds* f, u32 slot0, int finish)      /* uploaded in the plain way, for comparison */
{
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = f->w; d.Height = f->w; d.DepthOrArraySize = (UINT16)f->sheets; d.MipLevels = (UINT16)f->mips; d.Format = DXGI_FORMAT_BC7_UNORM; d.SampleDesc.Count = 1; ID3D12Resource* t = NULL;
    MUST(ID3D12Device_CreateCommittedResource(D, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&t)); D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[26]; UINT rows[26]; UINT64 row[26], total; const u32 n = f->mips * f->sheets; footprints(t, fp, rows, row, n, &total);
    ID3D12Resource* b = buffer(total, D3D12_HEAP_TYPE_UPLOAD); u8* m = NULL; const u8* s = f->file + HEAD; MUST(ID3D12Resource_Map(b, 0, NULL, (void**)&m)); for (u32 i = 0; i < n; i++) for (u32 y = 0; y < rows[i]; y++, s += row[i]) memcpy(m + fp[i].Offset + (u64)y * fp[i].Footprint.RowPitch, s, row[i]); begin();
    for (u32 i = 0; i < n; i++) { D3D12_TEXTURE_COPY_LOCATION a = {0}, c = {0}; a.pResource = b; a.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; a.PlacedFootprint = fp[i]; c.pResource = t; c.SubresourceIndex = i; ID3D12GraphicsCommandList_CopyTextureRegion(L, &c, 0, 0, 0, &a, NULL); }
    flip(t, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); end(); until(value); ID3D12Resource_Release(b);
    D3D12_SHADER_RESOURCE_VIEW_DESC v; memset(&v, 0, sizeof v); v.Format = DXGI_FORMAT_BC7_UNORM; v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY; v.Texture2DArray.MipLevels = f->mips; v.Texture2DArray.ArraySize = f->sheets; ID3D12Device_CreateShaderResourceView(D, t, &v, at(slot0 + (finish ? 2u : 0u)));
    if (!finish) { memset(&v.Texture2DArray, 0, sizeof v.Texture2DArray); v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = f->mips; ID3D12Device_CreateShaderResourceView(D, t, &v, at(slot0 + 1u)); }
}
static void noise(const char* p, u32 w, u32 seed) { u32 h[HEAD / 4] = {0}; memcpy(h, "DDS ", 4); h[1] = 124; h[2] = 0xA1007; h[3] = h[4] = w; h[7] = levels(w); h[19] = 32; h[20] = 4; memcpy(h + 21, "DX10", 4); h[32] = 98; h[33] = 3; h[35] = 2; FILE* f = fopen(p, "wb"); if (!f) exit(2); fwrite(h, 1, HEAD, f); for (u32 i = 0; i < sheet_bytes(w) * 2 / 4; i++) { seed = seed * 1664525u + 1013904223u; const u32 v = i & 3 ? seed : (seed & ~0x7Fu) | 0x40u; fwrite(&v, 1, 4, f); } fclose(f); }
static int wait_state(u32 design, int below) { for (int i = 0; i < 4000; i++) { const int s = rsx_live_draw_livery_state(design); if (s < 0 || s >= below) return s; begin(); end(); Sleep(1); } return 99; }

/* ---- 3: come and go ---- */
static dds C, N, C2, N2; static const char *pc, *pn; static volatile LONG go, stop_; static u8* pic[17]; static volatile LONG came;
static DWORD WINAPI title(LPVOID x)      /* the title's threads: a design comes, is bound to its car, stays a while, goes */
{
    (void)x; u32 next = 100, have[16] = {0};
    while (!stop_) {
        if (!go) { for (u32 i = 0; i < 16; i++) if (have[i]) { rsx_live_draw_livery_drop(have[i]); have[i] = 0; } Sleep(1); continue; }
        for (u32 i = 0; i < 16 && go; i++) {
            if (have[i]) rsx_live_draw_livery_drop(have[i]);
            have[i] = i < 4 ? ++next : 0x80000000u + ++next;      /* 4 of the player's own from files, 12 of others from memory */
            if (i < 4) rsx_live_draw_livery_load(have[i], pc, pn, NULL); else rsx_live_draw_livery_load_mem(have[i], C2.w, N2.w, 2, C2.file + HEAD, C2.bytes, N2.file + HEAD, N2.bytes, NULL);
            for (u32 k = 1; k <= 16; k++) rsx_live_draw_livery_bind((int)k, 3, k == i + 1u ? have[i] : have[k - 1u]);
            for (int t = 0; t < 400 && rsx_live_draw_livery_state(have[i]) == 1; t++) Sleep(1);
            if (rsx_live_draw_livery_state(have[i]) == 2) InterlockedIncrement(&came);
            Sleep(2);
        }
    }
    return 0;
}
static int up(const void* a, const void* b) { const double x = *(const double*)a, y = *(const double*)b; return x < y ? -1 : x > y; }
static double T[2][40000]; static u32 nT[2];
static void smaller(const dds* f, dds* o, u32 w) { const u32 skip = sheet_bytes(f->w) - sheet_bytes(w), n = sheet_bytes(w); o->w = w; o->sheets = 2; o->mips = levels(w); o->bytes = n * 2; o->file = (u8*)malloc(HEAD + n * 2); memcpy(o->file + HEAD, f->file + HEAD + skip, n); memcpy(o->file + HEAD + n, f->file + HEAD + skip + n + skip, n); }

int main(int argc, char** argv)
{
    char tc[MAX_PATH + 40], tn[MAX_PATH + 40], half[MAX_PATH + 40], dir[MAX_PATH]; GetTempPathA(MAX_PATH, dir); snprintf(tc, sizeof tc, "%stest_livery_%lu_c.dds", dir, GetCurrentProcessId()); snprintf(tn, sizeof tn, "%stest_livery_%lu_n.dds", dir, GetCurrentProcessId()); snprintf(half, sizeof half, "%stest_livery_%lu_h.dds", dir, GetCurrentProcessId());
    if (argc > 2) { pc = argv[1]; pn = argv[2]; } else { noise(tc, 512, 1); noise(tn, 256, 2); pc = tc; pn = tn; }
    setup(); C = read_dds(pc); N = read_dds(pn);
    static const float look[16] = { .5f, .25f, 700, 1,  .1f, .2f, .3f, .4f,  .6f };
    rsx_live_draw_livery_load(1, pc, pn, look);                 /* before the renderer stands */
    ok(rsx_live_draw_livery_state(1) == 1 && rsx_live_draw_livery_state(2) == 0, "asked for before the renderer stands: on its way; one nobody asked for: 0");
    rsx_livery_open(D, F, at);
    rsx_live_draw_livery_load_mem(0x80000001u, C.w, N.w, C.sheets, C.file + HEAD, C.bytes, N.file + HEAD, N.bytes, look);
    /* two cars side by side, the same car file: two pictures, two designs */
    for (int i = 0; i < 17; i++) { pic[i] = (u8*)malloc(0x55570); memset(pic[i], i < 2 ? 7 : i, 0x55570); }
    const u32 a = rsx_live_draw_livery_stamp(pic[0], 0x55570, 0, 9, 1), b = rsx_live_draw_livery_stamp(pic[1], 0x55570, 1, 9, 0x80000001u), c = rsx_live_draw_livery_stamp(pic[2], 0x55570, 2, 9, 0);
    ok(a && b && c && a != b && b != c, "three cars, three numbers");
    ok(wait_state(1, 2) == 2 && wait_state(0x80000001u, 2) == 2, "both are ready"); begin(); end();
    const int pa = rsx_livery_place(a), pb = rsx_livery_place(b); ok(pa >= 0 && pb >= 0 && pa != pb && rsx_livery_place(c) < 0 && rsx_livery_place(0) < 0 && rsx_livery_live == 2, "each on its own car, the third wears the factory paint");
    ok(!memcmp(rsx_livery_params((u32)pa), look, sizeof look) && !memcmp(rsx_livery_params((u32)pb), look, sizeof look), "the look comes with both");
    if (pa < 0 || pb < 0) return 1;
    ok(same_bytes(s_spot[pa].tex[0], &C) && same_bytes(s_spot[pa].tex[1], &N), "from files: every byte of every level of both sheets is on the card");
    ok(same_bytes(s_spot[pb].tex[0], &C) && same_bytes(s_spot[pb].tex[1], &N), "from memory: the same");
    plain(&C, REF, 0); plain(&N, REF, 1); { u8 *x = pixels((u32)pa * 3u), *y = pixels((u32)pb * 3u), *z = pixels(REF); u32 d = 0; for (u32 i = 4; i < W * 4 * H; i++) d += z[i] != z[i - 4];
        ok(!memcmp(x, y, W * 4 * H), "load and load_mem: the same pixels"); ok(!memcmp(x, z, W * 4 * H) && d > 1000u, "and the same as a picture uploaded in the plain way, through all three descriptors"); free(x); free(y); free(z); }
    { rsx_dsp_texture t; memset(&t, 0, sizeof t); t.format = 0xA8; t.dimension = 2; t.width = t.height = 512; u64 h0 = 0, h1 = 0; u8 tail[32]; u8* q = (u8*)malloc(0x55570); memset(q, 7, 0x55570); h0 = livery_hash(q, 0x55570);
      ok(rsx_livery_hash(&t, pic[0], 0x55570, &h1) && rsx_livery_number(&t, pic[0], 0x55570) == a && h1 == h0 && rsx_livery_tail(&t, pic[0], 0x55570, tail) && !memcmp(tail, q, 32), "the marked picture is read as if the mark were not there");
      ok(!rsx_livery_hash(&t, q, 0x55570, &h1) && !rsx_livery_number(&t, q, 0x55570), "a picture without a mark is none of ours"); t.format = 0xA6; ok(!rsx_livery_hash(&t, pic[0], 0x55570, &h1), "nor is one of another format"); free(q); }

    /* 2 */
    { FILE* f = fopen(half, "wb"); fwrite(C.file, 1, HEAD + C.bytes / 2, f); fclose(f); }
    rsx_live_draw_livery_load(11, "Z:/no such file.dds", pn, NULL); rsx_live_draw_livery_load(12, half, pn, NULL); rsx_live_draw_livery_load(13, pc, half, NULL); rsx_live_draw_livery_load_mem(14, C.w, N.w, 2, C.file + HEAD, C.bytes - 16, N.file + HEAD, N.bytes, NULL);
    ok(wait_state(11, 2) < 0 && wait_state(12, 2) < 0 && wait_state(13, 2) < 0 && wait_state(14, 2) < 0, "no file, half a file, a wrong length: a state below 0");
    rsx_live_draw_livery_bind(2, 9, 12); begin(); end(); ok(rsx_livery_place(c) < 0, "... and the factory paint");
    DeleteFileA(half); CopyFileA(pc, half, FALSE); rsx_live_draw_livery_load(12, half, pn, NULL); ok(wait_state(12, 2) == 2, "the same number again, now with a good file: ready"); begin(); end(); { const int p = rsx_livery_place(c); ok(p >= 0 && same_bytes(s_spot[p].tex[0], &C), "... and right"); }
    DeleteFileA(half);
    rsx_live_draw_livery_drop(1); begin(); end(); ok(rsx_livery_place(a) < 0 && rsx_live_draw_livery_state(1) == 0 && rsx_livery_place(b) == pb, "dropped: the factory paint with the next frame, the car beside it keeps its design");
    for (int i = 0; i < 200 && s_spot[pa].phase != FREE; i++) { begin(); end(); Sleep(1); } ok(s_spot[pa].phase == FREE && !s_spot[pa].tex[0], "and the card has its memory back");
    smaller(&C, &C2, C.w > 2048 ? 2048 : C.w); smaller(&N, &N2, N.w > 512 ? 512 : N.w);
    for (u32 i = 0; i < 24; i++) rsx_live_draw_livery_load_mem(200 + i, C2.w, N2.w, 2, C2.file + HEAD, C2.bytes, N2.file + HEAD, N2.bytes, NULL);
    for (int i = 0; i < 3000; i++) { int n = 0; for (u32 k = 0; k < 24; k++) n += rsx_live_draw_livery_state(200 + k) == 2; if (n >= 22) break; begin(); end(); Sleep(1); } for (int i = 0; i < 50; i++) { begin(); end(); Sleep(1); }
    { int n = 0; for (u32 k = 0; k < 24; k++) n += rsx_live_draw_livery_state(200 + k) == 2; ok(n == 22 && rsx_live_draw_livery_state(223) == 1, "24 places: two that are too many wait"); }
    rsx_live_draw_livery_drop(200); rsx_live_draw_livery_drop(222); ok(wait_state(223, 2) == 2 && !rsx_live_draw_livery_state(222), "one goes: the next comes; one that is dropped while it waits never comes"); for (u32 k = 0; k < 24; k++) rsx_live_draw_livery_drop(200 + k);
    rsx_live_draw_livery_drop(12); rsx_live_draw_livery_drop(0x80000001u); for (int i = 0; i < 400; i++) { begin(); end(); int n = 0; for (int k = 0; k < LIVERY_PLACES; k++) n += s_spot[k].phase != FREE; if (!n) break; Sleep(1); } { int n = 0; for (int k = 0; k < LIVERY_PLACES; k++) n += s_spot[k].phase != FREE; ok(!n && !rsx_livery_live, "all gone, all places free"); }

    /* 3 */
    for (int i = 0; i < 3; i++) ID3D12Device_CopyDescriptorsSimple(D, 1, at(FACTORY + (u32)i), at(REF + (u32)i), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    u32 id[17]; for (u32 k = 1; k <= 16; k++) id[k] = rsx_live_draw_livery_stamp(pic[k], 0x55570, (int)k, 3, 0);
    /* other programs' work shall not be read as ours: this thread, which mostly waits for the card, goes first, then the two that bring the designs */
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); SetThreadPriority(s_thread, THREAD_PRIORITY_HIGHEST);
    u32 work = 8; for (;; work = work * 3 / 2) { double best = 1e9; for (int i = 0; i < 12; i++) { const double t = ms(); begin(); for (u32 k = 0; k < 16; k++) draw(FACTORY, work, k, 16); end(); until(value); if (ms() - t < best) best = ms() - t; } if (best > 4.0 || work > 100000) break; }      /* a frame of 4 ms */
    HANDLE th = CreateThread(NULL, 0, title, NULL, 0, NULL); SetThreadPriority(th, THREAD_PRIORITY_HIGHEST); const int rounds = argc > 3 ? atoi(argv[3]) : 8; u32 shown = 0; t_view_max = 0;
    for (int r = 0; r < rounds * 2; r++) {
        const int on = r & 1; InterlockedExchange(&go, on); double last = 0;
        for (int i = 0; i < 260; i++) {
            begin(); for (u32 k = 0; k < 16; k++) { const int p = rsx_livery_place(id[k + 1]); shown += p >= 0; draw(p < 0 ? (u32)FACTORY : (u32)p * 3u, work, k, 16); } end();
            const double t = ms(); if (i > 60 && nT[on] < 40000) T[on][nT[on]++] = t - last; last = t;      /* the first 60: what is left of the round before */
        }
    }
    stop_ = 1; go = 0; WaitForSingleObject(th, INFINITE);
    for (int k = 0; k < 2; k++) { qsort(T[k], nT[k], sizeof(double), up); printf("      %s: %u frames, median %.2f ms, 99 of 100 below %.2f, 999 of 1000 below %.2f, longest %.2f\n", k ? "designs come and go" : "without            ", nT[k], T[k][nT[k] / 2], T[k][nT[k] * 99 / 100], T[k][nT[k] * 999 / 1000], T[k][nT[k] - 1]); }
    printf("      %ld designs came in (4 at %u/%u from files, 12 at %u/%u from memory, in turn), %u times one was drawn; the render thread's own part at most %.3f ms\n", came, C.w, N.w, C2.w, N2.w, shown, t_view_max);
    ok(came >= 16 && shown > 1000u, "designs really came and were drawn"); ok(t_view_max < 0.5, "the render thread's part of it: below half a millisecond");
    ok(T[1][nT[1] * 999 / 1000] <= T[0][nT[0] * 999 / 1000] * 1.1 + 0.5 && T[1][nT[1] - 1] <= T[0][nT[0] - 1] * 1.1 + 0.5, "no frame longer than without");
    MUST(ID3D12Device_GetDeviceRemovedReason(D)); until(value); rsx_livery_close(); ok(!s_thread && !s_dev, "closed"); DeleteFileA(tc); DeleteFileA(tn);
    printf("%d of %d checks passed\n", all - bad, all); return bad != 0;
}
