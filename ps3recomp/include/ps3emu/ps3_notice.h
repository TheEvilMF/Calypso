// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - what the runtime has to tell the player, and how it stops when it cannot go on
 *
 * The runtime draws nothing itself: the title sets the hooks and shows the texts in its own look. NULL = nobody
 * listens, the text is in the log only. Every hook can be called from any thread.
 */
#ifndef PS3EMU_NOTICE_H
#define PS3EMU_NOTICE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One message for the player: a head line, "\n\n", one sentence in plain words. */
extern void (*ps3_notice_hook)(const char* text);
/* A trophy was really won just now (never for one he had). grade: 1 platinum, 2 gold, 3 silver, 4 bronze. */
extern void (*ps3_trophy_hook)(int id, const char* name, int grade);
/* Its picture (a PNG file, *n bytes) from the player's own TROPHY.TRP; the bytes stay. NULL: none. */
const void* ps3_trophy_picture(int id, size_t* n);
/* The game cannot go on: shows head and line until the player has read them. NULL = a box of Windows. */
extern void (*ps3_stop_hook)(const char* head, const char* line);

/* Writes the text to the log and hands it to ps3_notice_hook. */
void ps3_notice(const char* text);
/* Says why (ps3_stop_hook or the box), lets a save that is being written finish and ends the program with code 1:
 * "the player has been told", the launcher shows no crash page then. Does not come back. */
void ps3_stop(const char* head, const char* line);

#ifdef __cplusplus
}
#endif

#endif /* PS3EMU_NOTICE_H */
