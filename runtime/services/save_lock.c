// The lock on the save folder (save_lock.h).
#include "save_lock.h"

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/file.h>
#endif

#define PATH_CAP 1100

struct SaveLock {
#ifdef _WIN32
    HANDLE h;
#else
    int fd;
#endif
};

static bool lock_path(const char *save_dir, char *out, size_t cap) {
    size_t n = strlen(save_dir);
    while (n > 1 && (save_dir[n - 1] == '/' || save_dir[n - 1] == '\\')) n--;
    return n + 6 < cap && snprintf(out, cap, "%.*s.lock", (int)n, save_dir) > 0;
}

SaveLockResult save_lock_take(const char *save_dir, SaveLock **out) {
    *out = NULL;
    char path[PATH_CAP];
    if (!lock_path(save_dir, path, sizeof path)) return SAVE_LOCK_UNAVAILABLE;
    SaveLock *l = calloc(1, sizeof *l);
    if (!l) return SAVE_LOCK_UNAVAILABLE;
#ifdef _WIN32
    l->h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (l->h == INVALID_HANDLE_VALUE) { free(l); return SAVE_LOCK_UNAVAILABLE; }
    OVERLAPPED ov = {0};
    if (!LockFileEx(l->h, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &ov)) {
        bool busy = GetLastError() == ERROR_LOCK_VIOLATION;
        CloseHandle(l->h);
        free(l);
        return busy ? SAVE_LOCK_BUSY : SAVE_LOCK_UNAVAILABLE;
    }
#else
    l->fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (l->fd < 0) { free(l); return SAVE_LOCK_UNAVAILABLE; }
    if (flock(l->fd, LOCK_EX | LOCK_NB) != 0) {
        bool busy = errno == EWOULDBLOCK;
        close(l->fd);
        free(l);
        return busy ? SAVE_LOCK_BUSY : SAVE_LOCK_UNAVAILABLE;
    }
#endif
    *out = l;
    return SAVE_LOCK_OK;
}

void save_lock_drop(SaveLock *l) {
    if (!l) return;
#ifdef _WIN32
    CloseHandle(l->h);  // (closing the handle releases the lock)
#else
    close(l->fd);
#endif
    free(l);
}
