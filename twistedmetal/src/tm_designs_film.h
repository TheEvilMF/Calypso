// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* CUSTOM PAINT SHOP one row higher: tm_designs_film.cpp makes the clips in the port's copy of the menus' film, tm_designs_menu.cpp shows them */
#include <cstdint>
#include <vector>
constexpr double TM_FILM_ROW = 27.75;      /* from the title's fourth line to its fifth, which it never uses */
#define TM_FILM_BOX "shopBox"
#define TM_FILM_LINES "shopLines"
#define TM_FILM_BLOOD "shopBlood"
void tm_designs_movie(std::vector<uint8_t>& movie);
