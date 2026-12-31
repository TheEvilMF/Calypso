// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The game's own code (the converted PS3 program and its SPU programs) as a data file, <id>.dat, instead of inside the program: a player's PC makes that file
 * from his own disc, and the program itself holds nothing of the game (built with TM_GAME_FILE, see CMakeLists.txt; the file: tmrs/tools/maker/src/gamefile.rs).
 *
 * The file is read to a place near the program, so that both reach each other directly, and its addresses are put in. What the program calls in it goes through
 * doors: one jump each, by a slot that is filled here. Before that every slot leads to tm_door_closed: a line in the log, end code 7, never a crash. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct tm_gameface {
    const char* id;                         /* the only file this program plays with */
    unsigned doors, outside;
    const char* const* door; void** slot;   /* names, and where each one leads */
    const char* const* out;                 /* names the file asks for ... */
    const void* const* at;                  /* ... and their addresses here (for __imp_ names: of the import's slot) */
} tm_gameface;
extern const tm_gameface* const g_tm_gameface;      /* written by `maker face`; NULL: the game's code is linked in (tm_gameface_none.c) */

/* 1: the code is there. 0: it is not; the log says what is wrong, head and line tell the player (tm_start_fail). The caller ends with code 7. */
int  tm_gamefile_load(const char* eboot, const char** head, const char** line);
void tm_door_closed(int door);
const uint8_t* tm_gamefile_sum(void);      /* the 32 bytes of the file's checksum, which the loader has compared; NULL: the code is linked in */
extern uintptr_t tm_game_code_lo, tm_game_code_hi;      /* where the file's code runs; 0: linked in */
#ifdef __cplusplus
}
#endif
