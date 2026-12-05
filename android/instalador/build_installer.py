#!/usr/bin/env python3
# Builds the installer APK of the Android port (android/PLAN_INSTALADOR.md), the one meant for GitHub releases.
# It contains NOTHING from the game: only Termux packages (clang, lld, Python and their libraries), SDL2, the port's
# runtime compiled from runtime/ (libtttrt.a), tools/at3_to_wav.cpp, and the files git tracks in the repo's own folders
# (recompiler/, patchers/, games/, runtime/, tools/). The user's ISO and EBOOT become the game on the phone.
#   build_installer.py [--tools DIR] [--out FILE] [-j N]
# Needs the same Termux packages as android/build_apk.py. Signs with apk-tools/tttrecomp-release.keystore (made the
# first time): keep it, every update of the app must be signed with the same key.
import argparse, glob, os, shutil, subprocess, sys, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'android'))
sys.path.insert(0, HERE)
from build_apk import fetch, run, PREFIX  # noqa: E402
import rt_lib  # noqa: E402
from toolchain import LIB, PYVER, EXES, PY_SKIP_EXT, closure, fix_elf, apk_name, sysroot_zip, python_zip  # noqa: E402

# what tools/build_from_iso.py copies into the install folder (its OWN list)
REPO_DIRS = ['recompiler', 'patchers', 'games', 'runtime', 'tools']
NEVER = ('game/', 'assets/', 'generated/')


