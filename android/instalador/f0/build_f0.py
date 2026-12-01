#!/usr/bin/env python3
# F0 of android/PLAN_INSTALADOR.md: a throwaway APK that checks the three risks of the installer app on a real phone.
#   A. Termux's clang and lld run from an ordinary app (binaries packed as lib*.so in nativeLibraryDir, the only place an
#      app targeting API 29+ may exec from), with an explicit --sysroot and -resource-dir instead of Termux's fixed paths.
#   B. The app loads with System.load a library it has just linked into its own files/ directory.
#   C. An embedded Python (Termux's, PYTHONHOME in files/) runs scripts and launches clang through subprocess.
# Contains nothing from the game: only Termux packages, the F0 activity and a tiny test source.
#   build_f0.py [--tools DIR] [--out FILE]
# Needs the same Termux packages as android/build_apk.py.
import argparse, glob, os, shutil, subprocess, sys, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'android'))
sys.path.insert(0, os.path.join(HERE, '..'))
from build_apk import fetch, run, PREFIX  # noqa: E402

from toolchain import LIB, PYVER, EXES, PY_SKIP_EXT, closure, fix_elf, apk_name, sysroot_zip, python_zip  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--tools', default=os.path.join(ROOT, '..', 'apk-tools'))
    ap.add_argument('--out', default=None)
    a = ap.parse_args()
    tools = os.path.abspath(a.tools)
    jar, _sdl = fetch(tools)
    b = os.path.join(tools, 'build_f0')
    shutil.rmtree(b, ignore_errors=True)
    libs = os.path.join(b, 'lib')
    tmp = os.path.join(b, 'tmp')
    os.makedirs(libs)
    os.makedirs(tmp)

    # 1. native side: the three executables and every Termux library they (and Python's extension modules) need
    exes = {k: os.path.realpath(os.path.join(PREFIX, v)) for k, v in EXES.items()}
    pyext = [p for p in glob.glob(os.path.join(LIB, 'python' + PYVER, 'lib-dynload', '*.so'))
             if not os.path.basename(p).split('.')[0].startswith(PY_SKIP_EXT)]
    deps = closure(list(exes.values()) + pyext)
    renames = {n: apk_name(n) for n in deps}
    for n, p in sorted(deps.items()):
        q = os.path.join(libs, renames[n])
        shutil.copy(p, q)
        fix_elf(q, renames, renames[n] if renames[n] != n else None)
    for k, p in exes.items():
        q = os.path.join(libs, k)
        shutil.copy(p, q)
        fix_elf(q, renames)
    print('bibliotecas: ' + ', '.join(sorted(os.listdir(libs))))

    # 2. assets: sysroot, Python standard library, test sources
    assets = os.path.join(b, 'assets')
    os.makedirs(assets)
    sysroot_zip(os.path.join(assets, 'sysroot.zip'))
    python_zip(os.path.join(assets, 'python.zip'), renames, tmp)
    for f in glob.glob(os.path.join(HERE, 'assets_src', '*')):
        shutil.copy(f, assets)

    # 3. Java
    cls = os.path.join(b, 'classes')
    os.makedirs(cls)
    run(['javac', '-nowarn', '--release', '8', '-classpath', jar, '-d', cls] +
        glob.glob(os.path.join(HERE, 'java', '**', '*.java'), recursive=True))
    dex = os.path.join(b, 'dex')
    os.makedirs(dex)
    run(['d8', '--release', '--min-api', '30', '--lib', jar, '--output', dex] +
        glob.glob(os.path.join(cls, '**', '*.class'), recursive=True))

    # 4. APK (assets stored uncompressed when they are zips already)
    base = os.path.join(b, 'base.apk')
    run(['aapt', 'package', '-f', '-M', os.path.join(HERE, 'AndroidManifest.xml'), '-I', jar, '-F', base],
        stderr=subprocess.DEVNULL)
    unaligned = os.path.join(b, 'unaligned.apk')
    shutil.copy(base, unaligned)
    with zipfile.ZipFile(unaligned, 'a', zipfile.ZIP_DEFLATED) as z:
        z.write(os.path.join(dex, 'classes.dex'), 'classes.dex')
        for f in sorted(os.listdir(libs)):
            z.write(os.path.join(libs, f), 'lib/arm64-v8a/' + f)
        for f in sorted(os.listdir(assets)):
            z.write(os.path.join(assets, f), 'assets/' + f,
                    compress_type=zipfile.ZIP_STORED if f.endswith('.zip') else zipfile.ZIP_DEFLATED)
    aligned = os.path.join(b, 'aligned.apk')
    run(['zipalign', '-f', '-p', '4', unaligned, aligned])
    ks = os.path.join(tools, 'tttrecomp.keystore')
    if not os.path.isfile(ks):
        run(['keytool', '-genkeypair', '-keystore', ks, '-storepass', 'tttrecomp', '-keypass', 'tttrecomp', '-alias', 'tttrecomp',
             '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000', '-dname', 'CN=TTTRecomp personal build'])
    apk = os.path.abspath(a.out or os.path.join(tools, 'TTTRecompF0.apk'))
    run(['apksigner', 'sign', '--ks', ks, '--ks-pass', 'pass:tttrecomp', '--out', apk, aligned])
    print('listo: %s (%.1f MB)' % (apk, os.path.getsize(apk) / 1048576))


if __name__ == '__main__':
    main()
