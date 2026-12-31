// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * A text field with letters for a controller (tm_letters.h), and the text field and the question that others open over the title's pages (tm_ask.h).
 * They lie over everything (tm_question). BCUS98106 1.06.
 *
 * Asked and answered on two sides: tm_ask.h's functions on the title's thread, the pages' own (pad, text, point, draw) under the pages' lock. s_mx is taken inside that lock, never the other
 * way round: tm_page_redraw is called without it.
 */
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>
#include "tm_letters.h"
#include "tm_pc_options.h"
#include "tm_ask.h"
#include "tm_test_env.h"
extern "C" int cellPad_prompt_kind(void);      /* cellPad.h: 0 the keyboard */

/* ---- the letters ---- */

namespace {
struct Cell { int row; float a, b; wchar_t c; };      /* a, b: from and to, in tenths of the line. Signs that are no letters: */
enum : wchar_t { CASE = 1, DELETES = 2 };
constexpr float X0 = 330, WIDE = 62, HIGH = 44;
std::vector<Cell> cells(const wchar_t* s) { std::vector<Cell> v; for (int i = 0; s[i]; i++) v.push_back({ i / 10, (float)(i % 10), (float)(i % 10 + 1), s[i] }); return v; }
const std::vector<Cell>& letters(bool name)
{
    static const std::vector<Cell> names = [] { auto v = cells(L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"); v.push_back({ 3, 8, 9, CASE }); v.push_back({ 3, 9, 10, DELETES }); return v; }();
    static const std::vector<Cell> words = [] { auto v = cells(L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.!"); v.push_back({ 4, 0, 5, L' ' }); v.push_back({ 4, 5, 10, DELETES }); return v; }();
    return name ? names : words;
}
wchar_t lower(wchar_t c) { return c >= L'A' && c <= L'Z' ? (wchar_t)(c + 32) : c; }
}
void TmLetters::open(uint32_t most, bool a_name, bool hidden, const wchar_t* begin) { clear(); limit = std::min<uint32_t>(most, MOST); name = a_name; secret = hidden; lows = false; at = 0; top = 0; while (*begin && n < limit) add(*begin++); }
void TmLetters::clear() { SecureZeroMemory(text, sizeof text); n = 0; }
TmLetters::Is TmLetters::add(wchar_t c)
{
    if (n >= limit || (name ? !((c | 32) >= L'a' && (c | 32) <= L'z') && !(c >= L'0' && c <= L'9') && c != L'-' && c != L'_' : c < 32 || c == 127)) return NOTHING;
    text[n++] = c; text[n] = 0; return CHANGED;
}
TmLetters::Is TmLetters::take() { if (!n) return NOTHING; text[--n] = 0; return CHANGED; }
TmLetters::Is TmLetters::press() { const wchar_t c = letters(name)[at].c; if (c == CASE) { lows = !lows; return MOVED; } return c == DELETES ? take() : add(lows ? lower(c) : c); }
TmLetters::Is TmLetters::pad(uint16_t hit)
{
    const auto& l = letters(name);
    if (hit & B_O) return BACK; if (hit & B_START) return DONE; if (hit & B_X) return press(); if (hit & B_SQ) return take();
    if (hit & B_TRI) { if (!name) return NOTHING; lows = !lows; return MOVED; }
    if (!(hit & (B_UP | B_DOWN | B_LEFT | B_RIGHT))) return NOTHING;
    const Cell was = l[at]; const int rows = l.back().row + 1; const auto find = [&](int row, float x) { for (size_t i = 0; i < l.size(); i++) if (l[i].row == row && x > l[i].a && x < l[i].b) return (int)i; return at; };
    if (hit & (B_LEFT | B_RIGHT)) at = hit & B_LEFT ? find(was.row, was.a > 0 ? was.a - 0.5f : 9.5f) : find(was.row, was.b < 10 ? was.b + 0.5f : 0.5f);
    else at = find((was.row + (hit & B_UP ? rows - 1 : 1)) % rows, (was.a + was.b) / 2 + 0.01f);
    return MOVED;
}
TmLetters::Is TmLetters::key(unsigned c, bool again) { return c == '\r' ? again ? NOTHING : DONE : c == 27 ? again ? NOTHING : BACK : c == '\b' ? take() : c < 0x10000u ? add((wchar_t)c) : NOTHING; }
TmLetters::Is TmLetters::point(float x, float y, bool click)
{
    const auto& l = letters(name); if (!top) return NOTHING;
    const float row = (y - top) / HIGH, a = (x - X0) / WIDE; if (row < 0 || a < 0) return NOTHING;
    for (size_t i = 0; i < l.size(); i++) if (l[i].row == (int)row && a >= l[i].a && a < l[i].b) { const bool moved = at != (int)i; at = (int)i; if (click) { const Is r = press(); return r == NOTHING ? MOVED : r; } return moved ? MOVED : NOTHING; }
    return NOTHING;
}
void TmLetters::draw(Pen& p, float y) const
{
    const auto f = DWRITE_FONT_WEIGHT_SEMI_BOLD; p.box(X0, y, X0 + 10 * WIDE, y + 46, C_BAR); std::wstring s = secret ? std::wstring(n, L'\u25CF') : std::wstring(text, n); const float size = secret ? 19.0f : 27.0f;
    float w = p.width(s, size, f); while (w > 520 && !s.empty()) { s.erase(0, 1); w = p.width(s, size, f); }      /* the end of a long one */
    p.text(s, X0 + 14, y + 22, size, C_LIT, 1, 0, f, false); p.box(X0 + 18 + w, y + 8, X0 + 21 + w, y + 38, C_RED);
    wchar_t c[32]; swprintf(c, 32, L"%u / %u", n, limit); p.text(c, X0 + 10 * WIDE - 12, y + 22, 16, C_TITLE_DIM, 1, 2, f, false);
    top = y + 86; const auto& l = letters(name);
    for (size_t i = 0; i < l.size(); i++) {
        const float x0 = X0 + l[i].a * WIDE, x1 = X0 + l[i].b * WIDE, yc = top + (l[i].row + 0.5f) * HIGH; const bool on = (int)i == at; if (on) p.stroke(x0 + 3, x1 - 3, yc, 38, C_RED, 1, 91, 0.6f);
        const wchar_t k[2] = { lows ? lower(l[i].c) : l[i].c, 0 }; const std::wstring t = l[i].c == CASE ? lows ? L"ABC" : L"abc" : l[i].c == DELETES ? L"DELETE" : l[i].c == L' ' ? L"SPACE" : k;
        p.text(t, (x0 + x1) / 2, yc - 1, t.size() > 1 ? 16.0f : 26.0f, on ? C_LIT : C_BONE, 1, 1); }
}
void TmLetters::hints(Pen& p, const Names& nm, float y) const
{
    const int kind = cellPad_prompt_kind(); std::vector<std::pair<Pen::Hint, uint16_t>> l;
    if (!kind) l = { { { L"ENTER", L"DONE", C_LIT }, B_START }, { { L"ESC", L"BACK", C_LIT }, B_O } };
    else {
        l = { { { nm.accept, L"LETTER", C_LIT }, B_X }, { { kind == 1 ? L"X" : kind == 4 ? L"Y" : L"\u25a1", L"DELETE", kind == 1 ? 0x6FA8DCu : 0xE8E0D6u }, B_SQ } };
        if (name) l.push_back({ { nm.def, L"abc / ABC", nm.cd }, B_TRI });
        l.push_back({ { L"START", L"DONE", C_LIT }, B_START }); l.push_back({ { nm.back, L"BACK", nm.cb }, B_O }); }
    float w = -40; for (auto& i : l) w += 2 * p.key_half(i.first.button) + 7 + p.width(i.first.words, 19, DWRITE_FONT_WEIGHT_SEMI_BOLD) + 40;
    tm_page_hints(p, l, 640 - w / 2, y);
}
void tm_two_answers(Pen& p, const wchar_t* left, const wchar_t* right, bool is_left, float y)
{
    const float x = is_left ? 520.0f : 760.0f; p.stroke(x - 96, x + 96, y, 38, C_RED, 1, 91);
    p.text(left, 520, y - 1, 27, is_left ? C_LIT : C_DIM, 1, 1); p.text(right, 760, y - 1, 27, is_left ? C_DIM : C_LIT, 1, 1);
}
int tm_answer_at(float x, float y, float at_y) { return std::abs(y - at_y) < 22 && std::abs(std::abs(x - 640) - 120) < 96 ? x > 640 : -1; }

/* ---- the text field and the question of tm_ask.h ---- */

namespace {
std::mutex s_mx; using Lock = std::lock_guard<std::mutex>;
enum Up { NONE, TYPES, BUSY, ANSWERED /* until its owner closes it: the field stays there while he looks at the text */, CANCELLED };
void redraw() { tm_page_redraw(); }
void paper(Pen& p, float y, float h) { p.box(280, y, 1000, y + h, 0x000000, 0.95f); p.stroke(272, 1008, y, 9, C_RED, 1, 17); p.stroke(272, 1008, y + h, 9, C_RED, 1, 53); }

struct Field : TmOver {
    Up up = NONE; TmLetters l; std::wstring head, line;
    void draw(Pen& p, const Names& nm) override
    {
        Lock k(s_mx); const float y = 110, h = 96 + l.height(); paper(p, y, h); p.text(head, 640, y + 42, 27, C_LIT, 1, 1); l.draw(p, y + 74);
        p.text(line, 640, y + 74 + 65, 17, up == BUSY ? C_HELP : C_NEXT, 1, 1, DWRITE_FONT_WEIGHT_SEMI_BOLD, false); if (up == TYPES) l.hints(p, nm, y + h + 34);
    }
    void done(TmLetters::Is is)
    {
        { Lock k(s_mx); if (is == TmLetters::NOTHING || up != TYPES) return; if (is == TmLetters::DONE) up = ANSWERED; if (is == TmLetters::BACK) up = CANCELLED; if (is == TmLetters::CHANGED) line.clear(); }
        redraw();
    }
    template <class F> void with(F f) { TmLetters::Is is; { Lock k(s_mx); if (up != TYPES) return; is = f(); } done(is); }
    void pad(uint16_t hit, uint16_t) override { with([&] { return l.pad(hit); }); }
    void point(float x, float y, bool click) override { with([&] { return l.point(x, y, click); }); }
    bool types() override { Lock k(s_mx); return up != NONE && up != CANCELLED; }
    bool text(unsigned c, bool again) override { with([&] { return l.key(c, again); }); return true; }
} s_field;

struct Ask : TmOver {
    Up up = NONE; bool yes = false, was_yes = false; std::wstring words; ULONGLONG since = 0;
    static constexpr float Y = 260, H = 190, B = Y + 136;
    void draw(Pen& p, const Names& nm) override
    {
        Lock k(s_mx); paper(p, Y, H); p.sentence(words, 640, Y + 66, 27, C_LIT, 660); tm_two_answers(p, L"YES", L"NO", yes, B);
        const auto f = DWRITE_FONT_WEIGHT_SEMI_BOLD; const float w = 2 * p.key_half(nm.accept) + 2 * p.key_half(nm.back) + p.width(L"SELECT", 19, f) + p.width(L"BACK", 19, f) + 54;
        tm_page_hints(p, { { { nm.accept, L"SELECT", C_LIT }, B_X }, { { nm.back, L"BACK", nm.cb }, B_O } }, 640 - w / 2, Y + H + 34);
    }
    void pad(uint16_t hit, uint16_t) override
    {
        { Lock k(s_mx); if (up != TYPES || GetTickCount64() - since < 300) return;
          if (hit & B_O) { was_yes = false; up = ANSWERED; } else if (hit & B_X) { was_yes = yes; up = ANSWERED; } else if (hit & (B_LEFT | B_RIGHT)) yes = (hit & B_LEFT) != 0; }
        redraw();
    }
    void point(float x, float y, bool click) override { const int a = tm_answer_at(x, y, B); if (a < 0) return; { Lock k(s_mx); if (yes == !a && !click) return; yes = !a; } if (click) pad(B_X, 0); else redraw(); }
} s_ask;
bool free_to_ask() { return !tm_page_covered() && !tm_pc_options_is_open() && tm_gfx(); }
}
TmOver* tm_ask_page(void) { Lock k(s_mx); return s_ask.up == TYPES ? (TmOver*)&s_ask : s_field.up != NONE && s_field.up != CANCELLED ? &s_field : nullptr; }

bool tm_ask_text(const char* head, uint32_t limit, bool secret)
{
    if (!free_to_ask()) return false; const std::wstring h = tm_wide_text(head); std::wstring begin;
    if (const char* w = secret ? tm_test_env("TM_DOOR_WORD") : nullptr) { begin = tm_wide_text(w); fprintf(stderr, "[ask] TM_DOOR_WORD is set: the field begins with it\n"); fflush(stderr); }
    Lock k(s_mx); if (s_field.up != NONE || s_ask.up == TYPES) return false;
    s_field.l.open(limit, false, secret, begin.c_str()); s_field.head = h; s_field.line.clear(); s_field.up = TYPES; return true;
}
int tm_ask_text_state(std::wstring& out)
{
    out.clear(); Lock k(s_mx);
    if (s_field.up == CANCELLED) { s_field.l.clear(); s_field.up = NONE; }
    if (s_field.up == ANSWERED) { out.assign(s_field.l.text, s_field.l.n); return 1; } return s_field.up == NONE ? 2 : 0;
}
void tm_ask_text_say(const char* line, bool busy) { const std::wstring w = tm_wide_text(line); { Lock k(s_mx); if (s_field.up == NONE || s_field.up == CANCELLED) return; s_field.line = w; s_field.up = busy ? BUSY : TYPES; if (!busy) s_field.l.clear(); } redraw(); }
void tm_ask_text_close(void) { { Lock k(s_mx); s_field.l.clear(); s_field.line.clear(); s_field.up = NONE; } }
int  tm_ask(const char* text) { if (!free_to_ask()) return 0; const std::wstring w = tm_wide_text(text); Lock k(s_mx); if (s_field.up != NONE || s_ask.up == TYPES) return 0; s_ask.words = w; s_ask.yes = s_ask.was_yes = false; s_ask.since = GetTickCount64(); s_ask.up = TYPES; return 1; }
int  tm_ask_state(void) { Lock k(s_mx); return s_ask.up == TYPES ? 0 : s_ask.up == ANSWERED && s_ask.was_yes ? 1 : 2; }
void tm_ask_close(void) { Lock k(s_mx); s_ask.up = NONE; }
