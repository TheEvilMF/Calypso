// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* DLSS 5, a switch of its own under DLSS. It is not ours: ReShade and an open add-on of RenoDX do it, from Calypso's folder wrapper\, with a file of NVIDIA's (nvngx_dlssnr.dll) that every player brings himself.
 *
 *   wrapper\ReShade64.dll, renodx-dlss5.addon64    built by us from their public source; the launcher puts them there out of engine\wrapper\ (launcher/Services/Wrapper.cs)
 *   wrapper\ReShade.ini                            ReShade's and the add-on's settings: our start values once, then the player's
 *   wrapper\nvngx_dlssnr.dll                       the player's. Here it is only asked whether it is there
 *
 * Off (TM_DLSS5 not set): no file is looked at, nothing is loaded. On: tm_wrapper_load() loads ReShade64.dll by its full path before the renderer's first call to DXGI or Direct3D 12, and ReShade
 * loads the add-on. It has to be the file of engine\release.json. Whatever is not right: one line in the log, and the game goes on without it. */
#include <string>
void tm_wrapper_load(void);                         /* once, in main(), behind tm_start_open and before the render thread */
bool tm_wrapper_on(void);                           /* it is loaded */
const wchar_t* tm_wrapper_why(void);                /* asked for at the start and not loaded: why, for the page GRAPHICS; else "" */
bool tm_wrapper_offered(void);                      /* this Calypso came with it (never on Linux) */
enum TmWrapperFile { TM_WRAPPER_FOUND, TM_WRAPPER_MISSING, TM_WRAPPER_ELSEWHERE };
TmWrapperFile tm_wrapper_file(std::wstring* where = nullptr);      /* the player's file, now; ELSEWHERE: in this folder of Calypso instead */
