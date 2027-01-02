// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* A switch for our own tests. In a player's program, whose game code comes from a file, there are none, whatever stands in its environment: no way around a password or a check may lie there. */
#include <cstdlib>
#include "tm_gamefile.h"
inline const char* tm_test_env(const char* name) { return g_tm_gameface ? nullptr : getenv(name); }
/* The renderer (ps3recomp) does not know whose program it is in: its own tests' switches are taken out of a player's environment before anything reads one. LD_.._TEST draws made-up attacks, LD_.._HLSL (LD_EVIL_SHADER) takes the text of
 * a shader out of a file (LD_EVIL_SHADERS those of a whole folder, rain and snow among them), LD_FIVE=0 and LD_PIZZA=0 leave the attacks of the five new cars out of the picture. main() calls it first. Not LD_WINE_HLSL: which way the shaders are written under Wine is a choice for repairs. */
#ifdef _WIN32
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
inline void tm_test_env_shut()
{
    if (!g_tm_gameface) return; std::vector<std::string> gone;
    for (char** e = _environ; e && *e; e++) {
        const char* const q = strchr(*e, '='); if (!q || q == *e) continue; std::string k(*e, (size_t)(q - *e)); for (char& c : k) c = (char)(c >= 'a' && c <= 'z' ? c - 32 : c);
        const auto ends = [&](const char* s) { const size_t n = strlen(s); return k.size() > n && !k.compare(k.size() - n, n, s); };
        if (k == "LD_ICE") gone.push_back(k);      /* 0: no Popsicle in the picture */
        if (k == "LD_LINE_PULL") gone.push_back(k);      /* how much nearer sparks and lightning are drawn: a large number shows them through walls */
        if (!k.compare(0, 13, "TM_EDGE_TEST_")) gone.push_back(k);      /* makes the output rings of the picture's jobs small, or loses some of their labels */
        if (k == "LD_FIVE" || k == "LD_PIZZA" || k == "LD_EVIL_SHADER" || k == "LD_EVIL_SHADERS" || (!k.compare(0, 3, "LD_") && (ends("_TEST") || ends("_HLSL")) && k != "LD_WINE_HLSL")) gone.push_back(k); }
    for (const std::string& k : gone) { _putenv_s(k.c_str(), ""); fprintf(stderr, "[calypso] %s is a switch of our own tests: it does nothing here\n", k.c_str()); }
}
#else
inline void tm_test_env_shut() {}
#endif
