// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - files a player must not lose: written whole or not at all (ps3emu/ps3_write_safely.h)
 */
#include "ps3emu/ps3_write_safely.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NAME_MAX_CHARS 1100

static int test_error(void)
{
    static int e = -1;
    if (e < 0) { const char* s = getenv("PS3_WRITE_FAILS"); e = s ? atoi(s) : 0; }
    return e;
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

enum { PATIENCE_MS = 2000, TRY_MS = 20 };

/* What another program that looks at the file causes, and what goes by when it is done. */
static int held(DWORD e)
{
    return e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION || e == ERROR_ACCESS_DENIED ||
           e == ERROR_USER_MAPPED_FILE || e == ERROR_DELETE_PENDING;
}

/* the code page of fopen, so that both mean the same file */
static int wide(const char* p, const char* tail, wchar_t w[NAME_MAX_CHARS])
{
    char b[NAME_MAX_CHARS];
    if (snprintf(b, sizeof b, "%s%s", p, tail) >= (int)sizeof b) return 0;
    return MultiByteToWideChar(CP_ACP, 0, b, -1, w, NAME_MAX_CHARS) > 0;
}

int read_file_missing(int err) { return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND; }
int read_file_damaged(int err)
{
    return err == ERROR_CRC || err == ERROR_SECTOR_NOT_FOUND || err == ERROR_SEEK || err == ERROR_READ_FAULT || err == ERROR_IO_DEVICE ||
           err == ERROR_FILE_CORRUPT || err == ERROR_DISK_CORRUPT || err == ERROR_FILE_TOO_LARGE;
}

static void* read_whole(const wchar_t* name, size_t* n, int* err, int patience_ms)
{
    const ULONGLONG until = GetTickCount64() + (ULONGLONG)patience_ms;
    for (;;) {
        HANDLE h = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
        DWORD e = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;
        if (!e) {
            LARGE_INTEGER size; char* d = NULL; DWORD got = 0;
            if (!GetFileSizeEx(h, &size)) e = GetLastError();
            else if (size.QuadPart > 0x3FFFFFFF) e = ERROR_FILE_TOO_LARGE;
            else if (!(d = (char*)malloc((size_t)size.QuadPart + 1))) e = ERROR_NOT_ENOUGH_MEMORY;
            else if (!ReadFile(h, d, (DWORD)size.QuadPart, &got, NULL)) e = GetLastError();
            CloseHandle(h);
            if (!e) { d[got] = 0; *n = got; *err = 0; return d; }
            free(d);
        }
        if (!held(e) || GetTickCount64() >= until) { *err = (int)e; return NULL; }
        Sleep(TRY_MS);
    }
}

void* read_file_safely(const char* path, size_t* n, int* err)
{
    wchar_t w[NAME_MAX_CHARS];
    if (!wide(path, "", w)) { *err = ERROR_FILENAME_EXCED_RANGE; return NULL; }
    return read_whole(w, n, err, PATIENCE_MS);
}

static DWORD write_new(const wchar_t* name, const void* data, size_t n, ULONGLONG until)
{
    for (;;) {
        HANDLE h = CreateFileW(name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        DWORD e = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;
        if (!e) {
            DWORD put = 0;
            if (!WriteFile(h, data, (DWORD)n, &put, NULL)) e = GetLastError();
            else if (put != n) e = ERROR_DISK_FULL;
            else if (!FlushFileBuffers(h)) e = GetLastError();
            if (!CloseHandle(h) && !e) e = GetLastError();
            if (!e) return 0;
            DeleteFileW(name);
        }
        if (!held(e) || GetTickCount64() >= until) return e;
        Sleep(TRY_MS);
    }
}

static DWORD move_over(const wchar_t* from, const wchar_t* to, DWORD how, ULONGLONG until)
{
    for (;;) {
        if (MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | how)) return 0;
        const DWORD e = GetLastError();
        if (!held(e) || GetTickCount64() >= until) return e;
        Sleep(TRY_MS);
    }
}

/* The state before gets its second name first (a link: at once, and <path> never goes away), or a copy where the drive
 * knows no links. It takes old_copy's place in one step, too. That it did not work is no reason not to save. */
static void keep_old(const wchar_t* path, const char* old_copy)
{
    wchar_t to[NAME_MAX_CHARS], tmp[NAME_MAX_CHARS];
    if (!wide(old_copy, "", to) || !wide(old_copy, ".tmp", tmp)) return;
    DeleteFileW(tmp);
    if (!CreateHardLinkW(tmp, path, NULL) && !CopyFileW(path, tmp, FALSE)) return;
    if (move_over(tmp, to, 0, GetTickCount64() + PATIENCE_MS / 4)) DeleteFileW(tmp);
}

int write_file_safely_to(const char* path, const void* data, size_t n, const char* old_copy)
{
    wchar_t to[NAME_MAX_CHARS], tmp[NAME_MAX_CHARS];
    if (test_error()) return test_error();
    if (!wide(path, "", to) || !wide(path, ".new", tmp) || n > 0x7FFFFFFF) return ERROR_FILENAME_EXCED_RANGE;

    size_t was = 0; int e = 0;
    void* old = read_whole(to, &was, &e, 0);
    const int same = old && was == n && (!n || !memcmp(old, data, n));
    free(old);
    if (same) return 0;
    const int there = GetFileAttributesW(to) != INVALID_FILE_ATTRIBUTES;

    const ULONGLONG until = GetTickCount64() + PATIENCE_MS;
    e = (int)write_new(tmp, data, n, until);
    if (e) return e;
    if (there && old_copy) keep_old(to, old_copy);
    e = (int)move_over(tmp, to, MOVEFILE_WRITE_THROUGH, until);
    if (e) {
        DeleteFileW(tmp);
        /* the folder can be written: the file itself is held, by a program that does not let it be replaced */
        if (e == ERROR_ACCESS_DENIED && !(GetFileAttributesW(to) & FILE_ATTRIBUTE_READONLY)) e = ERROR_SHARING_VIOLATION;
    }
    return e;
}

void write_error_words(int err, const char* path, char* out, size_t out_size)
{
    char drive[16] = "The drive";
    if (path && path[0] && path[1] == ':') snprintf(drive, sizeof drive, "Drive %c", path[0] >= 'a' ? path[0] - 32 : path[0]);
    switch (err) {
    case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: case ERROR_DISK_QUOTA_EXCEEDED:
        snprintf(out, out_size, "%s is full. Free some space on it.", drive); break;
    case ERROR_ACCESS_DENIED: case ERROR_WRITE_PROTECT: case ERROR_NETWORK_ACCESS_DENIED:
        snprintf(out, out_size, "Windows gives the game no access to this folder. Your antivirus program or the folder's permissions can be the reason."); break;
    case ERROR_SHARING_VIOLATION: case ERROR_LOCK_VIOLATION: case ERROR_USER_MAPPED_FILE: case ERROR_DELETE_PENDING:
        snprintf(out, out_size, "Another program is using the file. Close it."); break;
    case ERROR_PATH_NOT_FOUND: case ERROR_NOT_READY: case ERROR_DEV_NOT_EXIST: case ERROR_BAD_NETPATH: case ERROR_DEVICE_NOT_CONNECTED:
        snprintf(out, out_size, "The drive or the folder is not there any more."); break;
    default:
        snprintf(out, out_size, "Windows says error %d.", err); break;
    }
}

#else   /* POSIX */
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

int read_file_missing(int err) { return err == ENOENT || err == ENOTDIR; }
int read_file_damaged(int err) { return err == EIO; }

void* read_file_safely(const char* path, size_t* n, int* err)
{
    FILE* f = fopen(path, "rb"); struct stat st; char* d = NULL;
    if (!f) { *err = errno; return NULL; }
    if (fstat(fileno(f), &st) || !(d = (char*)malloc((size_t)st.st_size + 1))) { *err = errno; fclose(f); return NULL; }
    *n = fread(d, 1, (size_t)st.st_size, f); d[*n] = 0; *err = ferror(f) ? EIO : 0; fclose(f);
    if (*err) { free(d); return NULL; }
    return d;
}

int write_file_safely_to(const char* path, const void* data, size_t n, const char* old_copy)
{
    char tmp[NAME_MAX_CHARS], link_name[NAME_MAX_CHARS]; size_t was = 0; int e = 0;
    if (test_error()) return test_error();
    if (snprintf(tmp, sizeof tmp, "%s.new", path) >= (int)sizeof tmp) return ENAMETOOLONG;
    void* old = read_file_safely(path, &was, &e);
    const int same = old && was == n && (!n || !memcmp(old, data, n));
    free(old);
    if (same) return 0;
    const int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return errno;
    e = 0;
    for (size_t put = 0; put < n && !e;) { const ssize_t k = write(fd, (const char*)data + put, n - put); if (k > 0) put += (size_t)k; else e = k < 0 ? errno : ENOSPC; }
    if (!e && fsync(fd)) e = errno;
    if (close(fd) && !e) e = errno;
    if (!e && old_copy && snprintf(link_name, sizeof link_name, "%s.tmp", old_copy) < (int)sizeof link_name) {
        unlink(link_name);
        if (!link(path, link_name) && rename(link_name, old_copy)) unlink(link_name);
    }
    if (!e && rename(tmp, path)) e = errno;
    if (e) unlink(tmp);
    return e;
}

void write_error_words(int err, const char* path, char* out, size_t out_size)
{
    (void)path;
    if (err == ENOSPC || err == EDQUOT) snprintf(out, out_size, "The drive is full. Free some space on it.");
    else snprintf(out, out_size, "%s.", strerror(err));
}
#endif

int write_file_safely(const char* path, const void* data, size_t n)
{
    char bak[NAME_MAX_CHARS];
    snprintf(bak, sizeof bak, "%s.bak", path);
    return write_file_safely_to(path, data, n, bak);
}
