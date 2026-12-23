// User settings (dawnpeak.ini in the data root, runtime/paths.h), edited from the in-game menu.
#pragma once
#include <stdbool.h>

// Video > Anti-aliasing (runtime/nvn/output_scale.c rt_antialias)
enum { AA_OFF = 0, AA_SMAA = 1 };
enum { PERF_OFF = 0, PERF_FPS = 1, PERF_FULL = 2 };
// VSync (Video > VSync; runtime/nvn/vulkan/device.c picks the present mode): On waits for the display (FIFO; with
// G-SYNC / FreeSync the display waits for the game instead), Fast shows the newest frame at each refresh (MAILBOX),
// Adaptive is On but shows a late frame at once (FIFO_RELAXED), Off shows each frame at once (IMMEDIATE). With On and
// Adaptive the frame rate stays a little under the display's refresh rate (runtime/hle/framepace.c).
enum { VSYNC_ON = 0, VSYNC_FAST = 1, VSYNC_ADAPTIVE = 2, VSYNC_OFF = 3, VSYNC_COUNT };
#define VSYNC_DEFAULT VSYNC_FAST
// Video > HDR: Auto presents in HDR10 while Windows HDR is on for the window's monitor, On always (where the display
// takes it), Off never (an SDR picture, which Windows shows dim and dull while its HDR is on)
enum { HDR_AUTO = 0, HDR_ON = 1, HDR_OFF = 2, HDR_COUNT };
// Video > Fullscreen mode (runtime/window_size.c winsize_apply): Automatic is borderless at the desktop's size and the
// display's own mode at any other size it has; Borderless never changes the display's mode (another size is scaled to
// the screen); Exclusive always uses a display mode (the desktop's size too, at its highest refresh rate)
enum { FSMODE_AUTO = 0, FSMODE_BORDERLESS = 1, FSMODE_EXCLUSIVE = 2, FSMODE_COUNT };
typedef struct {
    bool fullscreen;
    int fullscreen_mode;     // FSMODE_*
    // Video > Monitor (runtime/window_size.c): 0 the window's own (where it is; the primary display at start), n the
    // n-th display connected; display_name is its name, which finds it again when the displays come in another order
    int display;
    char display_name[64];
    int window_w, window_h;  // Video > Window size, pixels (0: not chosen; runtime/window_size.c)
    int antialias;       // AA_*: anti-aliasing of the game image before it is scaled to the window
    int anisotropy;      // texture filtering: 0 the game's own, 1..4 = 2x, 4x, 8x, 16x (vulkan/textures.c)
    int sharpening;      // AMD CAS sharpening of the 3D image, 0 (off) .. 10 (100%) (vulkan/exec.c scene_post)
    float volume;        // master volume, 1 = 100%
    bool reverb;         // room reverb effect
    int perf_overlay;    // PERF_*: the performance overlay (F10 cycles it)
    int vsync;           // VSYNC_*
    bool dpad_move;      // the d-pad (and arrow keys) also act as the left stick while it is at rest
    float stick_deadzone[2];  // left, right stick: a controller's stick reads 0 within this much of full tilt (radial)
    bool mouse_camera;   // the mouse turns the camera (right stick); the cursor is held in the window while playing
    float mouse_sens;    // mouse camera speed, 1 = 100% (default MOUSE_SENS_DEFAULT)
    float mouse_sens_y;  // vertical mouse camera speed, a fraction of mouse_sens (1: the same as horizontal)
    bool mouse_invert_y; // mouse up looks down
    int button_icons;    // ICONS_*: the device whose buttons the game's prompts show
    float motion_sens;   // motion controls: how far turning the controller turns the aim, 1 = 100%
    int motion_invert;   // MOTION_INVERT_* bits: turning the controller up / down, left / right goes the other way
    bool async_shaders;  // draw on while new shaders compile (no stutter; what needs them is skipped meanwhile)
    bool precompile_shaders;  // setting the game files up also precompiles every shader (runtime/nvn/precompile.h)
    int hdr;             // HDR_* (runtime/nvn/vulkan/device.c hdr_*)
    int hdr_white;       // nits of SDR white in HDR (0: what Windows gives SDR content on that monitor)
    // Video > Colour (runtime/color_grade.h): 0 everywhere and no LUT = the game's own colours (nothing runs)
    int color_exposure;      // tenths of an EV, -20..20
    int color_contrast;      // percent, -50..50
    int color_saturation;    // percent, -100..100 (-100: black and white)
    int color_temperature;   // -100 (cooler, blue) .. 100 (warmer, orange)
    int color_tint;          // -100 (green) .. 100 (magenta)
    char color_lut[128];     // color_lut_id(): "" none, "sw:<file>" shipped, "<file>" the player's luts/ folder
    int color_lut_strength;  // percent, 0..100
    int text_language;   // index in g_text_languages (runtime/language.h), 0: the host's
    bool menu_tip_seen;  // the start screen's one-time "how to open the menu" note was shown (first PLAY ever)
} Settings;

#define STICK_DEADZONE_DEFAULT 0.10f  // (the Switch's own input service has one: the game expects 0 at rest)
#define MOUSE_SENS_DEFAULT 3.0f  // (300% of the first default, 1; user, 2026-10-19)
#define MOUSE_SENS_Y_CHOICES {50, 60, 70, 80, 90, 100, 110, 125, 150, 175, 200}  // (percent of the horizontal)
enum { ICONS_AUTO /* the one in use */, ICONS_KEYBOARD, ICONS_XBOX, ICONS_PLAYSTATION, ICONS_NINTENDO, ICONS_COUNT };
enum { MOTION_INVERT_UD = 1, MOTION_INVERT_LR = 2 };

extern Settings g_settings;

void settings_load(void);
void settings_save(void);