def repo_zip(dst, rt_lib_a):
    """The repo's own folders as git tracks them (so nothing local, nothing from the game), plus the prebuilt runtime."""
    files = subprocess.run(['git', '-C', ROOT, 'ls-files', '-z', '--'] + REPO_DIRS, capture_output=True, check=True).stdout
    files = [f for f in files.decode('utf-8').split('\0') if f]
    bad = [f for f in files if f.startswith(NEVER)]
    if bad or not files:
        sys.exit('repo.zip: rutas prohibidas o lista vacia: %s' % bad[:5])
    n = 0
    with zipfile.ZipFile(dst, 'w', zipfile.ZIP_DEFLATED) as z:
        for f in files:
            p = os.path.join(ROOT, f)
            if os.path.isfile(p):
                z.write(p, 'repo/' + f)
                n += 1
        z.write(rt_lib_a, 'rt/libtttrt.a')
    print('repo.zip: %d archivos del repo + libtttrt.a' % n)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--tools', default=os.path.join(ROOT, '..', 'apk-tools'))
    ap.add_argument('--out', default=None)
    ap.add_argument('-j', type=int, default=2)
    a = ap.parse_args()
    tools = os.path.abspath(a.tools)
    jar, sdl = fetch(tools)
    b = os.path.join(tools, 'build_inst')
    for d in ('apk', 'assets', 'tmp', 'classes', 'dex'):
        shutil.rmtree(os.path.join(b, d), ignore_errors=True)
    libs = os.path.join(b, 'apk', 'lib')
    assets = os.path.join(b, 'assets')
    tmp = os.path.join(b, 'tmp')
    for d in (libs, assets, tmp):
        os.makedirs(d)

    # 1. sysroot (the same headers the phone compiles with) and, unpacked, the compiler line for this machine's builds
    sysroot_zip(os.path.join(assets, 'sysroot.zip'))
    sx = os.path.join(b, 'sysroot')
    shutil.rmtree(sx, ignore_errors=True)
    with zipfile.ZipFile(os.path.join(assets, 'sysroot.zip')) as z:
        z.extractall(sx)
    cxx = ['clang++', '--target=aarch64-linux-android30', '--sysroot=' + os.path.join(sx, 'sr'), '-resource-dir=' + os.path.join(sx, 'res')]

    # 2. SDL2 for Android, the runtime archive, and the audio decoder (it runs during the build: it must be an exe in the APK)
    run([sys.executable, os.path.join(ROOT, 'android', 'build_sdl.py'), sdl, os.path.join(tools, 'build', 'sdl'), '-j', str(a.j)])
    lib_a = rt_lib.build(sdl, os.path.join(b, 'rt'), cxx, a.j)
    run(cxx + ['-O2', '-std=c++17', '-w', '-fPIE', '-pie', '-I' + os.path.join(ROOT, 'runtime'),
               os.path.join(ROOT, 'tools', 'at3_to_wav.cpp'), '-o', os.path.join(libs, 'libtc_at3.so')])

    # 3. native libraries: compiler/linker/Python and what they need, the game's own dependencies
    exes = {k: os.path.realpath(os.path.join(PREFIX, v)) for k, v in EXES.items()}
    pyext = [p for p in glob.glob(os.path.join(LIB, 'python' + PYVER, 'lib-dynload', '*.so'))
             if not os.path.basename(p).split('.')[0].startswith(PY_SKIP_EXT)]
    # libcurl: the game's online play and mod library (the runtime is built with TTT_CURL, android/rt_lib.py)
    deps = closure(list(exes.values()) + pyext + [os.path.join(LIB, 'libandroid-execinfo.so'), os.path.join(LIB, 'libcurl.so')])
    renames = {n: apk_name(n) for n in deps}
    for n, p in sorted(deps.items()):
        q = os.path.join(libs, renames[n])
        shutil.copy(p, q)
        fix_elf(q, renames, renames[n] if renames[n] != n else None)
    for k, p in exes.items():
        shutil.copy(p, os.path.join(libs, k))
        fix_elf(os.path.join(libs, k), renames)
    for f in ('libandroid-execinfo.so', 'libcurl.so'):
        shutil.copy(os.path.join(LIB, f), os.path.join(libs, f))
        fix_elf(os.path.join(libs, f), renames)
    shutil.copy(os.path.join(tools, 'build', 'sdl', 'libSDL2.so'), libs)
    for f in ('libSDL2.so', 'libtc_at3.so'):
        fix_elf(os.path.join(libs, f), renames)
    print('bibliotecas: ' + ', '.join(sorted(os.listdir(libs))))

    # 4. assets: Python's standard library, the repo's folders + runtime
    python_zip(os.path.join(assets, 'python.zip'), renames, tmp)
    repo_zip(os.path.join(assets, 'repo.zip'), lib_a)

    # 5. Java: SDL's activity, the game's TTTActivity, the installer
    jsrc = glob.glob(os.path.join(sdl, 'android-project', 'app', 'src', 'main', 'java', 'org', 'libsdl', 'app', '*.java'))
    jsrc += glob.glob(os.path.join(ROOT, 'android', 'java', '**', '*.java'), recursive=True)
    jsrc += glob.glob(os.path.join(HERE, 'java', '**', '*.java'), recursive=True)
    cls, dex = os.path.join(b, 'classes'), os.path.join(b, 'dex')
    os.makedirs(cls)
    os.makedirs(dex)
    run(['javac', '-nowarn', '--release', '8', '-classpath', jar, '-d', cls] + jsrc)
    run(['d8', '--release', '--min-api', '30', '--lib', jar, '--output', dex] +
        glob.glob(os.path.join(cls, '**', '*.class'), recursive=True))

    # 6. APK
    base = os.path.join(b, 'base.apk')
    run(['aapt', 'package', '-f', '-M', os.path.join(HERE, 'AndroidManifest.xml'), '-I', jar, '-F', base], stderr=subprocess.DEVNULL)
    unaligned = os.path.join(b, 'unaligned.apk')
    shutil.copy(base, unaligned)
    with zipfile.ZipFile(unaligned, 'a', zipfile.ZIP_DEFLATED) as z:
        z.write(os.path.join(dex, 'classes.dex'), 'classes.dex')
        for f in sorted(os.listdir(libs)):
            z.write(os.path.join(libs, f), 'lib/arm64-v8a/' + f)
        for f in sorted(os.listdir(assets)):
            z.write(os.path.join(assets, f), 'assets/' + f, compress_type=zipfile.ZIP_STORED)
    aligned = os.path.join(b, 'aligned.apk')
    run(['zipalign', '-f', '-p', '4', unaligned, aligned])
    ks = os.path.join(tools, 'tttrecomp-release.keystore')
    if not os.path.isfile(ks):
        run(['keytool', '-genkeypair', '-keystore', ks, '-storepass', 'tttrecomp', '-keypass', 'tttrecomp', '-alias', 'tttrecomp',
             '-keyalg', 'RSA', '-keysize', '3072', '-validity', '20000', '-dname', 'CN=TTTRecomp Android installer'])
        print('AVISO: clave nueva %s; guardala: las actualizaciones de la app deben firmarse con ella' % ks)
    apk = os.path.abspath(a.out or os.path.join(tools, 'TTTRecomp-installer.apk'))
    run(['apksigner', 'sign', '--ks', ks, '--ks-pass', 'pass:tttrecomp', '--out', apk, aligned])
    with zipfile.ZipFile(apk) as z:
        bad = [n for n in z.namelist() if n.startswith(tuple('assets/' + x for x in NEVER))]
    if bad:
        sys.exit('la APK lleva archivos prohibidos: %s' % bad[:5])
    print('listo: %s (%.1f MB)' % (apk, os.path.getsize(apk) / 1048576))


if __name__ == '__main__':
    main()
