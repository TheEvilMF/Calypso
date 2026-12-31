// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * PC SETTINGS, page MUSIC: the player's own music in place of the game's (tm_music.h), what plays with its picture, his
 * playlists as a page of their own. And the plate with the name of a new song, top right for four seconds: the title has none of
 * its own to follow, so it looks like the plate of a trophy.
 */
#include "tm_hud.h"
#include "tm_music.h"
#include "tm_music_files.h"
#include "tm_music_folder.h"
#include "tm_page.h"
#include "tm_pc_options.h"
#include "tm_perf.h"
#include <wincodec.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

extern "C" {
void rsx_live_draw_window_size(uint32_t* w, uint32_t* h);
int  rsx_live_draw_layer(int layer, const void* bgra, uint32_t w, uint32_t h, int x, int y);
}
bool tm_music_film(void);      /* tm_music.cpp */

namespace {
constexpr DWRITE_FONT_WEIGHT BOLD = DWRITE_FONT_WEIGHT_BOLD, HALF = DWRITE_FONT_WEIGHT_SEMI_BOLD, THIN = DWRITE_FONT_WEIGHT_NORMAL;

/* ---- pictures ------------------------------------------------------------------------------------------------------ */

/* A song's or a list's picture as a square of that many pixels, its middle when it is wider than high. Kept: a page draws the same ones with every press. */
std::vector<uint8_t> square(const std::vector<uint8_t>& f, UINT side)
{
    std::vector<uint8_t> o; UINT w = 0, h = 0; IWICImagingFactory* k = nullptr; IWICStream* s = nullptr; IWICBitmapDecoder* d = nullptr; IWICBitmapFrameDecode* fr = nullptr; IWICBitmapScaler* z = nullptr; IWICFormatConverter* c = nullptr; IWICBitmapClipper* cut = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&k))) && SUCCEEDED(k->CreateStream(&s)) && SUCCEEDED(s->InitializeFromMemory((BYTE*)f.data(), (DWORD)f.size())) &&
        SUCCEEDED(k->CreateDecoderFromStream(s, nullptr, WICDecodeMetadataCacheOnDemand, &d)) && SUCCEEDED(d->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(&w, &h)) && w && h && w <= 6000 && h <= 6000) {
        const UINT m = std::min(w, h); const WICRect r = { (INT)(w - m) / 2, (INT)(h - m) / 2, (INT)m, (INT)m };
        if (SUCCEEDED(k->CreateBitmapClipper(&cut)) && SUCCEEDED(cut->Initialize(fr, &r)) && SUCCEEDED(k->CreateFormatConverter(&c)) && SUCCEEDED(c->Initialize(cut, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
            SUCCEEDED(k->CreateBitmapScaler(&z)) && SUCCEEDED(z->Initialize(c, side, side, WICBitmapInterpolationModeFant))) { o.resize((size_t)side * side * 4); if (FAILED(z->CopyPixels(nullptr, side * 4, (UINT)o.size(), o.data()))) o.clear(); } }
    for (IUnknown* u : { (IUnknown*)z, (IUnknown*)c, (IUnknown*)cut, (IUnknown*)fr, (IUnknown*)d, (IUnknown*)s, (IUnknown*)k }) if (u) u->Release();
    return o;
}
bool picture(Pen& p, const TmMusicFile& f, float x, float y, float side, float a = 1, float high = 0)      /* high: only that much of its middle */
{
    struct Kept { TmMusicFile f; UINT side; std::vector<uint8_t> px; }; static std::vector<Kept> kept; static std::mutex mx; std::lock_guard<std::mutex> lk(mx);
    const UINT n = (UINT)std::lround(side * p.k); if (!f || !n || n > 4096) return false;
    auto i = std::find_if(kept.begin(), kept.end(), [&](const Kept& k) { return k.f == f && k.side == n; });
    if (i == kept.end()) { if (kept.size() > 60) kept.erase(kept.begin(), kept.begin() + 20); kept.push_back({ f, n, square(*f, n) }); i = kept.end() - 1; }
    ID2D1Bitmap* b = nullptr; if (i->px.empty() || FAILED(p.rt->CreateBitmap(D2D1::SizeU(n, n), i->px.data(), n * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96), &b))) return false;
    const float u = std::round(p.ox + x * p.k), v = std::round(p.oy + y * p.k), h = high ? std::round(high * p.k) : (float)n, t = (n - h) / 2; const D2D1_RECT_F from = D2D1::RectF(0, t, (float)n, t + h);
    p.whole(); p.rt->DrawBitmap(b, D2D1::RectF(u, v, u + n, v + h), a, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, &from); b->Release(); p.page(); return true;
}
void note(Pen& p, float x, float y, float s, uint32_t rgb, float a = 1)      /* where there is no picture: two notes, s high */
{
    p.col(rgb, a); for (float u : { 0.0f, 0.52f }) { p.rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + u * s, y + s * 0.88f - u * s * 0.12f), s * 0.15f, s * 0.11f), p.br); p.rt->FillRectangle(D2D1::RectF(x + u * s + s * 0.09f, y + s * 0.12f - u * s * 0.12f, x + u * s + s * 0.15f, y + s * 0.88f - u * s * 0.12f), p.br); }
    ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* k = nullptr; if (SUCCEEDED(tm_d2d->CreatePathGeometry(&g)) && SUCCEEDED(g->Open(&k))) {
        k->BeginFigure(D2D1::Point2F(x + s * 0.09f, y + s * 0.10f), D2D1_FIGURE_BEGIN_FILLED); k->AddLine(D2D1::Point2F(x + s * 0.67f, y - s * 0.03f)); k->AddLine(D2D1::Point2F(x + s * 0.67f, y + s * 0.14f)); k->AddLine(D2D1::Point2F(x + s * 0.09f, y + s * 0.27f)); k->EndFigure(D2D1_FIGURE_END_CLOSED); if (SUCCEEDED(k->Close())) p.rt->FillGeometry(g, p.br); }
    if (k) k->Release(); if (g) g->Release();
}
/* Letters in lines of that width, at most so many, the last one with an ellipsis. Returns how high they are. */
float lines(Pen& p, const std::wstring& s, float x, float y, float wide, int most, float size, uint32_t rgb, DWRITE_FONT_WEIGHT w, float a = 1)
{
    IDWriteTextFormat* f = s.empty() ? nullptr : p.fmt(size, w, DWRITE_TEXT_ALIGNMENT_LEADING); IDWriteTextLayout* l = nullptr; IDWriteInlineObject* dots = nullptr; float h = 0; if (!f) return 0;
    f->SetWordWrapping(most > 1 ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP); f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR); f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, size * 1.12f, size * 0.9f);
    if (SUCCEEDED(tm_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, wide, size * 1.12f * most + 1, &l))) {
        const DWRITE_TRIMMING t = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 }; if (SUCCEEDED(tm_dw->CreateEllipsisTrimmingSign(f, &dots))) l->SetTrimming(&t, dots);
        DWRITE_TEXT_METRICS m = {}; l->GetMetrics(&m); h = std::min(m.height, size * 1.12f * most); p.col(rgb, a); p.rt->DrawTextLayout(D2D1::Point2F(x, y), l, p.br, D2D1_DRAW_TEXT_OPTIONS_CLIP); }
    if (dots) dots->Release(); if (l) l->Release(); f->Release(); return h;
}

