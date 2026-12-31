// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * What Windows says about HDR on one screen (rsx_screen_hdr.h). For the renderer and for the small program the launcher asks,
 * which is why it stands alone.
 */
#include "rsx_screen_hdr.h"
#include <string.h>
#if !defined(_WIN32)
int rsx_screen_hdr_read(const wchar_t* device, rsx_screen_hdr* out) { (void)device; memset(out, 0, sizeof *out); return 0; }
#else
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <dxgi1_6.h>
#include <stdio.h>
#include <stdlib.h>
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "user32.lib")

/* Can it? The screen's own answer to the graphics driver. A screen that Windows only calibrates (wide colours in SDR) says
 * "advanced colour" too, so the newer question, with a bit for HDR alone, goes first (Windows 11 24H2). */
static int can_hdr(const wchar_t* device)
{
    DISPLAYCONFIG_PATH_INFO path[64]; DISPLAYCONFIG_MODE_INFO mode[128]; UINT32 np = 64, nm = 128;
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, path, &nm, mode, NULL) != ERROR_SUCCESS) return 0;
    for (UINT32 i = 0; i < np; i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME src = {0};
        src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; src.header.size = sizeof src;
        src.header.adapterId = path[i].sourceInfo.adapterId; src.header.id = path[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS || wcscmp(src.viewGdiDeviceName, device)) continue;
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 b = {0};
        b.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO_2; b.header.size = sizeof b;
        b.header.adapterId = path[i].targetInfo.adapterId; b.header.id = path[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&b.header) == ERROR_SUCCESS) { if (b.highDynamicRangeSupported) return 1; continue; }
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO a = {0};
        a.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO; a.header.size = sizeof a;
        a.header.adapterId = path[i].targetInfo.adapterId; a.header.id = path[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&a.header) == ERROR_SUCCESS && a.advancedColorSupported && !a.wideColorEnforced) return 1;
    }
    return 0;
}

float rsx_screen_hdr_peak(const rsx_screen_hdr* s) { const float p = s->peak > 0.0f ? s->peak : 600.0f; return p < 200.0f ? 200.0f : p > 2000.0f ? 2000.0f : p; }
int rsx_screen_hdr_read(const wchar_t* device, rsx_screen_hdr* out)
{
    memset(out, 0, sizeof *out);
    const char* t = getenv("RSX_TEST_SCREEN_HDR");
    if (t && sscanf(t, "%d,%d,%f", &out->can, &out->on, &out->peak) == 3) return 1;
    /* every card's outputs: on a laptop the screen often hangs on the other card than the one that draws */
    IDXGIFactory1* f = NULL; IDXGIAdapter1* a = NULL; int found = 0;
    if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory1, (void**)&f))) return 0;
    for (UINT i = 0; !found && SUCCEEDED(IDXGIFactory1_EnumAdapters1(f, i, &a)); i++) {
        IDXGIOutput* o = NULL;
        for (UINT k = 0; !found && SUCCEEDED(IDXGIAdapter1_EnumOutputs(a, k, &o)); k++) {
            IDXGIOutput6* o6 = NULL; DXGI_OUTPUT_DESC1 d;
            if (SUCCEEDED(IDXGIOutput_QueryInterface(o, &IID_IDXGIOutput6, (void**)&o6))) {
                if (SUCCEEDED(IDXGIOutput6_GetDesc1(o6, &d)) && !wcscmp(d.DeviceName, device)) {
                    found = 1; out->on = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
                    out->peak = d.MaxLuminance; out->full = d.MaxFullFrameLuminance; out->black = d.MinLuminance; }
                IDXGIOutput6_Release(o6); }
            IDXGIOutput_Release(o); }
        IDXGIAdapter1_Release(a); }
    IDXGIFactory1_Release(f);
    if (found) out->can = out->on || can_hdr(device);
    return found;
}
#endif
