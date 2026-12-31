// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * Letters, paint strokes and keys of the program's own pages over the game (PC SETTINGS, the dialogs, the question after a
 * change of the screen): Direct2D, in units of 1280 x 720 whatever the window's size and shape. Shapes, colours and places are
 * those of the approved drawings.
 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite_3.h>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

/* The colours of the pages. */
enum : uint32_t { C_LIT = 0xF4EDE4, C_BONE = 0xC9BBA0, C_DIM = 0x6E655F, C_MID = 0xA79C92, C_HELP = 0xD9D0C6, C_LEGEND = 0xC9BFB4, C_RED = 0xC24A34, C_TAB = 0x8E2C1B, C_FRAME = 0x8A0D16,
                  C_INK = 0x120806, C_NEXT = 0xC99A4E, C_NEXT_ON = 0xFFE3B8, C_BAR = 0x2A2422, C_TITLE_DIM = 0x8A8078 };

extern IDWriteFactory* tm_dw; extern ID2D1Factory* tm_d2d;
const wchar_t* tm_page_font(IDWriteFactory* dw);      /* Windows' Bahnschrift, or what stands for it (asked once) */
bool tm_gfx(void);       /* Direct2D is there (asked once): without it there are no pages */

struct Pen {
    ID2D1RenderTarget* rt; ID2D1SolidColorBrush* br;
    float W = 0, H = 0, k = 1, ox = 0, oy = 0;      /* the window in pixels; how many of them a unit of the page has; where the page begins */
    void whole();        /* from here on in the window's pixels ... */
    void page();         /* ... and in units of the page again */

    void col(uint32_t rgb, float a) { br->SetColor(D2D1::ColorF(rgb, a)); }
    void box(float x0, float y0, float x1, float y1, uint32_t rgb, float a = 1) { col(rgb, a); rt->FillRectangle(D2D1::RectF(x0, y0, x1, y1), br); }
    void shade(float left, float middle, float right);      /* black over the whole window, as dense at its left edge, at 0.7 of its width, at its right edge */
    void hole(float x0, float y0, float x1, float y1) { rt->PushAxisAlignedClip(D2D1::RectF(x0, y0, x1, y1), D2D1_ANTIALIAS_MODE_ALIASED); rt->Clear(D2D1::ColorF(0, 0, 0, 0)); rt->PopAxisAlignedClip(); }      /* the game shows through here */
    IDWriteTextFormat* fmt(float size, DWRITE_FONT_WEIGHT w, DWRITE_TEXT_ALIGNMENT al);
    float width(const std::wstring& s, float size, DWRITE_FONT_WEIGHT w);
    /* al: 0 = starts at x, 1 = centred on it, 2 = ends at it. y: the middle of the line */
    void text(const std::wstring& s, float x, float y, float size, uint32_t rgb, float a = 1, int al = 0, DWRITE_FONT_WEIGHT w = DWRITE_FONT_WEIGHT_BOLD, bool edge = true);
    /* A sentence in the middle of x, in one line or two about as long as each other when it is wider than max; y: the (last) line. */
    void sentence(const std::wstring& s, float x, float y, float size, uint32_t rgb, float max, float a = 1);
    /* the game's torn paint stroke: a bar with ragged ends and edges, the same every time (seed). ends: how ragged the ends are */
    void stroke(float x0, float x1, float yc, float h, uint32_t rgb, float a, uint32_t seed, float ends = 1);
    /* the thin torn line of the game's own boxes, and a box of four */
    void torn(float x0, float y0, float x1, float y1, float thick, uint32_t seed, uint32_t rgb = C_FRAME);
    void frame(float x, float y, float w, float h, float thick = 2.4f);
    void arrow(float x, float y, int dir, uint32_t rgb, float a = 1, float h = 5);      /* its point at x; dir -1 left, 1 right */
    /* the game's own kind of bar, v = 0..1 of it filled; on = its row is chosen */
    void level(float x, float y, float w, float h, float v, bool on = true, uint32_t seed = 3);
    /* a button or key: a controller's sign as a sign (round), a letter in a ring, a word in a box */
    void key(float x, float y, const std::wstring& s, uint32_t rgb = 0xE8E0D6, bool round = true);
    float key_half(const std::wstring& s, bool round = true);                           /* half its width */
    /* what the buttons do: { button, words, colour } side by side from x (al 1: the whole line centred on it); returns where it ends */
    struct Hint { std::wstring button, words; uint32_t rgb; };
    float hints(const std::vector<Hint>& l, float x, float y, int al = 0, float gap = 40);
};

/* What the buttons are called on the controller (or the keyboard) in use; cb, cd: the colours of back and defaults. */
struct Names { std::wstring accept, back, def, l, r; uint32_t cb, cd; };
Names tm_names(int port = -1);      /* port: the player whose page it is, -1 = anybody's */

std::wstring tm_wide_text(const char* utf8);

/* A picture of the window's size: paint draws it, done gets its pixels (premultiplied BGRA, w * 4 bytes a line). false: no Direct2D, no memory. */
bool tm_paint(uint32_t w, uint32_t h, const std::function<void(Pen&)>& paint, const std::function<void(const void*)>& done);