/* ---- the page ------------------------------------------------------------------------------------------------------------ */

std::atomic<bool> s_up{ false }, s_lists_up{ false };
enum { OFF, PLAYER, FOLDER }; std::atomic<int> s_from{ OFF };      /* where the music comes from: ownMusic and ownMusicSource in one row */
bool s_folder;      /* the rows on the page are those for a folder; with the music off those for what it was before */
bool on() { return s_from != OFF; }
std::wstring needs_on(const Row&) { return on() ? L"" : L"YOUR OWN MUSIC is off."; }
void kept(const Row&) { tm_music_settings(); }
void from(int what)      /* kept in both places it is made of; the page gets its rows anew */
{
    if (what != OFF) tm_setting_set("ownMusicSource", what == FOLDER ? "\"folder\"" : "\"player\""); tm_setting_set("ownMusic", what == OFF ? "false" : "true"); tm_music_settings(); tm_page_rebuild();
}
void folder_chosen(const std::wstring& f)      /* a thread of its own, when the folder window has closed */
{
    if (!f.empty() && tm_folder_keep(f)) { tm_folder_again(); from(FOLDER); }
}
void choose_folder() { tm_folder_choose(folder_chosen); }

void look_song(Row& r)
{
    static const wchar_t* const say[] = { L"-", L"LOOKING ...", L"NOT ON THIS PC", L"NO PLAYER IS RUNNING", L"PAUSED", L"PLAYING" }; const TmMusicNow n = tm_music_now(); r.c = { { "", n.folder && n.state == TM_MUSIC_CANNOT ? L"CANNOT BE PLAYED" : n.folder && n.state == TM_MUSIC_NOBODY ? L"NO SONGS" : n.state == TM_MUSIC_CANNOT && tm_music_by_files() ? L"NOT REACHED" : say[n.state] } }; r.cur = 0;
    r.verb = n.state == TM_MUSIC_PLAYS ? L"PAUSE" : n.state == TM_MUSIC_STANDS ? L"PLAY" : n.folder ? L"CHOOSE A FOLDER" : L"START SPOTIFY";
    r.help = !n.said.empty() ? n.said : n.state >= TM_MUSIC_STANDS ? L"Left: the song before. Right: the next one." : n.state == TM_MUSIC_NOBODY && !n.folder ? L"Start Spotify or another music player. It can stay behind the game." : L"";
}
std::wstring needs_player(const Row& r) { const std::wstring w = needs_on(r); return !w.empty() ? w : tm_music_now().state == TM_MUSIC_CANNOT ? tm_music_cannot() : L""; }
void turn_song(uint16_t hit)
{
    const TmMusicNow n = tm_music_now(); if (n.state == TM_MUSIC_NOBODY && !(hit & B_X)) return; if (n.folder && n.state == TM_MUSIC_NOBODY) { choose_folder(); return; }
    tm_music_do(hit & B_LEFT ? TM_MUSIC_BACK : hit & B_RIGHT ? TM_MUSIC_NEXT : TM_MUSIC_TOGGLE);
}
std::wstring needs_loud(const Row& r) { const std::wstring w = needs_on(r); return !w.empty() ? w : tm_music_now().loud ? L"" : L"The volume of this player cannot be changed from here."; }

