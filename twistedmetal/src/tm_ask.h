// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* A text field and a question of our own over the title's pages: a room's password, KICK <NAME>?. tm_ask.cpp. The title's thread. */
#include <cstdint>
#include <string>
bool tm_ask_text(const char* head, uint32_t limit, bool secret);      /* the field opens, empty; secret: dots, never the player's name in it. false: something of ours is up */
int  tm_ask_text_state(std::wstring& out);                            /* 0 he types, 1 OK (out: his text; it says so until _say or _close, and the field takes nothing meanwhile), 2 cancelled or none is open */
void tm_ask_text_say(const char* line, bool busy);                    /* a line under the field. busy: no keys ("CHECKING..."); else the field is emptied and he types again ("WRONG PASSWORD") */
void tm_ask_text_close(void);
int  tm_ask(const char* text);                                        /* YES and NO, NO is chosen. 0: something of ours is up */
int  tm_ask_state(void);                                              /* 0 he has not answered, 1 YES, 2 NO or none is open */
void tm_ask_close(void);
