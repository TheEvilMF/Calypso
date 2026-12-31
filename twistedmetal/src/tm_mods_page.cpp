// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * MODS, a page of the title's main menu (tm_quit_row.cpp has its row): what others have made for the game on GameBanana, one press and it is loaded, looked at, put in place and on; and what is here,
 * on, off, away. The game itself asks nobody and unpacks nothing: Calypso's launcher does (tm_mods_link.h). Here is only what the player sees and presses.
 *
 * It lies alone over the main menu (tm_page_alone) in the look of PC SETTINGS. Its state is under the pages' lock; it is drawn by the link's thread, not the game's.
 */
#include "tm_mods_link.h"
#include "tm_letters.h"
#include "tm_page.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

extern "C" int cellPad_key_for(uint16_t button, int driving); extern "C" const char* cellPad_key_name(int vk);

namespace {
constexpr DWRITE_FONT_WEIGHT BOLD = DWRITE_FONT_WEIGHT_BOLD, HALF = DWRITE_FONT_WEIGHT_SEMI_BOLD, THIN = DWRITE_FONT_WEIGHT_NORMAL;
constexpr float TOP = 166, END = 598, X0 = 108, X1 = 700, ROW_H = 72, PX = 118, PW = 96, PH = 54, TX = 230, SX = 742, SW = 480, SH = 232, ASKED = 390;
constexpr uint32_t C_ON = 0xB9C98A;      /* what is on */
const wchar_t* const OFFLINE = L"MODS ARE FOR PLAYING OFFLINE. WHILE ONE IS ON, ONLINE PLAY IS OFF.";

std::wstring upper(std::wstring s) { if (!s.empty()) CharUpperW(&s[0]); return s; }
std::wstring amount(int64_t b)
{
    wchar_t t[32]; const double m = b / 1048576.0; if (b < 1048576) swprintf(t, 32, L"%d KB", (int)std::max<int64_t>(1, (b + 1023) / 1024)); else if (m < 10) swprintf(t, 32, L"%.1f MB", m); else if (m < 1000) swprintf(t, 32, L"%.0f MB", m); else swprintf(t, 32, L"%.1f GB", m / 1024);
    return t;
}
std::wstring count(int n, const wchar_t* one, const wchar_t* more) { return std::to_wstring(n) + L" " + (n == 1 ? one : more); }
/* Why it cannot be done, in the player's words. brief: in the row. */
std::wstring reason(const std::string& w, int64_t need, bool brief)
{
    static const struct { const char* w; const wchar_t* brief; const wchar_t* whole; } t[] = {
        { "program", L"HAS A PROGRAM IN IT", L"HAS A PROGRAM IN IT. CAN NOT BE INSTALLED HERE." }, { "ps3", L"MADE FOR THE PS3", L"MADE FOR THE PS3, NOT FOR CALYPSO." },
        { "checking", L"NOT CHECKED YET", L"GAMEBANANA IS STILL CHECKING IT. TRY AGAIN LATER." }, { "big", L"TOO BIG", L"TOO BIG FOR A MOD." }, { "damaged", L"DAMAGED", L"THE DOWNLOAD WAS DAMAGED. TRY AGAIN." },
        { "locked", L"LOCKED", L"IT IS LOCKED WITH A PASSWORD. CAN NOT BE INSTALLED HERE." }, { "packed", L"NOT A ZIP FILE", L"IT IS PACKED IN A WAY CALYPSO CAN NOT OPEN." }, { "empty", L"NOTHING FOR CALYPSO", L"THERE IS NOTHING IN IT THAT CALYPSO KNOWS." },
        { "evil", L"NOT ALLOWED", L"A FILE IN IT HAS A NAME THAT IS NOT ALLOWED. CAN NOT BE INSTALLED HERE." }, { "noanswer", L"NO ANSWER", L"GAMEBANANA DOES NOT ANSWER. YOUR MODS WORK AS BEFORE." }, { "gone", L"GONE", L"IT IS NOT ON GAMEBANANA ANY MORE." },
        { "write", L"COULD NOT BE WRITTEN", L"IT COULD NOT BE WRITTEN INTO THE FOLDER MODS. TRY AGAIN." }, { "start", L"NOT KNOWN HOW", L"CALYPSO DOES NOT KNOW HOW THIS STARTS." }, { "scan", L"SCAN NOT CLEAN", L"GAMEBANANA'S VIRUS SCAN IS NOT CLEAN. CAN NOT BE INSTALLED." },
        { "windows", L"WINDOWS ONLY", L"WINDOWS ONLY." }, { "player", L"NOT IN THIS CALYPSO", L"ONLY IN A CALYPSO THAT WAS INSTALLED." }, { "blocked", L"NOT TO BE HAD", L"CAN NOT BE INSTALLED HERE." }, { "setup", L"SET UP FIRST", L"SET UP THE GAME IN CALYPSO FIRST." }, { "ask", L"NOT ASKED", L"PRESS INSTALL ONCE MORE." },
        { "links", L"WRONG DRIVE", L"THIS DRIVE CAN NOT DO THAT. IT NEEDS NTFS." }, { "long", L"TOO LONG A NAME", L"THE FOLDER OF CALYPSO HAS TOO LONG A NAME FOR IT." }, { "taken", L"TAKEN BY WINDOWS", L"WINDOWS TOOK A FILE OF THIS MOD AWAY. IT IS NOT INSTALLED." },
        { "old", L"TOO OLD", L"IT IS MADE FOR AN OLDER CALYPSO THAT THIS PC CAN NOT MAKE ANY MORE." }, { "nocalypso", L"NO ANSWER", L"THE OLDER CALYPSO IT NEEDS COULD NOT BE LOADED. TRY AGAIN." },
        { "newer", L"A NEWER ONE", L"THERE IS A NEWER ONE BY NOW. LOOK AT IT AND PRESS INSTALL AGAIN." }, { "changed", L"DAMAGED", L"FILES IT NEEDS ARE DAMAGED. REMOVE IT AND GET IT AGAIN." }, { "launcher", L"IN THE LAUNCHER", L"ITS GAME IS BUILT FIRST, ONCE. GET IT IN CALYPSO'S LAUNCHER, ON ITS PAGE MODS." },
        { "make", L"NOT BUILT", L"ITS GAME COULD NOT BE BUILT. TRY AGAIN IN CALYPSO'S LAUNCHER." }, { "memory", L"NOT ENOUGH MEMORY", L"THERE IS NOT ENOUGH FREE MEMORY TO BUILD ITS GAME. TRY AGAIN IN CALYPSO'S LAUNCHER." } };
    if (w == "room") return brief ? L"NOT ENOUGH ROOM" : need > 0 ? L"NOT ENOUGH ROOM: " + amount(need) + L" NEEDED." : L"NOT ENOUGH ROOM ON THIS DRIVE.";
    for (const auto& i : t) if (w == i.w) return brief ? i.brief : i.whole; return brief ? L"NOT KNOWN HERE" : L"CALYPSO DOES NOT KNOW WHERE THIS BELONGS.";
}
/* Letters in lines of that width, at most so many, the last one with an ellipsis. Returns how high they are. */
float lines(Pen& p, const std::wstring& s, float x, float y, float wide, int most, float size, uint32_t rgb, DWRITE_FONT_WEIGHT w, float a = 1)
{
    IDWriteTextFormat* f = s.empty() ? nullptr : p.fmt(size, w, DWRITE_TEXT_ALIGNMENT_LEADING); IDWriteTextLayout* l = nullptr; IDWriteInlineObject* dots = nullptr; float h = 0; if (!f) return 0; const float line = size * 1.16f;
    f->SetWordWrapping(most > 1 ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP); f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR); f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, line, size * 0.92f);
    if (SUCCEEDED(tm_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, wide, line * most + 1, &l))) {
        const DWRITE_TRIMMING t = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 }; if (SUCCEEDED(tm_dw->CreateEllipsisTrimmingSign(f, &dots))) l->SetTrimming(&t, dots);
        DWRITE_TEXT_METRICS m = {}; l->GetMetrics(&m); h = std::min(m.height, line * most); p.col(rgb, a); p.rt->DrawTextLayout(D2D1::Point2F(x, y), l, p.br, D2D1_DRAW_TEXT_OPTIONS_CLIP); }
    if (dots) dots->Release(); if (l) l->Release(); f->Release(); return h;
}
void bent(Pen& p, float x, float y, float w, float h, float thick, uint32_t c) { p.torn(x, y, x + w, y, thick, 5, c); p.torn(x, y + h, x, y, thick, 11, c); p.torn(x + w, y, x + w, y + h, thick, 23, c); p.torn(x + w, y + h, x, y + h, thick, 37, c); }
/* The mod's picture in that place; without one, the first letter of its name. whole: nothing is cut off, black beside it. */
void picture(Pen& p, int n, bool has, const std::wstring& name, float x, float y, float w, float h, bool whole, float a = 1)
{
    p.box(x, y, x + w, y + h, whole ? 0x050404 : 0x1C1412); const auto m = has ? tm_mods_picture(n, (int)std::lround(w * p.k), (int)std::lround(h * p.k), whole) : nullptr; ID2D1Bitmap* b = nullptr;
    if (m && !m->px.empty() && SUCCEEDED(p.rt->CreateBitmap(D2D1::SizeU(m->w, m->h), m->px.data(), m->w * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96), &b))) {
        const float u = std::round(p.ox + (x + w / 2) * p.k - m->w / 2.0f), v = std::round(p.oy + (y + h / 2) * p.k - m->h / 2.0f); p.whole(); p.rt->DrawBitmap(b, D2D1::RectF(u, v, u + m->w, v + m->h), a, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); b->Release(); p.page(); return; }
    std::wstring c; for (wchar_t l : upper(name)) if (iswalnum(l)) { c = l; break; } if (c.empty()) c = L"?"; const float s = h * 0.5f;
    p.stroke(x + w / 2 - h * 0.42f, x + w / 2 + h * 0.42f, y + h / 2, s * 1.1f, C_TAB, a, 61); p.text(c, x + w / 2, y + h / 2 - 1, s, C_BONE, a, 1, BOLD, false);
}

