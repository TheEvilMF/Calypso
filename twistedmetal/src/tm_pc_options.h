// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
#include <stdint.h>
#include <string>
/* PC OPTIONS in the game's Options menu. tm_pc_options.cpp: the entry; tm_pc_options_ui.cpp: the page over the game. */
bool tm_pc_options_show(int port = -1);      /* opens the page for the player with this controller (-1: who pressed X last), only he moves and closes it; false when it cannot be drawn */
void tm_pc_options_closed(void);    /* called by the page when the player leaves it */
void tm_dialog_install(void);       /* the system's yes/no and OK dialogs on screen, answered by the player */
struct ppu_context;
void tm_movie_set_number(ppu_context* ctx, uint32_t movie, const char* path, double v);   /* GFxMovie::SetVariable */
void tm_movie_set_text(ppu_context* ctx, uint32_t movie, const char* path, const std::u16string& s);
void tm_prompts_install(void);      /* tm_prompts.cpp: button symbols and words that follow the controller */
bool tm_pc_options_is_open(void);   /* the page, or a dialog */
/* tm_notice.cpp: messages of Calypso's own with an OK, one after the other. text: a head line, "\n\n", a sentence; any thread. */
void tm_notice(const char* text);
void tm_notice_frame(void);         /* once a frame, the game's main thread */
void tm_notice_install(bool dialogs); void tm_trophy_install(void);      /* tm_trophy.cpp: the plate of a won trophy */
bool tm_dialog_notice(const char* text); int tm_dialog_notice_read(void); bool tm_overlay_picture(const void* bgra, uint32_t w, uint32_t h);      /* tm_pc_options_ui.cpp: what they are shown with */
void tm_mouse_install(void);        /* tm_mouse.cpp: keyboard and mouse */
void tm_mouse_players(void);
void tm_prompts_tick(void);
void tm_prompts_movie(ppu_context* ctx, uint32_t movie);
int tm_prompts_layout_next(void); int tm_prompts_pad(void); unsigned tm_prompts_told(void); std::u16string tm_prompts_text(uint32_t key); std::string tm_prompts_key(char action, bool whole); bool tm_prompts_own(void); int tm_prompts_layout(void); std::string tm_prompts_pad_key(char action, int layout);      /* for the game's CONTROLS page */
void tm_lobby_hook(void);           /* tm_lobby.cpp: the page MULTI-PLAYER */
void tm_game_pages_hook(void);      /* tm_game_pages.cpp: the game's CONTROLS and DISPLAY pages */
void tm_pause_display(ppu_context* ctx, uint32_t self, int kind);      /* the pause menu's tab Display after it was built, without the screen borders: 0 a match, 1 online, 2 the story */
