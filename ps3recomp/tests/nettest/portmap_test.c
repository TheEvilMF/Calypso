// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * np_portmap by remote control, for portmap_test.py (which builds and drives it): reads commands from stdin, says what happens on stdout.
 *   start <port>      np_portmap_start      -> "started <ms>", later "door <ip> <port>" from its thread
 *   stop              np_portmap_stop       -> "stopped <ms> threads <n> handles <n>"
 *   set NAME=value    the environment of this program (another router = another network)
 *   count             -> "count threads <n> handles <n>"
 *   block <ms>        from now on the callback takes so long
 *   storm <n> <port>  n times start and stop with odd pauses between        -> "storm <longest stop in ms> threads <n> handles <n>"
 *   route             the way to the internet, out of the routing table     -> "route <router> <our address>"
 *   exit              exit(0) with the door open: atexit has to close it
 *   look <file>       ONE read-only look at the REAL router of this PC: search, description, GetExternalIPAddress. It opens nothing. What the router says over HTTP
 *                     goes into the file; the address outside is neither printed nor in the file.
 *
 *   clang-cl /O1 /std:c17 [-DLOOK_MS=200 -DCHECK_MS=1500 -DCALM_MS=500 "-DAGAIN_MS=400,800,1200,1600"] portmap_test.c /Fe:portmap_test.exe
 */
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <string.h>
static char s_heard[1 << 18]; static int s_nheard, s_hear;
static int hear(SOCKET s, char* b, int cap, int f) { const int n = recv(s, b, cap, f); if (s_hear && n > 0 && s_nheard + n < (int)sizeof s_heard) { memcpy(s_heard + s_nheard, b, (size_t)n); s_nheard += n; } return n; }
#define recv hear
#include "../../libs/network/np_portmap.c"
#include <tlhelp32.h>

static volatile LONG s_block;
static void door(const uint8_t ip[4], uint16_t port) { printf("door %u.%u.%u.%u %u\n", ip[0], ip[1], ip[2], ip[3], port); fflush(stdout); if (s_block) Sleep((DWORD)s_block); }
static int threads(void)                       /* those of this program; Windows has some of its own in every process, they come and go */
{
    typedef LONG (WINAPI *ask_fn)(HANDLE, int, void*, ULONG, ULONG*); const ask_fn start_of = (ask_fn)(void*)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationThread");
    const char* const me = (const char*)GetModuleHandleW(NULL); const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(const void*)(me + ((const IMAGE_DOS_HEADER*)(const void*)me)->e_lfanew);
    const HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 e; int n = 0; memset(&e, 0, sizeof e); e.dwSize = sizeof e;
    for (BOOL k = Thread32First(h, &e); k; k = Thread32Next(h, &e)) if (e.th32OwnerProcessID == GetCurrentProcessId()) {
        const HANDLE t = OpenThread(THREAD_QUERY_INFORMATION, FALSE, e.th32ThreadID); const char* from = NULL;
        if (t && !start_of(t, 9, &from, sizeof from, NULL) && from >= me && from < me + nt->OptionalHeader.SizeOfImage) n++;
        if (t) CloseHandle(t); }
    CloseHandle(h); return n;
}
static int handles(void) { DWORD n = 0; GetProcessHandleCount(GetCurrentProcess(), &n); return (int)n; }

