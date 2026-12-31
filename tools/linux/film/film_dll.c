// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* calypso_film.dll, the Windows half (film.h): hands each call over to the Linux half. Built by build.py, which also writes Wine's mark into it: Wine looks for the .so of the same name only then.
 * On Windows itself it does nothing (calypso_film gives 0). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "film.h"
typedef LONG (WINAPI *Query)(HANDLE, const void*, int, void*, SIZE_T, SIZE_T*);
typedef LONG (WINAPI *Unix)(UINT64, unsigned, void*);
static UINT64 so; static Unix unix_call;
/* 1: the call reached the other half and did what it is for */
__declspec(dllexport) int calypso_film(int what, struct film_call* c) { return unix_call && what >= 0 && what < FILM_CALLS && unix_call(so, (unsigned)what, c) >= 0 && c->ok; }
BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID more)
{
    (void)more; if (why != DLL_PROCESS_ATTACH) return TRUE;
    const HMODULE nt = GetModuleHandleW(L"ntdll.dll"); if (!nt || !GetProcAddress(nt, "wine_get_version")) return TRUE;
    const Query query = (Query)(void*)GetProcAddress(nt, "NtQueryVirtualMemory"); Unix* const at = (Unix*)(void*)GetProcAddress(nt, "__wine_unix_call_dispatcher");
    if (query && at && query(GetCurrentProcess(), self, 1000 /* MemoryWineLoadUnixLib */, &so, sizeof so, NULL) >= 0 && so) unix_call = *at;
    return TRUE;
}
