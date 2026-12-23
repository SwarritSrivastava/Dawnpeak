// The game's commands of the control endpoint (runtime/control.h, docs/CONTROL.md): the player safe ones (state, version,
// report) and the developer ones (shot). Add a command here by writing a handler and putting it in the table at the bottom.
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "control.h"
#include "perfmon.h"
#include "rt.h"

uint64_t renderer_present_count(void);  // presented frames (the backend)
bool control_shot_now(const char *path);  // the image of the frame being presented -> PNG (the backend; false: can't)

// ---- fps over the last second, kept every frame
#define FPS_WINDOW_NS 1000000000ull
static uint64_t win_start_ns, win_start_frame;
static double fps_now = -1;
static uint64_t boot_ns;

void control_prof_frame(uint64_t frame);  // runtime/control_prof.c

void control_game_frame(uint64_t frame) {
    if (control_enabled()) {  // (the profiler is developer mode only)
        control_prof_frame(frame);
    }
    uint64_t now = plat_now_ns();
    if (!boot_ns) boot_ns = now;
    if (!win_start_ns) { win_start_ns = now; win_start_frame = frame; return; }
    if (now - win_start_ns >= FPS_WINDOW_NS) {
        fps_now = (double)(frame - win_start_frame) * 1e9 / (double)(now - win_start_ns);
        win_start_ns = now;
        win_start_frame = frame;
    }
}

// ---- state: frame number, uptime, fps over the last second
static void cmd_state(int argc, char **argv, ControlReply *r) {
    (void)argc; (void)argv;
    control_field_int(r, "frame", (int64_t)renderer_present_count());
    control_field_num(r, "uptime_s", boot_ns ? (double)(plat_now_ns() - boot_ns) / 1e9 : 0);
    if (fps_now >= 0) control_field_num(r, "fps", fps_now);
}

// ---- shot <file>: a PNG of the frame being presented (written before the reply)
// Only a .png inside the game's folder: a relative path without "..", so a command can neither write nor delete a
// file anywhere else.
static bool shot_path_ok(const char *p) {
    size_t n = strlen(p);
    if (n < 5 || n > 260 || strcmp(p + n - 4, ".png") || p[0] == '/' || p[0] == '\\' || strchr(p, ':')) return false;
    for (const char *q = p; *q; q++) {
        if ((unsigned char)*q < 0x20) return false;
        bool start = q == p || q[-1] == '/' || q[-1] == '\\';
        if (start && q[0] == '.' && q[1] == '.' && (!q[2] || q[2] == '/' || q[2] == '\\')) return false;
    }
    return true;
}
static void cmd_shot(int argc, char **argv, ControlReply *r) {
    if (argc != 2) { control_fail(r, "Usage: shot <file>"); return; }
    if (!shot_path_ok(argv[1])) {
        control_fail(r, "The file must be a .png in the game's folder (a relative path without \"..\")");
        return;
    }
    remove(argv[1]);  // (so a failed save can't pass for a new file)
    if (!control_shot_now(argv[1])) { control_fail(r, "No image available"); return; }
    struct stat st;
    if (stat(argv[1], &st) || st.st_size <= 0) { control_fail(r, "Cannot write \"%s\"", argv[1]); return; }
    control_field_str(r, "path", argv[1]);
    control_field_int(r, "bytes", (int64_t)st.st_size);
    control_field_int(r, "frame", (int64_t)renderer_present_count());
}

// ---- version / report: what to paste into an issue
static const char *os_name(void) {
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#else
    return "Linux";
#endif
}
static const char *arch_name(void) {
#if defined(__x86_64__) || defined(_M_X64)
    return "x86-64";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#else
    return "unknown";
#endif
}
const char *rt_version(void);  // runtime/ui/launcher.mm

static void cmd_version(int argc, char **argv, ControlReply *r) {
    (void)argv;
    if (argc != 1) { control_fail(r, "Usage: version"); return; }
    control_field_str(r, "version", rt_version());
    control_field_str(r, "os", os_name());
    control_field_str(r, "arch", arch_name());
    control_text(r, "Dawnpeak %s (%s %s)", rt_version(), os_name(), arch_name());
}

// report: one block for an issue (also copied): version, machine, how it runs, every setting.
static void cmd_report(int argc, char **argv, ControlReply *r) {
    (void)argv;
    if (argc != 1) { control_fail(r, "Usage: report"); return; }
    char block[4096];
    size_t n = 0;
#define ADD(...) do { if (n < sizeof block) { int w = snprintf(block + n, sizeof block - n, __VA_ARGS__); if (w > 0) n += (size_t)w < sizeof block - n ? (size_t)w : sizeof block - n - 1; } } while (0)
    ADD("Dawnpeak %s (%s %s)\n", rt_version(), os_name(), arch_name());
    PerfStats ps;
    perfmon_snapshot(&ps);
    if (ps.gpu_name[0] || ps.cpu_name[0]) ADD("GPU: %s | CPU: %s\n", ps.gpu_name[0] ? ps.gpu_name : "unknown", ps.cpu_name[0] ? ps.cpu_name : "unknown");
    if (ps.ram_total_mb > 0) ADD("RAM: %.0f of %.0f MB used", ps.ram_used_mb, ps.ram_total_mb);
    if (ps.vram_total_mb > 0) ADD(" | VRAM: %.0f of %.0f MB used", ps.vram_used_mb, ps.vram_total_mb);
    if (ps.ram_total_mb > 0 || ps.vram_total_mb > 0) ADD("\n");
    if (ps.fps > 0) ADD("Frame rate: %.1f fps (average %.1f ms, worst %.1f ms)\n", ps.fps, ps.frame_ms_avg, ps.frame_ms_max);
    ControlConsoleResult g;
    control_exec_line("get", false, &g);
    if (!g.failed && g.text) {
        ADD("Settings:");
        for (const char *c = g.text; *c;) {
            const char *eol = strchr(c, '\n');
            size_t len = eol ? (size_t)(eol - c) : strlen(c);
            char item[128];
            if (len >= sizeof item) len = sizeof item - 1;
            memcpy(item, c, len); item[len] = 0;
            char *sep = strstr(item, ": ");
            if (sep) { sep[0] = '='; memmove(sep + 1, sep + 2, strlen(sep + 2) + 1); }
            ADD(" %s", item);
            c += len + (eol ? 1 : 0);
            if (!eol) break;
        }
        ADD("\n");
    }
    control_console_free(&g);
#undef ADD
    while (n && block[n - 1] == '\n') block[--n] = 0;
    control_field_str(r, "report", block);
    control_text(r, "%s", block);
    control_copy(r, block);
}

void control_settings_init(void);  // runtime/control_settings.c
void control_prof_init(void);      // runtime/control_prof.c
void control_input_init(void);     // runtime/control_input.c
void control_mem_init(void);       // runtime/control_mem.c

void control_game_init(void) {
    static const ControlCmd player[] = {
        {"state", "", "Frame number, uptime and fps", cmd_state, CONTROL_PLAYER},
        {"version", "", "Show the game version and system", cmd_version, CONTROL_PLAYER},
        {"report", "", "Build an issue report and copy it", cmd_report, CONTROL_PLAYER},
    };
    control_register(player, (int)(sizeof player / sizeof *player));
    control_settings_init();  // (get for everyone, set only in developer mode)
    if (!control_enabled()) return;
    static const ControlCmd dev[] = {
        {"shot", "<file>", "Save a screenshot as PNG", cmd_shot, 0},
    };
    control_register(dev, (int)(sizeof dev / sizeof *dev));
    control_prof_init();
    control_input_init();
    control_mem_init();
}
