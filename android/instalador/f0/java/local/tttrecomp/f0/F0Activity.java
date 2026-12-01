package local.tttrecomp.f0;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.system.Os;
import android.graphics.Typeface;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** F0 of android/PLAN_INSTALADOR.md: runs Termux's clang, lld and Python from an ordinary app and reports what works. */
public class F0Activity extends Activity {
    private TextView tv;
    private ScrollView sv;
    private final StringBuilder log = new StringBuilder();
    private boolean started;
    private String nl, sr, res, py, work, bin;

    static native String hola();

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        tv = new TextView(this);
        tv.setTypeface(Typeface.MONOSPACE);
        tv.setTextSize(11);
        tv.setPadding(16, 16, 16, 16);
        sv = new ScrollView(this);
        sv.addView(tv);
        setContentView(sv);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (started) return;
        if (!Environment.isExternalStorageManager()) {
            tv.setText("Concede «Acceso a todos los archivos» (para escribir /sdcard/TTTRecomp/f0.log) y vuelve.");
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName())));
            } catch (Exception e) {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
            return;
        }
        started = true;
        new Thread(this::pruebas, "f0").start();
    }

    private synchronized void say(String s) {
        log.append(s).append('\n');
        final String all = log.toString();
        runOnUiThread(() -> { tv.setText(all); sv.post(() -> sv.fullScroll(ScrollView.FOCUS_DOWN)); });
        try (OutputStream o = new FileOutputStream("/storage/emulated/0/TTTRecomp/f0.log")) {
            o.write(all.getBytes("UTF-8"));
        } catch (Exception ignored) {
        }
    }

    private void pruebas() {
        long t0 = System.nanoTime();
        say("TTTRecomp F0 — " + Build.MANUFACTURER + " " + Build.MODEL + ", Android " + Build.VERSION.RELEASE + " (SDK " +
            Build.VERSION.SDK_INT + "), targetSdk " + getApplicationInfo().targetSdkVersion);
        nl = getApplicationInfo().nativeLibraryDir;
        String files = getFilesDir().getAbsolutePath();
        String tc = files + "/tc";
        sr = tc + "/sr";
        res = tc + "/res";
        py = tc + "/py";
        work = files + "/w";
        bin = files + "/bin";
        say("nativeLibraryDir " + nl);
        try {
            long t = System.nanoTime();
            if (!new File(tc + "/.listo").exists()) {
                borrar(new File(tc));
                extraer("sysroot.zip", tc);
                extraer("python.zip", tc);
                new File(tc + "/.listo").createNewFile();
            }
            new File(work).mkdirs();
            for (String a : new String[] {"hola.cpp", "prueba.py"}) copiar(a, work + "/" + a);
            new File(bin).mkdirs();
            enlace(nl + "/libtc_clang.so", bin + "/clang");
            enlace(nl + "/libtc_clang.so", bin + "/clang++");
            enlace(nl + "/libtc_lld.so", bin + "/ld.lld");
            say(String.format("preparado en %.1f s (sysroot + Python extraidos en files/tc)", (System.nanoTime() - t) / 1e9));
        } catch (Exception e) {
            say("FALLO preparando: " + e);
            return;
        }

        say("\n== A. clang y lld");
        ejecutar("A1 clang directo", nl + "/libtc_clang.so", "--version");
        ejecutar("A2 clang++ por enlace simbolico", bin + "/clang++", "--version");
        ejecutar("A3 lld con -flavor gnu", nl + "/libtc_lld.so", "-flavor", "gnu", "--version");
        ejecutar("A4 ld.lld por enlace simbolico", bin + "/ld.lld", "--version");
        List<String> cxx = cxx();
        List<String> c = new ArrayList<>(cxx);
        c.addAll(Arrays.asList("-O2", "-fPIC", "-std=c++17", "-fno-emulated-tls", "-c", work + "/hola.cpp", "-o", work + "/hola.o"));
        boolean ok = ejecutar("A5 compilar hola.cpp (-O2)", c.toArray(new String[0])) == 0;
        String so = work + "/libhola.so";
        new File(so).delete();
        c = new ArrayList<>(cxx);
        c.addAll(Arrays.asList("--ld-path=" + bin + "/ld.lld", "-shared", "-Wl,-soname,libhola.so", work + "/hola.o", "-o", so));
        ok = ok && ejecutar("A6 enlazar libhola.so con lld", c.toArray(new String[0])) == 0;

        say("\n== B. System.load de lo enlazado en files/");
        if (ok) {
            File f = new File(so);
            say("B1 solo lectura: " + f.setReadOnly() + ", " + f.length() + " bytes");
            try {
                System.load(so);
                say("B2 System.load: bien");
                say("B3 llamada: " + hola());
            } catch (Throwable e) {
                say("B2 FALLO System.load: " + e);
            }
        } else {
            say("(sin biblioteca: fallo A)");
        }

        say("\n== C. Python embebido");
        ejecutar("C1 python -c", nl + "/libtc_python.so", "-c",
                 "import sys, zlib, struct, json; print(sys.version); print(sys.prefix, sys.platform)");
        ejecutar("C2 prueba.py (modulos del pipeline + clang por subprocess)", nl + "/libtc_python.so", work + "/prueba.py");

        File extra = new File("/storage/emulated/0/TTTRecomp/f0/cmds.txt");
        if (extra.exists()) {
            say("\n== D. comandos de /sdcard/TTTRecomp/f0/cmds.txt");
            try (BufferedReader r = new BufferedReader(new FileReader(extra))) {
                String line;
                while ((line = r.readLine()) != null) {
                    line = line.trim();
                    if (line.isEmpty() || line.startsWith("#")) continue;
                    line = line.replace("{CXX}", String.join(" ", cxx)).replace("{NL}", nl).replace("{PY}", nl + "/libtc_python.so")
                               .replace("{W}", work).replace("{BIN}", bin);
                    ejecutarEn(extra.getParent(), line, "sh", "-c", line);
                }
            } catch (Exception e) {
                say("FALLO leyendo cmds.txt: " + e);
            }
        }
        say(String.format("\nfin en %.1f s. Informe en /sdcard/TTTRecomp/f0.log", (System.nanoTime() - t0) / 1e9));
    }

    private List<String> cxx() {
        return new ArrayList<>(Arrays.asList(bin + "/clang++", "--target=aarch64-linux-android30", "--sysroot=" + sr,
                                             "-resource-dir=" + res));
    }

    private int ejecutar(String que, String... cmd) {
        return ejecutarEn(work, que, cmd);
    }

    private int ejecutarEn(String dir, String que, String... cmd) {
        long t = System.nanoTime();
        try {
            ProcessBuilder pb = new ProcessBuilder(cmd);
            pb.directory(new File(dir));
            pb.redirectErrorStream(true);
            Map<String, String> env = pb.environment();
            env.put("LD_LIBRARY_PATH", nl);
            env.put("PYTHONHOME", py);
            env.put("PYTHONDONTWRITEBYTECODE", "1");
            env.put("HOME", getFilesDir().getAbsolutePath());
            env.put("TMPDIR", getCacheDir().getAbsolutePath());
            env.put("PATH", bin + ":/system/bin");
            env.put("F0_CXX", String.join(" ", cxx()));
            env.put("F0_WORK", work);
            Process p = pb.start();
            StringBuilder out = new StringBuilder();
            try (BufferedReader r = new BufferedReader(new InputStreamReader(p.getInputStream()))) {
                String l;
                while ((l = r.readLine()) != null) if (out.length() < 6000) out.append("    ").append(l).append('\n');
            }
            int rc = p.waitFor();
            say(String.format("%s %s: rc %d, %.2f s", rc == 0 ? "[ok]" : "[FALLO]", que, rc, (System.nanoTime() - t) / 1e9));
            if (out.length() > 0) say(out.toString().replaceAll("\n$", ""));
            return rc;
        } catch (Exception e) {
            say("[FALLO] " + que + ": " + e);
            return -1;
        }
    }

    private void enlace(String destino, String nombre) throws Exception {
        new File(nombre).delete();
        Os.symlink(destino, nombre);
    }

    private void copiar(String asset, String dst) throws Exception {
        try (InputStream in = getAssets().open(asset); OutputStream o = new FileOutputStream(dst)) {
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) o.write(buf, 0, n);
        }
    }

    private void extraer(String asset, String dst) throws Exception {
        byte[] buf = new byte[1 << 16];
        try (ZipInputStream z = new ZipInputStream(getAssets().open(asset))) {
            ZipEntry e;
            while ((e = z.getNextEntry()) != null) {
                File f = new File(dst, e.getName());
                if (!f.getCanonicalPath().startsWith(new File(dst).getCanonicalPath() + File.separator))
                    throw new SecurityException("ruta fuera del destino: " + e.getName());
                if (e.isDirectory()) { f.mkdirs(); continue; }
                f.getParentFile().mkdirs();
                try (OutputStream o = new FileOutputStream(f)) {
                    int n;
                    while ((n = z.read(buf)) > 0) o.write(buf, 0, n);
                }
            }
        }
    }

    private static void borrar(File f) {
        File[] l = f.listFiles();
        if (l != null) for (File x : l) borrar(x);
        f.delete();
    }
}
