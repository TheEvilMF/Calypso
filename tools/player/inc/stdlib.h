// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* For the SPU programs on a player's PC (tools/player/setup_player.py): the few names of C they use. Our own text; Windows' SDK is neither needed nor shipped.
 * CRT marks what the C library's DLL has, as Microsoft's headers do: the engine hands over exactly these names (tm_gamefile.cpp). */
#pragma once
#ifndef CRT
#define CRT __declspec(dllimport)
#endif
#include <stddef.h>
CRT char* getenv(const char*); CRT int atoi(const char*); CRT double atof(const char*); CRT void abort(void); CRT void exit(int); CRT void* malloc(size_t); CRT void* calloc(size_t, size_t); CRT void* realloc(void*, size_t); CRT void free(void*); int abs(int);
CRT unsigned long strtoul(const char*, char**, int); CRT long strtol(const char*, char**, int); CRT unsigned long long strtoull(const char*, char**, int);
CRT unsigned short _byteswap_ushort(unsigned short); CRT unsigned long _byteswap_ulong(unsigned long); CRT unsigned long long _byteswap_uint64(unsigned long long);
