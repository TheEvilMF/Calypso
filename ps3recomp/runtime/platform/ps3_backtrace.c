// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* See ps3_backtrace.h. */
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "ps3_backtrace.h"

int (*g_ps3_code_name_hook)(const void*, char*, unsigned) = 0;

unsigned short ps3_backtrace_from(const void* context, unsigned long count, void** frames)
{
    CONTEXT c = *(const CONTEXT*)context;
    ULONG_PTR lo, hi;
    unsigned short n = 0;
    GetCurrentThreadStackLimits(&lo, &hi);
    while (n < count && c.Rip) {
        DWORD64 base = 0;
        PRUNTIME_FUNCTION f;
        frames[n++] = (void*)c.Rip;
        if (c.Rsp < lo || c.Rsp > hi - 8 || (c.Rsp & 7)) break;        /* no stack of this thread */
        f = RtlLookupFunctionEntry(c.Rip, &base, NULL);
        if (f) {
            void* data; DWORD64 frame;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, NULL);
        } else if (n == 1) {                                           /* a function without a frame, or a jump to nowhere */
            c.Rip = *(DWORD64*)c.Rsp; c.Rsp += 8;
        } else break;
    }
    return n;
}

__declspec(noinline) unsigned short ps3_backtrace(unsigned long skip, unsigned long count, void** frames, unsigned long* hash)
{
    CONTEXT c;
    void* all[128];
    unsigned long n, i;
    RtlCaptureContext(&c);
    skip += 1;                                                         /* this function */
    n = ps3_backtrace_from(&c, count + skip < 128 ? count + skip : 128, all);
    n = n > skip ? n - skip : 0;
    if (n > count) n = count;
    for (i = 0; i < n; i++) frames[i] = all[i + skip];
    if (hash) { *hash = 0; for (i = 0; i < n; i++) *hash += (unsigned long)(ULONG_PTR)frames[i]; }
    return (unsigned short)n;
}

const char* ps3_code_name(const void* address, char* out, unsigned size)
{
    HMODULE m = NULL;
    char path[MAX_PATH] = "";
    if (g_ps3_code_name_hook && g_ps3_code_name_hook(address, out, size)) return out;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)address, &m);
    if (!m) snprintf(out, size, "%p", address);
    else if (m == GetModuleHandleA(NULL)) snprintf(out, size, "rva=0x%llX", (unsigned long long)((const char*)address - (char*)m));
    else {
        GetModuleFileNameA(m, path, sizeof path);
        snprintf(out, size, "%s+0x%llX", strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path, (unsigned long long)((const char*)address - (char*)m));
    }
    return out;
}
#else
typedef int ps3_backtrace_unused;
#endif
