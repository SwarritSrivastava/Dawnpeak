// Frame rate. The game advances by 1/30 s every frame, however long the frame took (GAME_FPS), so the presents are held
// to 30 frames per second on a steady grid (nvn/objects.c present_pace, framepace_period_ns): paced faster, the game
// would play faster. Shared by the macOS, Linux and Windows builds.
// Test and debug switches:
//   DAWNPEAK_FPS=<n>             another frame rate (0: no limit; the game speeds up with it)
//   DAWNPEAK_FRAMEPACE=0         the window's present interval sets the pace instead
//   DAWNPEAK_MOVIE_FPS=<n>       frame rate while a movie plays (default: the chosen one, the pictures paced by
//                                  their time; with DAWNPEAK_MOVIE_PACE=0 the movie's own; 0: the chosen one)
#include <math.h>
#include <stdlib.h>

#include "../framepace.h"
#include "../game.h"
#include "../hle.h"
#include "../settings.h"
#include "../window_size.h"

extern volatile int g_movie_playing;  // runtime/hle/movie.c: video decoders running
extern volatile int g_movie_fps;      // runtime/hle/movie.c: the playing movie's frame rate

static int env_int(const char *name, int def) {
    const char *e = getenv(name);
    return e && *e ? atoi(e) : def;
}

bool framepace_on(void) {
    static int on = -1;
    if (on < 0) on = env_int("DAWNPEAK_FRAMEPACE", 1) != 0;
    return on;
}

int framepace_target(void) {
    static int forced = -2, movie = -2;
    if (forced == -2) forced = env_int("DAWNPEAK_FPS", -1);
    extern bool movie_paced(void);
    if (movie == -2) movie = env_int("DAWNPEAK_MOVIE_FPS", movie_paced() ? 0 : -1);  // (-1: the movie's own frame rate)
    int fps = forced >= 0 ? forced : GAME_FPS;
    if (movie != 0 && __atomic_load_n(&g_movie_playing, __ATOMIC_RELAXED) > 0) {
        int cap = movie > 0 ? movie : g_movie_fps;
        if (fps == 0 || fps > cap) fps = cap;
    }
    return fps;
}

#define FPS_CEILING 300  // (no limit still stops here)

// With VSync On or Adaptive (FIFO), a frame rate at or over the display's refresh rate waits for the display: up to a
// refresh of delay, and with G-SYNC / FreeSync the display leaves its variable rate at the top of its range. So the
// frame rate stays under it there, at refresh - refresh^2 / 3600 (NVIDIA Reflex's cap: 59 fps at 60 Hz, 138 at 144,
// 224 at 240). Fast (MAILBOX) and Off (IMMEDIATE) never wait for the display: no cap.
static double vsync_cap(void) {
    if (g_settings.vsync != VSYNC_ON && g_settings.vsync != VSYNC_ADAPTIVE) return 0;
    double hz = winsize_refresh_rate();
    return hz >= 30 ? hz - hz * hz / 3600 : 0;
}

// A frame rate within 1% of the refresh rate divided by a whole number takes exactly that (60 on a 239.77 Hz display:
// 59.94, a picture every 4 refreshes; 30: 29.97). Otherwise the frames drift against the refreshes, and on a display
// without G-SYNC / FreeSync one in a few hundred waits a refresh less or more (a judder every few seconds). With
// G-SYNC / FreeSync it changes nothing that shows. Not with VSync Off, which doesn't wait for refreshes.
static double on_refresh(double fps) {
    double hz = g_settings.vsync == VSYNC_OFF ? 0 : winsize_refresh_rate();
    if (hz < 30 || fps > hz) return fps;
    double n = round(hz / fps);
    return n >= 1 && fabs(hz / n - fps) < fps * 0.01 ? hz / n : fps;
}

uint64_t framepace_period_ns(void) {
    int target = framepace_target();
    double fps = target > 0 ? target : FPS_CEILING, cap = vsync_cap();
    if (cap > 0 && fps > cap) fps = cap;
    return (uint64_t)(1e9 / on_refresh(fps) + 0.5);
}

// ------------------------------------------------------------------ test scripts
// DAWNPEAK_SCRIPT_CLOCK=1: DAWNPEAK_INPUT and DAWNPEAK_SHOT_AT count 30ths of a second (the console's frames)
// instead of presented frames, so one script drives the game the same way at any frame rate: each presented frame
// adds its length x 30, at most 1.5 (a load's long frames count like the console's).
uint64_t framepace_script_frame(uint64_t presented) {
    static int on = -1;
    static double t;  // (the script frames so far)
    static uint64_t last;
    if (on < 0) on = env_int("DAWNPEAK_SCRIPT_CLOCK", 0) != 0;
    if (!on) return presented;
    uint64_t now = plat_now_ns();
    double units = last ? (now - last) / 1e9 * 30 : 1;
    last = now;
    t += units > 1.5 ? 1.5 : units;
    return (uint64_t)t;
}
