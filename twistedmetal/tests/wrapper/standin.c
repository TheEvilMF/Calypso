// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* In place of ReShade64.dll in tests of tm_wrapper.cpp: does nothing but write into its folder (standin.txt) that it was loaded, with which folder for its settings, and whether a Direct3D 12 device was there already.
 *   cl /nologo /LD /O2 /MT standin.c /Fe:ReShade64.dll */
#include <windows.h>
#include <stdio.h>
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID x)
{
    (void)x;
    if (why == DLL_PROCESS_ATTACH) {
        char at[1024], base[1024] = "(none)"; GetModuleFileNameA(h, at, sizeof at); GetEnvironmentVariableA("RESHADE_BASE_PATH_OVERRIDE", base, sizeof base); char* e = strrchr(at, '\\'); if (e) strcpy(e + 1, "standin.txt");
        FILE* f = fopen(at, "a"); if (f) { fprintf(f, "loaded in process %lu, settings in %s, D3D12Core.dll %s\n", GetCurrentProcessId(), base, GetModuleHandleA("D3D12Core.dll") ? "is there already" : "is not there yet"); fclose(f); }
    }
    return TRUE;
}
