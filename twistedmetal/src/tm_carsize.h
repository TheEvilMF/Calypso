// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The title's own Darkside is a tenth smaller (the owner, 2027-01-01): tm_carsize.cpp */
#include <cstdint>
void tm_carsize_install(void);      /* before everybody else who looks at paths: so it is asked last and gets the file that is really taken (the disc's, the full one for others, a mod's) */
void tm_carsize_rows(void);         /* before a car is made: his numbers in feet */
void tm_carsize_stand(void);        /* the menus' tables are filled: his driver, and the camera before his face */
void tm_carsize_menu(uint32_t world);      /* the menus' files are read, nothing stands yet */
