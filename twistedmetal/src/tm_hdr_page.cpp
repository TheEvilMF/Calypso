// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * PC SETTINGS, CALIBRATE on the page HDR: four short steps, each with a picture in which the right value can be seen, and behind them
 * the match without its pause menu. A page of ours ends at white and at the darkest grey, so the marks to look for are drawn by the
 * renderer in nits (rsx_live_draw_hdr_field). The values are those of the rows of the page HDR: kept and shown as they are changed.
 */
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "rsx_live_draw.h"
#include "tm_page.h"

namespace {
const DWRITE_FONT_WEIGHT THIN = DWRITE_FONT_WEIGHT_NORMAL, HALF = DWRITE_FONT_WEIGHT_SEMI_BOLD;
const wchar_t* const TAB[4] = { L"1  DARKEST", L"2  BRIGHTEST", L"3  WHITE", L"4  SDR AND HDR" };
struct Slider { const char* key; float lo, hi, y; } const SLIDER[5] = { { "hdrDark", -5, 5, 557 }, { "hdrPeak", 200, 2000, 557 }, { "hdrPaper", 80, 500, 557 }, { "hdrHighlights", 0, 150, 549 }, { "hdrColor", 80, 120, 589 } };
const float BAR = 490, BAR_W = 330;

float number(const Choice& c) { return (float)_wtoi(c.text.c_str()); }
float part(const Slider& s, float v) { return s.lo == 200 ? log10f(v / 200) : (v - s.lo) / (s.hi - s.lo); }      /* a peak: every doubling is as far as the next */

struct Calibrate : TmOver {
    int step = 0, row = 0;                 /* the step; the last one has two rows */
    float line = 0.5f;                     /* the last one's line, a part of its picture */
    bool match = false; float x[4][2] = {}, from = 0, wide = 1280;      /* a match runs behind us; where the steps' names and the last one's picture stand */

    const Slider& at() const { return SLIDER[step + (step == 3 ? row : 0)]; }
    void turn(int by) { if (Row* r = tm_row(at().key)) if (r->cur + by >= 0 && r->cur + by < (int)r->c.size()) tm_row_set(at().key, r->c[r->cur + by].val); }
    void go(int to) { if (to < 0 || to > 3) { tm_page_over(nullptr); return; } step = to; row = 0; tm_page_redraw(); }

    void closed() override { rsx_live_draw_hdr_field(0, 0, 0, 0, 0); rsx_live_draw_scene(nullptr); }
    void tick() override
    {
        const ULONGLONG now = GetTickCount64(); static ULONGLONG next; static float says;      /* the window went to another screen, whose own peak is another one */
        if (now >= next) { next = now + 500; rsx_screen_hdr s; rsx_live_draw_screen_hdr(&s); if (s.peak != says) { says = s.peak; for (const char* k : { "hdr", "hdrPeak" }) if (Row* r = tm_row(k)) if (r->look) r->look(*r); tm_page_redraw(); } }
        if (!rsx_live_draw_hdr()) { tm_page_over(nullptr); return; }      /* switched off in Windows, or the window went to another screen */
        if ((rsx_live_draw_in_match() != 0) != match) tm_page_redraw();
    }
    void pad(uint16_t hit, uint16_t) override
    {
        if (hit & B_O) { go(step - 1); return; }
        if (hit & B_X) { go(step + 1); return; }
        if (hit & (B_LEFT | B_RIGHT)) turn(hit & B_LEFT ? -1 : 1);
        if (hit & B_TRI) if (Row* r = tm_row(at().key)) tm_row_set(at().key, r->c[r->def].val);
        if (step == 3) { if (hit & (B_UP | B_DOWN)) row ^= 1; if (hit & (B_L1 | B_R1)) line = std::clamp(line + (hit & B_L1 ? -0.05f : 0.05f), 0.05f, 0.95f); }
        tm_page_redraw();
    }
    void point(float px, float py, bool click) override
    {
        if (std::abs(py - 132) < 20) { for (int i = 0; click && i < 4; i++) if (px >= x[i][0] - 17 && px < x[i][1] + 17) go(i); return; }
        if (step == 3) for (int i = 0; i < 2; i++) if (std::abs(py - SLIDER[3 + i].y) < 19 && row != i) { row = i; tm_page_redraw(); }
        if (!click) return;
        if (step == 3 && py > 176 && py < 470) { line = std::clamp((px - from) / wide, 0.05f, 0.95f); tm_page_redraw(); return; }
        if (std::abs(py - at().y) >= 19) return;
        if (px >= BAR - 26 && px < BAR - 3) turn(-1); else if (px >= BAR + BAR_W + 3 && px < BAR + BAR_W + 26) turn(1);
        else if (px >= BAR - 3 && px < BAR + BAR_W + 3) if (Row* r = tm_row(at().key)) {
            int best = 0; auto away = [&](int i) { return std::abs(part(at(), number(r->c[i])) - (px - BAR) / BAR_W); }; for (int i = 1; i < (int)r->c.size(); i++) if (away(i) < away(best)) best = i;
            turn(best - r->cur); }
        tm_page_redraw();
    }

