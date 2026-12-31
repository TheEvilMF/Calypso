// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* calypso_designs.dll: paint jobs of other players (crate cdz). Any thread; never a thread of the game for cdz_pictures. */
#pragma once
#include <stdint.h>
typedef struct { uint16_t vehicle; uint8_t sheets, look[16]; uint32_t w, fw; uint8_t* colour; uint32_t colour_len; uint8_t* finish; uint32_t finish_len; } cdz_pics;
typedef int  (*cdz_check_fn)(const uint8_t* file, uint32_t size, uint16_t* vehicle, uint8_t name[16]);     /* 1 = a design file: the car it is for, its name. 3 ms */
typedef int  (*cdz_pictures_fn)(const uint8_t* file, uint32_t size, int half, cdz_pics* out);              /* 1 = BC7 with all mips, sheet after sheet (look[9] = 2: the finish has three times as many). Half a second */
typedef void (*cdz_free_fn)(cdz_pics* p);
typedef int  (*cdz_coat_fn)(const uint8_t* colr, uint32_t nc, const uint8_t* prot, uint32_t np, uint16_t vehicle, int pearl, const uint8_t colours[9], uint8_t** file, uint32_t* len);      /* 1 = a ready coat of pearl or colour shift as a design file, out of the car's own cars/<car>/<pre>_colr.rtt and _prot.rtt. A third of a second */
typedef void (*cdz_free_file_fn)(uint8_t* file, uint32_t len);
