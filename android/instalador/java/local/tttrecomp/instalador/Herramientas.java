package local.tttrecomp.instalador;

import android.content.Context;
import android.content.pm.PackageInfo;
import android.system.Os;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.HashMap;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * The build tools the app carries (android/instalador/build_installer.py): Termux's clang, lld and Python as lib*.so in
 * nativeLibraryDir (the only place an app may run programs from), and in assets the sysroot, Python's standard library,
 * the prebuilt runtime (libtttrt.a) and the repo's own folders (tools/, recompiler/, patchers/, runtime/, games/).
 * The assets are unpacked into files/tc once per app version.
 */
final class Herramientas {
    final String nl, files, tc, bin, py, repo, rt, libmain;

    Herramientas(Context c) {
        nl = c.getApplicationInfo().nativeLibraryDir;
        files = c.getFilesDir().getAbsolutePath();
        tc = files + "/tc";
        bin = files + "/bin";
        py = tc + "/py";
        repo = tc + "/repo";
        rt = tc + "/rt/libtttrt.a";
        libmain = files + "/game/libmain.so";
    }

    /** App version: a new one unpacks the tools again and relinks the game (TTT_APP_ID). */
    static String version(Context c) {
        try {
            PackageInfo pi = c.getPackageManager().getPackageInfo(c.getPackageName(), 0);
            return pi.getLongVersionCode() + "-" + pi.lastUpdateTime;
        } catch (Exception e) {
            return "0";
        }
    }

    interface Aviso {
        void linea(String s);
    }

    void preparar(Context c, Aviso aviso) throws Exception {
        String v = version(c);
        File marca = new File(tc, ".version");
        if (!(marca.isFile() && v.equals(leer(marca)))) {
            aviso.linea("preparando las herramientas (compilador, Python, runtime)...");
            borrar(new File(tc));
            for (String z : new String[] {"sysroot.zip", "python.zip", "repo.zip"}) extraer(c, z, tc);
            try (OutputStream o = new FileOutputStream(marca)) {
                o.write(v.getBytes("UTF-8"));
            }
        }
        new File(bin).mkdirs();
        new File(libmain).getParentFile().mkdirs();
        // the clang driver reads its mode from argv[0] (clang / clang++) and lld its flavour (ld.lld): symlinks give the
        // names; exec through them works because the target is in nativeLibraryDir
        enlace(nl + "/libtc_clang.so", bin + "/clang");
        enlace(nl + "/libtc_clang.so", bin + "/clang++");
        enlace(nl + "/libtc_lld.so", bin + "/ld.lld");
        enlace(nl + "/libtc_at3.so", bin + "/at3_to_wav");
    }

    String cxx() {
        return bin + "/clang++ --target=aarch64-linux-android30 --sysroot=" + tc + "/sr -resource-dir=" + tc + "/res";
    }

    /** Environment of the build: tools/build_from_iso.py in app mode. */
    Map<String, String> entorno(Context c) {
        Map<String, String> e = new HashMap<>();
        e.put("LD_LIBRARY_PATH", nl);
        e.put("PYTHONHOME", py);
        e.put("PYTHONDONTWRITEBYTECODE", "1");
        e.put("PYTHONUNBUFFERED", "1");
        e.put("PYTHONIOENCODING", "utf-8");
        e.put("HOME", files);
        e.put("TMPDIR", c.getCacheDir().getAbsolutePath());
        e.put("PATH", bin + ":/system/bin");
        e.put("TTT_APP_CXX", cxx());
        e.put("TTT_APP_LINK", "-fuse-ld=lld --ld-path=" + bin + "/ld.lld -Wl,--whole-archive " + rt + " -Wl,--no-whole-archive -L" + nl +
                              " -lSDL2 -lcurl -landroid-execinfo -ldl -llog");
        e.put("TTT_APP_OUT", libmain);
        e.put("TTT_APP_ID", version(c));
        e.put("TTT_AT3_DEC", bin + "/at3_to_wav");
        return e;
    }

    String python() {
        return nl + "/libtc_python.so";
    }

    private static void enlace(String destino, String nombre) throws Exception {
        File f = new File(nombre);
        try {
            if (destino.equals(Os.readlink(nombre))) return;
        } catch (Exception ignored) {
        }
        f.delete();
        Os.symlink(destino, nombre);
    }

    private static String leer(File f) throws Exception {
        byte[] b = new byte[(int) f.length()];
        try (InputStream in = new java.io.FileInputStream(f)) {
            int n = 0;
            while (n < b.length) {
                int r = in.read(b, n, b.length - n);
                if (r < 0) break;
                n += r;
            }
        }
        return new String(b, "UTF-8");
    }

    private static void extraer(Context c, String asset, String dst) throws Exception {
        byte[] buf = new byte[1 << 16];
        String raiz = new File(dst).getCanonicalPath() + File.separator;
        try (ZipInputStream z = new ZipInputStream(c.getAssets().open(asset))) {
            ZipEntry e;
            while ((e = z.getNextEntry()) != null) {
                File f = new File(dst, e.getName());
                if (!f.getCanonicalPath().startsWith(raiz)) throw new SecurityException("ruta fuera del destino: " + e.getName());
                if (e.isDirectory()) {
                    f.mkdirs();
                    continue;
                }
                f.getParentFile().mkdirs();
                try (OutputStream o = new FileOutputStream(f)) {
                    int n;
                    while ((n = z.read(buf)) > 0) o.write(buf, 0, n);
                }
            }
        }
    }

    static void borrar(File f) {
        File[] l = f.listFiles();
        if (l != null) for (File x : l) borrar(x);
        f.delete();
    }
}
