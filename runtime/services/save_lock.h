// The lock on the save folder: while a game runs it holds the file <save_dir>.lock, next to the folder, so a second one
// can say that both save to the same place. The operating system drops the lock when its process ends, however it ends,
// so a crashed game leaves nothing stale behind (the file itself stays, empty).
#pragma once

typedef struct SaveLock SaveLock;
typedef enum {
    SAVE_LOCK_OK,           // taken: *out is the lock (save_lock_take)
    SAVE_LOCK_BUSY,         // another process holds it
    SAVE_LOCK_UNAVAILABLE,  // the lock file can't be made or locked (read-only folder...): *out is NULL
} SaveLockResult;
SaveLockResult save_lock_take(const char *save_dir, SaveLock **out);
void save_lock_drop(SaveLock *lock);  // NULL is fine