    /* ---- the pictures ---- */
    static void fade(Pen& p, float y0, float y1, float a0, float a1, float a2, float bend)      /* black over a strip of the window, all of its width; a0, a1 at bend of it, a2 */
    {
        const D2D1_GRADIENT_STOP s[3] = { { 0, D2D1::ColorF(0x050404, a0) }, { bend, D2D1::ColorF(0x050404, a1) }, { 1, D2D1::ColorF(0x050404, a2) } }; ID2D1GradientStopCollection* c = nullptr; ID2D1LinearGradientBrush* b = nullptr;
        const float top = p.oy + y0 * p.k, low = p.oy + y1 * p.k; p.whole();
        if (SUCCEEDED(p.rt->CreateGradientStopCollection(s, 3, &c)) && SUCCEEDED(p.rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, top), D2D1::Point2F(0, low)), c, &b)))
            p.rt->FillRectangle(D2D1::RectF(0, y0 > 0 ? top : 0, p.W, y0 > 0 ? p.H : low), b);
        if (b) b->Release(); if (c) c->Release(); p.page();
    }
    static void mark(Pen& p, float mx, float my, float r, uint32_t rgb, float th)      /* what to look for: a gun sight */
    {
        p.col(rgb, 1); p.rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(mx, my), r, r), p.br, th);
        for (int i = 0; i < 4; i++) { const float a = i & 1 ? 0.0f : i ? -1.0f : 1.0f, b = i & 1 ? (i == 1 ? 1.0f : -1.0f) : 0.0f; p.rt->DrawLine(D2D1::Point2F(mx + a * r * 0.55f, my + b * r * 0.55f), D2D1::Point2F(mx + a * r * 1.42f, my + b * r * 1.42f), p.br, th); }
    }
    static void field(int kind, float fx, float fy, float w, float h) { float f[4]; if (tm_page_covered()) kind = 0; if (tm_page_place(fx, fy, w, h, f)) rsx_live_draw_hdr_field(kind, f[0], f[1], f[2], f[3]); }
    static void slider(Pen& p, const Slider& s, bool on)
    {
        const Row* r = tm_row(s.key); if (!r) return;
        if (on) p.stroke(212, 1000, s.y, 38, C_RED, 1, 91);
        p.text(r->label, 452, s.y - 1, 25, on ? C_LIT : C_MID, 1, 2); p.level(BAR, s.y, BAR_W, 17, part(s, number(r->c[r->cur])), on);
        if (on) { p.arrow(BAR - 12, s.y, -1, C_LIT, r->cur ? 1 : 0.35f); p.arrow(BAR + BAR_W + 12, s.y, 1, C_LIT, r->cur + 1 < (int)r->c.size() ? 1 : 0.35f); }
        p.text(r->c[r->cur].text, 854, s.y - 1, 23, on ? C_LIT : C_MID);
    }
    static void hints(Pen& p, const std::vector<std::pair<Pen::Hint, uint16_t>>& l)
    {
        float w = -40; for (auto& i : l) w += 2 * p.key_half(i.first.button) + 47 + p.width(i.first.words, 19, HALF); tm_page_hints(p, l, 640 - w / 2, 664);
    }
    static void paper(Pen& p)      /* a sheet to compare white with */
    {
        ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* s = nullptr;
        if (SUCCEEDED(tm_d2d->CreatePathGeometry(&g)) && SUCCEEDED(g->Open(&s))) {
            const D2D1_POINT_2F l[3] = { { 1106, 206 }, { 1112, 402 }, { 823, 410 } }; s->BeginFigure(D2D1::Point2F(818, 214), D2D1_FIGURE_BEGIN_FILLED); s->AddLines(l, 3); s->EndFigure(D2D1_FIGURE_END_CLOSED); s->Close();
            p.col(0xF2F0EC, 1); p.rt->FillGeometry(g, p.br); }
        if (s) s->Release(); if (g) g->Release();
        const bool half = tm_row_val("hdrMiddle") == "\"auto\""; D2D1_MATRIX_3X2_F was; p.rt->GetTransform(&was);
        p.rt->SetTransform(D2D1::Matrix3x2F::Rotation(-1.55f, D2D1::Point2F(965, 308)) * *D2D1::Matrix3x2F::ReinterpretBaseType(&was));
        p.text(L"A SHEET OF PAPER", 965, half ? 246 : 257, 25, 0x3A3430, 1, 1, DWRITE_FONT_WEIGHT_BOLD, false); float y = half ? 284.0f : 295.0f;
        for (const wchar_t* t : { L"White letters in the HUD and in", L"the menus are as bright as this.", half ? L"The game itself follows" : L"The game itself follows.", half ? L"half as much." : L"" }) { p.text(t, 965, y, 19, 0x3A3430, 1, 1, THIN, false); y += 27; }
        p.rt->SetTransform(was);
    }

    void draw(Pen& p, const Names& nm) override
    {
        match = rsx_live_draw_in_match() != 0; rsx_scene_window w = { 0, 0, 1, 1, 0, 0 }; float f[4]; bool scene = match;
        if (step == 3 && !match && tm_page_place(340, 176, 600, 294, f)) { w = { f[0], f[1], f[2], f[3], 0, 1 }; scene = true; }      /* no match: a picture of our own */
        from = match ? -p.ox / p.k : 340; wide = match ? p.W / p.k : 600; const float cut = from + line * wide;
        if (step == 3) w.sdr = (p.ox + cut * p.k) / p.W;
        rsx_live_draw_scene(scene ? &w : nullptr);

        if (step < 2 || (step == 3 && !match)) { p.whole(); p.box(0, 0, p.W, p.H, 0x000000, 0.72f); p.page(); }
        if (step == 3 && !match) { p.hole(340, 176, 940, 470); p.frame(340, 176, 600, 294); }
        if (step < 3 || match) fade(p, 0, 190, 0.94f, 0.86f, 0, 0.72f);
        fade(p, step == 3 && !match ? 478.0f : 450.0f, 720, 0, 0.88f, 0.96f, 0.17f);
        p.stroke(74, 450, 59, 42, C_RED, 1, 7); p.text(L"CALIBRATE HDR", 93, 56, 31, C_INK, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false);
        for (int i = 0; i < 4; i++) {
            x[i][0] = i ? x[i - 1][1] + 46 : 130; x[i][1] = x[i][0] + p.width(TAB[i], 24, DWRITE_FONT_WEIGHT_BOLD);
            if (i == step) p.stroke(x[i][0] - 17, x[i][1] + 17, 132, 34, C_TAB, 1, 31 + (uint32_t)i);
            p.text(TAB[i], x[i][0], 131, 24, i == step ? C_LIT : i < step ? C_BONE : C_DIM); }

        if (step == 0) {      /* the marks are 10 and 3 of 255: with DARK PARTS as they would look in the game */
            p.box(400, 206, 880, 438, 0x000000); p.frame(400, 206, 480, 232); mark(p, 520, 306, 43, 0x0A0A0A, 6); mark(p, 760, 306, 43, 0x030303, 6); field(1, 456, 242, 368, 128);
            p.text(L"JUST VISIBLE", 520, 404, 18, C_MID, 1, 1, HALF); p.text(L"GONE", 760, 404, 18, C_MID, 1, 1, HALF); }
        else if (step == 1) { p.hole(437, 206, 843, 438); mark(p, 640, 322, 56, 0xFFFFFF, 8); field(2, 437, 206, 406, 232); }      /* the mark is as bright as HDR PEAK, the field brighter than any screen: once the mark is, too, they are the same */
        else rsx_live_draw_hdr_field(0, 0, 0, 0, 0);
        if (step == 2) paper(p);
        if (step == 3) {
            if (match) p.torn(cut, 176, cut, 470, 3.4f, 77, 0xE6DCC0); else p.torn(cut, 180, cut, 466, 3.4f, 77, 0xE6DCC0);
            for (int s = -1; s < 2; s += 2) { const float at = cut + s * 62.0f; p.stroke(at - 40, at + 40, 214, 34, s < 0 ? 0x2A2422u : (uint32_t)C_TAB, 1, 60 + (uint32_t)s); p.text(s < 0 ? L"SDR" : L"HDR", at, 213, 25, C_LIT, 1, 1); } }

        static const wchar_t* const ask[4] = { L"TURN IT UP UNTIL YOU CAN JUST SEE THE LEFT MARK", L"TURN IT UP UNTIL THE MARK HAS JUST GONE", L"MAKE IT LOOK LIKE PAPER, NOT LIKE A LAMP", L"THE SAME GAME WITHOUT AND WITH HDR" };
        p.text(step == 3 && !match ? L"THE SAME PICTURE WITHOUT AND WITH HDR" : ask[step], 640, step == 3 ? 509.0f : 506.0f, 26, C_LIT, 1, 1, HALF);
        if (step < 3) slider(p, SLIDER[step], true); else for (int i = 0; i < 2; i++) slider(p, SLIDER[3 + i], i == row);
        if (step == 1) { rsx_screen_hdr s; rsx_live_draw_screen_hdr(&s); if (s.peak >= 200 && s.peak <= 2000) {
            const float ax = BAR + BAR_W * part(SLIDER[1], s.peak); ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* k = nullptr;
            if (SUCCEEDED(tm_d2d->CreatePathGeometry(&g)) && SUCCEEDED(g->Open(&k))) { const D2D1_POINT_2F l[2] = { { ax - 5, 587 }, { ax + 5, 587 } }; k->BeginFigure(D2D1::Point2F(ax, 578), D2D1_FIGURE_BEGIN_FILLED); k->AddLines(l, 2); k->EndFigure(D2D1_FIGURE_END_CLOSED); k->Close(); p.col(C_NEXT_ON, 1); p.rt->FillGeometry(g, p.br); }
            if (k) k->Release(); if (g) g->Release();
            p.text(L"YOUR SCREEN SAYS " + std::to_wstring((int)(s.peak + 0.5f)), ax, 597, 16, C_NEXT_ON, 1, 1, HALF); } }
        static const wchar_t* const help[4] = { L"Higher: more to see in the dark corners of an arena. Lower: deeper black.", L"The brightest your screen can do. Fire and explosions go up to here and no further.", L"In a dark room about 120, by daylight about 250.", L"How bright fire and lamps get." };
        const std::wstring h = step == 3 && row ? L"Paler or stronger colors." : help[step]; p.text(step == 3 && match ? h + L" The HUD stays the same on both sides." : h, 640, step == 0 || step == 2 ? 618.0f : step == 1 ? 623.0f : 625.0f, 19, C_HELP, 1, 1, THIN);

        const Pen::Hint turn = { L"\u2194", L"CHANGE", C_LIT }, back = { nm.back, L"BACK", nm.cb }, def = { nm.def, L"DEFAULT", nm.cd };
        if (step < 3) hints(p, { { turn, 0 }, { { nm.accept, L"NEXT STEP", C_LIT }, B_X }, { def, B_TRI }, { back, B_O } });
        else hints(p, { { { L"\u2195", L"PREV/NEXT", C_LIT }, 0 }, { turn, 0 }, { { nm.l + L" " + nm.r, L"MOVE THE LINE", C_LIT }, 0 }, { def, B_TRI }, { { nm.accept, L"DONE", C_LIT }, B_X }, { back, B_O } });
    }
} s_calibrate;
}

void tm_hdr_calibrate(void) { if (!rsx_live_draw_hdr()) return; s_calibrate.step = s_calibrate.row = 0; s_calibrate.line = 0.5f; tm_page_over(&s_calibrate); }
