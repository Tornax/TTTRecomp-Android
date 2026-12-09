#!/usr/bin/env python3
# Builds a personal APK of the port on the phone itself (Termux), without Gradle or a PC:
#   libSDL2.so (SDL's Android backend, android/build_sdl.py) + libmain.so (the objects already compiled by
#   tools/build_from_iso.py, plus boot/window rebuilt with -DTTT_APK=1) + SDLActivity (javac + d8) + aapt/zipalign/apksigner.
# The game data is NOT packed: the APK reads game/ and assets/ from /storage/emulated/0/TTTRecomp (android/install_data.sh).
# The native code comes from the user's own EBOOT: the APK is for that user's devices only, never to be shared.
#   build_apk.py [--tools DIR] [--out FILE] [-j N] [--libmain FILE (already linked, e.g. by build_from_iso.py's app mode)]
# Needs: pkg install openjdk-17 aapt d8 apksigner patchelf ndk-multilib; downloads android.jar and SDL2 into --tools.
import argparse, glob, os, shutil, subprocess, sys, tarfile, urllib.request, zipfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
SDL_VER = '2.32.10'
SDL_URL = 'https://github.com/libsdl-org/SDL/releases/download/release-%s/SDL2-%s.tar.gz' % (SDL_VER, SDL_VER)
PLATFORM_URL = 'https://dl.google.com/android/repository/platform-35_r02.zip'
PREFIX = os.environ.get('PREFIX', '/data/data/com.termux/files/usr')
NDK = os.path.join(PREFIX, 'opt', 'ndk-multilib', 'aarch64-linux-android', 'lib')


def run(cmd, **kw):
    print('$ ' + ' '.join(cmd) if len(' '.join(cmd)) < 300 else '$ ' + ' '.join(cmd)[:300] + ' ...', flush=True)
    r = subprocess.run(cmd, **kw)
    if r.returncode:
        sys.exit('fallo: %s' % cmd[0])
    return r


def fetch(tools):
    jar = os.path.join(tools, 'android-35', 'android.jar')
    if not os.path.isfile(jar):
        z = os.path.join(tools, 'platform-35.zip')
        print('descargando android.jar (plataforma 35 del SDK de Android)')
        urllib.request.urlretrieve(PLATFORM_URL, z)
        with zipfile.ZipFile(z) as f:
            f.extract('android-35/android.jar', tools)
        os.remove(z)
    sdl = os.path.join(tools, 'src', 'SDL2-' + SDL_VER)
    if not os.path.isdir(sdl):
        t = os.path.join(tools, 'SDL2-%s.tar.gz' % SDL_VER)
        print('descargando SDL2 %s' % SDL_VER)
        urllib.request.urlretrieve(SDL_URL, t)
        with tarfile.open(t) as f:
            f.extractall(os.path.join(tools, 'src'))
    return jar, sdl


def link_libmain(a, gen, sdl, b, so):
    obj = os.path.join(b, 'obj')
    os.makedirs(obj, exist_ok=True)
    flags = ['-O2', '-std=c++17', '-fno-strict-aliasing', '-w', '-fPIC', '-I' + os.path.join(ROOT, 'runtime'), '-I' + gen,
             '-DTTT_SDL=1', '-DTTT_APK=1', '-DTTT_CURL=1', '-fno-emulated-tls', '-I' + os.path.join(sdl, 'include')]
    prof = os.path.join(ROOT, 'generated', 'pgo.profdata')
    if os.path.isfile(prof):   # PGO, as in mk_termux.sh
        flags += ['-fprofile-use=' + prof, '-mllvm', '-pgso=false']
        print('PGO: ' + prof)
    # gpu and online too: they have thread_local variables, and the Termux objects use the executable-only TLS model
    rebuilt = ('boot', 'window', 'gpu', 'online')
    for name, srcf in (('boot', 'core/boot.cpp'), ('window', 'ui/window.cpp'), ('gpu', 'gpu/gpu.cpp'), ('online', 'net/online.cpp')):
        run(['clang++'] + flags + ['-c', os.path.join(ROOT, 'runtime', srcf), '-o', os.path.join(obj, name + '.o')])
    objs = [o for o in sorted(glob.glob(os.path.join(gen, '*.o'))) if os.path.basename(o)[:-2] not in rebuilt]
    objs += [os.path.join(obj, n + '.o') for n in rebuilt]
    run(['clang++', '-shared', '-Wl,-Bsymbolic', '-Wl,-soname,libmain.so', '-o', so] + objs +
        ['-L' + os.path.join(b, 'sdl'), '-lSDL2', '-L' + NDK, '-L' + os.path.join(PREFIX, 'lib'), '-lcurl', '-landroid-execinfo', '-ldl', '-llog'])