struct Item { enum Kind { MOD, HEAD, ALL, NOTE } kind; int n; const TmModRow* r; const TmModMine* m; float h; std::wstring words; };

struct ModsPage : TmOver {
    enum { BROWSE, MINE }; enum Over { NONE, SEARCH, ASK, WAYS };
    std::shared_ptr<const TmModsNow> now = tm_mods_now(); Over over = NONE; int tab = BROWSE, pick[2] = { 0, 0 } /* the chosen mod's number; 0 the first there is, -1 ALL OFF */, first[2] = { 0, 0 };
    bool goes = false /* PLAY on a mod with a program of its own */; std::vector<int> went /* those that are being installed while he looks */; std::shared_ptr<const TmModsNow> looked; int opened = 0 /* the mod whose page was asked for */; int acted = 0 /* the mod whose INSTALL or STOP was just pressed */; ULONGLONG chosen = 0, asked_more = 0, told = 0, acted_at = 0; std::wstring said;      /* said: a line of ours for some seconds */
    struct { std::wstring words, more /* smaller, under it */; const wchar_t* left; const wchar_t* right; bool is_left; std::function<void(bool)> then; ULONGLONG since; } ask; std::wstring label;      /* the left answer, when it is a mod's own word */
    struct { int n; std::wstring name; std::vector<TmModWay> l; int at; bool flashing; } ways;
    TmLetters letters; std::wstring last;      /* what he searched for last */

    /* ---- what there is ---- */

    const TmModJob* job(int n) const { for (const TmModJob& j : now->jobs) if (j.n == n) return &j; return nullptr; }
    /* the program of one that is here and is played by itself, never on or off; nullptr: it is a mod as all others, or it is not here */
    const TmModProgram* plays(const Item& i) const { if (i.m) return i.m->program.alone() ? &i.m->program : nullptr; if (i.r && i.r->have) for (const TmModMine& m : now->mine) if (m.n == i.n) return m.program.alone() ? &m.program : nullptr; return nullptr; }
    static bool at_it(const TmModJob* j) { return j && j->step != "done" && j->step != "failed"; }
    std::vector<Item> items(int t) const
    {
        std::vector<Item> l;
        if (t == BROWSE) {
            int head = 0; for (const TmModRow& r : now->rows) { const int h = r.can != 2 || r.have ? 0 : r.why == "launcher" ? 1 : 2; if (h > head) { head = h; l.push_back({ Item::HEAD, 0, nullptr, nullptr, 38, h == 1 ? L"ONLY IN CALYPSO'S LAUNCHER" : L"CAN NOT BE INSTALLED HERE" }); } l.push_back({ Item::MOD, r.n, &r, nullptr, ROW_H, L"" }); }
            if (!l.empty() && now->busy && now->more) l.push_back({ Item::NOTE, 0, nullptr, nullptr, 38, L"LOOKING FOR MORE ..." });
        } else {
            const bool any = std::any_of(now->mine.begin(), now->mine.end(), [](const TmModMine& m) { return m.on; }); if (any || now->back) l.push_back({ Item::ALL, -1, nullptr, nullptr, 48, any ? L"ALL OFF, PLAY ONLINE" : now->back == 1 ? L"TURN IT ON AGAIN" : L"TURN THEM ON AGAIN" });
            for (const TmModMine& m : now->mine) l.push_back({ Item::MOD, m.n, nullptr, &m, ROW_H, L"" });
        }
        return l;
    }
    static bool can(const Item& i) { return i.kind == Item::MOD || i.kind == Item::ALL; }
    int place(const std::vector<Item>& l) const      /* the chosen one; -1: there is none */
    {
        for (size_t i = 0; i < l.size(); i++) if (can(l[i]) && l[i].n == pick[tab] && pick[tab]) return (int)i;
        for (size_t i = 0; i < l.size(); i++) if (l[i].kind == Item::MOD) return (int)i; for (size_t i = 0; i < l.size(); i++) if (can(l[i])) return (int)i; return -1;
    }
    void say(const std::wstring& s) { said = s; told = GetTickCount64(); }
    bool here() const { return now->side == TmModsNow::HERE; }

