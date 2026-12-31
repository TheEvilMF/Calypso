// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The sets of PRESET and the one that suits this PC (tm_presets.h).
 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <algorithm>
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include "tm_presets.h"

const char* const tm_preset_key[TM_PRESET_KEYS] = { "scale", "aniso", "ao", "mblur" };
const TmPreset tm_presets[TM_PRESETS] = {
    { "low",    "LOW",    { "1",   "4",  "false", "false" } },
    { "medium", "MEDIUM", { "1.5", "16", "true",  "true" } },
    { "high",   "HIGH",   { "2",   "16", "true",  "true" } },
    { "ultra",  "ULTRA",  { "3",   "16", "true",  "true" } } };

TmCard tm_card_here(void)
{
    TmCard c = { "", 0, true };      /* nothing found out: as if it were a weak one */
    IDXGIFactory6* f = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) return c;
    IDXGIAdapter1* a = nullptr; bool found = false;
    for (UINT i = 0; !found && SUCCEEDED(f->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&a))); i++) {
        DXGI_ADAPTER_DESC1 d; ID3D12Device* dev = nullptr;
        if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && !(d.VendorId == 0x1414 && d.DeviceId == 0x8C) &&
            SUCCEEDED(D3D12CreateDevice(a, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)))) {
            D3D12_FEATURE_DATA_ARCHITECTURE ar = {}; char name[256] = "";
            WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, name, sizeof name, nullptr, nullptr);
            c = { name, d.DedicatedVideoMemory, SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE, &ar, sizeof ar)) && ar.UMA };
            found = true; dev->Release();
        }
        a->Release();
    }
    f->Release();
    return c;
}

TmScreenSize tm_screen_size(void* window)
{
    MONITORINFOEXW mi = {}; mi.cbSize = sizeof mi; DEVMODEW m = {}; m.dmSize = sizeof m;
    GetMonitorInfoW(MonitorFromWindow((HWND)window, MONITOR_DEFAULTTOPRIMARY), &mi);
    if (!EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &m)) return { 1920, 1080 };
    return { (int)m.dmPelsWidth, (int)m.dmPelsHeight };      /* the mode's, whatever the scaling in Windows */
}

int tm_preset_best(const TmCard& c, TmScreenSize s)
{
    const uint64_t MB = 1ull << 20;
    /* The lines count: a wide picture has more pixels across by itself (rsx_live_draw_across). On a screen that stands on its side the picture is no higher than 4:3.
     * Those more pixels need a stronger card: 5120 x 1440 takes 1.4 times as long as 2560 x 1440 (12-24, RTX 4070 SUPER: 5.3 and 3.7 ms), so HIGH from 8.8 GB on there, from 6.6 at 3440 x 1440. */
    const int lines = s.w ? (std::min)(s.h, s.w * 3 / 4) : s.h; const double more = s.w && s.h ? std::clamp(s.w / (s.h * 16.0 / 9), 1.0, 2.0) : 1.0;
    if (c.shared || c.own < 1000 * MB) return TM_PRESET_LOW;
    return c.own < (uint64_t)(5500 + 3300 * (more - 1)) * MB || lines <= 1080 ? TM_PRESET_MEDIUM : TM_PRESET_HIGH;      /* a card sold with 6 GB says a little under 6000 MB */
}

std::string tm_presets_json(const TmCard& c, TmScreenSize screen)
{
    std::string name; for (char ch : c.name) if ((unsigned char)ch >= 0x20) { if (ch == '"' || ch == '\\') name += '\\'; name += ch; }
    std::string s = "\"card\":{\"name\":\"" + name + "\",\"memory\":" + std::to_string(c.own >> 20) + ",\"shared\":" + (c.shared ? "true" : "false") + "},\"sets\":[";
    for (const TmPreset& p : tm_presets) {
        s += std::string(&p == tm_presets ? "" : ",") + "{\"id\":\"" + p.id + "\"";
        for (int i = 0; i < TM_PRESET_KEYS; i++) s += std::string(",\"") + tm_preset_key[i] + "\":" + p.val[i];
        s += "}"; }
    return s + "],\"best\":\"" + tm_presets[tm_preset_best(c, screen)].id + "\"";
}