SYSTEM_LIBS = {'libc.so', 'libm.so', 'libdl.so', 'liblog.so', 'libandroid.so'}


def elf_dyn(path, tag):
    out = subprocess.run(['readelf', '-d', path], capture_output=True, text=True).stdout
    return [l.split('[')[1].rstrip(']') for l in out.splitlines() if '(%s)' % tag in l]


def bundle_tree(libs, root):
    """Copies Termux's `root` (e.g. libcurl.so, for online play) and every library it needs into the APK. Android only
    unpacks lib*.so files: a versioned name (libssl.so.3) becomes libssl3.so, in its SONAME and in every NEEDED entry."""
    new = lambda n: n if n.endswith('.so') else n.split('.so.')[0] + n.split('.so.')[1].replace('.', '_') + '.so'
    seen, todo = [], [root]
    while todo:
        n = todo.pop()
        if n in seen or n in SYSTEM_LIBS or os.path.isfile(os.path.join(libs, n)):
            continue
        seen.append(n)
        src = os.path.realpath(os.path.join(PREFIX, 'lib', n))
        dst = os.path.join(libs, new(n))
        shutil.copy(src, dst)
        os.chmod(dst, 0o755)
        todo += elf_dyn(dst, 'NEEDED')
    for f in glob.glob(os.path.join(libs, '*.so')):
        for n in elf_dyn(f, 'NEEDED'):
            if n != new(n):
                run(['patchelf', '--replace-needed', n, new(n), f])
        for n in elf_dyn(f, 'SONAME'):
            if n != new(n):
                run(['patchelf', '--set-soname', new(n), f])
    print('en el APK con %s: %s' % (root, ', '.join(new(n) for n in seen)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--tools', default=os.path.join(ROOT, '..', 'apk-tools'))
    ap.add_argument('--out', default=None)
    ap.add_argument('-j', type=int, default=2)
    ap.add_argument('--libmain', help='libmain.so ya enlazado (p. ej. el del modo app de build_from_iso.py) en lugar de enlazarlo aqui')
    a = ap.parse_args()
    tools = os.path.abspath(a.tools)
    os.makedirs(tools, exist_ok=True)
    gen = os.path.join(ROOT, 'generated', 'src')
    if not a.libmain and not os.path.isfile(os.path.join(gen, 'tttrecomp')):
        sys.exit('compila primero el port: python3 tools/build_from_iso.py ...')
    jar, sdl = fetch(tools)
    b = os.path.join(tools, 'build')
    libs = os.path.join(b, 'apk', 'lib', 'arm64-v8a')
    shutil.rmtree(os.path.join(b, 'apk'), ignore_errors=True)
    os.makedirs(libs)

    # 1. SDL2 with the Android backend
    run([sys.executable, os.path.join(ROOT, 'android', 'build_sdl.py'), sdl, os.path.join(b, 'sdl'), '-j', str(a.j)])

    # 2. libmain.so: the port's objects, with boot (SDL_main entry) and window rebuilt against SDL's Android headers
    so = os.path.join(libs, 'libmain.so')
    if a.libmain:
        shutil.copy(a.libmain, so)
    else:
        link_libmain(a, gen, sdl, b, so)
    shutil.copy(os.path.join(b, 'sdl', 'libSDL2.so'), libs)
    for dep in ('libc++_shared.so', 'libandroid-execinfo.so'):
        shutil.copy(os.path.join(PREFIX, 'lib', dep), libs)
    bundle_tree(libs, 'libcurl.so')   # online play and the mod library: HTTPS and WebSocket (net/online_curl.inc)
    # Termux's clang writes a RUNPATH to its own lib folder, which the app cannot (and must not) read
    for f in glob.glob(os.path.join(libs, '*.so')):
        run(['patchelf', '--remove-rpath', f])
    out = subprocess.run(['readelf', '-d', so], capture_output=True, text=True).stdout
    needed = [l.split('[')[1].rstrip(']') for l in out.splitlines() if 'NEEDED' in l]
    print('libmain.so necesita: ' + ', '.join(needed))
    bad = [n for n in needed if n not in SYSTEM_LIBS and not os.path.isfile(os.path.join(libs, n))]
    if bad:
        sys.exit('libmain.so depende de bibliotecas que no van en el APK: ' + ', '.join(bad))

    # 3. Java: SDL's activity classes + TTTActivity -> classes.dex
    jsrc = glob.glob(os.path.join(sdl, 'android-project', 'app', 'src', 'main', 'java', 'org', 'libsdl', 'app', '*.java'))
    jsrc += glob.glob(os.path.join(ROOT, 'android', 'java', '**', '*.java'), recursive=True)
    cls = os.path.join(b, 'classes')
    shutil.rmtree(cls, ignore_errors=True)
    os.makedirs(cls)
    # --release 8: the JDK's own classes (lambda support), Android's API from android.jar; d8 desugars for Android
    run(['javac', '-nowarn', '--release', '8', '-classpath', jar, '-d', cls] + jsrc)
    dex = os.path.join(b, 'dex')
    shutil.rmtree(dex, ignore_errors=True)
    os.makedirs(dex)
    run(['d8', '--release', '--min-api', '30', '--lib', jar, '--output', dex] + glob.glob(os.path.join(cls, '**', '*.class'), recursive=True))

    # 4. APK: manifest (aapt2), dex and libraries, aligned and signed with a local key
    base = os.path.join(b, 'base.apk')
    # the manifest is the only resource: classic aapt does it (Termux's aapt2 has been broken by protobuf/abseil updates)
    run(['aapt', 'package', '-f', '-M', os.path.join(ROOT, 'android', 'AndroidManifest.xml'), '-I', jar, '-F', base],
        stderr=subprocess.DEVNULL)
    unaligned = os.path.join(b, 'unaligned.apk')
    shutil.copy(base, unaligned)
    with zipfile.ZipFile(unaligned, 'a', zipfile.ZIP_DEFLATED) as z:
        z.write(os.path.join(dex, 'classes.dex'), 'classes.dex')
        for f in sorted(glob.glob(os.path.join(libs, '*.so'))):
            z.write(f, 'lib/arm64-v8a/' + os.path.basename(f))
    aligned = os.path.join(b, 'aligned.apk')
    run(['zipalign', '-f', '-p', '4', unaligned, aligned])
    ks = os.path.join(tools, 'tttrecomp.keystore')
    if not os.path.isfile(ks):
        run(['keytool', '-genkeypair', '-keystore', ks, '-storepass', 'tttrecomp', '-keypass', 'tttrecomp', '-alias', 'tttrecomp',
             '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000', '-dname', 'CN=TTTRecomp personal build'])
    apk = os.path.abspath(a.out or os.path.join(tools, 'TTTRecomp.apk'))
    run(['apksigner', 'sign', '--ks', ks, '--ks-pass', 'pass:tttrecomp', '--out', apk, aligned])
    print('listo: %s (%.1f MB)' % (apk, os.path.getsize(apk) / 1048576))


if __name__ == '__main__':
    main()
