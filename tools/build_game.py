"""Builds the game for this PC from your own extracted copy (build.bat runs this).

Usage: build_game.py [folder] [--jobs N] [--check]

folder: where your extracted game is: the folder that holds exefs/ and romfs/ (or one with it a level or two inside).
Without one: the files of an earlier build (extracted/), else it asks. --check only checks the files.

What it does, each step skipped when it is already done, so an interrupted build goes on where it stopped:
  1. checks the files: the right game and version, the code modules undamaged, the data folders all there
  2. puts them in extracted/ (hard links on the same drive, which take no space; copies otherwise). Yours stay as they are
  3. compiles the app (build/dawnpeak.exe)
  4. recompiles the game's code to C (generated/) and compiles that (build/swgame.dll)
Nothing is downloaded and nothing leaves the computer. The game is not included: without your own copy there is nothing to build.
"""
import argparse
import ctypes
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import time

import layout
from nso import header

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXTRACTED = os.path.join(ROOT, 'extracted')
GENERATED = os.path.join(ROOT, 'generated')
BUILD = os.path.join(ROOT, 'build')
LOG = os.path.join(BUILD, 'build.log')
WINDOWS = sys.platform == 'win32'
MSYS = r'C:\msys64'
LIBRARY = 'swgame.dll' if WINDOWS else 'swgame.so'
APP = 'dawnpeak.exe' if WINDOWS else 'dawnpeak'

MODULES = ['main'] + layout.GAME_SUBSDKS + ['sdk']
ROMFS_DIRS = ['bin/' + d for d in ('appli', 'archive', 'chara', 'demo', 'effect', 'event', 'field', 'flagwork', 'font',
                                   'message', 'misc', 'pml', 'pokemon', 'sound', 'trainer')] + ['system_resource']
PACKED = ('.nsp', '.xci', '.nsz', '.xcz', '.nca')
GEN_SOURCES = ['gen.py', 'lifter.py', 'analyze.py', 'nso.py', 'passes.py', 'simd_c.py', 'layout.py',
               '../runtime/hle/hle_symbols.txt']


class BuildError(Exception):
    pass


# ------------------------------------------------------------------ the game files
def find_game(folder):
    """The folder with exefs/ and romfs/ at `folder` or up to two levels inside it."""
    level = [os.path.abspath(folder)]
    if not os.path.isdir(level[0]):
        raise BuildError(f'There is no folder {level[0]}')
    for _ in range(3):
        for d in level:
            if os.path.isdir(os.path.join(d, 'exefs')) and os.path.isdir(os.path.join(d, 'romfs')):
                return d
        inner = []
        for d in level:
            try:
                inner += [e.path for e in os.scandir(d) if e.is_dir()]
            except OSError:  # (a folder we may not read)
                pass
        level = inner[:2000]
    if any(f.lower().endswith(PACKED) for f in os.listdir(folder)):
        raise BuildError('That folder has a packed copy of the game. This needs it extracted: a folder with exefs and '
                         'romfs inside, with the 1.1.1 update applied.')
    raise BuildError(f'No exefs and romfs folders in {folder}')


def check_module(path):
    """Compares an NSO's three segments with the SHA-256 its own header has for them."""
    import lz4.block
    name = os.path.basename(path)
    with open(path, 'rb') as f:
        raw = f.read()
    if len(raw) < 0x100 or raw[:4] != b'NSO0':
        raise BuildError(f'exefs/{name} is not a Switch code module')
    flags = struct.unpack_from('<I', raw, 0xC)[0]
    for i, segment in enumerate(('text', 'rodata', 'data')):
        offset, _, size = struct.unpack_from('<III', raw, 0x10 + 0x10 * i)
        packed = struct.unpack_from('<I', raw, 0x60 + 4 * i)[0]
        try:
            data = raw[offset:offset + (packed if flags >> i & 1 else size)]
            if flags >> i & 1:
                data = lz4.block.decompress(data, uncompressed_size=size)
        except lz4.block.LZ4BlockError:
            data = b''
        if len(data) != size or (flags >> (3 + i) & 1 and hashlib.sha256(data).digest() != raw[0xA0 + 0x20 * i:][:0x20]):
            raise BuildError(f'exefs/{name} is damaged ({segment}). Extract the game again.')


def check_game(game):
    exefs, romfs = os.path.join(game, 'exefs'), os.path.join(game, 'romfs')
    missing = [f'exefs/{n}' for n in MODULES + ['main.npdm'] if not os.path.isfile(os.path.join(exefs, n))]
    missing += [f'romfs/{d}/' for d in ROMFS_DIRS if not os.path.isdir(os.path.join(romfs, *d.split('/')))]
    if missing:
        raise BuildError('These are missing from your game files:\n    ' + '\n    '.join(missing))
    for n in MODULES:
        check_module(os.path.join(exefs, n))
    build_id = header(os.path.join(exefs, 'main'))['build_id'][:16]
    if build_id != layout.GAME_MAIN_ID:
        raise BuildError('This is not Pokemon Legends: Arceus 1.1.1, the only version that works.\n'
                         f'    its main module is {build_id}, 1.1.1 has {layout.GAME_MAIN_ID}\n'
                         '    An original 1.0.0 copy needs the 1.1.1 update applied when it is extracted.')
    layout.checked(exefs)


