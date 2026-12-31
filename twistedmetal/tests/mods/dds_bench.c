// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Broken pictures of mods, without the game: the renderer's own reader (ps3recomp/libs/video/rsx_hd.h, hd_read and hd_texture) with the pictures of a folder
 * and with pictures spoilt here, on Windows' own software card (WARP), with its checker (the debug layer) if it is installed. dds_bench.bat <folder for the program> <folder of pictures> [how many spoilt ones]
 * Good: it goes to the end (built with the address checker: a byte read outside of a file ends it), and the card is still there. */
#define COBJMACROS
#define _CRT_SECURE_NO_WARNINGS
#include <initguid.h>
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef struct { u32 w, h; const u8* data; u32 row_bytes, rows; } tex_level_t;
typedef struct { u32 format, location, offset, width, height, cubemap; } rsx_dsp_texture;
typedef struct { ID3D12Resource* tex; u64 content_hash, made; u32 job; u8 hd, raw; } texcache_t;
static struct { ID3D12Device* dev; ID3D12GraphicsCommandList* list; texcache_t textures[4]; u64 fence_value; } g;
enum { TEX_FMT_BASE_MASK = 0x9F, TEX_FMT_DXT1 = 0x86, TEX_FMT_DXT23 = 0x87, TEX_FMT_DXT45 = 0x88 }; enum { LT_SHEET, LT_FILE };
#define LT_BEGIN(t) (void)0
#define LT_END(a, t) (void)0
#define LD_TP_HEAP_BYTES ((u64)64 << 20)
static u32 g_ld_frames, g_add_n, g_ehd_nkeys; static int g_evil_hd_on; static ID3D12Resource* old[64]; static u32 olds;
static void ld_evil_hd_init(void) { } static int ld_opt(int n) { (void)n; return 0; } static int sheet_index(u64 h) { (void)h; return -1; } static int ld_texture_is_volume(const rsx_dsp_texture* t) { (void)t; return 0; }
static ID3D12Resource* ld_sheet_texture(int i, const rsx_dsp_texture* t, const char* f, int from) { (void)i; (void)t; (void)f; (void)from; return NULL; }
static int ld_hd_file(u64 hash, const rsx_dsp_texture* t, char* path, size_t cap) { (void)hash; (void)t; (void)path; (void)cap; return 0; }
static void retire_texture(ID3D12Resource* r) { if (r) old[olds++] = r; }
static ID3D12Resource* ld_guest_buffer(D3D12_HEAP_TYPE type, UINT64 bytes)      /* as in rsx_live_draw.c */
{
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = type; D3D12_RESOURCE_DESC bd = {0}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = bytes; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1;
    bd.Format = DXGI_FORMAT_UNKNOWN; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; ID3D12Resource* b = NULL;
    return SUCCEEDED(ID3D12Device_CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void**)&b)) ? b : NULL;
}
static HRESULT ld_tp_create(const D3D12_RESOURCE_DESC* rd, D3D12_RESOURCE_STATES state, ID3D12Resource** out)
{
    D3D12_RESOURCE_ALLOCATION_INFO ai = {0}; const D3D12_HEAP_PROPERTIES hp = { D3D12_HEAP_TYPE_DEFAULT }; *out = NULL; g.dev->lpVtbl->GetResourceAllocationInfo(g.dev, &ai, 0, 1, rd);
    return ID3D12Device_CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, rd, state, NULL, &IID_ID3D12Resource, (void**)out);
}
#include "../../../ps3recomp/libs/video/rsx_hd.h"
static u64 texture_content_hash(const rsx_dsp_texture* t, int* readable) { (void)t; *readable = 0; return 0; } static void write_texture_srv(u32 index, const texcache_t* e) { (void)index; (void)e; }

