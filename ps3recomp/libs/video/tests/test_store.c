// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * rsx_store.h: the file for what is made out of the title's shader programs. Tries to break it: several copies writing at once, killed while writing,
 * cut off, changed, filled with rubbish, foreign, write protected, thrown out by the sweep.
 *   clang-cl /O2 -msse4.2 /I libs/video libs/video/tests/test_store.c && test_store <empty folder>        exit code 0 = every check passed
 *   test_store -w <file> <first>          (its own child process: writes records until it is killed, or 4000 of them)
 */
#include "rsx_store.h"
#include <stdio.h>
enum { N = 3000 };
static int g_pass, g_fail;
static void check(const char* what, int ok) { printf("[%s] %s\n", ok ? "PASS" : "FAIL", what); if (ok) g_pass++; else g_fail++; }
static uint32_t fill(unsigned char* b, uint32_t i) { const uint32_t n = i % 97u ? 100u + i * 7919u % 9900u : 0u; for (uint32_t k = 0; k < n; k++) b[k] = (unsigned char)(i * 31u + k * (i | 1u)); return n; }
static unsigned char* slurp(const char* p, size_t* n) { FILE* f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); unsigned char* b = malloc(*n + 1); *n = fread(b, 1, *n, f); fclose(f); return b; }
static void spit(const char* p, const void* b, size_t n) { FILE* f = fopen(p, "wb"); if (f) { fwrite(b, 1, n, f); fclose(f); } }
static void shut(rsx_store* s) { if (s->f != INVALID_HANDLE_VALUE) CloseHandle(s->f); free(s->t); memset(s, 0, sizeof *s); s->f = INVALID_HANDLE_VALUE; }   /* tests only: a program keeps its store until it ends */
static void count(rsx_store* s, uint32_t kind, uint32_t from, uint32_t n, uint32_t* right, uint32_t* wrong)
{
    static unsigned char b[10000]; *right = *wrong = 0;
    for (uint32_t i = from; i < from + n; i++) { uint32_t l; const void* p = rsx_store_get(s, kind, i, &l); if (!p) continue; const uint32_t w = fill(b, i); if (l == w && !memcmp(p, b, w)) ++*right; else ++*wrong; }
}
static rsx_store g_s; static volatile LONG g_next;
static DWORD WINAPI putter(LPVOID a) { unsigned char* b = malloc(10000); (void)a; for (;;) { const LONG i = InterlockedIncrement(&g_next) - 1; if (i >= N) break; rsx_store_put(&g_s, 'P', (uint64_t)i, b, fill(b, (uint32_t)i)); } free(b); return 0; }
static int keep_x(uint32_t kind) { return kind == 'X'; }
static HANDLE child(const char* self, const char* file, uint32_t first)
{
    char c[1024]; STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; snprintf(c, sizeof c, "\"%s\" -w \"%s\" %u", self, file, first);
    if (!CreateProcessA(NULL, c, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return NULL; CloseHandle(pi.hThread); return pi.hProcess;
}
int main(int argc, char** argv)
{
    static unsigned char b[10000];
    if (argc == 4 && !strcmp(argv[1], "-w")) { rsx_store s; rsx_store_open(&s, argv[2]); const uint32_t f = (uint32_t)atoi(argv[3]); for (uint32_t i = f; i < f + 4000u; i++) rsx_store_put(&s, 'W', i, b, fill(b, i)); return s.ok ? 0 : 1; }
    if (argc != 2) return 2;
    char self[MAX_PATH], one[MAX_PATH], two[MAX_PATH]; uint32_t r, w; GetModuleFileNameA(NULL, self, sizeof self);
    snprintf(one, sizeof one, "%s\\one.store", argv[1]); snprintf(two, sizeof two, "%s\\two.store", argv[1]); DeleteFileA(one); DeleteFileA(two);

    check("a new file is opened", rsx_store_open(&g_s, one) == 1);
    HANDLE th[8]; for (int i = 0; i < 8; i++) th[i] = CreateThread(NULL, 0, putter, NULL, 0, NULL); WaitForMultipleObjects(8, th, TRUE, INFINITE); count(&g_s, 'P', 0, N, &r, &w);
    check("eight threads write, all of it is found at once", r == N && !w);
    const uint64_t size = g_s.size; for (uint32_t i = 0; i < 50; i++) rsx_store_put(&g_s, 'P', i, b, fill(b, i));
    check("what is there already is not written again", g_s.size == size); shut(&g_s);
    rsx_store_open(&g_s, one); count(&g_s, 'P', 0, N, &r, &w); check("opened again: all of it, nothing damaged", r == N && !w && !g_s.damaged && g_s.n == N && g_s.size == size);
    rsx_store_put(&g_s, 'P', 7, "new", 3); { uint32_t l; const char* p = rsx_store_get(&g_s, 'P', 7, &l); check("a later record of the same name counts", l == 3 && p && !memcmp(p, "new", 3)); } rsx_store_put(&g_s, 'P', 7, b, fill(b, 7)); shut(&g_s);

    size_t n; unsigned char* const all = slurp(one, &n); srand(7); uint32_t bad = 0, lost = 0, after = 0;
    for (int k = 0; k < 150; k++) {      /* the power went */
        const size_t c = (size_t)(((uint64_t)rand() << 15 | (uint64_t)rand()) % n); spit(two, all, c); uint32_t whole = 0; for (size_t at = 16; at + sizeof(rsx_store_rec) <= c;) { rsx_store_rec q; memcpy(&q, all + at, sizeof q); if (at + sizeof q + q.length > c) break; whole++; at = (at + sizeof q + q.length + 7) & ~(size_t)7; }
        rsx_store s; rsx_store_open(&s, two); count(&s, 'P', 0, N, &r, &w); bad += w; lost += r != whole && whole <= N; rsx_store_put(&s, 'T', 5, "after", 5); shut(&s);
        rsx_store_open(&s, two); uint32_t l; const char* p = rsx_store_get(&s, 'T', 5, &l); after += !p || l != 5 || memcmp(p, "after", 5) || ((uintptr_t)p & 7); shut(&s);
    }
    check("150 times cut off: nothing wrong, no whole record lost, what is written behind it is found", !bad && !lost && !after);
    uint32_t more = 0, most = 0; bad = 0;
    for (int k = 0; k < 150; k++) {
        unsigned char* c = malloc(n); memcpy(c, all, n); const size_t at = (size_t)(((uint64_t)rand() << 15 | (uint64_t)rand()) % (n - 5016)); if (k % 3) c[at] ^= (unsigned char)(1 + rand() % 255); else for (int q = 0; q < 5000; q++) c[at + (size_t)q] = (unsigned char)rand(); spit(two, c, n); free(c);
        rsx_store s; rsx_store_open(&s, two); count(&s, 'P', 0, N, &r, &w); bad += w; if (k % 3) more += N - r > 1; else if (N - r > most) most = N - r; shut(&s);
    }
    printf("       (5,000 bytes of rubbish cost %u records at most)\n", most);
    check("100 times one byte changed: at most that record is gone, nothing wrong", !more && !bad); check("50 times 5,000 bytes of rubbish: the rest is there", most < 120);
    free(all);

    uint32_t right = 0; bad = 0;
    for (int k = 0; k < 8; k++) {      /* ended while it writes */
        DeleteFileA(two); const HANDLE h = child(self, two, 0); Sleep(60 + 25 * (DWORD)k); TerminateProcess(h, 1); WaitForSingleObject(h, INFINITE); CloseHandle(h);
        rsx_store s; rsx_store_open(&s, two); count(&s, 'W', 0, 4000, &r, &w); right += r; bad += w + (r != s.n); shut(&s);
    }
    printf("       (%u records in 8 files)\n", right); check("8 times ended while writing: what is there is right", !bad && right > 0);
    DeleteFileA(two); HANDLE h[3]; for (uint32_t k = 0; k < 3; k++) h[k] = child(self, two, k * 4000u); WaitForMultipleObjects(3, h, TRUE, 120000); for (int k = 0; k < 3; k++) CloseHandle(h[k]);
    { rsx_store s; rsx_store_open(&s, two); count(&s, 'W', 0, 12000, &r, &w); check("three copies of the program write 4,000 records each at once: all 12,000", r == 12000 && !w && !s.damaged);
      const uint64_t before = s.size; for (uint32_t i = 0; i < 6000; i++) rsx_store_get(&s, 'W', i, NULL); rsx_store_put(&s, 'X', 1, "kept", 4); shut(&s); rsx_store_open(&s, two); for (uint32_t i = 0; i < 6000; i++) rsx_store_get(&s, 'W', i, NULL);
      rsx_store other; rsx_store_open(&other, two); check("no sweep while another copy has the file open", !rsx_store_sweep(&s, keep_x) || GetFileAttributesA(two) != INVALID_FILE_ATTRIBUTES); shut(&other);
      const int swept = rsx_store_sweep(&s, keep_x); rsx_store_put(&s, 'T', 9, "behind", 6); const uint64_t now = s.size; shut(&s); rsx_store_open(&s, two); count(&s, 'W', 0, 12000, &r, &w);
      printf("       (sweep %d: %.1f MB, then %.1f MB)\n", swept, before / 1e6, now / 1e6);
      check("the sweep throws out what this run did not want, and nothing else", r == 6000 && !w && rsx_store_get(&s, 'X', 1, NULL) && rsx_store_get(&s, 'T', 9, NULL) && now < before * 3 / 4); shut(&s); }

    { rsx_store s; char no[MAX_PATH + 32]; snprintf(no, sizeof no, "%s\\no such folder\\x.store", argv[1]); const int m = rsx_store_open(&s, no); rsx_store_put(&s, 'P', 1, "abc", 3); check("no file possible: works in memory", !m && rsx_store_get(&s, 'P', 1, NULL)); shut(&s);
      SetFileAttributesA(one, FILE_ATTRIBUTE_READONLY); const int p = rsx_store_open(&s, one); count(&s, 'P', 0, N, &r, &w); rsx_store_put(&s, 'T', 1, "abc", 3); check("a write protected file is read, new things stay in memory", !p && r == N && rsx_store_get(&s, 'T', 1, NULL)); shut(&s); SetFileAttributesA(one, FILE_ATTRIBUTE_NORMAL);
      spit(two, "something else, not a store at all", 34); rsx_store_open(&s, two); const uint32_t n0 = s.n; rsx_store_put(&s, 'P', 1, "abc", 3); shut(&s); rsx_store_open(&s, two); check("a file of another kind: nothing is taken from it, what is written then is found", !n0 && s.n == 1 && rsx_store_get(&s, 'P', 1, NULL)); shut(&s);
      spit(two, "", 0); rsx_store_open(&s, two); rsx_store_put(&s, 'P', 1, "abc", 3); shut(&s); rsx_store_open(&s, two); check("an empty file is a new one", s.n == 1); shut(&s);
      check("a missing name", rsx_store_open(&s, NULL) == 0 && rsx_store_put(&s, 'P', 1, "abc", 3) && rsx_store_get(&s, 'P', 1, NULL)); shut(&s); }
    DeleteFileA(one); DeleteFileA(two);
    printf("[test_store] Results: %d passed, %d failed\n", g_pass, g_fail); return g_fail ? 1 : 0;
}