def same_file(a, b):
    try:
        x, y = os.stat(a), os.stat(b)
    except OSError:
        return False
    return os.path.samestat(x, y) or (x.st_size == y.st_size and int(x.st_mtime) == int(y.st_mtime))


def place(game):
    """The game files into extracted/, linked where the drive allows it."""
    if os.path.exists(EXTRACTED) and os.path.samefile(game, EXTRACTED):
        return
    todo, size = [], 0
    for part in ('exefs', 'romfs'):
        for d, _, names in os.walk(os.path.join(game, part)):
            for n in names:
                src = os.path.join(d, n)
                dst = os.path.join(EXTRACTED, os.path.relpath(src, game))
                if not same_file(src, dst):
                    todo.append((src, dst))
                    size += os.path.getsize(src)
    if not todo:
        return
    linked = True
    for i, (src, dst) in enumerate(todo):
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if os.path.lexists(dst):
            os.remove(dst)
        if linked:
            try:
                os.link(src, dst)
                continue
            except OSError:  # another drive, or a file system without them
                linked = False
                if shutil.disk_usage(ROOT).free < size + (4 << 30):
                    raise BuildError(f'Copying the game files here needs {size / 2**30 + 4:.0f} GB free on this drive.')
        part = dst + '.part'  # (an interrupted copy is never taken for the file)
        shutil.copy2(src, part)
        os.replace(part, dst)
        if i % 200 == 0:
            progress(f'copying {i}/{len(todo)}')
    progress('')
    print(f'   {len(todo)} files {"linked (they take no extra space)" if linked else "copied"}')


# ------------------------------------------------------------------ building
def progress(text):
    if sys.stdout.isatty():
        print('\r   ' + text.ljust(70), end='\r' if not text else '', flush=True)


def free_memory():
    if not WINDOWS:
        return os.sysconf('SC_AVPHYS_PAGES') * os.sysconf('SC_PAGE_SIZE')

    class Status(ctypes.Structure):
        _fields_ = [('length', ctypes.c_ulong), ('load', ctypes.c_ulong)] + [
            (n, ctypes.c_ulonglong) for n in ('total', 'free', 'page_total', 'page_free', 'virt_total', 'virt_free', 'ext')]
    s = Status(length=ctypes.sizeof(Status))
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(s))
    return s.free


def default_jobs():
    """A compile takes ~100 MB (a few files 600): as many as fit the free memory, leaving two threads for the PC."""
    return max(2, min((os.cpu_count() or 4) - 2, int(free_memory() / 300e6)))


def tools_env():
    env = dict(os.environ)
    if WINDOWS:
        env['PATH'] = os.pathsep.join([MSYS + r'\ucrt64\bin', MSYS + r'\usr\bin', env.get('PATH', '')])
        env['MSYSTEM'] = 'UCRT64'
    return env


