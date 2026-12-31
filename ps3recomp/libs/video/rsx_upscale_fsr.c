// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* AMD FSR upscaling through the FSR SDK 2.x interface (amd_fidelityfx_loader_dx12.dll + amd_fidelityfx_upscaler_dx12.dll), plain C.
 * The helper that describes a D3D12 resource exists only for C++ in AMD's header; res() below is the same table for the formats used here. */
#ifdef _WIN32
#include "rsx_upscale_engine.h"
#if __has_include("ffx_upscale.h")
#include "ffx_upscale.h"
#include "dx12/ffx_api_dx12.h"

static struct {
    HMODULE dll; ID3D12Device* dev;
    PfnFfxCreateContext Create; PfnFfxDestroyContext Destroy; PfnFfxQuery Query; PfnFfxDispatch Dispatch; PfnFfxConfigure Configure;
    ffxContext ctx[UP_VIEWS]; u64 id[16]; char name[16][32]; int n; u32 flags;
} F;

static void fsr_say(uint32_t type, const wchar_t* m) { static int n; if (n++ < 40) fprintf(stderr, "[upscale] fsr %s: %ls\n", type == FFX_API_MESSAGE_TYPE_ERROR ? "ERROR" : "warning", m); }

/* The versions this card can run: asked with the device, so FSR 4 (machine learning) is only in the list where it works. */
static int fsr_open(ID3D12Device* dev, IDXGIAdapter1* ad, const wchar_t* dir, const wchar_t* data, char* why, size_t n)
{
    (void)data;
    if (up_software(ad)) { snprintf(why, n, "Needs a graphics card."); return 0; }
    wchar_t p[MAX_PATH * 2], u[MAX_PATH * 2]; _snwprintf(p, MAX_PATH * 2, L"%ls\\amd_fidelityfx_loader_dx12.dll", dir); _snwprintf(u, MAX_PATH * 2, L"%ls\\amd_fidelityfx_upscaler_dx12.dll", dir);
    if ((!up_whole(p) || !up_whole(u))) { snprintf(why, n, "An FSR file is missing or damaged."); return 0; }
    F.dll = LoadLibraryExW(p, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!F.dll) { snprintf(why, n, "An FSR file is missing or damaged."); fprintf(stderr, "[upscale] fsr: error %lu\n", GetLastError()); return 0; }
    F.Create = (PfnFfxCreateContext)(void*)GetProcAddress(F.dll, "ffxCreateContext"); F.Destroy = (PfnFfxDestroyContext)(void*)GetProcAddress(F.dll, "ffxDestroyContext");
    F.Query = (PfnFfxQuery)(void*)GetProcAddress(F.dll, "ffxQuery"); F.Dispatch = (PfnFfxDispatch)(void*)GetProcAddress(F.dll, "ffxDispatch");
    F.Configure = (PfnFfxConfigure)(void*)GetProcAddress(F.dll, "ffxConfigure");
    if (!F.Create || !F.Destroy || !F.Query || !F.Dispatch || !F.Configure) { snprintf(why, n, "An FSR file is missing or damaged."); fprintf(stderr, "[upscale] fsr: the loader lacks one of the five functions\n"); return 0; }
    F.dev = dev;
    struct ffxQueryDescGetVersions q; memset(&q, 0, sizeof q);
    q.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS; q.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE; q.device = dev;
    u64 count = 16; const char* names[16] = {0}; q.outputCount = &count; q.versionIds = F.id; q.versionNames = names;
    const ffxReturnCode_t r = F.Query(NULL, &q.header);
    if (r == FFX_API_RETURN_NO_PROVIDER) { snprintf(why, n, "An FSR file is missing or damaged."); return 0; }      /* the loader found no upscaler DLL next to it */
    if (r != FFX_API_RETURN_OK || !count) { snprintf(why, n, "FSR does not run on this card."); fprintf(stderr, "[upscale] fsr: no version for this card (%u, %llu)\n", r, (unsigned long long)count); return 0; }
    F.n = count > 16 ? 16 : (int)count;
    for (int i = 0; i < F.n; i++) { snprintf(F.name[i], 32, "%s", names[i] ? names[i] : "?"); fprintf(stderr, "[upscale] fsr: version %d: %s (id 0x%llX)\n", i, F.name[i], (unsigned long long)F.id[i]); }
    return 1;
}
static int fsr_size(int mode, u32 ow, u32 oh, u32* rw, u32* rh)
{
    struct ffxCreateBackendDX12Desc b; memset(&b, 0, sizeof b); b.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12; b.device = F.dev;
    struct ffxQueryDescUpscaleGetRenderResolutionFromQualityMode q; memset(&q, 0, sizeof q);
    q.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE; q.header.pNext = &b.header;
    q.displayWidth = ow; q.displayHeight = oh; q.qualityMode = (uint32_t)mode; q.pOutRenderWidth = rw; q.pOutRenderHeight = rh;   /* our order of modes is theirs */
    const ffxReturnCode_t r = F.Query(NULL, &q.header);
    if (g_up_verbose) fprintf(stderr, "[upscale] fsr: mode %d for %ux%u: %u render %ux%u\n", mode, ow, oh, r, *rw, *rh);
    return r == FFX_API_RETURN_OK && *rw && *rh;
}
/* AMD's library throws a C++ exception when a picture of its own is not to be had (card full), and nobody behind this call would catch it: the whole program ended.
 * It is an answer like any other: FSR does not start, the picture is drawn without it. */
