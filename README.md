# Dawnpeak

> [!IMPORTANT]
> **You must have your own copy of the game. Dawnpeak does nothing without it.** This repository has none of it: no game
> files, no code made from them, none of its sound or fonts, no keys, and no way to get these. Please don't ask for them.
> The only pictures of it are the screenshots below.

Dawnpeak is a static recompiler and a runtime for one Nintendo Switch game. On your PC, it translates the code in your own
extracted copy to C, compiles that and runs it natively on Vulkan. The result is made from your copy, for your use only.

The game it works with is *Pokémon Legends: Arceus*, version 1.1.1. Dawnpeak is an unofficial fan project. It is not affiliated
with, endorsed by or sponsored by Nintendo, Creatures Inc., GAME FREAK inc. or The Pokémon Company, which own that name and
the game.

## Screenshots

| | |
|---|---|
| ![The player in front of a village, with keyboard prompts on screen](docs/images/village.jpg) | ![The player running past a wooden house](docs/images/running.jpg) |
| ![The controls page of the menu: a keyboard, a mouse and the key for each action](docs/images/controls.jpg) | ![The video page of the menu](docs/images/video.jpg) |

Taken from Dawnpeak running on a PC. The game shown in them belongs to its owners.

## What you need

- **Your own copy of the game (required)**, extracted, with the 1.1.1 update applied: one folder with these two inside.

  ```
  exefs/   main, main.npdm, subsdk0, subsdk1, sdk
  romfs/   bin/, system_resource/
  ```

  Packed copies (`.nsp`, `.xci`) can't be read. Other versions are refused, and damaged files are found before the build
  starts.
- **Windows 10 or 11, 64-bit**, with a processor that has AVX2 (nearly all since 2013) and a graphics card with a Vulkan 1.3
  driver.
- **About 12 GB of free space**: 3 for the build tools, 3 for the build, and 6 more only if your game files are on another
  drive (on the same drive they are linked, not copied).

## Run it from a release

A release has Dawnpeak's source, not a finished game: your PC builds the game once, from your own copy.

1. Open [Releases](https://github.com/SwarritSrivastava/Dawnpeak/releases/latest) and, under **Assets**, download
   **Source code (zip)**.
2. Extract the whole zip (right-click it, **Extract All**) to a folder whose path has no spaces, such as `C:\Games`. Don't
   start anything from inside the zip.
3. Open the extracted folder and drop your own game folder, the one with `exefs` and `romfs` inside, on **`build.bat`**. If
   Windows warns about an unknown publisher, choose **More info**, then **Run anyway**.
4. The first time, it asks to install the build tools (MSYS2 and Python 3.12). Press **Y**. This needs the internet.
5. Wait for `Done in ... min. Start the game with play.bat`. It takes about 10 minutes on a 22-thread laptop with 16 GB of
   memory; an older PC can need much longer. If it stops, run `build.bat` again: it goes on where it was.
6. Start **`play.bat`**. From now on this is all you need. `play.bat --config` opens the configuration screen instead.

**Updating to a newer release:** extract it to a new folder, copy `save/` over from the old one, and `dawnpeak.ini` if it is
there (it holds your settings, once you change one). Then do steps 3 to 6 again. Delete the old folder only once your save
loads in the new one.

**From a clone of this repository** the steps are the same from step 3 on. After pulling changes, run `build.bat` without a
folder: it rebuilds what changed.

More detail, and what to do when something fails: [docs/BUILD.md](docs/BUILD.md).

## Status

It boots, starts a new game, saves, loads and plays at the game's own 30 frames a second. How far the story can be played is
not known yet: expect bugs. The game moves a fixed step with every picture it draws, so it can't run faster than 30.

Tested on Windows with an NVIDIA card. The source also has a Linux platform layer, which nobody has tried with this game.

## Controls

Any controller works; buttons go by position. Keyboard and mouse, all of it changeable in the menu:

| Keys | Switch |
|---|---|
| W A S D / mouse | left stick / camera |
| E / Left Ctrl / F / Space | A / B / X / Y |
| Left Shift | left stick press |
| Left click / right click / middle click | ZR / ZL / right stick press |
| Q / R | L / R |
| Tab, 1, 2, 3 | d-pad up, left, right, down |
| G / M | Plus / Minus |
| C (held) | walk |

The game's button prompts follow the device you used last: keycaps, or your controller's own buttons (Xbox, PlayStation,
Nintendo). F1 or Esc opens the menu (controller: Home / Guide, or Back + Start), F2 frees the mouse, F10 shows the frame rate,
F11 is fullscreen.

Saves are in `save/` and settings in `dawnpeak.ini`, both in this folder. Back up `save/` before deleting anything.

## Your game files stay yours

- `extracted/`, `generated/`, `build/` and `save/` are made from your copy or hold your progress. Git ignores them. They
  contain Nintendo's work: don't upload or share them.
- Issues and pull requests with game files, keys, generated code or links to copies are removed.
- Whether you may dump a game you own depends on where you live; that is your responsibility.

## Credits

- [Savage Wind Recomp](https://github.com/Revivedx/SavageWindRecomp), the project this one was made from, and
  [LAS Recomp](https://github.com/peiikai/LASRecomp) by peiikai, the recompiler and runtime under both (MIT). Notes in the code
  that name *BOTW* are about the game Savage Wind runs: they say where a behaviour of the Switch's graphics library was found.
- [Ryujinx](https://github.com/Ryujinx/Ryujinx) (MIT), [envytools](https://github.com/envytools/envytools) and
  [Switchbrew](https://switchbrew.org): the documentation the shader translator and the system calls were written from.
- Libraries: [SDL 3](https://libsdl.org) (zlib), [FFmpeg](https://ffmpeg.org) (LGPL),
  [Dear ImGui](https://github.com/ocornut/imgui) (MIT),
  [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) (MIT),
  [SMAA](https://github.com/iryoku/smaa) (MIT), [AMD FidelityFX CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS) (MIT),
  [stb](https://github.com/nothings/stb) (public domain / MIT), [shaderc](https://github.com/google/shaderc) (Apache 2.0),
  [Capstone](https://www.capstone-engine.org) (BSD), [Unicorn](https://www.unicorn-engine.org) (GPL 2.0),
  [python-lz4](https://github.com/python-lz4/python-lz4) (BSD).
- Fonts: [Fira Sans](https://github.com/mozilla/Fira) and [Noto Sans Thai](https://github.com/notofonts/thai) (SIL OFL 1.1).
  Colour LUTs from [FreshLUTs](https://freshluts.com) (CC0, `third_party/luts/README.md`).

This project is made with the assistance of AI (Anthropic's Claude), directed and tested by a human.

## License

[MIT](LICENSE) for this project's code and that of the two projects it comes from; `third_party/` keeps its own licenses. It
grants nothing for the game, which stays its owners' property.