    /* ---- drawn ---- */

    void bar(Pen& p, const TmModJob& j, float x, float y, float w, bool on) const
    {
        const float v = j.total > 0 ? std::clamp((float)((double)j.done / (double)j.total), 0.0f, 1.0f) : 0; wchar_t t[48];
        if (j.step == "wait") { p.text(L"WAITS ITS TURN", x, y, 16, on ? C_LIT : C_MID, 1, 0, HALF, false); return; }
        if (j.step == "again") { swprintf(t, 48, L"NO ANSWER, TRYING AGAIN     %d%%", (int)(v * 100)); p.text(t, x, y, 16, on ? C_LIT : C_NEXT, 1, 0, HALF, false); return; }
        const bool size = j.step == "load" && j.total > 0; if (size) { p.text(amount(j.done) + L" OF " + amount(j.total), x + w, y, 16, on ? C_LIT : C_MID, 1, 2, HALF, false); w -= 150; }      /* so that he sees it move when it is a large one */
        if (j.step == "load") swprintf(t, 48, L"LOADING %d%%", (int)(v * 100)); else if (j.step == "calypso") swprintf(t, 48, L"CALYPSO %d%%", (int)(v * 100)); else if (j.step == "code") swprintf(t, 48, L"BUILDING %d%%", (int)(v * 100)); else wcscpy_s(t, j.step == "check" ? L"CHECKING" : j.step == "cars" ? L"ITS CARS" : j.step == "house" ? L"PUT IN PLACE" : L"UNPACKING");
        p.text(t, x, y, 16, on ? C_LIT : C_NEXT, 1, 0, HALF, false); p.level(x + 118, y, w - 118, 9, j.step == "check" || j.step == "cars" ? 1 : v, true, 3);
    }
    /* What stands at the right of a row that is here. */
    static std::pair<std::wstring, uint32_t> state(bool on, bool began, bool newer) { return on ? began && !newer ? std::make_pair(std::wstring(L"ON"), (uint32_t)C_ON) : std::make_pair(std::wstring(L"ON AFTER A RESTART"), (uint32_t)C_NEXT) : began ? std::make_pair(std::wstring(L"OFF AFTER A RESTART"), (uint32_t)C_NEXT) : std::make_pair(std::wstring(L"OFF"), (uint32_t)C_MID); }
    void row(Pen& p, const Item& i, int index, float y, bool on) const
    {
        const float yc = y + i.h / 2;
        if (i.kind == Item::HEAD || i.kind == Item::NOTE) { p.text(i.words, X0 + 10, yc + 3, 17, i.kind == Item::HEAD ? C_NEXT : C_MID, 1, 0, HALF, false); if (i.kind == Item::HEAD) { const float w = p.width(i.words, 17, HALF); p.torn(X0 + 22 + w, yc + 4, X1, yc + 4, 2, 7, C_FRAME); } return; }
        tm_page_spot(TmSpot::ROW, index, X0, y, X1, y + i.h);
        if (i.kind == Item::ALL) { if (on) p.stroke(X0, X1, yc, 38, C_RED, 1, 91); p.text(i.words, PX + 8, yc - 1, 25, on ? C_LIT : C_BONE, 1, 0, BOLD); return; }
        const std::wstring& name = i.r ? i.r->name : i.m->name; const std::wstring& author = i.r ? i.r->author : i.m->author; const bool has = i.r ? i.r->picture : i.m->picture, no = i.r && i.r->can == 2 && !i.r->have; const TmModJob* const j = job(i.n);
        if (on) p.stroke(X0, X1, yc, ROW_H - 8, no ? C_TAB : C_RED, 1, 91);
        picture(p, i.n, has, name, PX, yc - PH / 2, PW, PH, false, no && !on ? 0.45f : 1); if (!on) p.box(PX, yc - PH / 2, PX + PW, yc + PH / 2, 0x000000, 0.25f); bent(p, PX, yc - PH / 2, PW, PH, on ? 3.0f : 2.0f, on ? C_INK : C_FRAME);
        const uint32_t main = on ? C_LIT : no ? C_DIM : C_BONE, faint = on ? C_HELP : no ? C_DIM : C_MID; const float wide = X1 - 18 - TX; const bool began = i.m && tm_mods_began_with(i.m->folder);
        lines(p, name, TX, yc - 29, wide, 1, 24, main, BOLD); const float y2 = yc + 17;
        if (at_it(j)) { bar(p, *j, TX, y2, wide, on); return; }
        std::wstring left = author.empty() ? L"" : L"by " + author, right; uint32_t rc = faint;
        if (j && j->step == "failed") { right = reason(j->why, j->need, true); rc = C_NEXT_ON; }
        else if (plays(i)) { right = i.m && i.m->up ? L"UPDATE     PLAYS BY ITSELF" : i.m ? L"PLAYS BY ITSELF" : L"INSTALLED"; rc = on ? C_LIT : i.m && i.m->up ? C_NEXT : i.m ? C_MID : C_ON; }
        else if (i.r) {
            if (i.r->have) { const TmModMine* m = nullptr; for (const TmModMine& q : now->mine) if (q.n == i.n) m = &q; const auto s = state(i.r->have == 2, m && tm_mods_began_with(m->folder), m && m->on && tm_mods_newer(*m)); right = i.r->have == 1 && !(m && tm_mods_began_with(m->folder)) ? L"INSTALLED, OFF" : s.first; rc = on ? C_LIT : s.second; }
            else if (no) { right = reason(i.r->why, 0, true); }
            else if (!i.r->can) right = L"...";
            else { right = amount(i.r->size); if (i.r->likes) right = count(i.r->likes, L"like", L"likes") + L"     " + right; if (!i.r->program.kind.empty()) right = L"OWN PROGRAM     " + right; }
        } else { const auto s = state(i.m->on, began, tm_mods_newer(*i.m)); right = i.m->up ? L"UPDATE     " + s.first : s.first; rc = on ? C_LIT : i.m->up ? C_NEXT : s.second; }
        const float rw = right.empty() ? 0 : p.width(right, 16, HALF); p.text(right, X1 - 18, y2, 16, rc, 1, 2, HALF, false); lines(p, left, TX, y2 - 10, wide - rw - 16, 1, 16, faint, HALF);
    }
    void side(Pen& p, const Item& i) const
    {
        if (i.kind == Item::ALL) {
            const bool off = now->back == 0; p.box(SX, TOP + 6, SX + SW, TOP + 6 + SH, 0x050404, 0.82f); p.frame(SX, TOP + 6, SW, SH);
            p.text(off ? L"PLAY ONLINE AGAIN" : L"YOUR MODS", SX + SW / 2, TOP + 74, 26, C_LIT, 1, 1, BOLD, false);
            p.sentence(off ? L"Online play is off while a mod is on, so that everybody plays the same game." : L"They were turned off for online play. They come back as they were.", SX + SW / 2, TOP + 126, 19, C_HELP, 400);
            p.sentence(off ? L"This turns all of them off. Nothing is deleted." : L"Online play is off again then.", SX + SW / 2, TOP + 186, 19, C_HELP, 400); return; }
        const bool gb = i.r != nullptr; const std::wstring& name = gb ? i.r->name : i.m->name; const TmModJob* const j = job(i.n);
        picture(p, i.n, gb ? i.r->picture : i.m->picture, name, SX, TOP + 6, SW, SH, true); p.frame(SX, TOP + 6, SW, SH);
        float y = TOP + 6 + SH + 12; y += lines(p, name, SX, y, SW, 2, 23, C_LIT, BOLD) + 3;
        std::wstring by = gb ? i.r->author : i.m->author; if (!by.empty()) by = L"by " + by; const std::wstring& ver = gb ? i.r->version : i.m->version; if (!ver.empty()) by += (by.empty() ? L"Version " : L"     version ") + ver; if (gb && !i.r->have && i.r->can == 1) by += (by.empty() ? L"" : L"     ") + amount(i.r->size);
        y += lines(p, by, SX, y, SW, 1, 16, C_MID, HALF) + 6;
        std::wstring why; if (j && j->step == "failed") why = reason(j->why, j->need, false); else if (gb && i.r->can == 2 && !i.r->have) why = reason(i.r->why, 0, false); else if (!gb && i.m->gone) why = L"GONE FROM GAMEBANANA. YOURS STAYS."; else if (!gb && i.m->up) why = L"THERE IS A NEWER ONE: " + amount(i.m->up_size) + L".";
        if (at_it(j) && j->step == "load" && j->speed > 0) { const int64_t s = (j->total - j->done) / j->speed + 1; wchar_t t[80]; swprintf(t, 80, L"%.1f MB A SECOND, ABOUT %d %s LEFT.", j->speed / 1048576.0, (int)(s < 60 ? s : (s + 59) / 60), s < 60 ? L"SECONDS" : L"MINUTES"); why = t; }
        if (!why.empty()) y += lines(p, why, SX, y, SW, 2, 17, C_NEXT_ON, HALF) + 6;
        std::vector<std::pair<std::wstring, uint32_t>> facts; const TmModProgram* const pr = plays(i) ? plays(i) : gb && !i.r->have && i.r->program.alone() ? &i.r->program : nullptr;
        if (pr) { facts.push_back({ L"Brings its own program. You play it by itself, offline.", C_NEXT }); if (!pr->made.empty()) facts.push_back({ L"Made for Calypso " + pr->made + L". It plays with that one.", C_MID }); if (pr->own) facts.push_back({ pr->own == 2 ? L"Has its own save. It starts as a copy of yours." : L"Has its own save.", C_MID }); if (pr->hand) facts.push_back({ L"An older one was put in by hand. Calypso's launcher takes it away.", C_NEXT });
            const std::wstring how = where(*pr); if (!how.empty()) y += lines(p, how, SX, y, SW, 3, 17, C_LIT, HALF) + 6; }
        if (pr && !gb && i.m->up && !pr->buttons.empty()) facts.push_back({ upper(pr->buttons[0]) + L" is in Calypso's launcher, too.", C_MID });
        const int files = gb ? i.r->files : i.m->files, tex = gb ? i.r->textures : i.m->textures; std::wstring ch; if (files) ch = count(files, L"game file", L"game files"); if (tex) ch += (ch.empty() ? L"" : L", ") + count(tex, L"texture", L"textures"); if (gb ? i.r->balance : i.m->balance) ch += (ch.empty() ? L"" : L", ") + std::wstring(L"the balance of the cars");
        if (!ch.empty()) facts.push_back({ L"Changes: " + ch, C_MID }); const std::wstring& same = gb ? i.r->same : i.m->same; if (!same.empty()) facts.push_back({ L"Same files as: " + same + (gb || i.m->on ? L". The first one in the list wins." : L""), C_NEXT });
        const bool ours = gb || i.m->ours; const std::wstring& lic = gb ? i.r->licence : i.m->licence; std::wstring from = ours ? L"gamebanana.com/mods/" + std::to_wstring(i.n) : L"Put into the folder mods by hand"; if (!lic.empty()) from += L"     " + lic; facts.push_back({ from, C_MID });
        if (gb && i.r->flashing) facts.push_back({ L"The author warns: flashing lights.", C_NEXT });
        while (facts.size() > 1 && END - 2 - 19 * (float)facts.size() < y) { const auto last = std::find_if(facts.rbegin(), facts.rend(), [](const auto& q) { return q.second == C_MID; }); if (last == facts.rend()) break; facts.erase(std::next(last).base()); }      /* no room for all of them under a long name: the last of the plain ones give way */
        const float fy = END - 2 - 19 * (float)facts.size(); std::wstring text = gb ? i.r->text : i.m->text; if (text.empty() && !gb) for (const TmModRow& r : now->rows) if (r.n == i.n) text = r.text; const int room = (int)((fy - 6 - y) / (17 * 1.16f)); if (room > 0) lines(p, text, SX, y, SW, std::min(room, 6), 17, C_HELP, THIN);
        for (size_t f = 0; f < facts.size(); f++) lines(p, facts[f].first, SX, fy + 19 * f, SW, 1, 15, facts[f].second, HALF);
    }
    /* where it is in the game, or what comes first */
    static std::wstring where(const TmModProgram& g) { return g.needs ? L"Play one match of your own game first. Then press " + upper(g.first.empty() ? L"Settings" : g.first) + L" here." : g.how; }
    std::wstring sign(const Names& nm) const      /* SQUARE, as the others are named */
    {
        if (nm.accept == L"\u2715") return L"\u25a1"; if (nm.accept == L"A" && nm.back == L"B") return L"X"; if (nm.accept == L"B" && nm.back == L"A") return L"Y"; const char* const n = cellPad_key_name(cellPad_key_for(B_SQ, 0)); return *n ? tm_wide_text(n) : L"?";
    }
    /* What X does with the chosen one; "" nothing. */
    std::wstring verb(const Item& i) const
    {
        if (i.kind == Item::ALL) return now->back ? L"TURN ON" : L"ALL OFF"; const TmModJob* const j = job(i.n); if (at_it(j)) return L"STOP"; if (j && j->step == "failed" && !(i.r && i.r->can == 2)) return L"TRY AGAIN";
        if (const TmModProgram* g = plays(i)) return g->first.empty() ? L"PLAY" : upper(g->first); if (i.m) return i.m->on ? L"TURN OFF" : L"TURN ON"; if (i.r->have) return i.r->have == 2 ? L"TURN OFF" : L"TURN ON"; return i.r->can == 1 ? L"INSTALL" : i.r->can == 2 && i.r->why != "launcher" && i.r->why != "setup" ? L"OPEN ITS PAGE" : L"";
    }
    /* another button of one with a program: PLAY, as long as something else comes first */
    static std::wstring other(const TmModProgram& g) { return !g.first.empty() ? L"PLAY" : g.buttons.empty() ? L"" : upper(g.buttons[0]); }
    std::wstring tri(const Item* i) const { return tab == BROWSE ? now->view == "newest" ? L"MOST LIKED" : L"NEWEST" : !i || !i->m || at_it(job(i->n)) ? L"" : i->m->up ? L"UPDATE" : i->m->program.alone() ? other(i->m->program) : i->m->on && !i->m->same.empty() && now->mine.front().n != i->n ? L"PUT FIRST" : L""; }

