// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* What the program's files are, when the server asks (np_vlan_files_handler), and what the player is told if they are changed. tm_files.cpp; tm_files*.cpp are sources by themselves. */
void        tm_files_start(const char* eboot);      /* boot_main.cpp, right behind tm_gamefile_load */
void        tm_files_frame(bool menus);             /* tm_online_frame, offline too; menus: no match */
bool        tm_files_notice(void);                  /* like tm_ban_notice: the server lets him not play with others, and he is told so */
const char* tm_files_line(void);                    /* the line of the empty list of games; nullptr: nothing to say */
