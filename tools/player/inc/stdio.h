// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* For the SPU programs on a player's PC (tools/player/setup_player.py): the few names of C they use. Our own text; Windows' SDK is neither needed nor shipped.
 * CRT marks what the C library's DLL has, as Microsoft's headers do: the engine hands over exactly these names (tm_gamefile.cpp). */
#pragma once
#ifndef CRT
#define CRT __declspec(dllimport)
#endif
#include <stddef.h>
#include <stdarg.h>
typedef struct _iobuf FILE;
CRT FILE* __acrt_iob_func(unsigned); CRT int fflush(FILE*); CRT int fputs(const char*, FILE*); CRT int puts(const char*);
#define stdin (__acrt_iob_func(0))
#define stdout (__acrt_iob_func(1))
#define stderr (__acrt_iob_func(2))
CRT int __stdio_common_vfprintf(unsigned long long, FILE*, const char*, void*, va_list); CRT int __stdio_common_vsprintf(unsigned long long, char*, size_t, const char*, void*, va_list);
static __inline int fprintf(FILE* f, const char* s, ...) { va_list a; va_start(a, s); int n = __stdio_common_vfprintf(0, f, s, 0, a); va_end(a); return n; }
static __inline int printf(const char* s, ...) { va_list a; va_start(a, s); int n = __stdio_common_vfprintf(0, stdout, s, 0, a); va_end(a); return n; }
static __inline int snprintf(char* to, size_t room, const char* s, ...) { va_list a; va_start(a, s); int n = __stdio_common_vsprintf(2, to, room, s, 0, a); va_end(a); return n < 0 ? -1 : n; }