    void middle(Pen& p, const std::wstring& a, const std::wstring& b, uint32_t c = C_LIT) const { p.text(a, 640, 336, 31, c, 1, 1); p.sentence(b, 640, 386, 20, C_HELP, 760); }
    void draw(Pen& p, const Names& nm) override
    {
        now = tm_mods_now(); tm_page_backdrop(p, 0.97f, 0.96f, 0.90f); tm_page_head(p, nm, L"MODS", { L"BROWSE", now->mine.empty() ? L"INSTALLED" : L"INSTALLED  " + std::to_wstring(now->mine.size()) }, tab);
        const std::vector<Item> l = items(tab); const int at = place(l); const Item* const i = at >= 0 ? &l[at] : nullptr; const bool nobody = now->side == TmModsNow::NOBODY, quiet = nobody || (tab == BROWSE && l.empty());
        if (tab == BROWSE && !nobody) {      /* how the list is ordered, at the right of the tabs */
            if (now->view == "find") p.text(L"SEARCH: " + upper(now->words), 1222, 131, 19, C_LIT, 1, 2, HALF);
            else { const float w = p.width(L"MOST LIKED", 19, HALF), v = p.width(L"NEWEST", 19, HALF); const bool n = now->view == "newest"; p.text(L"MOST LIKED", 1222, 131, 19, n ? C_DIM : C_LIT, 1, 2, HALF); p.text(L"NEWEST", 1222 - w - 30, 131, 19, n ? C_LIT : C_DIM, 1, 2, HALF); tm_page_spot(TmSpot::PRESS, B_TRI, 1222 - w - v - 40, 114, 1230, 148); } }
        if (nobody) middle(p, L"OPEN CALYPSO TO GET NEW MODS", L"Its launcher loads them, and it is closed. Mods that are on work without it.");
        else if (tab == BROWSE && l.empty()) {
            if (now->say == "noanswer") middle(p, L"GAMEBANANA DOES NOT ANSWER", L"Is this PC online? Your mods work as before."); else if (!here() || now->busy) middle(p, L"LOOKING AT GAMEBANANA ...", L"There you find what others have made for this game.", C_MID);
            else if (now->view == "find") middle(p, L"NOTHING FOUND FOR " + upper(now->words), L"Try a shorter word, or the name of an arena."); else middle(p, L"NOTHING THERE YET", L""); }
        else if (tab == MINE && now->mine.empty()) middle(p, !now->known ? L"LOOKING ..." : L"NO MODS YET", !now->known ? L"" : L"Choose one under BROWSE and install it. It is loaded and put in place by itself.");
        if (!quiet && !l.empty()) {      /* the list moves with the chosen one; the head line over it comes along */
            int& f = first[tab]; f = std::clamp(f, 0, (int)l.size() - 1); int want = at > 0 && l[at - 1].kind == Item::HEAD ? at - 1 : at; if (at >= 0 && want < f) f = want;
            const auto high = [&](int a, int b) { float h = 0; for (int k = a; k <= b; k++) h += l[k].h; return h; }; while (at > f && high(f, at) > END - TOP + 1) f++; while (f > 0 && high(f - 1, (int)l.size() - 1) <= END - TOP) f--;
            float y = TOP; int k = f; for (; k < (int)l.size() && y + l[k].h <= END + 1; k++) { row(p, l[k], k, y, k == at); y += l[k].h; }
            for (const int down : { 0, 1 }) if (down ? k < (int)l.size() : f > 0) { const float u = down ? END - 12 : TOP + 14; p.text(down ? L"\u25BC" : L"\u25B2", X1 + 18, u, 17, C_LIT, 1, 1); tm_page_spot(TmSpot::PRESS, down ? B_DOWN : B_UP, X1 + 2, u - 20, X1 + 34, u + 20); }
            if (i) side(p, *i); }
        /* the line under it */
        std::wstring s = OFFLINE; uint32_t sc = C_HELP; const bool own = !said.empty() && GetTickCount64() - told < 6000;
        if (tm_mods_restarting()) { s = goes ? L"ONE MOMENT ..." : L"RESTARTING ..."; sc = C_NEXT_ON; } else if (own) { s = said; sc = C_NEXT_ON; } else if (now->say == "noanswer" && tab == BROWSE && !l.empty()) { s = L"GAMEBANANA DOES NOT ANSWER. THIS IS THE LIST OF THE LAST TIME."; sc = C_NEXT_ON; } else if (tm_mods_changed()) { s = L"PRESS BACK TO RESTART THE GAME WITH YOUR CHANGES."; sc = C_NEXT_ON; }
        p.text(s, 640, 624, 18, sc, 1, 1, HALF, false);
        std::vector<std::pair<Pen::Hint, uint16_t>> h; const std::wstring v = i && !quiet ? verb(*i) : nobody || (tab == BROWSE && now->say == "noanswer") ? L"TRY AGAIN" : L""; const std::wstring sq = sign(nm); const uint32_t sqc = sq == L"X" && nm.accept == L"A" ? 0x6FA8DCu : 0xE8E0D6u;
        if (!v.empty()) h.push_back({ { nm.accept, v, C_LIT }, B_X }); if (!nobody && tab == BROWSE) h.push_back({ { sq, L"SEARCH", sqc }, B_SQ }); if (tab == MINE && i && i->m && i->m->ours && !nobody) h.push_back({ { sq, L"REMOVE", sqc }, B_SQ });
        if (const std::wstring t = tri(i); !t.empty() && !nobody) h.push_back({ { nm.def, t, nm.cd }, B_TRI }); h.push_back({ { nm.l + L" " + nm.r, tab ? L"BROWSE" : L"INSTALLED", C_LIT }, tab ? B_L1 : B_R1 }); h.push_back({ { nm.back, L"BACK", nm.cb }, B_O }); 
        if (over == NONE) { if (!tm_mods_restarting()) tm_page_hints(p, h); return; }
        /* something stands over it: the page stays, dimmed, and cannot be reached */
        p.whole(); p.box(0, 0, p.W, p.H, 0x000000, 0.72f); p.page(); tm_page_unspot();
        const auto paper = [&](float y, float hh) { /* with room for the buttons under it */ hh += 44; p.box(260, y, 1020, y + hh, 0x080606); p.stroke(252, 1028, y, 9, C_RED, 1, 17); p.stroke(252, 1028, y + hh, 9, C_RED, 1, 53); };
        const auto two = [&](const wchar_t* a, const wchar_t* b, float y) { const float w = 2 * p.key_half(nm.accept) + 2 * p.key_half(nm.back) + p.width(a, 19, HALF) + p.width(b, 19, HALF) + 54; tm_page_hints(p, { { { nm.accept, a, C_LIT }, B_X }, { { nm.back, b, nm.cb }, B_O } }, 640 - w / 2, y); };
        if (over == SEARCH) { const float y = 118, hh = 96 + letters.height(); paper(y, hh); p.text(L"SEARCH MODS", 640, y + 42, 27, C_LIT, 1, 1); letters.draw(p, y + 74); p.text(L"A NAME, A CAR, AN ARENA. LEAVE IT EMPTY TO SEE ALL OF THEM.", 640, y + 139, 16, C_MID, 1, 1, HALF, false); letters.hints(p, nm, y + hh + 16); }
        else if (over == ASK) { if (ask.more.empty()) { paper(245, 200); p.sentence(ask.words, 640, 315, 26, C_LIT, 690); } else { paper(165, 280); p.sentence(ask.words, 640, 203, 25, C_LIT, 700); const size_t cut = ask.more.find(L'\n'); const bool two_of = cut != std::wstring::npos; p.sentence(ask.more.substr(0, cut), 640, two_of ? 262.0f : 290.0f, 18, C_HELP, 690); if (two_of) p.sentence(ask.more.substr(cut + 1), 640, 322, 18, C_HELP, 690); } tm_two_answers(p, ask.left, ask.right, ask.is_left, ASKED); two(L"SELECT", L"BACK", 457); }
        else {
            const int n = (int)ways.l.size(); const float hh = 118 + 58.0f * n, y = 338 - hh / 2; paper(y, hh); p.text(L"WHICH ONE?", 640, y + 36, 27, C_LIT, 1, 1); p.text(ways.name, 640, y + 68, 17, C_MID, 1, 1, HALF, false);
            for (int k = 0; k < n; k++) { const TmModWay& w = ways.l[k]; const float yc = y + 122 + 58.0f * k; const bool on = k == ways.at; if (on) p.stroke(290, 990, yc, 52, C_RED, 1, 91); const std::wstring r = amount(w.size); const float rw = p.width(r, 17, HALF);
                const bool more = !w.text.empty() || !w.version.empty(); lines(p, w.name, 312, yc - (more ? 24 : 13), 640 - rw, 1, 21, on ? C_LIT : C_BONE, BOLD); if (more) lines(p, w.text.empty() ? L"version " + w.version : w.text, 312, yc + 2, 640 - rw, 1, 15, on ? C_HELP : C_MID, HALF); p.text(r, 970, yc, 17, on ? C_LIT : C_MID, 1, 2, HALF, false);
                tm_page_spot(TmSpot::VALUE, k, 290, yc - 28, 990, yc + 28); }
            two(L"INSTALL", L"BACK", y + hh + 14); }
    }

