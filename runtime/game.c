// Which game the files are (runtime/game.h).
#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rt.h"

uint64_t g_program_id;

bool port_log(void) {
    static int on = -1;
    if (on < 0) on = getenv("DAWNPEAK_LOG_PORT") != NULL;
    return on;
}

// The program id in a main.npdm: "META", the offset of its ACI0 part at 0x70, the id 0x10 into that. 0: not one.
static uint64_t npdm_program_id(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint8_t head[0x80], aci[0x18];
    uint32_t at = 0;
    uint64_t id = 0;
    bool ok = fread(head, 1, sizeof head, f) == sizeof head && !memcmp(head, "META", 4);
    if (ok) memcpy(&at, head + 0x70, 4);
    ok = ok && !fseek(f, (long)at, SEEK_SET) && fread(aci, 1, sizeof aci, f) == sizeof aci && !memcmp(aci, "ACI0", 4);
    if (ok) memcpy(&id, aci + 0x10, 8);
    fclose(f);
    return id;
}

bool game_check(const char *root, uint64_t *id) {
    char path[1100];
    snprintf(path, sizeof path, "%s/exefs/main.npdm", root);
    uint64_t found = npdm_program_id(path);
    if (id) *id = found;
    return found == GAME_PROGRAM_ID;
}
