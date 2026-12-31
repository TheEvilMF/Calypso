// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* tm_warm.h: the whole program in memory before it is needed. Part of boot_main.cpp; a file of its own so that a test can have it too.
 *
 * Windows brings a program's pages from the disk when they are used for the first time, 32 KB at a time. This program has 120 MB, and a sound, a weapon or a
 * place that comes for the first time in the middle of a match needs pages nobody has used yet. The thread that meets one stands until the disk has given it.
 * Mostly that is a tenth of a millisecond, but a disk that has much to do needs far longer, and it is the thread of the sound as well as the picture's.
 * So a thread of its own, behind all others, reads the program once when it starts. After that it looks at each page twice a minute: when memory is short,
 * Windows takes away first what nobody has touched for a long time. That costs less than a millisecond.
 * TM_WARM=0: not. */
#include <memoryapi.h>
namespace {
struct Warm { uint8_t* at; size_t size; };
int s_warm_n; Warm s_warm[24];
size_t tm_warm_touch(const uint8_t* at, size_t size) { size_t sum = 0; for (size_t k = 0; k < size; k += 4096) sum += *(const volatile uint8_t*)(at + k); return sum; }
DWORD WINAPI tm_warm(void*)
{
    SetThreadDescription(GetCurrentThread(), L"warm");
    uint8_t* const at = (uint8_t*)GetModuleHandleW(nullptr); const auto* const nt = (const IMAGE_NT_HEADERS*)(at + ((const IMAGE_DOS_HEADER*)at)->e_lfanew);
    const IMAGE_SECTION_HEADER* const sec = IMAGE_FIRST_SECTION(nt); size_t all = 0; const LONGLONG t0 = tm_clock();
    for (int i = 0; i < nt->FileHeader.NumberOfSections && s_warm_n < 24; i++) {
        const DWORD c = sec[i].Characteristics; if (!(c & IMAGE_SCN_MEM_READ) || (c & IMAGE_SCN_MEM_DISCARDABLE)) continue;
        size_t n = sec[i].Misc.VirtualSize; if ((c & IMAGE_SCN_MEM_WRITE) && n > sec[i].SizeOfRawData) n = sec[i].SizeOfRawData;      /* what is not in the file is nobody's until it is written */
        if (n) { s_warm[s_warm_n++] = { at + sec[i].VirtualAddress, n }; all += n; }
    }
    for (int i = 0; i < s_warm_n; i++) for (size_t o = 0; o < s_warm[i].size; o += 1 << 20) {
        WIN32_MEMORY_RANGE_ENTRY r = { s_warm[i].at + o, (std::min)((size_t)1 << 20, s_warm[i].size - o) };
        PrefetchVirtualMemory(GetCurrentProcess(), 1, &r, 0); tm_warm_touch(s_warm[i].at + o, r.NumberOfBytes);
    }
    fprintf(stderr, "[warm] the program's %.0f MB are in memory, after %.0f ms (TM_WARM=0: each page when it is needed)\n", all / 1048576.0, (double)(tm_clock() - t0) * 5.0 / (double)tm_clock_5ms());
    for (;;) { Sleep(30000); for (int i = 0; i < s_warm_n; i++) tm_warm_touch(s_warm[i].at, s_warm[i].size); }
}
}
static void tm_warm_start(void)
{
    const char* const e = getenv("TM_WARM"); if (e && e[0] == '0') return;
    if (const HANDLE h = CreateThread(nullptr, 256 * 1024, tm_warm, nullptr, CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) { SetThreadPriority(h, THREAD_PRIORITY_LOWEST); ResumeThread(h); CloseHandle(h); }
}