    /* ---- pressed ---- */

    void open()
    {
        over = NONE; goes = false; went.clear(); tab = BROWSE; pick[0] = pick[1] = 0; first[0] = first[1] = 0; opened = 0; said.clear(); chosen = GetTickCount64(); tm_mods_link(true); now = tm_mods_now();
        if (now->view != "newest" || now->rows.empty()) tm_mods_do("list newest");
    }
    void closed() override { for (const TmModJob& j : now->jobs) if (j.step == "failed" || j.step == "done") tm_mods_do("seen " + std::to_string(j.n)); letters.clear(); tm_mods_link(false); }
    void question(const std::wstring& words, const wchar_t* left, const wchar_t* right, bool is_left, std::function<void(bool)> then, const std::wstring& more = L"") { ask = { words, more, left, right, is_left, std::move(then), GetTickCount64() }; over = ASK; }
    void leave()
    {
        const bool busy = std::any_of(now->jobs.begin(), now->jobs.end(), [](const TmModJob& j) { return at_it(&j); });
        if (tm_mods_changed() && !busy && here()) { question(L"Your changes are there after a restart. Restart the game now?", L"RESTART", L"LATER", true, [this](bool yes) { if (yes) tm_mods_restart(false); else tm_page_over(nullptr); }); return; }
        tm_page_over(nullptr);
    }
    /* The one question before a mod with a program: what it is, who made it, what was looked at and what not. */
    void trust(const std::wstring& name, const std::wstring& author, const TmModProgram& g, bool flashing, const wchar_t* act, std::function<void()> then)
    {
        std::wstring s = (author.empty() ? L"" : L"Made by " + author + L". ") + std::wstring(L"GameBanana's virus scan: clean. Calypso has not checked it. A program can do anything on this PC that you can. Install it only if you trust the maker.");
        std::wstring t; if (!g.made.empty()) t = L" Made for Calypso " + g.made + (g.load > 0 ? L". It gets that one beside yours: " + amount(g.load) + L"." : L"."); if (g.own) t += g.own == 2 ? L" It has its own save. That starts as a copy of yours, and what you earn there stays there." : L" It has its own save."; if (g.hand) t += L" An older one was put in by hand: Calypso's launcher takes it away."; if (flashing) t += L" The author warns: flashing lights."; if (!t.empty()) s += L"\n" + t.substr(1);
        question(upper(name) + L" BRINGS ITS OWN PROGRAM", act, L"BACK", false, [then](bool yes) { if (yes) then(); }, s);
    }
    void renew(const TmModMine& m)
    {
        const std::string n = std::to_string(m.n), file = std::to_string(m.program.file); if (m.program.kind.empty()) { tm_mods_do("up " + n); return; } TmModProgram g = m.program; g.made.clear(); trust(m.name, m.author, g, false, L"UPDATE", [n, file] { tm_mods_do("up " + n + " 1 " + file); });
    }
    /* what: "" PLAY, or what stands on another of its buttons */
    void play(int n, const std::wstring& name, const std::wstring& what, const TmModProgram& g)
    {
        if (g.needs && !what.empty() && what == g.first) { say(upper(where(g))); return; }
        label = what.empty() ? L"PLAY" : upper(what); question(what.empty() ? L"This game ends and " + name + L" starts." : L"This game ends. " + what + L" of " + name + L" opens in Calypso.", label.c_str(), L"BACK", true, [this, n, what](bool yes) { if (yes) { goes = true; tm_mods_play(n, narrow(what)); } });
    }
    /* one with a program that he has watched being installed is there: where it is in the game, and the button to press first */
    void there()
    {
        const auto n = tm_mods_now(); if (n == looked) return; looked = n; if (went.empty() && n->jobs.empty()) return; now = n;
        for (const TmModJob& j : now->jobs) if (at_it(&j)) { if (std::find(went.begin(), went.end(), j.n) == went.end()) went.push_back(j.n); }
        if (over != NONE) { looked = nullptr; return; }      /* something is being asked: afterwards */
        for (const TmModJob& j : now->jobs) if (j.step == "done") if (const auto w = std::find(went.begin(), went.end(), j.n); w != went.end()) {
            const auto m = std::find_if(now->mine.begin(), now->mine.end(), [&](const TmModMine& q) { return q.n == j.n; }); if (m == now->mine.end()) continue; went.erase(w); looked = nullptr; if (!m->program.alone()) return;
            const TmModProgram& g = m->program; const std::wstring how = where(g), what = g.first; const int n = m->n; if (g.needs) { say(upper(m->name) + L" IS INSTALLED."); return; } label = what.empty() ? L"PLAY" : upper(what);      /* (LATER is chosen: what he was just pressing for something else ends no game) */
            question(upper(m->name) + L" IS INSTALLED", label.c_str(), L"LATER", false, [this, n, what](bool yes) { if (yes) { goes = true; tm_mods_play(n, narrow(what)); } }, (how.empty() ? L"It is played by itself, offline." : how) + (what.empty() ? L"\nThis game ends, and it starts." : L"\nThis game ends, and that opens in Calypso.")); return; }
    }
    void get(const TmModRow& r)
    {
        if (!r.program.kind.empty()) {      /* several to start: which one first, then the question */
            if (r.ways.size() > 1) { ways = { r.n, r.name, r.ways, 0, false }; over = WAYS; } else trust(r.name, r.author, r.program, r.flashing, L"INSTALL", [s = "get " + std::to_string(r.n) + " " + std::to_string(r.program.file) + " " + std::to_string(r.program.no) + " 1"] { tm_mods_do(s); }); return; }
        const auto go = [this, n = r.n, name = r.name, l = r.ways] { if (l.size() > 1) { ways = { n, name, l, 0, false }; over = WAYS; } else { acted = n; acted_at = GetTickCount64(); tm_mods_do("get " + std::to_string(n)); } };
        if (r.flashing) question(L"THE AUTHOR WARNS: FLASHING LIGHTS.", L"INSTALL", L"BACK", false, [go](bool yes) { if (yes) go(); }); else go();
    }
    void press(const Item& i, bool mouse)
    {
        const std::string n = std::to_string(i.n); const TmModJob* const j = job(i.n);
        if (i.kind == Item::ALL) { tm_mods_do(now->back ? "backon" : "alloff"); return; }
        if (acted == i.n && GetTickCount64() - acted_at < 700) return; acted = 0;      /* the second of two quick presses: it is not meant for what the first has made of the button */
        if (at_it(j)) { acted = i.n; acted_at = GetTickCount64(); tm_mods_do("stop " + n); return; } if (j && j->step == "failed" && !(i.r && i.r->can == 2)) { if (i.r) get(*i.r); else renew(*i.m); return; }
        if (const TmModProgram* g = plays(i)) { play(i.n, i.r ? i.r->name : i.m->name, g->first, *g); return; }
        if (i.m || i.r->have) { const bool on = i.m ? i.m->on : i.r->have == 2; tm_mods_do("set " + n + (on ? " 0" : " 1")); return; }
        if (i.r->can == 1) get(*i.r); else if (i.r->can == 2 && !mouse && verb(i).size()) { tm_mods_do("page " + n); say(L"ITS PAGE IS OPEN IN YOUR BROWSER, BEHIND THE GAME: GAMEBANANA.COM/MODS/" + tm_wide_text(n.c_str())); }
        else if (i.r->can == 2) say(reason(i.r->why, 0, false)); else if (!i.r->can) say(L"IT IS STILL BEING LOOKED AT. ONE MOMENT.");      /* never a press without an answer */
    }
    void turn(int t) { if (t == tab) return; tab = t; chosen = GetTickCount64(); if (t == MINE) tm_mods_do("mine"); }
    void go(const std::vector<Item>& l, int at, int by)      /* the next one that can be chosen; by itself not from the end to the start */
    {
        if (l.empty()) return; int k = at; const int step = by < 0 ? -1 : 1; for (int left = std::abs(by), q = at + step; left && q >= 0 && q < (int)l.size(); q += step) if (can(l[q])) { k = q; left--; }
        if (k != at && k >= 0) { pick[tab] = l[k].n; chosen = GetTickCount64(); }
        if (tab == BROWSE && by > 0 && now->more && !now->busy && k + 4 >= (int)l.size() && GetTickCount64() - asked_more > 1500) { asked_more = GetTickCount64(); tm_mods_do("more"); }
    }
    void pad(uint16_t hit, uint16_t) override
    {
        if (tm_mods_restarting()) return; now = tm_mods_now(); tm_mods_draw_soon();
        if (over == SEARCH) { typed(letters.pad(hit)); return; }
        if (over == ASK) {
            if (hit & (B_LEFT | B_RIGHT)) ask.is_left = (hit & B_LEFT) != 0;
            if ((hit & (B_X | B_O)) && GetTickCount64() - ask.since >= 250) { const auto then = ask.then; over = NONE; if (!(hit & B_O)) then(ask.is_left); } return; }      /* BACK: as if it had not been asked */
        if (over == WAYS) {
            const int n = (int)ways.l.size(); if (hit & B_O) over = NONE; else if (hit & B_X) { const TmModWay& w = ways.l[ways.at]; const std::string s = "get " + std::to_string(ways.n) + " " + std::to_string(w.file) + " " + std::to_string(w.no); over = NONE; const TmModRow* r = nullptr; for (const TmModRow& q : now->rows) if (q.n == ways.n && !q.program.kind.empty()) r = &q; if (r) trust(r->name, r->author, r->program, r->flashing, L"INSTALL", [s] { tm_mods_do(s + " 1"); }); else { acted = ways.n; acted_at = GetTickCount64(); tm_mods_do(s); } } else if (hit & B_UP) ways.at = (ways.at + n - 1) % n; else if (hit & B_DOWN) ways.at = (ways.at + 1) % n; return; }
        if (hit & (B_O | B_START)) { leave(); return; }
        if (hit & (B_L1 | B_R1)) { turn(1 - tab); return; }
        const std::vector<Item> l = items(tab); const int at = place(l); if (now->side == TmModsNow::NOBODY) { if (hit & B_X) { tm_mods_link(false); tm_mods_link(true); tm_mods_do("list newest"); } return; }
        if (hit & B_UP) go(l, at, -1); else if (hit & B_DOWN) go(l, at, 1); else if (hit & B_L2) go(l, at, -5); else if (hit & B_R2) go(l, at, 5);
        else if (hit & B_X) { if (at >= 0) { pick[tab] = l[at].n; press(l[at], false); } else if (tab == BROWSE) again(); }
        else if (hit & B_SQ) {
            if (tab == BROWSE) { letters.open(TmLetters::MOST, false, false); over = SEARCH; }
            else if (at >= 0 && l[at].m && l[at].m->ours) { const int n = l[at].n; question(L"REMOVE " + upper(l[at].m->name) + L"?" + (l[at].m->program.alone() ? L" ITS OWN SAVE GOES, TOO." : L""), L"REMOVE", L"BACK", false, [n](bool yes) { if (yes) tm_mods_do("off " + std::to_string(n)); }); } }
        else if (hit & B_TRI) {
            const std::wstring t = tri(at >= 0 ? &l[at] : nullptr); if (tab == BROWSE) { tm_mods_do(now->view == "newest" ? "list liked" : "list newest"); pick[0] = 0; first[0] = 0; } else if (t == L"UPDATE") renew(*l[at].m); else if (at >= 0 && l[at].m && l[at].m->program.alone()) { const TmModProgram& g = l[at].m->program; if (!t.empty()) play(l[at].n, l[at].m->name, g.first.empty() ? g.buttons[0] : L"", g); } else if (t == L"PUT FIRST") tm_mods_do("top " + std::to_string(l[at].n)); }
    }
    void again() { tm_mods_do(now->view == "liked" ? "list liked" : now->view == "find" && !last.empty() ? "find " + narrow(last) : "list newest"); }
    static std::string narrow(const std::wstring& w) { std::string s(w.size() * 3, 0); s.resize(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr)); return s; }
    void typed(TmLetters::Is is)
    {
        if (is == TmLetters::BACK) over = NONE; if (is != TmLetters::DONE) return; std::wstring w(letters.text, letters.n); while (!w.empty() && w.back() == L' ') w.pop_back(); while (!w.empty() && w.front() == L' ') w.erase(0, 1);
        over = NONE; last = w; tm_mods_do(w.empty() ? "list newest" : "find " + narrow(w)); pick[0] = 0; first[0] = 0;
    }
    bool types() override { return over == SEARCH; }
    bool text(unsigned c, bool again) override { if (over != SEARCH) return false; typed(letters.key(c, again)); tm_mods_draw_soon(); return true; }
    void point(float x, float y, bool click) override
    {
        if (tm_mods_restarting()) return;
        if (over == SEARCH) { const auto is = letters.point(x, y, click); if (is != TmLetters::NOTHING) { typed(is); tm_mods_draw_soon(); } return; }
        if (over == ASK) { const int a = tm_answer_at(x, y, ASKED); if (a < 0) return; if (ask.is_left != !a) { ask.is_left = !a; tm_mods_draw_soon(); } if (click) pad(B_X, B_X); return; }
        const TmSpot* at = nullptr; for (const TmSpot& s : tm_page_spots()) if (x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1) at = &s; if (!at) return; const int index = at->index; const TmSpot::Kind kind = at->kind;
        if (over == WAYS) { if (kind != TmSpot::VALUE || index >= (int)ways.l.size()) return; if (ways.at != index) { ways.at = index; tm_mods_draw_soon(); } if (click) pad(B_X, B_X); return; }
        if (kind == TmSpot::TAB) { if (click) { turn(index); tm_mods_draw_soon(); } return; }
        if (kind != TmSpot::ROW) return; const std::vector<Item> l = items(tab); if (index >= (int)l.size() || !can(l[index])) return; if (place(l) != index) { pick[tab] = l[index].n; chosen = GetTickCount64(); tm_mods_draw_soon(); }
        if (click) { now = tm_mods_now(); const std::vector<Item> m = items(tab); const int k = place(m); if (k >= 0) press(m[k], true); tm_mods_draw_soon(); }
    }
    void tick() override      /* about once a frame: only what costs nothing */
    {
        const ULONGLONG t = GetTickCount64(); if (!said.empty() && t - told > 6000) { said.clear(); tm_mods_draw_soon(); }
        if (!tm_mods_restarting()) { const Over was = over; there(); if (over != was) tm_mods_draw_soon(); }
        if (tab != BROWSE || over != NONE || t - chosen < 250 || !here()) return; const auto n = tm_mods_now(); int at = pick[0]; if (!at && !n->rows.empty()) at = n->rows.front().n; if (at == opened || !at) return;
        for (const TmModRow& r : n->rows) if (r.n == at) { opened = at; if (!r.can) tm_mods_do("open " + std::to_string(at)); }      /* he looks at this one: it is asked for first */
    }
} s_page;
}   // namespace

bool tm_mods_show(int port)
{
    if (tm_page_is_alone()) return false; s_page.open(); if (tm_page_alone(&s_page, port)) { tm_mods_draw_soon(); return true; } tm_mods_link(false); return false;
}