static ffxReturnCode_t fsr_create(ffxContext* ctx, ffxCreateContextDescHeader* d)
{
    __try { return F.Create(ctx, d, NULL); }
    __except (GetExceptionCode() == 0xE06D7363u ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { fprintf(stderr, "[upscale] fsr: the library gave up while it was starting (no room on the card?)\n"); return FFX_API_RETURN_ERROR_RUNTIME_ERROR; }
}
/* model: 0 = the newest version that runs here; else the version whose name starts with that number (2, 3, 4) */
static int fsr_make(ID3D12GraphicsCommandList* l, int mode, u32 rw, u32 rh, u32 ow, u32 oh, u32 flags, int model, int view)
{
    (void)l; (void)mode; ffxContext* const ctx = &F.ctx[view];
    struct ffxCreateBackendDX12Desc b; memset(&b, 0, sizeof b); b.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12; b.device = F.dev;
    struct ffxCreateContextDescUpscaleVersion v; memset(&v, 0, sizeof v); v.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION; v.version = FFX_UPSCALER_VERSION; v.header.pNext = &b.header;
    struct ffxOverrideVersion o; memset(&o, 0, sizeof o); o.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION; o.header.pNext = &v.header;
    struct ffxCreateContextDescUpscale c; memset(&c, 0, sizeof c); c.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE; c.header.pNext = &v.header;
    if (model) for (int i = 0; i < F.n; i++) { const char* d = strpbrk(F.name[i], "0123456789"); if (d && *d == '0' + model) { o.versionId = F.id[i]; c.header.pNext = &o.header; break; } }
    if (model && !o.versionId) { fprintf(stderr, "[upscale] fsr: no version %d here\n", model); return 0; }
    c.flags = (flags & UP_HDR ? FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE : FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE) | (flags & UP_AUTOEXP ? FFX_UPSCALE_ENABLE_AUTO_EXPOSURE : 0) |
              (flags & UP_DYNRES ? FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION : 0) | (flags & UP_CHECK ? FFX_UPSCALE_ENABLE_DEBUG_CHECKING : 0);
    c.maxRenderSize.width = rw; c.maxRenderSize.height = rh; c.maxUpscaleSize.width = ow; c.maxUpscaleSize.height = oh; c.fpMessage = fsr_say;
    F.flags = flags;
    const ffxReturnCode_t r = fsr_create(ctx, &c.header);
    if (r != FFX_API_RETURN_OK) { fprintf(stderr, "[upscale] fsr: create %ux%u -> %ux%u: %u\n", rw, rh, ow, oh, r); *ctx = NULL; return 0; }
    struct ffxQueryGetProviderVersion q; memset(&q, 0, sizeof q); q.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
    if (F.Query(ctx, &q.header) == FFX_API_RETURN_OK && g_up_verbose) fprintf(stderr, "[upscale] fsr: made with %s\n", q.versionName ? q.versionName : "?");
    return 1;
}
static struct FfxApiResource res(ID3D12Resource* r, u32 state)
{
    struct FfxApiResource o; memset(&o, 0, sizeof o); o.resource = r; o.state = state;
    if (!r) return o;
    D3D12_RESOURCE_DESC d; r->lpVtbl->GetDesc(r, &d);
    o.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D; o.description.width = (u32)d.Width; o.description.height = d.Height; o.description.depth = d.DepthOrArraySize;
    o.description.mipCount = d.MipLevels; o.description.usage = d.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS ? FFX_API_RESOURCE_USAGE_UAV : FFX_API_RESOURCE_USAGE_READ_ONLY;
    switch (d.Format) {
    case DXGI_FORMAT_R16G16B16A16_FLOAT: o.description.format = FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT; break;
    case DXGI_FORMAT_R8G8B8A8_UNORM: o.description.format = FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM; break;
    case DXGI_FORMAT_R16G16_FLOAT: o.description.format = FFX_API_SURFACE_FORMAT_R16G16_FLOAT; break;
    case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_R32_FLOAT: o.description.format = FFX_API_SURFACE_FORMAT_R32_FLOAT; break;
    case DXGI_FORMAT_R16_FLOAT: o.description.format = FFX_API_SURFACE_FORMAT_R16_FLOAT; break;
    case DXGI_FORMAT_R8_UNORM: o.description.format = FFX_API_SURFACE_FORMAT_R8_UNORM; break;
    default: fprintf(stderr, "[upscale] fsr: format %d is not in the table\n", (int)d.Format); break;
    }
    return o;
}
static int fsr_draw(const up_frame* f)
{
    if (!F.ctx[f->view]) return 0;
    struct ffxDispatchDescUpscale d; memset(&d, 0, sizeof d); d.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    d.commandList = f->list; d.color = res(f->color, FFX_API_RESOURCE_STATE_COMPUTE_READ); d.depth = res(f->depth, FFX_API_RESOURCE_STATE_COMPUTE_READ);
    d.motionVectors = res(f->motion, FFX_API_RESOURCE_STATE_COMPUTE_READ); d.exposure = res(f->exposure, FFX_API_RESOURCE_STATE_COMPUTE_READ);
    d.reactive = res(f->reactive, FFX_API_RESOURCE_STATE_COMPUTE_READ); d.transparencyAndComposition = res(f->composition, FFX_API_RESOURCE_STATE_COMPUTE_READ); d.output = res(f->out, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    d.jitterOffset.x = f->jx; d.jitterOffset.y = f->jy; d.motionVectorScale.x = f->mvx; d.motionVectorScale.y = f->mvy;
    d.renderSize.width = f->rw; d.renderSize.height = f->rh; d.upscaleSize.width = f->ow; d.upscaleSize.height = f->oh;
    d.frameTimeDelta = f->dt_ms; d.preExposure = 1.0f; d.reset = f->reset != 0; d.cameraNear = f->znear; d.cameraFar = f->zfar; d.cameraFovAngleVertical = f->fovy;
    d.viewSpaceToMetersFactor = 1.0f; d.flags = F.flags & UP_HDR ? 0u : (u32)FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB;
    const ffxReturnCode_t r = F.Dispatch(&F.ctx[f->view], &d.header);
    if (r != FFX_API_RETURN_OK) { static int said; if (said++ < 4) fprintf(stderr, "[upscale] fsr: dispatch: %u\n", r); return 0; }
    return 1;
}
static u64 fsr_memory(void)
{
    struct FfxApiEffectMemoryUsage m; memset(&m, 0, sizeof m);
    struct ffxQueryDescUpscaleGetGPUMemoryUsage q; memset(&q, 0, sizeof q); q.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GPU_MEMORY_USAGE; q.gpuMemoryUsageUpscaler = &m;
    u64 b = 0; for (int i = 0; i < UP_VIEWS; i++) if (F.ctx[i] && F.Query(&F.ctx[i], &q.header) == FFX_API_RETURN_OK) b += m.totalUsageInBytes;
    return b;
}
static void fsr_drop(void) { for (int i = 0; i < UP_VIEWS; i++) if (F.ctx[i]) { F.Destroy(&F.ctx[i], NULL); F.ctx[i] = NULL; } }
static void fsr_close(void) { fsr_drop(); if (F.dll) FreeLibrary(F.dll); F.dll = NULL; }
const up_engine up_fsr = { "FSR", fsr_open, fsr_size, fsr_make, fsr_draw, fsr_memory, fsr_drop, fsr_close };
#else
static int no_open(ID3D12Device* dev, IDXGIAdapter1* ad, const wchar_t* dir, const wchar_t* data, char* why, size_t n)
{ (void)dev; (void)ad; (void)dir; (void)data; snprintf(why, n, "Not in this build."); return 0; }
const up_engine up_fsr = { "FSR", no_open, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
#endif
#endif