def make(jobs, *targets, objects=None):
    """Runs make with its output in build/build.log. objects: (folder, how many) to show how far it is."""
    env = tools_env()
    cmd = [os.path.join(MSYS, 'usr', 'bin', 'make.exe') if WINDOWS else 'make', f'-j{jobs}']
    if WINDOWS:  # (the compiler's temporary files: MSYS would hand it a /tmp it can't open)
        tmp = os.path.join(BUILD, 'tmp')
        os.makedirs(tmp, exist_ok=True)
        cmd += [f'{v}=' + tmp.replace('\\', '/') for v in ('TMP', 'TEMP', 'TMPDIR')]
    start = time.time()
    with open(LOG, 'a', encoding='utf-8') as log:
        log.write(f'\n==== make {" ".join(targets)}\n')
        log.flush()
        at = log.tell()
        p = subprocess.Popen(cmd + list(targets), cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
        first = None
        while True:
            try:
                p.wait(5)
                break
            except subprocess.TimeoutExpired:
                text = f'{(time.time() - start) / 60:.0f} min'
                if objects:
                    done = sum(n.endswith('.o') for _, _, names in os.walk(objects[0]) for n in names)
                    first = first or (time.time(), done)
                    rate = (done - first[1]) / max(time.time() - first[0], 1)
                    text = f'{done}/{objects[1]} files, {text}'
                    if rate > 0 and time.time() - first[0] > 20:
                        text += f', about {(objects[1] - done) / rate / 60 + 0.5:.0f} min left'
                progress(text)
    progress('')
    if p.returncode:
        with open(LOG, encoding='utf-8', errors='replace') as f:
            f.seek(at)
            lines = f.read().splitlines()
        errors = [l for l in lines if re.search(r'error|\*\*\*|not found|No such file', l)] or lines
        raise BuildError('The build stopped:\n    ' + '\n    '.join(errors[:12]) + f'\n  The whole log: {LOG}')
    return time.time() - start


def check_tools():
    if not WINDOWS:
        return
    ucrt = os.path.join(MSYS, 'ucrt64')
    need = {'make': os.path.join(MSYS, 'usr', 'bin', 'make.exe'), 'clang': ucrt + r'\bin\clang.exe',
            'lld': ucrt + r'\bin\ld.lld.exe', 'SDL3': ucrt + r'\include\SDL3\SDL.h',
            'FFmpeg': ucrt + r'\include\libavformat\avformat.h', 'Vulkan': ucrt + r'\include\vulkan\vulkan.h',
            'shaderc': ucrt + r'\include\shaderc\shaderc.h', 'Vulkan Memory Allocator': ucrt + r'\include\vma\vk_mem_alloc.h'}
    missing = [n for n, path in need.items() if not os.path.isfile(path)]
    if missing:
        raise BuildError('Missing build tools: ' + ', '.join(missing) + '. Run tools\\setup_windows.ps1 (README, "Building").')


def generator_id():
    """What generated/ is made from: the generator and the game's modules."""
    h = hashlib.sha256()
    for path in ([os.path.join(ROOT, 'tools', *f.split('/')) for f in GEN_SOURCES] +
                 [os.path.join(EXTRACTED, 'exefs', n) for n in MODULES]):
        with open(path, 'rb') as f:
            h.update(f.read())
    return h.hexdigest()


def generate():
    stamp, want = os.path.join(GENERATED, 'made_from.txt'), generator_id()
    try:
        with open(stamp) as f:
            if f.read() == want:
                return None
    except OSError:
        pass
    if os.path.exists(stamp):
        os.remove(stamp)
    seconds = make(len(MODULES), 'gen')
    with open(stamp, 'w') as f:
        f.write(want)
    return seconds


def step(n, text):
    print(f'\n[{n}/4] {text}', flush=True)


def ask():
    print('You need your own copy of the game: it is not included. Choose the folder with it extracted (exefs and romfs inside).')
    try:
        import tkinter
        from tkinter import filedialog
        window = tkinter.Tk()
        window.withdraw()
        window.attributes('-topmost', True)
        folder = filedialog.askdirectory(title='Your extracted Pokemon Legends: Arceus (exefs and romfs inside)')
        window.destroy()
    except Exception:  # (no tkinter, no display)
        folder = input('Folder: ').strip().strip('"')
    if not folder:
        raise BuildError('No folder chosen.')
    return folder


def main():
    ap = argparse.ArgumentParser(description='Builds the game for this PC from your own extracted copy.')
    ap.add_argument('folder', nargs='?', help='the folder with exefs/ and romfs/ (default: the files already set up)')
    ap.add_argument('--jobs', type=int, help='compiles at the same time (default: what the free memory allows)')
    ap.add_argument('--check', action='store_true', help='only check the game files')
    args = ap.parse_args()
    if not args.check:
        check_tools()
    if ' ' in ROOT:
        raise BuildError(f'The path of this project has a space in it, which make cannot handle: {ROOT}\n'
                         '    Move it somewhere like C:\\Games\\Dawnpeak.')
    ready = os.path.isdir(os.path.join(EXTRACTED, 'exefs'))
    start = time.time()

    step(1, 'Checking your game files')
    game = find_game(args.folder or (EXTRACTED if ready else ask()))
    check_game(game)
    print(f'   Pokemon Legends: Arceus 1.1.1, complete: {game}')
    if args.check:
        return

    step(2, 'Setting them up')
    place(game)
    print(f'   ready in {EXTRACTED}')

    os.makedirs(BUILD, exist_ok=True)
    open(LOG, 'w').close()
    jobs = args.jobs or default_jobs()
    step(3, f'Building the app ({jobs} compiles at a time)')
    print(f'   done in {make(jobs, "build/" + APP) / 60:.1f} min')

    step(4, 'Building the game code (the long part; you can stop and run this again to go on)')
    seconds = generate()
    print('   already recompiled to C' if seconds is None else f'   recompiled to C in {seconds / 60:.1f} min')
    files = sum(n.endswith('.c') for _, _, names in os.walk(GENERATED) for n in names)
    print(f'   compiled in {make(jobs, objects=(os.path.join(BUILD, "obj"), files)) / 60:.1f} min')
    if not os.path.isfile(os.path.join(BUILD, LIBRARY)):
        raise BuildError(f'{LIBRARY} was not made. The log: {LOG}')
    print(f'\nDone in {(time.time() - start) / 60:.0f} min. Start the game with ' +
          ('play.bat' if WINDOWS else './build/dawnpeak extracted --play'))


if __name__ == '__main__':
    try:
        main()
    except (BuildError, layout.LayoutError) as e:
        sys.exit(f'\nERROR: {e}')
    except KeyboardInterrupt:
        sys.exit('\nStopped. Run it again to go on from here.')