int first_key(const Row& r) { const std::string& v = r.c[r.cur].val; return v == "\"F6\"" ? VK_F6 : v == "\"F1\"" ? VK_F1 : v == "\"F3\"" ? VK_F3 : 0; }
std::wstring keys_taken(const Row& r) { const int k = first_key(r); return k && (!tm_perf_key_free(k) || !tm_perf_key_free(k + 1) || !tm_perf_key_free(k + 2)) ? L"IN USE" : L""; }

void card(const TmDraw& d)      /* what plays now */
{
    Pen& p = d.p; const TmMusicNow n = tm_music_now(); constexpr float X = 742, Y = 184, W = 480, H = 232, M = 16, S = H - 2 * M, T = X + M + S + 18, R = X + W - 14;
    p.box(X, Y, X + W, Y + H, 0x050404, 0.82f); const bool song = on() && n.state >= TM_MUSIC_STANDS && !(n.title.empty() && n.artist.empty());
    if (song) picture(p, n.picture, X, Y, W, 0.16f, H);      /* its own colours, faint, behind it all */
    p.frame(X, Y, W, H);
    if (!song) {
        note(p, X + W / 2 - 24, Y + 44, 62, C_DIM); const wchar_t* const say = !on() ? L"HERE YOU SEE WHAT PLAYS" : n.folder ? L"NOTHING PLAYS YET" : n.state == TM_MUSIC_STANDS ? L"YOUR PLAYER IS READY" : n.state == TM_MUSIC_CANNOT ? L"NO MUSIC PLAYER CAN BE REACHED" : L"NOTHING PLAYS YET";
        p.text(say, X + W / 2, Y + 146, 21, C_MID, 1, 1, HALF, false); p.text(s_folder ? L"The songs in your folder, played by the game itself." : L"Spotify, Apple Music, a browser: whatever plays on this PC.", X + W / 2, Y + 176, 17, C_HELP, 0.8f, 1, THIN, false); return; }
    const float x = X + M, y = Y + M; if (!picture(p, n.picture, x, y, S)) { p.box(x, y, x + S, y + S, 0x1C1412); note(p, x + S * 0.34f, y + S * 0.3f, S * 0.42f, C_DIM); }
    const bool plays = n.state == TM_MUSIC_PLAYS; p.text(plays ? L"NOW PLAYING" : L"PAUSED", T, y + 9, 16, plays ? C_NEXT : C_MID, 1, 0, HALF, false);
    float at = y + 28; at += lines(p, n.title.empty() ? L"?" : n.title, T, at, R - T, 3, 26, C_LIT, BOLD) + 6; lines(p, n.artist, T, at, R - T, 2, 19, C_BONE, HALF); p.text(n.app, T, Y + H - M - 9, 16, C_MID, 1, 0, HALF, false);
}