static ID3D12CommandQueue* q; static ID3D12CommandAllocator* al; static ID3D12Fence* fe; static u64 fv; static u32 n_read, n_made, n_no, n_lost;
static void one(const char* path)
{
    hd_picture p; if (!hd_read(path, &p)) { n_no++; return; } n_read++; const D3D12_RESOURCE_DESC d = hd_desc(&p); ID3D12Resource* t = hd_texture(&p); if (t) { n_made++; retire_texture(t); }
    const HRESULT c = ID3D12GraphicsCommandList_Close(g.list); if (FAILED(c)) { if (n_lost++ < 20) printf("THE LIST IS NOT TAKEN (%08lX): %llu x %u, %u levels, kind %u\n", c, (unsigned long long)d.Width, d.Height, d.MipLevels, d.Format); }
    else { ID3D12CommandList* l = (ID3D12CommandList*)g.list; ID3D12CommandQueue_ExecuteCommandLists(q, 1, &l); ID3D12CommandQueue_Signal(q, fe, ++fv); if (ID3D12Fence_GetCompletedValue(fe) < fv) ID3D12Fence_SetEventOnCompletion(fe, fv, NULL); }
    if (FAILED(ID3D12Device_GetDeviceRemovedReason(g.dev))) { printf("THE CARD IS GONE after %s\n", path); exit(3); }
    while (olds) { ID3D12Resource* const r = old[--olds]; ID3D12Resource_Release(r); } ID3D12CommandAllocator_Reset(al); if (SUCCEEDED(c)) ID3D12GraphicsCommandList_Reset(g.list, al, NULL); else { ID3D12GraphicsCommandList_Release(g.list); ID3D12Device_CreateCommandList(g.dev, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, NULL, &IID_ID3D12GraphicsCommandList, (void**)&g.list); }
}
static u32 seed = 12345; static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
int main(int n, char** a)
{
    if (n < 3) return 2; ID3D12Debug* dbg = NULL; const int checked = SUCCEEDED(D3D12GetDebugInterface(&IID_ID3D12Debug, (void**)&dbg)); if (checked) ID3D12Debug_EnableDebugLayer(dbg);
    IDXGIFactory4* f = NULL; IDXGIAdapter* ad = NULL; CreateDXGIFactory1(&IID_IDXGIFactory4, (void**)&f); IDXGIFactory4_EnumWarpAdapter(f, &IID_IDXGIAdapter, (void**)&ad);
    if (FAILED(D3D12CreateDevice((IUnknown*)ad, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void**)&g.dev))) { puts("no device"); return 2; }
    const D3D12_COMMAND_QUEUE_DESC qd = {0}; ID3D12Device_CreateCommandQueue(g.dev, &qd, &IID_ID3D12CommandQueue, (void**)&q); ID3D12Device_CreateCommandAllocator(g.dev, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void**)&al);
    ID3D12Device_CreateCommandList(g.dev, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, NULL, &IID_ID3D12GraphicsCommandList, (void**)&g.list); ID3D12Device_CreateFence(g.dev, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void**)&fe);
    char pat[1024], path[2048]; snprintf(pat, sizeof pat, "%s\\*.dds", a[1]); WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd); if (h == INVALID_HANDLE_VALUE) { puts("no pictures there"); return 2; }
    do { snprintf(path, sizeof path, "%s\\%s", a[1], fd.cFileName); one(path); } while (FindNextFileA(h, &fd));
    printf("the folder: %u read, %u of them made a texture, %u refused\n", n_read, n_made, n_no); fflush(stdout); n_read = n_made = n_no = 0;
    static const u32 odd[] = { 0, 1, 2, 3, 4, 5, 7, 8, 12, 16, 60, 64, 128, 252, 256, 1024, 4096, 8192, 16384, 16388, 65536, 0x3FFFFFFF, 0x40000000, 0x40000001, 0x40000004, 0x7FFFFFFF, 0x80000000, 0x80000004, 0xFFFFFFFC, 0xFFFFFFFD, 0xFFFFFFFF };
    static const u32 kinds[] = { 98, 83, 71, 77, 28, 87, 0, 99, 0xFFFFFFFF }; static u8 b[300000]; const u32 many = (u32)atoi(a[2]);
    for (u32 i = 0; i < many; i++) {
        for (u32 k = 0; k < sizeof b / 4; k++) ((u32*)b)[k] = rnd(); memset(b, 0, 148); memcpy(b, "DDS ", 4); const u32 O = sizeof odd / 4; u32 v = 124; memcpy(b + 4, &v, 4);
        v = rnd() % 3 ? 4u << rnd() % 7 : odd[rnd() % O]; memcpy(b + 12, &v, 4); v = rnd() % 3 ? 4u << rnd() % 7 : odd[rnd() % O]; memcpy(b + 16, &v, 4); v = rnd() % 2 ? rnd() % 16 : odd[rnd() % O]; memcpy(b + 28, &v, 4);
        switch (rnd() % 4) { case 0: v = 32; memcpy(b + 88, &v, 4); v = rnd() % 2 ? 0x00FF0000u : 0xFFu; memcpy(b + 92, &v, 4); break; case 1: memcpy(b + 84, rnd() % 2 ? "DXT1" : "DXT5", 4); break; default: memcpy(b + 84, "DX10", 4); v = kinds[rnd() % 9]; memcpy(b + 128, &v, 4); }
        for (u32 k = rnd() % 4 ? 0 : 1 + rnd() % 6; k; k--) b[rnd() % 160] = (u8)rnd();
        const u32 len = rnd() % 5 ? 128 + rnd() % (sizeof b - 128) : rnd() % 260; snprintf(path, sizeof path, "%s\\spoilt.tmp", a[3]); FILE* o = fopen(path, "wb"); fwrite(b, 1, len, o); fclose(o); one(path); }
    remove(path); printf("spoilt here: %u read, %u of them made a texture, %u refused, %u lists not taken; Windows' checker %s\n", n_read, n_made, n_no, n_lost, checked ? "on" : "not installed"); return n_lost != 0;
}
