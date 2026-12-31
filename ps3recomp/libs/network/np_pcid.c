// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - what names this PC (np_pcid.h): each the first 16 bytes of SHA-256 over "calypso pc 1", a byte for the kind, the value.
 *   1  the board's UUID (SMBIOS), as its 16 bytes      2  Windows' MachineGuid, as text      3  under Wine Linux' /etc/machine-id, as text
 *   4  the program's own number, 16 bytes (np_pcid_key)
 * A value that is missing or that many PCs have in common is left out.
 * PS3_NET_PC=board:guid:machine:key   a test's PC in place of this one: any words, - = it has none. Only when the server is one of this PC's own (127.x).
 */
#include "np_pcid.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <stdlib.h>
#include <string.h>
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "advapi32.lib")

/* Boards whose maker never wrote a number of their own into them: all 0, all FF and the like (11111111-2222-3333-4444-555555555555), and some that are in many PCs (as text and as SMBIOS has them, the first three parts turned round). */
static int common(const uint8_t v[16])
{
    enum { MANY = 5 }; static const uint8_t many[MANY][16] = { { 3,0,2,0, 4,0, 5,0, 0,6, 0,7,0,8,0,9 }, { 0x12,0x34,0x56,0x78, 0x12,0x34, 0x56,0x78, 0x90,0xAB, 0xCD,0xDE,0xEF,0xAA,0xBB,0xCC },
        { 0,1,2,3, 4,5, 6,7, 8,9, 10,11,12,13,14,15 }, { 0x4C,0x4C,0x45,0x44, 0,0, 0x20,0x10, 0x80,0x20, 0x80,0xC0,0x4F,0x20,0x20,0x20 }, { 0x4C,0x4C,0x45,0x44, 0,0x20, 0x20,0x10, 0x80,0x20, 0xA0,0xC0,0x4F,0x20,0x20,0x20 } /* Dell's with no service tag */ };
    static const uint8_t turned[16] = { 3,2,1,0, 5,4, 7,6, 8,9,10,11,12,13,14,15 };
    int kinds = 0; for (int i = 0; i < 16; i++) { int k = 0; while (k < i && v[k] != v[i]) k++; kinds += k == i; }
    if (kinds < 6) return 1;
    for (int m = 0; m < MANY; m++) { int same = 1, round = 1; for (int i = 0; i < 16; i++) { same &= v[i] == many[m][i]; round &= v[i] == many[m][turned[i]]; } if (same || round) return 1; }
    return 0;
}
/* A number written with 32 hexadecimal digits, with or without dashes; 0: it is none. */
static int number(const char* t, uint8_t v[16])
{
    int n = 0; memset(v, 0, 16);
    for (; *t; t++) { const int c = *t, d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (c == '-') continue; if (d < 0 || n == 32) return 0; v[n / 2] = (uint8_t)(v[n / 2] << 4 | d); n++; }
    return n == 32;
}
static int print_of(uint8_t kind, const void* value, uint32_t len, uint8_t out[16])
{
    uint8_t b[128] = "calypso pc 1", h[32]; if (len > sizeof b - 13) return 0;
    b[12] = kind; memcpy(b + 13, value, len); BCRYPT_ALG_HANDLE sha = NULL; if (BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0) return 0;
    const int ok = BCryptHash(sha, NULL, 0, b, 13 + len, h, sizeof h) >= 0; BCryptCloseAlgorithmProvider(sha, 0); SecureZeroMemory(b, sizeof b);
    if (ok) memcpy(out, h, 16);
    return ok;
}
/* The table is the board maker's: nothing it says about lengths is believed. */
static int board(uint8_t v[16])
{
    const UINT n = GetSystemFirmwareTable('RSMB', 0, NULL, 0); int found = 0; if (n < 8 || n > 1u << 20) return 0;
    uint8_t* t = (uint8_t*)calloc(1, n); if (!t) return 0;
    const UINT got = GetSystemFirmwareTable('RSMB', 0, t, n); uint32_t len = 0, at = 8; if (got >= 8 && got <= n) memcpy(&len, t + 4, 4);
    const uint32_t end = got < 8 || got > n ? 0 : len < got - 8 ? 8 + len : got;      /* a head of 8 bytes, the table's length last */
    while (end >= 4 && at <= end - 4 && t[at] != 127) {
        const uint32_t l = t[at + 1]; if (l < 4 || l > end - at) break;
        if (t[at] == 1 && l >= 24) { memcpy(v, t + at + 8, 16); found = 1; break; }
        for (at += l; at + 1 < end && (t[at] || t[at + 1]); at++) {}      /* its texts, up to two zeros */
        at += 2; }
    free(t); return found;
}
static uint8_t s_key[16]; static int s_has_key;
void np_pcid_key(const uint8_t key[16]) { memcpy(s_key, key, 16); s_has_key = 1; }
int np_pcid(uint8_t out[4][16], uint8_t kind[4], int test)
{
    uint8_t v[16]; char t[80]; DWORD l = sizeof t; int n = 0;
    #define PRINT(k, value, len) do { if (print_of(k, value, len, out[n])) kind[n++] = k; } while (0)
    const char* made = test ? getenv("PS3_NET_PC") : NULL;
    if (made && *made) {
        for (uint8_t k = 1; k <= 4; k++) { const size_t w = strcspn(made, ":"); if (w && w < 80 && !(w == 1 && *made == '-')) PRINT(k, made, (uint32_t)w); made += w; if (*made) made++; }
        return n; }
    if (board(v) && !common(v)) PRINT(1, v, 16);
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Cryptography", "MachineGuid", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, NULL, t, &l) == ERROR_SUCCESS && number(t, v) && !common(v)) PRINT(2, t, (uint32_t)strlen(t));
    const HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    if (nt && GetProcAddress(nt, "wine_get_version")) {
        const HANDLE f = CreateFileW(L"\\\\?\\unix\\etc\\machine-id", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); DWORD k = 0;
        if (f != INVALID_HANDLE_VALUE) { if (!ReadFile(f, t, sizeof t - 1, &k, NULL)) k = 0; CloseHandle(f); }
        while (k && (uint8_t)t[k - 1] <= ' ') k--;
        t[k] = 0; if (number(t, v) && !common(v)) PRINT(3, t, k); }
    if (s_has_key) PRINT(4, s_key, 16);
    #undef PRINT
    SecureZeroMemory(v, sizeof v); SecureZeroMemory(t, sizeof t); return n;
}
#else
void np_pcid_key(const uint8_t key[16]) { (void)key; }
int np_pcid(uint8_t out[4][16], uint8_t kind[4], int test) { (void)out; (void)kind; (void)test; return 0; }
#endif
