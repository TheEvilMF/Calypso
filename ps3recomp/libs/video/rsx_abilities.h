// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - one line in the log at the start: which Windows this is, how old its Direct3D 12 is, and what that and the card's driver let pass.
 *
 * Two PCs with the same card differ in this: an older Windows or an older driver refuses calls a newer one takes (rsx_old_windows.h), and a report of a picture that
 * stands could not say which kind it came from. Nothing about the player is in it. Part of rsx_live_draw.c.
 */
#ifndef RSX_ABILITIES_H
#define RSX_ABILITIES_H

/* the version of a library that is loaded, out of its own head: "10.0.22621.3527" */
static void ab_version(const wchar_t* file, char* to, size_t room)
{
    snprintf(to, room, "not loaded"); const HMODULE m = GetModuleHandleW(file); if (!m) return; snprintf(to, room, "loaded");
    const HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16)); const HGLOBAL h = r ? LoadResource(m, r) : NULL; const u8* const p = h ? (const u8*)LockResource(h) : NULL; const DWORD n = r ? SizeofResource(m, r) : 0;
    for (DWORD i = 0; p && i + sizeof(VS_FIXEDFILEINFO) <= n; i += 4) { VS_FIXEDFILEINFO f; memcpy(&f, p + i, sizeof f); if (f.dwSignature == 0xFEEF04BDu) { snprintf(to, room, "%u.%u.%u.%u", (unsigned)HIWORD(f.dwFileVersionMS), (unsigned)LOWORD(f.dwFileVersionMS), (unsigned)HIWORD(f.dwFileVersionLS), (unsigned)LOWORD(f.dwFileVersionLS)); return; } }
}
static void ld_say_abilities(void)
{
    RTL_OSVERSIONINFOW v = { sizeof v }; LONG (WINAPI *ask)(PRTL_OSVERSIONINFOW) = (LONG (WINAPI*)(PRTL_OSVERSIONINFOW))(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"); if (ask) ask(&v);
    DWORD ubr = 0, n = sizeof ubr; char core[32], d3d[32]; RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR", RRF_RT_REG_DWORD, NULL, &ubr, &n); ab_version(L"D3D12Core.dll", core, sizeof core); ab_version(L"d3d12.dll", d3d, sizeof d3d);
#define AB_ASK(name, feature) D3D12_FEATURE_DATA_##name name; memset(&name, 0, sizeof name); const int has_##name = SUCCEEDED(g.dev->lpVtbl->CheckFeatureSupport(g.dev, D3D12_FEATURE_##feature, &name, sizeof name)); (void)has_##name
    AB_ASK(D3D12_OPTIONS, D3D12_OPTIONS); AB_ASK(D3D12_OPTIONS2, D3D12_OPTIONS2); AB_ASK(D3D12_OPTIONS3, D3D12_OPTIONS3); AB_ASK(D3D12_OPTIONS8, D3D12_OPTIONS8); AB_ASK(D3D12_OPTIONS12, D3D12_OPTIONS12); AB_ASK(D3D12_OPTIONS13, D3D12_OPTIONS13);
    AB_ASK(D3D12_OPTIONS15, D3D12_OPTIONS15); AB_ASK(D3D12_OPTIONS16, D3D12_OPTIONS16); AB_ASK(D3D12_OPTIONS19, D3D12_OPTIONS19);
#undef AB_ASK
    D3D12_FEATURE_DATA_SHADER_MODEL sm; u32 model = 0; for (u32 k = 0x69; k >= 0x60 && !model; k--) { sm.HighestShaderModel = (D3D_SHADER_MODEL)k; if (SUCCEEDED(g.dev->lpVtbl->CheckFeatureSupport(g.dev, D3D12_FEATURE_SHADER_MODEL, &sm, sizeof sm))) model = (u32)sm.HighestShaderModel; }      /* asked for more than it knows it says no: the next lower one */
    const struct { const char* name; int has; } all[] = { { "copies-anywhere", D3D12_OPTIONS13.UnrestrictedBufferTextureCopyPitchSupported }, { "vertices-anywhere", D3D12_OPTIONS13.UnrestrictedVertexElementAlignmentSupported }, { "ports-upside-down", D3D12_OPTIONS13.InvertedViewportHeightFlipsYSupported }, { "depth-upside-down", D3D12_OPTIONS13.InvertedViewportDepthFlipsZSupported },
        { "copies-2D-3D", D3D12_OPTIONS13.TextureCopyBetweenDimensionsSupported }, { "alpha-factor", D3D12_OPTIONS13.AlphaBlendFactorSupported }, { "odd-blocks", D3D12_OPTIONS8.UnalignedBlockTexturesSupported }, { "casts", D3D12_OPTIONS3.CastingFullyTypedFormatSupported }, { "free-casts", D3D12_OPTIONS12.RelaxedFormatCastingSupported }, { "new-barriers", D3D12_OPTIONS12.EnhancedBarriersSupported },
        { "fans", D3D12_OPTIONS15.TriangleFanSupported }, { "live-bias", D3D12_OPTIONS16.DynamicDepthBiasSupported }, { "mixed-sizes", D3D12_OPTIONS19.MismatchingOutputDimensionsSupported }, { "typed-loads", D3D12_OPTIONS.TypedUAVLoadAdditionalFormats }, { "ordered-views", D3D12_OPTIONS.ROVsSupported }, { "depth-bounds", D3D12_OPTIONS2.DepthBoundsTestSupported } };
    char yes[400] = "", no[400] = ""; for (u32 i = 0; i < sizeof all / sizeof *all; i++) { char* const s = all[i].has ? yes : no; const size_t k = strlen(s); snprintf(s + k, 400 - k, " %s", all[i].name); }
    fprintf(stderr, "[d3d12] Windows %lu.%lu build %lu.%lu, Direct3D %s (d3d12.dll %s), shader model %u.%u, places tier %d, heaps tier %d; lets pass:%s; refuses:%s\n", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, ubr, core, d3d, model >> 4, model & 15u,
            (int)D3D12_OPTIONS.ResourceBindingTier, (int)D3D12_OPTIONS.ResourceHeapTier, *yes ? yes : " nothing", *no ? no : " nothing");
}

/* ---- which of our own effects of the specials stand in a frame, for the line about one that was refused ---- */
enum { OWN_STORM, OWN_SKULL, OWN_QUAKE, OWN_RIDERS, OWN_MARK, OWN_PIZZA, OWN_FIVE, OWN_WAVE, OWN_ICE, OWN_AURA, OWN_NAMES, OWN_ALL };
static u32 g_own_drew[OWN_ALL];                        /* the last frame each was drawn in, + 1 */
static void ld_own_drew(int k) { g_own_drew[k] = g_ld_frames + 1u; }
static const char* ld_own_now(void)                    /* those of this frame or the one before: the list that failed may be of either */
{
    static const char* const name[OWN_ALL] = { "storm", "skull", "quake", "riders", "mark", "pizza", "five", "wave", "ice", "aura", "names" }; static char s[80]; s[0] = 0;
    for (int k = 0; k < OWN_ALL; k++) if (g_own_drew[k] && g_ld_frames + 1u - g_own_drew[k] <= 1u) { const size_t n = strlen(s); snprintf(s + n, sizeof s - n, "%s%s", n ? " " : "", name[k]); } return *s ? s : "none";
}
#endif
