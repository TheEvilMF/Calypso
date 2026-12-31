// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The game's shader programs, out of the player's own files. */
#ifndef TM_GAMEFILES_H
#define TM_GAMEFILES_H
#ifdef __cplusplus
extern "C" {
#endif
/* root: the folder that holds PS3_GAME (and game\, the update); eboot: the game's program file. add gets every program once, in the same order every time: the code as
 * the renderer sees it (vertex: native words, fragment: as it lies in memory). share: how much has been read, 0..1, while it runs. Both on the caller's thread.
 * 0: all read. 1: some files are missing or damaged, stderr names them, the rest has been given. -1: no game there. */
int tm_gamefiles_programs(const char* root, const char* eboot, void (*add)(void* u, int vertex, const void* code, unsigned size), void (*share)(void* u, double done), void* u);
#ifdef __cplusplus
}
#endif
#endif
