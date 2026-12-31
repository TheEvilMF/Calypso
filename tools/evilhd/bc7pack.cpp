// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// bc7pack: Evil HD pack files (RGBA8 .dds with mips) -> BC7 .dds (DX10
// header, DXGI_FORMAT_BC7_UNORM, the same mips) -- a quarter of the size on disk and in video memory.
//   bc7pack <in dir> <out dir>        every *.dds in <in dir> not already in <out dir>
// The block encoder is the mode-6 one of bc7_enc.h.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#define NOMINMAX
#include <windows.h>

#include "bc7_enc.h"

static bool convert(const std::string& in, const std::string& out)
{
    FILE* f = fopen(in.c_str(), "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); const long len = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> d((size_t)len); const bool ok = fread(d.data(), 1, d.size(), f) == d.size(); fclose(f);
    if (!ok || len < 128 || memcmp(d.data(), "DDS ", 4)) return false;
    uint32_t h, w, mips; memcpy(&h, &d[12], 4); memcpy(&w, &d[16], 4); memcpy(&mips, &d[28], 4); if (!mips) mips = 1;
    std::vector<uint8_t> o(148, 0);
    const uint32_t hdr[31] = {124, 0x1007 | 0x20000 | 0x80000, h, w, ((w + 3) / 4) * 16 * ((h + 3) / 4), 0, mips};
    memcpy(&o[0], "DDS ", 4); memcpy(&o[4], hdr, 7 * 4);
    { uint32_t pf[8] = {32, 4, 0x30315844u /* 'DX10' */}; memcpy(&o[4 + 18 * 4], pf, 3 * 4); }
    { uint32_t caps = 0x1000 | 0x400000 | 0x8; memcpy(&o[4 + 26 * 4], &caps, 4); }
    { uint32_t dx10[5] = {98 /* BC7_UNORM */, 3 /* TEXTURE2D */, 0, 1, 0}; memcpy(&o[128], dx10, 20); }
    size_t at = 128;
    for (uint32_t m = 0; m < mips; m++) {
        const uint32_t mw = std::max(1u, w >> m), mh = std::max(1u, h >> m);
        const size_t bytes = (size_t)mw * mh * 4;
        if (at + bytes > d.size()) break;
        std::vector<uint8_t> blocks((size_t)((mw + 3) / 4) * ((mh + 3) / 4) * 16);
        encode_rows(&d[at], mw, mh, mw * 4, 0, (mh + 3) / 4, blocks.data());
        o.insert(o.end(), blocks.begin(), blocks.end());
        at += bytes;
    }
    FILE* g = fopen(out.c_str(), "wb"); if (!g) return false;
    fwrite(o.data(), 1, o.size(), g); fclose(g);
    return true;
}

int main(int argc, char** argv)
{
    if (argc < 3) { fprintf(stderr, "usage: bc7pack <in dir> <out dir>\n"); return 2; }
    const std::string src = argv[1], dst = argv[2];
    CreateDirectoryA(dst.c_str(), NULL);
    std::vector<std::string> names;
    WIN32_FIND_DATAA fd; HANDLE fh = FindFirstFileA((src + "\\*.dds").c_str(), &fd);
    if (fh != INVALID_HANDLE_VALUE) {
        do { if (GetFileAttributesA((dst + "\\" + fd.cFileName).c_str()) == INVALID_FILE_ATTRIBUTES) names.push_back(fd.cFileName); }
        while (FindNextFileA(fh, &fd));
        FindClose(fh);
    }
    std::atomic<size_t> next{0}, done{0}, bad{0};
    const unsigned nt = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> t;
    for (unsigned i = 0; i < nt; i++) t.emplace_back([&] {
        for (size_t k; (k = next++) < names.size();) {
            if (!convert(src + "\\" + names[k], dst + "\\" + names[k])) bad++;
            if (++done % 100 == 0) fprintf(stderr, "  %zu / %zu\n", done.load(), names.size());
        } });
    for (auto& x : t) x.join();
    printf("bc7pack: %zu converted, %zu failed (%u threads)\n", names.size() - bad, bad.load(), nt);
    return bad ? 1 : 0;
}
