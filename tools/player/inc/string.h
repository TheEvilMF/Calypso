// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* For the SPU programs on a player's PC (tools/player/setup_player.py): the few names of C they use. Our own text; Windows' SDK is neither needed nor shipped.
 * CRT marks what the C library's DLL has, as Microsoft's headers do: the engine hands over exactly these names (tm_gamefile.cpp). */
#pragma once
#ifndef CRT
#define CRT __declspec(dllimport)
#endif
#include <stdint.h>
#include <stddef.h>
void* memcpy(void*, const void*, size_t); CRT void* memmove(void*, const void*, size_t); void* memset(void*, int, size_t); int memcmp(const void*, const void*, size_t);
size_t strlen(const char*); int strcmp(const char*, const char*); CRT int strncmp(const char*, const char*, size_t); CRT char* strstr(const char*, const char*); CRT char* strchr(const char*, int);
