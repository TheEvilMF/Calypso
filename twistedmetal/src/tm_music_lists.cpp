// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The player's playlists: music\lists.txt beside the program, one line for each, "playlist:<22 letters and digits>", a tab, its
 * name. The launcher takes the links he pastes apart and writes it; here every line is looked through again before anything is
 * opened with it. The pictures lie beside it as playlist_<22>.jpg.
 */
#include "tm_music.h"
#include "tm_page.h"
#include <cstdio>
#include <cstring>

bool tm_music_address(const std::string& s)
{
    for (const char* k : { "playlist:", "album:", "artist:" }) {
        const size_t n = strlen(k); if (s.compare(0, n, k)) continue;
        if (s.size() != n + 22) return false;
        for (size_t i = n; i < s.size(); i++) { const char c = s[i]; if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) return false; }
        return true; }
    return false;
}

static std::vector<uint8_t> file_of(const std::string& path, size_t most)
{
    std::vector<uint8_t> v; const HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return v;
    LARGE_INTEGER n; DWORD got = 0; if (GetFileSizeEx(h, &n) && n.QuadPart > 0 && (size_t)n.QuadPart <= most) { v.resize((size_t)n.QuadPart); if (!ReadFile(h, v.data(), (DWORD)v.size(), &got, nullptr) || got != v.size()) v.clear(); }
    CloseHandle(h); return v;
}

std::vector<TmMusicList> tm_music_lists(void)
{
    constexpr size_t MOST = 48; std::vector<TmMusicList> l; const std::vector<uint8_t> f = file_of(tm_root() + "music\\lists.txt", 64 * 1024); const std::string s(f.begin(), f.end());
    for (size_t i = 0; i < s.size() && l.size() < MOST;) {
        size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); std::string line = s.substr(i, e - i); i = e + 1; if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t t = line.find('\t'); TmMusicList m{ line.substr(0, t), {} }; if (!tm_music_address(m.address)) continue;
        for (wchar_t c : tm_wide_text(t == std::string::npos ? "" : line.c_str() + t + 1)) if (c >= 32 && c != 127 && m.name.size() < 80) m.name += c;
        if (m.name.empty()) m.name = m.address[0] == 'p' ? L"PLAYLIST" : m.address[1] == 'l' ? L"ALBUM" : L"ARTIST";
        l.push_back(std::move(m)); }
    return l;
}

TmMusicFile tm_music_file(const std::string& path, size_t most) { auto v = file_of(path, most); return v.empty() ? nullptr : std::make_shared<const std::vector<uint8_t>>(std::move(v)); }

TmMusicFile tm_music_cover(const TmMusicList& l)
{
    if (!tm_music_address(l.address)) return nullptr;
    std::string n = l.address; n[n.find(':')] = '_'; return tm_music_file(tm_root() + "music\\" + n + ".jpg", 2 << 20);
}
