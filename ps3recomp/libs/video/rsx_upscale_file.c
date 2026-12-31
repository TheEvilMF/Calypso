// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Is a library's file whole? AMD's loader and Windows itself load a DLL whose bytes were changed (tried here), only NVIDIA checks its own.
 * Windows can check the maker's signature over every byte. No network: no revocation lists, only certificates that are on the PC. */
#ifdef _WIN32
#include "rsx_upscale_engine.h"
#pragma comment(lib, "wintrust.lib")
#include <wintrust.h>
#include <softpub.h>

/* 1: signed and unchanged; 0: missing, cut short, altered or never signed. A PC that does not know the maker's root certificate still gets 1:
 * the check is there for damage, not against an attacker (who could change the game itself). */
int up_whole(const wchar_t* file)
{
    WINTRUST_FILE_INFO f; memset(&f, 0, sizeof f); f.cbStruct = sizeof f; f.pcwszFilePath = file;
    WINTRUST_DATA d; memset(&d, 0, sizeof d); d.cbStruct = sizeof d; d.dwUIChoice = WTD_UI_NONE; d.fdwRevocationChecks = WTD_REVOKE_NONE;
    d.dwUnionChoice = WTD_CHOICE_FILE; d.pFile = &f; d.dwStateAction = WTD_STATEACTION_VERIFY; d.dwProvFlags = WTD_REVOCATION_CHECK_NONE | WTD_CACHE_ONLY_URL_RETRIEVAL;
    GUID g = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    LARGE_INTEGER a, b, q; QueryPerformanceFrequency(&q); QueryPerformanceCounter(&a);
    const LONG r = WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &g, &d);
    QueryPerformanceCounter(&b); d.dwStateAction = WTD_STATEACTION_CLOSE; WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &g, &d);
    const int ok = r == ERROR_SUCCESS || r == CERT_E_UNTRUSTEDROOT || r == CERT_E_CHAINING || r == CERT_E_EXPIRED || r == CERT_E_REVOCATION_FAILURE;
    const wchar_t* n = wcsrchr(file, L'\\');
    fprintf(stderr, "[upscale] file: %ls: %s (0x%08lX) in %.0f ms\n", n ? n + 1 : file, ok ? "whole" : "NOT WHOLE", (unsigned long)r, (double)(b.QuadPart - a.QuadPart) * 1e3 / (double)q.QuadPart);
    return ok;
}
/* Windows' own software card ("Microsoft Basic Render Driver"): FSR 3.1.6 crashes on it, the others are far too slow. */
int up_software(IDXGIAdapter1* ad) { DXGI_ADAPTER_DESC1 d; return ad && SUCCEEDED(IDXGIAdapter1_GetDesc1(ad, &d)) && (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE); }
#endif
