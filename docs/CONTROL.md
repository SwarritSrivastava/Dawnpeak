# Control commands

One list of named commands that more than one front end can run. Today that is a local socket, for scripts, AI agents
and `tools/swctl.py`, and the in-game console. Each command is either player safe (it only reads state or copies text, it cannot break the game)
or developer only.

## Who may run what

| | player safe commands | developer commands |
|---|---|---|
| normal start | yes | no |
| `DAWNPEAK_DEV=1` | yes | yes |
| `DAWNPEAK_CONTROL=<port>` | yes | yes |

A normal start has no socket and no developer commands: they are not listed by `help`, not run, and answer
`Unknown command`. `DAWNPEAK_CONTROL=<port>` also opens the socket, `DAWNPEAK_DEV=1` only unlocks the developer
commands in the in-game console.

The socket listens on `127.0.0.1` only (not reachable from the network). A connection whose first line is an HTTP
request (a web page in a browser on the same machine can send one to `127.0.0.1`) is closed before anything runs.

```
DAWNPEAK_CONTROL=7777 ./dawnpeak        (Windows: set the variable, then start dawnpeak.exe)
python tools/swctl.py state
```

A command is player safe when its entry in the table has the `CONTROL_PLAYER` flag (`runtime/control.h`). Leave the flag
off for anything that writes memory or files, moves things or ends the game.

## The in-game console

The same commands can be typed in the game: press F12 or the key below Esc, left of 1.
The game gets no input while the console is open. The same key, F12 or Esc closes it. Up and Down walk through what you typed,
Tab completes a command, Ctrl+V pastes from the system clipboard, `clear` empties the screen. The console is in English,
like the command names and replies it shows.

It runs the same commands as the socket, with the same rights: a normal start offers only the player safe commands
below, with no socket. Text a command asks to copy (`report`) goes to the system clipboard. `exit` closes the
game the way the window's close button does.

## Player safe commands

| command | what it does |
|---|---|
| `help` | the commands you can use |
| `version` | game version, operating system and architecture |
| `report` | one block for an issue: version, graphics card, processor, memory, frame rate and every setting (copied to the clipboard in the console) |
| `get [key]` | the current settings, or one; keys are `Settings` field names, plus `window_size`, `left_stick_deadzone` and `right_stick_deadzone`. Enum values use lowercase names; values are the configured ones (environment overrides and hardware fallbacks still apply). Read only |
| `state` | frame number, uptime, fps over the last second |
| `exit` | end the game: the console closes the window the normal way, the socket exits at once |

## Developer commands

Only with `DAWNPEAK_CONTROL` or `DAWNPEAK_DEV=1`. Anything that writes memory, moves things or presses buttons is here.

| command | what it does |
|---|---|
| `ping` | Check that the game answers (data: `pong` = true) |
| `shot <file>` | Save a screenshot as PNG, on the machine the game runs on (Vulkan only for now). The file must be a `.png` inside the game's folder: a relative path without `..` |
| `set <key> <value>` | Change a setting in memory. Answers with the new value and `applied: live` or `needs_restart`. Examples: `set antialias smaa`, `set vsync off`. Enums accept names or indices, booleans on/off, true/false or 1/0. Unavailable backend options are rejected. No settings file is written, but a later menu save may keep the change |
| `frames [seconds]` | Frame intervals of the last seconds (default 5, max 60): count, fps average, frame time average, p50, p95, p99 and max, and the number of frames over 33 and 50 ms. Includes pacing and hitches, not GPU time alone |
| `sample start <seconds> [interval_us]` \| `sample status` | Windows only: background stack capture, written to `build/samples.txt` (analyse with `tools/profile_samples.py`). Refuses overlapping captures |
| `vkprof`, `gpuprof` | Only explain how to turn the profilers on, with `DAWNPEAK_VK_PROF` and `DAWNPEAK_GPUPROF_AT` at startup, because they cannot be switched safely at runtime |
| `mem regions` | Readable mappings inside the guest window |
| `mem read <addr> <len> [u8\|u16\|u32\|u64\|s32\|f32\|f64\|hex]` | Read 1 to 4096 bytes |
| `mem write <addr> <type> <value>` | Write one numeric value; rejects inaccessible ranges and values outside the type |
| `mem scan <type> <value> [tolerance] [region=..] [from=.. to=..] [resident=1]`, `mem scan status`, `mem rescan <changed\|unchanged\|increased\|decreased\|equal <v>\|near <v> <tol>>`, `mem list [n]`, `mem reset` | Search guest memory for a value on a background thread and narrow the candidates, like a memory scanner. One session is shared by all clients. Poll `mem scan status` |
| `mem path <root> <target> [depth=1..6] [window=16..65528]` | Find how to reach `target` from the object at `root`, as pointer offsets. Poll `mem path status`. Heap addresses move between runs but layouts do not, so a chain found once keeps working |
| `press <button> [frames]`, `hold <button>`, `release [<button>\|all]`, `stick <l\|r> <x> <y> [frames]`, `input` | Scripted controller input, merged with the real one. Buttons: a b x y l r zl zr plus minus up down left right lstick rstick. Sticks run from -1 to 1, positive y is up |

## Using swctl

`tools/swctl.py` needs only Python 3.8 or later, with no extra packages.

```
swctl help                 every command with its arguments and a one line description
swctl state                frame number, fps, ...
swctl shot out.png         save a screenshot (developer)
swctl --json state         raw reply, for scripts
swctl --port 7777 ...      other port (default: DAWNPEAK_CONTROL, else 7777)
swctl --host 127.0.0.1 ... other host (default: 127.0.0.1)
swctl --timeout 5 ...      connect and reply timeout in seconds (default: 5)
swctl --wait 10 state      retry connecting for up to 10 seconds (default: 0)
```

Options go before the command. The default port uses `DAWNPEAK_CONTROL` only when it is numeric, else 7777.
Ports must be from 1 to 65535. `--wait` retries only connecting, so it never sends a command twice.

Output is plain `key: value` lines, with dotted keys for nested objects and one line per object in a list.
`help` prints an aligned command table. Errors go to stderr. `--json` prints only the original reply line to
stdout, including when the game answers with an error.

Exit code 0 on success, 1 when the game answered with an error, 2 for connection failures, timeouts or invalid
replies. A reply needs its final newline, even if the game closes the connection. With no command, the client
prints usage and suggests `help`.

## Protocol

TCP, text, one request per line, one reply per line, UTF-8, `\n` line ends. Several requests may be sent over one
connection; replies come in the same order.

Request: the command and its arguments separated by spaces. Double quotes keep spaces inside one argument, and
`\"` and `\\` work inside them.

```
get vsync
state
```

Reply: one JSON object.

```
{"ok":true,"data":{"vsync":"on"}}
{"ok":false,"error":"Unknown setting: x"}
```

A command that gives no data answers `{"ok":true,"data":{}}`. Commands run once per presented frame, on the thread
that presents, so they never run in the middle of a frame; a reply can take up to one frame. Unknown commands answer
an error that says so.

Always there: `help` (data: `commands`, a list of `{"name","args","help"}`) and `exit` (ends the game; no data).

## Adding a command

Write a handler in `runtime/control_game.c`, answer with `control_field_*()` for the data and `control_fail()` for an
error, and add it to the table at the bottom with `CONTROL_PLAYER` if it is player safe. `help` and this page pick it up
from there. `control_text()` and `control_copy()` are for front ends that print text or use a clipboard, and are
ignored by the socket.

`make test-control` covers the command layer: who may run what, the queue and the replies.
