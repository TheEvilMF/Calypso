// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
#include <cstdint>
/* The cars of everybody else as their owners see them (tm_fullcars.cpp). TM_FULL_CARS=0: the console's lighter ones. */
void tm_fullcars_install(void);                            /* at the start, before tm_newcars_install: what that one or a mod finds goes first */
void tm_fullcars_room(void);                               /* before a car is made (func_001DAD9C): takes the memory, once */
bool tm_fullcars_on(void);
void tm_fullcars_paint(uint32_t mixer, uint32_t tex);      /* behind CBBF0, for a picture of 1024 x 1024 */
