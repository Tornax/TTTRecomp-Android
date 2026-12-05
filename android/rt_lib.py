#!/usr/bin/env python3
# The port's runtime (repo code only, nothing from the game) as a static library for Android apps: libtttrt.a.
# The game's translated code (generated/src: f_*.cpp, b*.cpp, tablas.cpp, game_data.cpp) only needs runtime/psp.h and
# runtime/cpu/vfpu_exec.h, and the runtime only reads 9 data tables from it (BANKS, IMPORTS, GAME_CONV60...), so the
# runtime can be compiled once, shipped inside the installer app, and linked with the game's objects on the phone:
#   libmain.so = game objects + --whole-archive libtttrt.a + libSDL2.so (+ libc++_shared, libandroid-execinfo, libdl, liblog)
# The source list comes from the Makefile template in recompiler/generator.py, so it follows upstream's changes.
#   rt_lib.py SDL_SRC OUT_DIR [-j N] [--cxx "clang++ ..."]   (normally called from build_apk.py / the installer build)
import argparse, concurrent.futures, glob, os, re, shutil, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
RT = os.path.join(ROOT, 'runtime')
# compile flags of the runtime inside an app (TTT_APK: SDLActivity entry point, data folder from TTT_DATA_DIR; TTT_CURL:
# online play and the mod library over libcurl, net/online_curl.inc)
RT_FLAGS = ['-O2', '-std=c++17', '-fno-strict-aliasing', '-w', '-fPIC', '-fno-emulated-tls', '-DTTT_SDL=1', '-DTTT_APK=1', '-DTTT_CURL=1']
JUICE_FLAGS = ['-x', 'c', '-O2', '-w', '-fPIC', '-DJUICE_STATIC', '-DNO_SERVER']
# (the game's translated code is compiled on the phone by tools/build_from_iso.py, build_app)


def sources():
    """(object name, source) of the runtime, as generator.py's Makefile builds them (main.o is the PC console entry: no)."""
    txt = open(os.path.join(ROOT, 'recompiler', 'generator.py'), encoding='utf-8').read()
    out = []
    for name, src in re.findall(r"'(\w+)\.o: \.\./\.\./runtime/([\w/]+\.cpp)", txt):
        if name != 'main' and (name, src) not in out:
            out.append((name, src))
    if not any(n == 'boot' for n, _ in out) or len(out) < 8:
        sys.exit('rt_lib: no reconozco la plantilla del Makefile en recompiler/generator.py')
    jdir = os.path.join(RT, 'net', 'juice')
    out += [('j_' + f[:-2], 'net/juice/' + f) for f in sorted(os.listdir(jdir)) if f.endswith('.c')]
    return out


def build(sdl_src, out, cxx=('clang++',), jobs=2, log=print):
    """Compiles the runtime against SDL's own headers and archives it as OUT/libtttrt.a (only what changed)."""
    obj = os.path.join(out, 'rt_obj')
    os.makedirs(obj, exist_ok=True)
    inc = ['-I' + RT, '-I' + os.path.join(sdl_src, 'include')]
    # backtrace() (crash log): bionic has it only from API 33; Termux's libandroid-execinfo provides it (the APK carries
    # its .so). Only its header is needed here, alone, so nothing else from Termux's include folder leaks in.
    # libcurl's headers likewise (the library itself travels in the APK, android/build_apk.py and the installer)
    pre = os.path.join(os.environ.get('PREFIX', '/data/data/com.termux/files/usr'), 'include')
    ei, cu = os.path.join(pre, 'execinfo.h'), os.path.join(pre, 'curl')
    if not os.path.isfile(os.path.join(cu, 'curl.h')):
        sys.exit('rt_lib: faltan las cabeceras de libcurl (pkg install libcurl)')
    os.makedirs(os.path.join(out, 'inc'), exist_ok=True)
    shutil.copytree(cu, os.path.join(out, 'inc', 'curl'), dirs_exist_ok=True)
    if os.path.isfile(ei):
        shutil.copy(ei, os.path.join(out, 'inc', 'execinfo.h'))
    inc.append('-I' + os.path.join(out, 'inc'))
    newest_hdr = max(os.path.getmtime(os.path.join(d, f)) for d, _, fs in os.walk(RT) for f in fs
                     if f.endswith(('.h', '.inc', '.hpp')))
    # objects built with other flags or another compiler line are stale too (dates alone would keep them)
    stamp = os.path.join(obj, 'flags.txt')
    want = ' '.join(list(cxx) + RT_FLAGS + JUICE_FLAGS)
    if not os.path.isfile(stamp) or open(stamp).read() != want:
        for f in glob.glob(os.path.join(obj, '*.o')):
            os.remove(f)
        open(stamp, 'w').write(want)
    jobs_l = []
    for name, src in sources():
        s, o = os.path.join(RT, src), os.path.join(obj, name + '.o')
        if os.path.exists(o) and os.path.getmtime(o) >= max(os.path.getmtime(s), newest_hdr):
            continue
        if src.endswith('.c'):
            cmd = list(cxx) + JUICE_FLAGS + ['-I' + os.path.join(RT, 'net', 'juice'), '-c', s, '-o', o]
        else:
            cmd = list(cxx) + RT_FLAGS + inc + ['-c', s, '-o', o]
        jobs_l.append((name, cmd))

    def one(j):
        r = subprocess.run(j[1], capture_output=True, text=True)
        return j[0], r.returncode, r.stdout + r.stderr

    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex:
        for name, rc, txt in ex.map(one, jobs_l):
            log('runtime: %s.o%s' % (name, '' if rc == 0 else ' FALLO\n' + txt[-3000:]))
            if rc:
                sys.exit('rt_lib: fallo compilando %s' % name)
    lib = os.path.join(out, 'libtttrt.a')
    objs = [os.path.join(obj, n + '.o') for n, _ in sources()]
    if jobs_l or not os.path.exists(lib):
        if os.path.exists(lib):
            os.remove(lib)
        subprocess.run(['llvm-ar', 'rcs', lib] + objs, check=True)
    return lib


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('sdl_src')
    ap.add_argument('out')
    ap.add_argument('-j', type=int, default=2)
    ap.add_argument('--cxx', default='clang++')
    a = ap.parse_args()
    print(build(a.sdl_src, a.out, a.cxx.split(), a.j))


if __name__ == '__main__':
    main()
