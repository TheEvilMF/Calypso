/* QUIT GAME, the last row of the title's main menu.
 *
 * On the console the game was left with the PS button; its menu has no way out. The row is made of the title's own parts: its clip is a fifth copy of the menu's row in the film (tm_quit_movie), so it comes,
 * glows and goes with the others; it stands in the title's list, so stick, keys, mouse and sounds know it without a word more. It asks with the page of a match's "Exit Game?" (class 0x00D06610: YES and NO,
 * NO chosen first), a second one of which is made here for the menu and laid over it like a message. YES ends the program as the X of the window does (ps3_host_quit: a save is written to its end).
 * Hooks: tm_pc_options.cpp (the list and its rows are made), tm_lobby.cpp (the menu opens, a row is chosen), tm_prompts.cpp (the film). Addresses: 1.06. TM_QUIT_ROW=0: without it. */
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "tm_guest.h"

extern "C" void ps3_host_quit(const char* why);      /* cellSysutil.c */
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
int tm_tongue(void);                                 /* tm_prompts.cpp: 0 French, 1 Spanish, -1 English */
void func_005F7FBC_lifted(ppu_context* ctx);

namespace {
constexpr uint32_t MAIN = 0x00D07118u, SOUNDS = 0x00F58BBCu, P_MENUS = 0x0C, P_FILM = 0x58, P_PADS = 0x54, P_OWNER = 0x55, P_LIST = 0x88, L_COUNT = 0x20;
constexpr uint32_t Q_SIZE = 0xC0, Q_HEAD = 0x98, Q_TABS = 0xA8, Q_LINES = 0xB4, T_ON = 0x4A;      /* the question: its head (three texts), YES and NO, a line under each */
constexpr uint32_t TEXTS = 0x00EEE400u;                                                             /* ..EEE7FF unused, see tm_pc_options.cpp */
constexpr uint32_t CLIP = TEXTS, NAME = TEXTS + 0x20, EMPTY = TEXTS + 0x3E, ROW = TEXTS + 0x40, HEAD = TEXTS + 0x80, YES = TEXTS + 0x100, NO = TEXTS + 0x180, PAD = TEXTS + 0x200;
constexpr uint32_t ROOM = 0x4000;      /* the question takes less than half of it */
/* The words, in the letters of the title's own font (Latin-1). */
const char* const k_words[3][4] = { { "QUIT GAME", "Quit Game?", "Yes, Quit Game", "No, Return to the Menu" },
                                    { "QUITTER LE JEU", "Quitter le jeu ?", "Oui, quitter le jeu.", "Non, revenir au menu." },
                                    { "SALIR DEL JUEGO", "\xbfSalir del juego?", "S\xed, salir del juego.", "No, volver al men\xfa." } };

bool on() { static const bool v = [] { const char* e = getenv("TM_QUIT_ROW"); return !e || e[0] != '0'; }(); return v; }
bool ok(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
bool is(uint32_t p, const char* s) { if (!ok(p)) return false; for (uint32_t i = 0;; i++) { if (vm_read8(p + i) != (uint8_t)s[i]) return false; if (!s[i]) return true; } }
uint32_t text8(uint32_t at, const char* s) { uint32_t i = 0; do vm_write8(at + i, (uint8_t)s[i]); while (s[i++]); return at; }
uint32_t text16(uint32_t at, const char* s) { uint32_t i = 0; do vm_write16(at + 2 * i, (uint8_t)s[i]); while (s[i++]); return at; }

struct { uint32_t list, movie, row, question, menu; bool bound, hidden; } s;      /* of the main menu that is there now; it is made anew after every match */

bool clip_there(Frame& f, uint32_t movie)      /* does this film have the fifth row? (GFxMovie::GetVariable) */
{
    const uint32_t v = f.local(0x80); vm_write64(v, 0); vm_write64(v + 8, 0); const uint32_t opd = vm_read32(vm_read32(movie) + 0x44u), code = ok(opd) ? vm_read32(opd) : 0;
    return code && (f.call(code, movie, v, text8(f.local(0xA0), "MainMenu.btn4._y")) & 0xFFu) && (vm_read32(v + 4) & 0x3Fu) == 3u;
}
/* The film is drawn over the title's plain pages: its logo would stand on the question. So the menu is away while that is up (GFxMovie::SetVariable), as it is under PC SETTINGS. */
void show(Frame& f, bool there)
{
    if (s.hidden == !there) return; s.hidden = !there; const uint32_t v = f.local(0x80); vm_write32(v, 0); vm_write32(v + 4, 2 /* yes or no */); vm_write64(v + 8, there ? 0x0100000000000000ull : 0);
    const uint32_t opd = vm_read32(vm_read32(s.movie) + 0x40u); if (ok(opd)) f.call(vm_read32(opd), s.movie, text8(f.local(0xA0), "MainMenu._visible"), v, 1);
}
void sound(Frame& f, uint32_t which) { const uint32_t o = vm_read32(SOUNDS), t = ok(o) ? vm_read32(o) : 0, opd = ok(t) ? vm_read32(t + which) : 0; if (ok(opd)) f.call(vm_read32(opd), o); }
void line(uint32_t item, uint32_t text) { if (!ok(item)) return; vm_write32(item + 0x24u, text); vm_write32(item + 0x1Cu, 0); vm_write16(item + 0x20u, 0xFFFFu); }      /* a text in a row of a page (as 05F810C sets it) */

void (*s_select)(ppu_context*), (*s_back)(ppu_context*);
void away(ppu_context* ctx, uint32_t page) { Frame f(ctx); f.call(0x005CC958u, vm_read32(page + P_MENUS), vm_read8(page + P_OWNER)); show(f, true); }
void select(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; if (page != s.question || !s.hidden) { s_select(ctx); return; }      /* a match's own "Exit Game?" may lie where ours was */
    const uint32_t tabs = vm_read32(page + Q_TABS); const bool yes = ok(tabs) && !vm_read8(tabs + T_ON); { Frame f(ctx); sound(f, 0x1Cu); }
    fprintf(stderr, "[quit] QUIT GAME: %s\n", yes ? "yes" : "no"); fflush(stderr);
    if (yes) ps3_host_quit("main menu"); else away(ctx, page);
}
void back(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; if (page != s.question || !s.hidden) { s_back(ctx); return; }
    { Frame f(ctx); sound(f, 0x24u); } fprintf(stderr, "[quit] QUIT GAME: back\n"); fflush(stderr); away(ctx, page);
}
}   // namespace

/* The film: mainMenu (sprite 434) gets btn4 as btn3 has it, one step (37.85) further down: in the first frame, where it stands outside, in the 25th, where all rows come in, and in the 26th, where they go.
 * Three tags known by their bytes; one that is not there, and the film stays as it is (no row then, clip_there). */
void tm_quit_movie(std::vector<uint8_t>& o)
{
    if (!on()) return;
    static const uint8_t head[] = { 0xFF, 9, 0x74, 3, 0, 0, 0xB2, 1, 0x1E, 0 };
    static const uint8_t first[] = { 0xBF, 6, 0x14, 0, 0, 0, 0x26, 0x16, 0, 0x58, 0, 0xC9, 0x2B, 0x4B, 0x4A, 0xD2, 0xD0, 0xA9, 0xA0, 0x16, 0xF6, 'b', 't', 'n', '3', 0 };
    static const uint8_t in[] = { 0x8D, 6, 5, 0x16, 0, 0xC9, 0x2B, 0x4B, 0x4A, 0xD2, 0xCF, 0xB4, 0x20, 0x5B, 0xD8 }, out[] = { 0x8D, 6, 5, 0x16, 0, 0xC9, 0x2B, 0x4B, 0x4A, 0xD2, 0xD0, 0xA9, 0xA0, 0x16, 0xF6 };
    const auto h = std::search(o.begin(), o.end(), head, head + sizeof head); if (h == o.end()) { fprintf(stderr, "[quit] ui.gfx: the main menu is another one, no QUIT GAME\n"); return; }
    const size_t at = h - o.begin(), end = std::min(o.size(), at + 6 + 0x374);
    std::vector<uint8_t> was(o.begin() + at, o.begin() + end), now;
    auto more = [&](const uint8_t* tag, size_t n, size_t depth, size_t y, uint8_t y0, uint8_t y1) {
        const auto p = std::search(was.begin(), was.end(), tag, tag + n); if (p == was.end()) return false;
        std::vector<uint8_t> t(tag, tag + n); t[depth] = 0x13 /* free */; t[y] = y0; t[y + 1] = y1; if (n == sizeof first) t[n - 2] = '4';
        was.insert(p + n, t.begin(), t.end()); return true; };
    if (!more(first, sizeof first, 7, 19, 0x19, 0xEB) || !more(in, sizeof in, 3, 13, 0x67, 0xAC) || !more(out, sizeof out, 3, 13, 0x19, 0xEB)) { fprintf(stderr, "[quit] ui.gfx: the rows of the main menu are others, no QUIT GAME\n"); return; }
    const uint32_t n = 0x374 + (uint32_t)(sizeof first + sizeof in + sizeof out); for (int i = 0; i < 4; i++) was[2 + i] = (uint8_t)(n >> (8 * i));
    o.erase(o.begin() + at, o.begin() + end); o.insert(o.begin() + at, was.begin(), was.end());
}

/* A list is made (05F10B0: factory, places, box). The main menu's is known by what its builder has on its stack: the names of its four clips. One place more. */
bool tm_quit_list(ppu_context* ctx, bool before)
{
    if (!before) { s = {}; s.list = (uint32_t)ctx->gpr[3]; return true; }
    if (!on() || !s_select || (uint32_t)ctx->gpr[4] != 4u) return false; const uint32_t sp = (uint32_t)ctx->gpr[1], a = vm_read32(sp + 0x80u), b = vm_read32(sp + 0x8Cu);
    if (a > 0x00EF0000u || b > 0x00EF0000u || !is(a, "MainMenu.btn0") || !is(b, "MainMenu.btn3")) return false;
    ctx->gpr[4] = 5u; return true;
}
/* ... and its rows (05F7FBC: factory, w, h, text, clip, film). After the fourth: ours, and the question, while there is memory for pages to be made of (factory: memory, the pages' own of it, parent). */
void tm_quit_after_row(ppu_context* ctx, const uint64_t a[6])
{
    if (!s.list || s.row || !is((uint32_t)a[4], "MainMenu.btn3")) return;
    const uint32_t factory = (uint32_t)a[0], movie = (uint32_t)a[5], memory = vm_read32(factory); if (!ok(movie) || !ok(memory)) return;
    Frame f(ctx, 0x500u); const uint32_t left = vm_read32(memory + 0x10u) - vm_read32(memory + 4u);
    if (left < ROOM || !clip_there(f, movie)) { fprintf(stderr, "[quit] no QUIT GAME: %s (%u bytes left)\n", left < ROOM ? "no room for it" : "the film has no such row", left); fflush(stderr); return; }
    const char* const* const w = k_words[tm_tongue() + 1]; text8(CLIP, "MainMenu.btn4"); text8(NAME, "tm_quit_row"); vm_write16(EMPTY, 0); text16(ROW, w[0]); text16(HEAD, w[1]); text16(YES, w[2]); text16(NO, w[3]); vm_write32(PAD, 0);
    const uint32_t row = f.call(0x005F7FBCu, factory, (uint32_t)a[1], (uint32_t)a[2], ROW, CLIP, movie), q = f.call(0x004ED728u, memory, Q_SIZE, 0x10u, NAME, 1u); if (!ok(row) || !ok(q)) return;
    f.call(0x0045EBACu, q, vm_read32(factory + 4u) - 0x2A30u, memory, vm_read32(factory + 8u), PAD);
    s.row = row; s.movie = movie; s.question = q;
    fprintf(stderr, "[quit] QUIT GAME: row %08X, question %08X, %u of %u bytes taken\n", row, q, left - (vm_read32(memory + 0x10u) - vm_read32(memory + 4u)), left); fflush(stderr);
}
void tm_quit_open(ppu_context* ctx, uint32_t page)      /* the main menu opens: the first time the row goes into its list */
{
    if (s.hidden && page == s.menu) { Frame f(ctx); show(f, true); }
    if (!s.row || s.bound || vm_read32(page) != MAIN || vm_read32(page + P_LIST) != s.list || vm_read8(s.list + L_COUNT) != 4u) return;
    Frame f(ctx, 0x500u); f.call(0x005F1A0Cu, s.list, s.row, CLIP, s.movie, s.movie); f.call(0x005CE164u, f.call(0x005D8C24u, s.list + 4u, 4u), 8u, 1u); s.bound = vm_read8(s.list + L_COUNT) == 5u; s.menu = page;
    fprintf(stderr, "[quit] the main menu has %u rows\n", vm_read8(s.list + L_COUNT)); fflush(stderr);
}
bool tm_quit_chosen(ppu_context* ctx, uint32_t page)      /* true: it was our row */
{
    if (!s.bound || page != s.menu || vm_read8(s.list + 0x30u) != 4u) return false;
    const uint32_t q = s.question; Frame f(ctx, 0x500u); sound(f, 0x1Cu);
    vm_write8(q + P_PADS, vm_read8(page + P_PADS)); vm_write8(q + P_OWNER, vm_read8(page + P_OWNER)); f.call(0x005CC7FCu, vm_read32(page + P_MENUS), q, vm_read8(page + P_OWNER));
    /* it has written what is played where into its head, and "Exit Game?" */
    const uint32_t head = vm_read32(q + Q_HEAD); for (uint32_t i = 1; i < 4; i++) line(f.call(0x005D8C24u, head, i), i == 1 ? HEAD : EMPTY);
    show(f, false); line(vm_read32(q + Q_LINES), YES); line(vm_read32(q + Q_LINES + 4u), NO);
    fprintf(stderr, "[quit] QUIT GAME: the question is up\n"); fflush(stderr); return true;
}
void tm_quit_hook(void)      /* once, when the loader has registered the game's functions: both are called through the page's table only (0x00D0662C, 0x00D06630) */
{
    if (!on()) return; s_select = (void (*)(ppu_context*))ppu_lookup_function(0x0045EEB8u); s_back = (void (*)(ppu_context*))ppu_lookup_function(0x0045F0B0u);
    if (!s_select || !s_back) { s_select = nullptr; fprintf(stderr, "[quit] the question is not where it was: no QUIT GAME\n"); fflush(stderr); return; }
    ppu_register_function(0x0045EEB8u, select); ppu_register_function(0x0045F0B0u, back);
}
