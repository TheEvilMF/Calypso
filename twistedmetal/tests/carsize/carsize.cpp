// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The scaler of the cars as a tool (src/tm_carsize_core.h):  carsize <in.psarc|.ngp|.hkx> <out> <numerator of k over 128> <road: -3.5, Darkside -7>
 * clang++ -O2 -std=c++17 -I../../src carsize.cpp ../../src/tm_inflate_fast.cpp -o carsize.exe */
#include "tm_carsize_core.h"
#include <cstdlib>
extern "C" int tm_inflate_fast(uint8_t* out, uint32_t out_cap, const uint8_t* src, uint32_t src_len);
int main(int n, char** a)
{
    if (n != 5) { puts("carsize <in> <out> <n of n/128> <road>"); return 2; } const float k = (float)atoi(a[3]) / 128.f, road = (float)atof(a[4]); std::vector<uint8_t> in, out; std::string said;
    if (FILE* f = fopen(a[1], "rb")) { uint8_t b[65536]; for (size_t g; (g = fread(b, 1, sizeof b, f)) > 0;) in.insert(in.end(), b, b + g); fclose(f); } else { puts("no such file"); return 1; }
    std::string why; if (in.size() > 4 && !memcmp(in.data(), "PSAR", 4)) why = tm_carsize::archive(in, out, k, road, tm_inflate_fast, &said);
    else { try { if (!memcmp(in.data(), "ps3", 4)) { tm_carsize::Model m(in.data(), (uint32_t)in.size(), k, road); m.all(); said = std::to_string(m.meshes) + " meshes, " + std::to_string(m.clips) + " clips, " + std::to_string(m.conflicts) + " in two spaces"; } else said = std::to_string(tm_carsize::hulls(in.data(), (uint32_t)in.size(), k, road)) + " hulls"; out = in; } catch (const tm_carsize::Fail& f) { why = f.why; char t[32]; snprintf(t, sizeof t, " (%X)", f.at); why += t; } }
    if (!why.empty()) { printf("FAILED: %s\n", why.c_str()); return 1; }
    if (FILE* f = fopen(a[2], "wb")) { fwrite(out.data(), 1, out.size(), f); fclose(f); } printf("%s: %s\n", a[2], said.c_str()); return 0;
}
