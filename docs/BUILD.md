# Building

`build.bat` runs `tools/setup_windows.ps1` when the tools are missing, then `tools/build_game.py`, which does four things:

| Step | Makes | Done again when |
|---|---|---|
| 1. Checks the game files: version, every code module against the checksums in its own header, the data folders | | every time |
| 2. Sets them up (hard links on the same drive, else copies; your folder is only read) | `extracted/` | a file is new or changed |
| 3. Compiles the app: the Switch system's replacement, the renderer, the menus | `build/dawnpeak.exe` | its source changed |
| 4. Translates the game's code to C (`tools/gen.py`) and compiles it | `generated/`, `build/swgame.dll` | the translator or the game files changed |

    build.bat D:\game            build from that folder
    build.bat                    build again with the files already set up
    build.bat D:\game --check    only check the files
    build.bat --jobs 4           fewer compiles at a time (default: what the free memory allows)

## When something fails

- **"These are missing from your game files"**, **"This is not ... 1.1.1"**: the game has to be extracted together with its
  1.1.1 update.
- **"... is damaged"**: extract the game again.
- **"Missing build tools"**: run `powershell -ExecutionPolicy Bypass -File tools\setup_windows.ps1`. It installs
  [MSYS2](https://www.msys2.org) into `C:\msys64` (the build looks for it there), its packages and Python 3.12.
- **The build stops**: the last errors are shown, all of it is in `build/build.log`. If the PC ran out of memory, close other
  programs or use `--jobs 4`.
- **The game stops**: start `play.bat` from a terminal, the reason is in the last lines.

To start over, delete `generated/` and `build/`. Don't delete `save/`.

## By hand

From an MSYS2 UCRT64 shell, with the game in `extracted/`:

    make -j                      # the app
    make -j4 gen                 # the game's code as C, one job per module
    make -j                      # its library
    build/dawnpeak.exe extracted --play

`make test-control test-console test-swkbd test-vibration test-bind-capture test-input-focus test-pc-controls
test-game-file-size test-file-size-cache` runs the tests that need no game files; `tools/test_layout.py` and
`tools/test_simd.py` test the translator, `python -m unittest tools.test_swctl` the control client.

## Layout

- `tools/gen.py`, `lifter.py`, `analyze.py`, `simd_c.py`: the translator from the Switch's ARM code to C. `layout.py` places the
  modules in memory and knows the game's version.
- `runtime/`: `kernel.c`, `loader.c`, `ipc.c` and `services/` stand in for the Switch's system; `hle/` replaces parts of its SDK
  (input, movies, memory); `nvn/` is the graphics library on Vulkan, with the shader translator in `nvn/maxwell/`; `ui/` has the
  menus; `game.h` is what the rest knows about this game.
- `DAWNPEAK_*` environment variables switch debugging help on: search the source for `getenv`.