static void look(const char* file)
{
    s_hear = 1;
    static door_t d; WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); d.limit = NEVER; d.stop = CreateEventW(NULL, TRUE, FALSE, NULL); d.port = 1;
    if (!way_out(&d.way)) { printf("no router\n"); return; }
    printf("router %u.%u.%u.%u, we are %u.%u.%u.%u\n", d.way.gw[0], d.way.gw[1], d.way.gw[2], d.way.gw[3], d.way.me[0], d.way.me[1], d.way.me[2], d.way.me[3]);
    const SOCKET u = from_here(&d, SOCK_DGRAM); int ttl = 2, found = 0; place_t at_[8]; const ULONGLONG t0 = now();
    setsockopt(u, IPPROTO_IP, IP_MULTICAST_IF, (const char*)d.way.me, 4); setsockopt(u, IPPROTO_IP, IP_MULTICAST_TTL, (const char*)&ttl, sizeof ttl);
    search_upnp(&d, u, 0);                                                                                     /* once: four small packets */
    while (now() - t0 < 3000) {
        char b[1500]; struct sockaddr_in a; int l = sizeof a; if (!ready(&d, u, 0, t0 + 3000)) break;
        const int n = recvfrom(u, b, sizeof b - 1, 0, (struct sockaddr*)&a, &l); if (n < 0) continue;
        const uint8_t* p = (const uint8_t*)&a.sin_addr; b[n] = 0; const int ours = !memcmp(p, d.way.gw, 4);
        printf("%4llu ms: %d bytes from %s port %u\n", now() - t0, n, ours ? "the router" : "another device", ntohs(a.sin_port));
        if (!ours || found == 8) continue;
        printf("---\n%s---\n", b); if (!location(b, &at_[found])) { printf("no usable LOCATION\n"); continue; }
        int i = 0; while (!same_place(&at_[i], &at_[found])) i++; found += i == found;
    }
    for (int i = 0; i < found; i++) {
        service_t s[8]; const ULONGLONG t = now(); const int n = services(&d, &at_[i], s);
        printf("port %u path %s: %d services that connect to the internet, %llu ms\n", at_[i].port, at_[i].path, n, now() - t);
        for (int k = 0; k < n; k++) printf("  %s at %s, good %d (address outside: %s)\n", s[k].type, s[k].url, s[k].good, s[k].good == 4 ? "one of the internet" : s[k].good == 3 ? "a private one" : "none");
    }
    closesocket(u); if (!found) printf("the router does not answer the search\n");
    for (char* p = s_heard; (p = strstr(p, "NewExternalIPAddress>")) != NULL;) for (p += 21; *p && *p != '<'; p++) if (*p != '.') *p = 'x';
    FILE* f = fopen(file, "wb"); if (f) { fwrite(s_heard, 1, (size_t)s_nheard, f); fclose(f); }
}

int main(void)
{
    char l[1024]; setvbuf(stdout, NULL, _IOFBF, 1 << 14); setvbuf(stderr, NULL, _IONBF, 0); srand(GetCurrentProcessId());
    printf("ready threads %d handles %d\n", threads(), handles()); fflush(stdout);
    while (fgets(l, sizeof l, stdin)) {
        l[strcspn(l, "\r\n")] = 0; LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
        if (!strncmp(l, "start ", 6)) { np_portmap_start((uint16_t)atoi(l + 6), door); QueryPerformanceCounter(&b); printf("started %.2f\n", (b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart); }
        else if (!strcmp(l, "stop")) { np_portmap_stop(); QueryPerformanceCounter(&b); printf("stopped %.1f threads %d handles %d\n", (b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart, threads(), handles()); }
        else if (!strncmp(l, "set ", 4)) { _putenv(l + 4); printf("ok\n"); }
        else if (!strncmp(l, "block ", 6)) { s_block = atoi(l + 6); printf("ok\n"); }
        else if (!strcmp(l, "count")) printf("count threads %d handles %d\n", threads(), handles());
        else if (!strcmp(l, "route")) { way_t w; if (way_out(&w)) printf("route %u.%u.%u.%u %u.%u.%u.%u\n", w.gw[0], w.gw[1], w.gw[2], w.gw[3], w.me[0], w.me[1], w.me[2], w.me[3]); else printf("route none\n"); }
        else if (!strncmp(l, "storm ", 6)) {
            int n = 0, port = 0; double worst = 0; sscanf(l + 6, "%d %d", &n, &port);
            for (int i = 0; i < n; i++) {
                np_portmap_start((uint16_t)port, door); const int r = rand() % 10; Sleep(r < 3 ? 0 : r < 6 ? (DWORD)(rand() % 30) : r < 9 ? (DWORD)(rand() % 400) : (DWORD)(rand() % 1500));
                QueryPerformanceCounter(&a); np_portmap_stop(); QueryPerformanceCounter(&b); const double ms = (b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart; if (ms > worst) worst = ms; }
            printf("storm %.1f threads %d handles %d\n", worst, threads(), handles()); }
        else if (!strncmp(l, "look ", 5)) { look(l + 5); printf("looked\n"); }
        else if (!strcmp(l, "exit")) { fflush(stdout); exit(0); }
        fflush(stdout);
    }
    np_portmap_stop();
    return 0;
}
