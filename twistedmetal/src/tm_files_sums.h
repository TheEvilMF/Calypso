// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The sums of files on the player's drive, for tm_files.cpp. No network, nothing of the game: tests/files tries this part alone. All paths of folders without a \ at the end. */
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#ifdef TM_FILES_SMALL
#include "small_table.h"      /* tests/files */
#else
#include "tm_files_table.h"
#endif
constexpr uint8_t TM_FILE_SUM = 0, TM_FILE_NONE = 1, TM_FILE_HELD = 2, TM_FILE_LOOKING = 3, TM_FILE_ODD = 4, TM_FILE_CHANGED = 5;      /* the states of np_files_t: the sum counts; not there, and that is right; cannot be read; still looking; odd since the setup; changed */

/* The sums that are known already, with what Windows says of each file: only a file that is another one now is read again. The drive is asked for one piece at a time, and `breath` is called before each: it comes back when the next one may be read. */
struct TmSums {
    enum Got { DONE, GONE, HELD };
    using Breath = void (*)();
    Breath breath = nullptr; int read = 0;      /* files read since the start */
    void open(const std::wstring& file);        /* where they are kept; a file that is not whole is as good as none */
    void keep();                                /* writes it, if there is something new */
    Got  of(const std::wstring& path, const std::string& key, uint8_t sum[32]);
private:
    struct Seen { uint64_t size = 0, written = 0, changed = 0, id[3] = {}; bool operator==(const Seen&) const = default; };
    struct Line { Seen seen; uint8_t sum[32]; };
    static bool look(void* handle, Seen& s);
    std::map<std::string, Line> l; std::wstring at; bool dirty = false;
};
/* Each: the state, and the sum if it is TM_FILE_SUM or TM_FILE_ODD. */
uint8_t tm_sum_file(const std::wstring& path, uint8_t sum[32]);
uint8_t tm_sum_program(const std::wstring& path, uint8_t sum[32]);                                              /* the loaded part of the PS3 program */
uint8_t tm_sum_cars(TmSums& s, const std::wstring& folder, uint32_t set, uint8_t sum[32], int* files);          /* the files in newcars.stamp, in its order; another set than the program's own is in no game */
uint8_t tm_sum_data(TmSums& s, const std::wstring& root, const std::wstring& odd, uint8_t sum[32], int* files, std::vector<std::string>* changed);      /* root: PS3_GAME and game\BCUS98106 lie in it. odd: the setup's disc.odd */
bool    tm_sha256(const void* d, size_t n, uint8_t sum[32]);
