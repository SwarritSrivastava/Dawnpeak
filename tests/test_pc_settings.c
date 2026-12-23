// The settings file: written by one start, read by the next (run twice with the same file; argv[2]: which start).
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../runtime/settings.c"
#include "../runtime/hle/bindings.c"

const TextLanguage g_text_languages[] = {{"Auto", NULL, NULL}};
const int g_ntext_languages = 1;
int input_pad_family(void) { return 0; }

int main(int argc, char **argv) {
    assert(argc == 3);
    setenv("DAWNPEAK_SETTINGS", argv[1], 1);
    settings_load();
    if (!strcmp(argv[2], "first")) {  // (a file of an older version: settings this one does not have, and "taa")
        assert(g_settings.antialias == AA_SMAA);
        assert(g_settings.mouse_camera);
        g_settings.antialias = AA_OFF, g_settings.sharpening = 3;
        g_settings.mouse_camera = false, g_settings.mouse_sens = 1.5f;
        g_bind_key[BIND_A] = SDL_SCANCODE_P;
        settings_save();
    } else {
        assert(g_settings.antialias == AA_OFF && g_settings.sharpening == 3);
        assert(!g_settings.mouse_camera && g_settings.mouse_sens > 1.49f && g_settings.mouse_sens < 1.51f);
        assert(g_bind_key[BIND_A] == SDL_SCANCODE_P);
    }
    printf("PASS: settings, %s start\n", argv[2]);
}