/* ---- the playlists -------------------------------------------------------------------------------------------------------- */

struct Lists : TmOver {
    static constexpr int COLS = 6, ROWS = 2; static constexpr float X = 118, Y = 110, WIDE = 178, HIGH = 226, PIC = 154;
    std::vector<TmMusicList> l; std::vector<TmMusicFile> pic; int at = 0;
    void open() { l = tm_music_lists(); pic.clear(); for (auto& i : l) pic.push_back(tm_music_cover(i)); const std::string now = tm_music_now().list; at = 0; for (size_t i = 0; i < l.size(); i++) if (l[i].address == now) at = (int)i; s_lists_up = true; tm_page_over(this); }
    void closed() override { s_lists_up = false; pic.clear(); }
    int page() const { return at / (COLS * ROWS); }
    void place(int i, float& x, float& y) const { i %= COLS * ROWS; x = X + WIDE * (i % COLS); y = Y + HIGH * (i / COLS); }
    void draw(Pen& p, const Names& nm) override
    {
        const TmMusicNow n = tm_music_now(); const std::vector<std::pair<Pen::Hint, uint16_t>> back = { { { nm.back, L"BACK", nm.cb }, B_O } };
        tm_page_backdrop(p, 0.97f, 0.95f, 0.86f); p.stroke(74, 450, 59, 42, C_RED, 1, 7); p.text(L"PLAYLISTS", 93, 56, 31, C_INK, 1, 0, BOLD, false);
        if (l.empty()) {
            note(p, 604, 190, 84, C_DIM); p.text(L"NO PLAYLISTS YET", 640, 326, 31, C_LIT, 1, 1);
            p.text(L"In Spotify: the three dots of a playlist, SHARE, COPY LINK.", 640, 374, 20, C_HELP, 1, 1, THIN); p.text(L"Paste the link on the page MUSIC of the launcher. Then it is here.", 640, 402, 20, C_HELP, 1, 1, THIN); tm_page_hints(p, back); return; }
        const int first = page() * COLS * ROWS, pages = ((int)l.size() - 1) / (COLS * ROWS) + 1; if (pages > 1) p.text(std::to_wstring(page() + 1) + L" / " + std::to_wstring(pages), 1170, 57, 21, C_MID, 1, 2, HALF);
        for (int i = first; i < std::min((int)l.size(), first + COLS * ROWS); i++) {
            float x, y; place(i, x, y); const bool on = i == at, plays = n.state == TM_MUSIC_PLAYS && n.list == l[i].address;
            if (!picture(p, pic[i], x, y, PIC)) { p.box(x, y, x + PIC, y + PIC, 0x1C1412); note(p, x + PIC * 0.34f, y + PIC * 0.3f, PIC * 0.42f, C_DIM); }
            if (!on) p.box(x, y, x + PIC, y + PIC, 0x000000, 0.42f);
            const float th = on ? 5.0f : 2.4f; const uint32_t c = on ? C_RED : C_FRAME; p.torn(x, y, x + PIC, y, th, 5, c); p.torn(x, y + PIC, x, y, th, 11, c); p.torn(x + PIC, y, x + PIC, y + PIC, th, 23, c); p.torn(x + PIC, y + PIC, x, y + PIC, th, 37, c);
            if (on) p.stroke(x - 6, x + PIC + 6, y + PIC + 22, 28, C_RED, 1, 91); lines(p, l[i].name, x + 3, y + PIC + 11, PIC - 4, 1, 20, on ? C_LIT : C_MID, BOLD);
            p.text(plays ? L"PLAYING" : l[i].address[0] == 'p' ? L"PLAYLIST" : l[i].address[1] == 'l' ? L"ALBUM" : L"ARTIST", x + 3, y + PIC + 47, 14, plays ? C_NEXT_ON : C_DIM, 1, 0, HALF, false);
            tm_page_spot(TmSpot::ROW, i, x - 6, y - 4, x + PIC + 6, y + PIC + 56); }
        const std::wstring now = !n.said.empty() ? n.said : n.state == TM_MUSIC_PLAYS && !n.title.empty() ? L"Now playing: " + n.title + (n.artist.empty() ? L"" : L", " + n.artist) : L"Spotify plays the list you choose. It can stay behind the game.";
        p.sentence(now, 640, 608, 19, C_HELP, 1000);
        tm_page_hints(p, { { { L"\u2195", L"CHOOSE", C_LIT }, 0 }, { { nm.accept, L"PLAY", C_LIT }, B_X }, back[0] });
    }
    void pad(uint16_t hit, uint16_t) override
    {
        const int n = (int)l.size(); if (hit & (B_O | B_START)) { tm_page_over(nullptr); return; } if (!n) return;
        if (hit & B_X) tm_music_play(l[at]);
        else if (hit & B_LEFT) at = (at + n - 1) % n; else if (hit & B_RIGHT) at = (at + 1) % n;
        else if (hit & B_UP) { if (at >= COLS) at -= COLS; } else if (hit & B_DOWN) { if (at / COLS < (n - 1) / COLS) at = std::min(at + COLS, n - 1); }
        else if (hit & B_L1) at = std::max(0, at - COLS * ROWS); else if (hit & B_R1) at = std::min(n - 1, at + COLS * ROWS);
        tm_page_redraw();
    }
    void point(float x, float y, bool click) override
    {
        for (const TmSpot& s : tm_page_spots()) if (s.kind == TmSpot::ROW && x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1) { if (s.index != at && s.index < (int)l.size()) { at = s.index; tm_page_redraw(); } if (click) pad(B_X, B_X); return; }
    }
} s_lists;

