// Exercise the window-thread cursor policy and ordinary gameplay bindings without opening a window.
// Unrelated guest imports are left out; SDL window operations are replaced below.
#include <assert.h>
#include <stdio.h>
#include "../runtime/hle.h"
// The test calls the host entry points directly; don't root unrelated guest imports in HLE sections.
#undef HLE_FUNC
#define HLE_FUNC(sym, fn) static void fn(Cpu *c)
#undef RT_ON_RESET
#define RT_ON_RESET(fn) static void fn(void)
#include "../runtime/hle/input.c"
#include "../runtime/hle/bindings.c"

Settings g_settings = {.mouse_camera = true};
static bool captured, freed, visible = true, relative;
static int relative_changes, visibility_changes;
static uint64_t now = 1000000000;

bool menu_input_captured(void) { return captured; }
bool menu_cursor_free(void) { return freed; }
void vibration_update(SDL_Gamepad *p, bool focused) { (void)p; (void)focused; }
void motion_poll(void) {}
bool control_enabled(void) { return false; }
void control_input_frame(uint64_t frame) { (void)frame; }
void control_input_apply(uint64_t *b,int32_t *lx,int32_t *ly,int32_t *rx,int32_t *ry) {
    (void)b;(void)lx;(void)ly;(void)rx;(void)ry;
}
uint64_t renderer_present_count(void) { return 0; }
SDL_WindowFlags SDL_GetWindowFlags(SDL_Window *w) {
    (void)w;return win_focused?SDL_WINDOW_INPUT_FOCUS:0;
}
uint64_t plat_now_ns(void) { return now; }
bool SDL_SetWindowRelativeMouseMode(SDL_Window *w, bool on) {
    (void)w; relative = on; relative_changes++; return true;
}
bool SDL_CursorVisible(void) { return visible; }
bool SDL_ShowCursor(void) { visible = true; visibility_changes++; return true; }
bool SDL_HideCursor(void) { visible = false; visibility_changes++; return true; }
SDL_MouseButtonFlags SDL_GetMouseState(float *x, float *y) { (void)x; (void)y; return 0; }

// Unrelated game/window entry points must never run in this synthetic test.
Cpu *kernel_current_cpu(void) { abort(); }
void motion_pad_opened(SDL_Gamepad *p) { (void)p; abort(); }
void motion_pad_closed(void) { abort(); }
void motion_sensor_event(const SDL_Event *e) { (void)e; abort(); }
void motion_mouse(float x, float y) { (void)x; (void)y; abort(); }
void motion_script(float p, float r, float x, float y) { (void)p; (void)r; (void)x; (void)y; abort(); }
void watch_arm(void) { abort(); }

static void update(void) { input_mouse_update((SDL_Window *)(uintptr_t)1); }
int main(void) {
    unsetenv("DAWNPEAK_INPUT"); unsetenv("DAWNPEAK_HOST_INPUT");
    assert(g_bind_key[BIND_LEFT] == SDL_SCANCODE_1);
    assert(g_bind_key[BIND_RIGHT] == SDL_SCANCODE_2);
    assert(g_bind_key[BIND_DOWN] == SDL_SCANCODE_3);
    assert(g_bind_key[BIND_UP] == SDL_SCANCODE_TAB);
    update(); assert(relative && !visible);
    int changes = relative_changes;
    update(); assert(relative_changes == changes);
    freed = true; update(); assert(visible && !relative);  // F2
    freed = false; update(); assert(!visible && relative);
    captured = true; update(); assert(visible && !relative);  // a menu of ours is up
    captured = false; win_focused = false; update(); assert(visible && !relative);
    win_focused = true; update(); assert(!visible && relative);
    g_settings.mouse_camera = false; update(); assert(!relative && visible);
    changes = visibility_changes; update(); assert(visibility_changes == changes);
    puts("PASS: the cursor: held in play, shown for F2, menus, no focus and with the mouse camera off");

    // The default mouse and keyboard bindings: right mouse ZL, F X, left mouse ZR.
    mouse_held=true;
    SDL_Event e={0};e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;e.button.button=SDL_BUTTON_RIGHT;
    input_handle_event(&e);assert(input_buttons_now()&(1ull<<BTN_ZL));
    assert(!(input_buttons_now()&(1ull<<BTN_ZR)));
    e.type=SDL_EVENT_MOUSE_BUTTON_UP;input_handle_event(&e);
    e.type=SDL_EVENT_KEY_DOWN;e.key.scancode=SDL_SCANCODE_F;
    input_handle_event(&e);assert(input_buttons_now()&(1ull<<BTN_X));
    e.type=SDL_EVENT_KEY_UP;input_handle_event(&e);
    e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;e.button.button=SDL_BUTTON_LEFT;
    input_handle_event(&e);assert(input_buttons_now()&(1ull<<BTN_ZR));
    e.type=SDL_EVENT_MOUSE_BUTTON_UP;input_handle_event(&e);
    puts("PASS: right mouse, F and left mouse through the default bindings");
}
