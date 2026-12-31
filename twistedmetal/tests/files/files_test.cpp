// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* tm_files_sums.cpp without the game: prints what it says of a folder. files_test.py builds and calls it. */
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "tm_files_sums.h"
static int s_breaths;
static void say(const char* what, uint8_t is, const uint8_t* sum, int files, int read) { printf("%s %u ", what, is); for (int i = 0; i < 32; i++) printf("%02x", sum[i]); printf(" %d %d\n", files, read); }
int wmain(int n, wchar_t** a)      /* kept.txt | program <file> | cars <folder> <set hex> | data <root> <disc.odd> */
{
    TmSums s; s.breath = [] { s_breaths++; }; s.open(a[1]); uint8_t sum[32] = {}; int files = 0; const std::wstring k = n > 2 ? a[2] : L"";
    if (k == L"program") { const uint8_t is = tm_sum_program(a[3], sum); say("program", is, sum, 1, 1); }
    else if (k == L"cars") { const uint8_t is = tm_sum_cars(s, a[3], (uint32_t)wcstoul(a[4], nullptr, 16), sum, &files); say("cars", is, sum, files, s.read); }
    else if (k == L"data") { std::vector<std::string> c; const uint8_t is = tm_sum_data(s, a[3], a[4], sum, &files, &c); say("data", is, sum, files, s.read); for (const auto& x : c) printf("changed %s\n", x.c_str()); }
    else return 2;
    s.keep(); printf("breaths %d\n", s_breaths); return 0;
}