const TmPageRows music(TM_PAGE_MUSIC, 0, [](Tab& t) {
    const char* e = getenv("TM_OWN_MUSIC"); if (e && e[0] == '0') return;
    const std::vector<Choice> off_on = { { "false", L"OFF" }, { "true", L"ON" } }; std::vector<Choice> loud; for (int i = 0; i <= 100; i += 5) loud.push_back({ std::to_string(i), i ? std::to_wstring(i) + L"%" : L"SILENT" });
    Row song{ false, "", L"SONG", { { "", L"" } }, -1, L"", true }; song.look = look_song; song.turn = turn_song; song.off = needs_player;
    const size_t n = tm_music_lists().size(); Row lists{ false, "", L"PLAYLISTS", { { "", n ? std::to_wstring(n) + (n == 1 ? L" LIST ..." : L" LISTS ...") : L"NONE YET ..." } }, -1, L"Your Spotify playlists, albums and artists. Their links go into the launcher once, on its page MUSIC.", true }; lists.act = [] { s_lists.open(); }; lists.off = needs_on;
    const bool offered = tm_folder_offered(); s_folder = offered && tm_setting("ownMusicSource") == "\"folder\""; s_from = tm_setting("ownMusic") != "true" ? OFF : s_folder ? FOLDER : PLAYER;
    Row own{ false, "", L"YOUR OWN MUSIC", { { "0", L"OFF" }, { "1", offered ? L"SPOTIFY & OTHERS" : L"ON" } }, 0, L"Spotify or any other player on this PC in place of the game's music. Only you hear it; everything else sounds as always.", true, [](const Row& r) { from(r.cur); } }; own.cur = s_from;
    if (offered) own.c.push_back({ "2", L"FOLDER ON THIS PC", L"The game plays the songs in a folder on this PC in place of its own music. Only you hear it; everything else sounds as always." });
    std::wstring path = tm_folder_path(), name = path; while (!name.empty() && name.back() == L'\\') name.pop_back(); if (const size_t e = name.rfind(L'\\'); e != name.npos) name = name.substr(e + 1); if (name.size() > 16) name = name.substr(0, 15) + L"\u2026"; if (!name.empty()) CharUpperW(&name[0]); if (path.size() > 90) path = L"\u2026" + path.substr(path.size() - 89);
    Row folder{ false, "", L"FOLDER", { { "", name.empty() ? L"NONE YET ..." : name + L" ..." } }, -1, (path.empty() ? L"" : path + L".  ") + L"MP3, M4A, WMA, FLAC and WAV files, in its subfolders too.", true }; folder.act = choose_folder; folder.verb = L"CHOOSE";
    t.rows = { own, song }; if (s_folder) { t.rows.push_back(folder); t.rows.push_back({ false, "ownMusicShuffle", L"SHUFFLE", off_on, 1, L"The songs come in a mixed order. Off: in the order of their names, folder by folder.", true, kept, needs_on }); } else t.rows.push_back(lists);
    for (Row& r : std::vector<Row>{
        { false, "ownMusicVolume", L"MUSIC VOLUME", loud, 20, s_folder ? L"How loud your songs are beside the game." : L"How loud your player is beside the game. 100% is the volume you gave it yourself; it gets that back when the game ends.", true, kept, needs_loud },
        { false, "ownMusicFilms", L"DURING FILMS", { { "\"quieter\"", L"QUIETER" }, { "\"pause\"", L"PAUSED" }, { "\"same\"", L"AS LOUD" } }, 0, L"What your music does while the story is told, so that you can follow it.", true, kept, needs_on },
        { false, "ownMusicNames", L"SONG NAMES", off_on, 1, L"The name of each new song at the top right, for a few seconds.", true, kept, needs_on },
        { false, "ownMusicKeys", L"MUSIC KEYS", { { "\"F6\"", L"F6   F7   F8" }, { "\"F3\"", L"F3   F4   F5" }, { "\"F1\"", L"F1   F2   F3" }, { "\"off\"", L"OFF" } }, 0, L"Three keys that work at any time: the song before, pause, the next song.", true, kept, needs_on, keys_taken },
        { false, "ownMusicPad", L"ON THE CONTROLLER", { { "\"off\"", L"OFF" }, { "\"select\"", L"SELECT + D-PAD" } }, 0, L"Hold SELECT: right is the next song, left the one before, down is pause. SELECT alone does what it always did.", true, kept, needs_on } }) t.rows.push_back(r);
    t.right = 700; t.side = card; t.shown = [](bool up) { s_up = up; };
});

