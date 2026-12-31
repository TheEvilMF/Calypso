// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - files a player must not lose: written whole or not at all
 *
 * The bytes go into <path>.new and onto the disc, then the new file takes the old one's place in one step. Whenever the
 * program or the PC stops, <path> is the whole old file or the whole new one. A virus scanner, a backup or a sync
 * program may hold a file for a moment: tried again for about 2 s. Nothing is written when the file has these bytes already.
 */
#ifndef PS3EMU_WRITE_SAFELY_H
#define PS3EMU_WRITE_SAFELY_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 0 = written and on the disc; else the Windows error (errno elsewhere), and <path> is as it was. The state before is
 * kept as <path>.bak. The folder must exist. PS3_WRITE_FAILS=<error> (a test's switch): every write answers with it. */
int write_file_safely(const char* path, const void* data, size_t n);
/* The same, for places where a .bak in the same folder does harm: the state before goes to old_copy (NULL: nowhere). */
int write_file_safely_to(const char* path, const void* data, size_t n, const char* old_copy);

/* The whole file, with a 0 behind it, to be freed with free(). NULL: *err says why. missing: it is not there. damaged: the
 * drive cannot read it. Neither: it may well be whole, but another program holds it, Windows says no, its drive is away. */
void* read_file_safely(const char* path, size_t* n, int* err);
int read_file_missing(int err);
int read_file_damaged(int err);

/* Why it failed, one or two sentences for the player: "Drive C: is full. ...". */
void write_error_words(int err, const char* path, char* out, size_t out_size);

#ifdef __cplusplus
}
#endif

#endif /* PS3EMU_WRITE_SAFELY_H */
