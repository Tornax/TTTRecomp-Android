#!/usr/bin/env python3
# Termux's compiler and Python packed for an ordinary Android app (shared by f0/build_f0.py and build_installer.py):
#   executables as lib*.so (an app targeting API 29+ may exec only from nativeLibraryDir), every Termux library they need
#   renamed to lib*.so (the package installer extracts nothing else) with Termux's RUNPATH removed; a sysroot zip (bionic +
#   libc++ headers, crt objects, clang's resource dir) and Python's standard library without tests or GUI.
import glob, os, shutil, subprocess, sys, zipfile

PREFIX = os.environ.get('PREFIX', '/data/data/com.termux/files/usr')
LIB = os.path.join(PREFIX, 'lib')
PYVER = '3.14'
# libraries every app process already has from the system
SYSTEM = {'libc.so', 'libm.so', 'libdl.so', 'liblog.so', 'libandroid.so', 'libz.so'}
# executables: packed as lib*.so so the package installer extracts them with exec permission
EXES = {'libtc_clang.so': 'bin/clang-21', 'libtc_lld.so': 'bin/lld', 'libtc_python.so': 'bin/python' + PYVER}
# Python extension modules the build does not need (and that would pull in ssl, sqlite, curses, readline...)
PY_SKIP_EXT = ('_curses', '_curses_panel', '_dbm', '_gdbm', '_sqlite3', '_ssl', '_hashlib', 'readline', '_test', 'xx',
               '_ctypes_test', '_xxtestfuzz', '_remote_debugging')
PY_SKIP_DIR = {'test', 'idlelib', 'tkinter', 'turtledemo', 'ensurepip', 'site-packages', '__pycache__', 'lib2to3', 'venv',
               'pydoc_data', 'curses', 'dbm', 'sqlite3', 'debpython', '_pyrepl', 'unittest'}


def apk_name(soname):
    """Name inside the APK: the installer only extracts files called lib*.so."""
    if soname.startswith('lib') and soname.endswith('.so'):
        return soname
    base = soname[3:].split('.so')[0]
    return 'libtc_' + base.replace('.', '_').replace('-', '_') + '.so'


def needed(path):
    out = subprocess.run(['readelf', '-d', path], capture_output=True, text=True).stdout
    return [l.split('[')[1].rstrip(']') for l in out.splitlines() if '(NEEDED)' in l]


def closure(paths):
    """Every Termux library the given ELF files need, by soname."""
    todo, seen = list(paths), {}
    while todo:
        for n in needed(todo.pop()):
            if n in SYSTEM or n in seen:
                continue
            p = os.path.join(LIB, n)
            if not os.path.exists(p):
                sys.exit('no encuentro %s en %s' % (n, LIB))
            seen[n] = p
            todo.append(p)
    return seen


def fix_elf(path, renames, soname=None):
    """Point NEEDED entries at the APK names, drop Termux's RUNPATH."""
    cmd = ['patchelf', '--remove-rpath']
    for n in needed(path):
        if renames.get(n, n) != n:
            cmd += ['--replace-needed', n, renames[n]]
    if soname:
        cmd += ['--set-soname', soname]
    subprocess.run(cmd + [path], check=True)


def sysroot_zip(dst):
    """Bionic + libc++ headers, crt objects and clang's resource dir, laid out as SYSROOT/usr/... and RES/..."""
    files = subprocess.run(['dpkg', '-L', 'ndk-sysroot'], capture_output=True, text=True, check=True).stdout.split('\n')
    with zipfile.ZipFile(dst, 'w', zipfile.ZIP_DEFLATED) as z:
        for f in files:
            if os.path.isfile(f) and f.startswith(PREFIX + '/') and '/share/doc/' not in f:
                z.write(f, 'sr/usr/' + f[len(PREFIX) + 1:])
        z.write(os.path.join(LIB, 'libc++_shared.so'), 'sr/usr/lib/libc++_shared.so')
        res = os.path.join(LIB, 'clang')
        ver = sorted(os.listdir(res))[-1]
        res = os.path.join(res, ver)
        for f in glob.glob(os.path.join(res, 'include', '**', '*'), recursive=True):
            if os.path.isfile(f):
                z.write(f, 'res/' + os.path.relpath(f, res))
        z.write(os.path.join(res, 'lib', 'linux', 'libclang_rt.builtins-aarch64-android.a'),
                'res/lib/linux/libclang_rt.builtins-aarch64-android.a')


def python_zip(dst, renames, tmp):
    """The standard library (no tests, no GUI), extension modules re-pointed at the APK library names."""
    src = os.path.join(LIB, 'python' + PYVER)
    exts = []
    with zipfile.ZipFile(dst, 'w', zipfile.ZIP_DEFLATED) as z:
        for d, dirs, files in os.walk(src):
            dirs[:] = sorted(x for x in dirs if x not in PY_SKIP_DIR and not x.startswith('config-'))
            for f in sorted(files):
                p = os.path.join(d, f)
                rel = 'py/lib/python%s/%s' % (PYVER, os.path.relpath(p, src))
                if os.path.basename(d) == 'lib-dynload':
                    if f.split('.')[0].startswith(PY_SKIP_EXT):
                        continue
                    q = os.path.join(tmp, f)
                    shutil.copy(p, q)
                    exts.append(q)
                    fix_elf(q, renames)
                    p = q
                z.write(p, rel)
    return exts