/* ---- the plate with a song's name ------------------------------------------------------------------------------------------ */

constexpr int LAYER = 3;      /* RSX_LAYER_SONG (rsx_live_draw.h) */
constexpr float TALL = 84, PIC = 64, LEFT = 11 + PIC + 14, EDGE = 24;
struct Plate { std::vector<uint8_t> px; uint32_t w = 0, h = 0, W = 0, H = 0; int x = 0, y = 0; float under = 0; };
std::mutex s_mx; bool s_runs; unsigned s_asked;

bool make(const TmMusicNow& n, Plate& p)
{
    rsx_live_draw_window_size(&p.W, &p.H); if (!p.W || !p.H || !tm_gfx()) return false; const float k = std::min(p.H / 720.0f, p.W / 1280.0f); Pen m{ nullptr, nullptr };
    std::wstring a = n.title, b = n.artist; const bool said = !n.said.empty(); if (said) { a = n.said; b.clear(); const size_t e = a.find(L". "); if (e != a.npos) { b = a.substr(e + 2); a.resize(e + 1); } }
    const float s1 = said ? 19.0f : 23.0f, s2 = 17, wide = std::clamp(std::max(m.width(a, s1, BOLD), m.width(b, s2, HALF)), 190.0f, 400.0f), all = LEFT + wide + 20; p.w = (uint32_t)std::ceil(all * k) + 2; p.h = (uint32_t)std::ceil(TALL * k) + 2;
    p.x = (int)(std::min((float)p.W, p.W * 0.5f + (640 + (float)tm_hud_further()) * k) + 0.5f) - (int)p.w - (int)std::lround(EDGE * k);      /* where the HUD ends, as the trophies (tm_trophy.cpp) */
    p.y = (int)std::lround(EDGE * k); p.under = tm_trophy_low();
    if (tm_perf_on()) { tmhud::Box o; if (tm_perf_plate(0, o) && o.x1 > 640 && o.y0 < 200) p.y = (int)std::lround((o.y1 + 10) * k); }      /* the performance display has that corner: under it. Under a trophy too */
    if (p.under > 0) p.y = std::max(p.y, (int)std::lround((p.under + 8) * k));
    return tm_paint(p.w, p.h, [&](Pen& q) {
        q.k = k; q.ox = q.oy = 1; q.page(); q.box(3, 3, all - 3, TALL - 3, 0x0A0605, 0.86f); q.frame(3, 3, all - 6, TALL - 6, 2.2f);
        if (!picture(q, said ? nullptr : n.picture, 11, (TALL - PIC) / 2, PIC)) note(q, 11 + PIC * 0.3f, (TALL - PIC) / 2 + PIC * 0.26f, PIC * 0.48f, C_MID);
        q.text(said ? L"YOUR MUSIC" : L"NOW PLAYING", LEFT, 19, 15, C_NEXT, 1, 0, HALF); if (!said) q.text(n.app, all - 18, 19, 15, C_MID, 1, 2, HALF);
        lines(q, a, LEFT, 30, wide + 3, 1, s1, C_LIT, BOLD); lines(q, b, LEFT, 55, wide + 3, 1, s2, C_BONE, HALF);
    }, [&](const void* px) { p.px.assign((const uint8_t*)px, (const uint8_t*)px + (size_t)p.w * p.h * 4); });
}
void put(const Plate& p, float a)      /* premultiplied: all four by the same share */
{
    if (a >= 1) { rsx_live_draw_layer(LAYER, p.px.data(), p.w, p.h, p.x, p.y); return; }
    std::vector<uint8_t> o(p.px); const int s = (int)(a * 256); for (uint8_t& v : o) v = (uint8_t)(v * s >> 8); rsx_live_draw_layer(LAYER, o.data(), p.w, p.h, p.x, p.y);
}
bool same(const TmMusicNow& a, const TmMusicNow& b) { return a.song == b.song && a.picture_no == b.picture_no && a.said == b.said; }
void work()
{
    for (;;) {
        unsigned asked; { std::lock_guard<std::mutex> lk(s_mx); asked = s_asked; } const auto newer = [&] { std::lock_guard<std::mutex> lk(s_mx); return s_asked != asked; }; const auto busy = [] { return tm_pc_options_is_open() || tm_music_film(); };
        if (tm_music_now().said.empty()) Sleep(700);      /* its picture comes a moment later */
        while (busy() && !tm_music_page_up() && tm_music_now().state != TM_MUSIC_OFF) Sleep(100);
        TmMusicNow n = tm_music_now(); Plate p;
        if (!tm_music_page_up() && !newer() && (!n.said.empty() || (n.state == TM_MUSIC_PLAYS && !n.title.empty())) && make(n, p)) {
            for (int i = 1; i < 6; i++) { put(p, i / 6.0f); Sleep(33); } put(p, 1); const ULONGLONG most = n.said.empty() ? 4000 : 7000;
            for (ULONGLONG from = GetTickCount64(); GetTickCount64() - from < most && !tm_pc_options_is_open(); Sleep(50)) {
                const TmMusicNow m = tm_music_now(); if (m.state == TM_MUSIC_OFF) break; uint32_t w = 0, h = 0; rsx_live_draw_window_size(&w, &h);
                if (m.state == TM_MUSIC_PLAYS && !same(m, n)) { if (m.song != n.song) from = GetTickCount64(); n = m; if (make(n, p)) put(p, 1); std::lock_guard<std::mutex> lk(s_mx); asked = s_asked; }      /* the next song already, or the picture */
                else if (((w != p.W || h != p.H) && w && h) || tm_trophy_low() != p.under) { if (make(n, p)) put(p, 1); } }
            if (!tm_pc_options_is_open()) for (int i = 5; i > 0; i--) { put(p, i / 6.0f); Sleep(33); }
            rsx_live_draw_layer(LAYER, nullptr, 0, 0, 0, 0); }
        std::lock_guard<std::mutex> lk(s_mx); if (s_asked == asked) { s_runs = false; return; }
    }
}
}   // namespace

void tm_music_plate(void) { std::lock_guard<std::mutex> lk(s_mx); s_asked++; if (!s_runs) { s_runs = true; std::thread(work).detach(); } }
bool tm_music_page_up(void) { return s_up || s_lists_up; }
void tm_music_page_new(void) { if (tm_music_page_up()) tm_page_redraw(); }
