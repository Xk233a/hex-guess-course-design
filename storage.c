/* Local files shared by both frontends. Keep Windows directory names Unicode. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "storage.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#if defined(__MINGW32__) && defined(__STRICT_ANSI__) && !defined(__MINGW64_VERSION_MAJOR)
/* Original MinGW hides this CRT prototype in strict C99 mode. */
_CRTIMP FILE *__cdecl _wfopen(const wchar_t *, const wchar_t *);
#endif
typedef wchar_t PathChar;
#else
typedef char PathChar;
#endif

#define PATH_CAP 512

void storage_name(char out[STORAGE_NAME], int slot, const char *base)
{
    if (slot == 1) { snprintf(out, STORAGE_NAME, "%s", base); }
    else { snprintf(out, STORAGE_NAME, "player%d-%s", slot, base); }
}

static int data_path(PathChar path[PATH_CAP], const char *name, int temporary)
{
#ifdef _WIN32
    const wchar_t *dir = _wgetenv(L"HEXGUESS_DATA_DIR");
    size_t n = dir ? wcslen(dir) : 0;
#else
    const char *dir = getenv("HEXGUESS_DATA_DIR");
    size_t n = dir ? strlen(dir) : 0;
#endif
    const char *suffix = temporary ? ".tmp" : "";
    int separator = n && dir[n - 1] != '/' && dir[n - 1] != '\\';
    if (n + separator + strlen(name) + strlen(suffix) >= PATH_CAP) {
        errno = ENAMETOOLONG;
        return 0;
    }
    if (n) { memcpy(path, dir, n * sizeof(*path)); }
    if (separator) { path[n++] = '/'; }
    while (*name) { path[n++] = *name++; }
    while (*suffix) { path[n++] = *suffix++; }
    path[n] = 0;
    return 1;
}

FILE *storage_read(const char *name)
{
    PathChar path[PATH_CAP];
    if (!data_path(path, name, 0)) { return NULL; }
#ifdef _WIN32
    return _wfopen(path, L"rb");
#else
    return fopen(path, "rb");
#endif
}

int storage_remove(const char *name)
{
    PathChar path[PATH_CAP];
    if (!data_path(path, name, 0)) { return 0; }
#ifdef _WIN32
    return DeleteFileW(path) || GetLastError() == ERROR_FILE_NOT_FOUND;
#else
    return remove(path) == 0 || errno == ENOENT;
#endif
}

FILE *storage_stage(const char *name)
{
    PathChar temp[PATH_CAP];
    if (!data_path(temp, name, 1)) { return NULL; }
#ifdef _WIN32
    return _wfopen(temp, L"w");
#else
    return fopen(temp, "w");
#endif
}

int storage_commit(const char *name, FILE *file, int ok)
{
    PathChar temp[PATH_CAP], path[PATH_CAP];
    if (ferror(file)) { ok = 0; }
    if (fclose(file) != 0) { ok = 0; }
    if (!data_path(temp, name, 1) || !data_path(path, name, 0)) { return 0; }
#ifdef _WIN32
    if (ok && MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { return 1; }
    DeleteFileW(temp);
#else
    if (ok && rename(temp, path) == 0) { return 1; }
    remove(temp);
#endif
    return 0;
}
