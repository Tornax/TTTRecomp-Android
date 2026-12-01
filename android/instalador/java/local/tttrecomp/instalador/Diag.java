package local.tttrecomp.instalador;

import android.content.Context;
import android.os.Build;

import java.io.File;
import java.io.FileOutputStream;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * Installer diagnostics that survive the app being closed: a short trace of what the installer did, and the stack of any
 * crash, appended to /storage/emulated/0/TTTRecomp-instalador.log (needs "All files access") and to the app's own
 * files dir. The last crash is also kept in the preferences so the installer shows it on the next start.
 */
final class Diag {
    static final String PUBLICO = "/storage/emulated/0/TTTRecomp-instalador.log";
    private static Context app;

    static synchronized void iniciar(Context c) {
        if (app != null) return;
        app = c.getApplicationContext();
        final Thread.UncaughtExceptionHandler prev = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((t, e) -> {
            try {
                StringWriter sw = new StringWriter();
                e.printStackTrace(new PrintWriter(sw));
                anotar("CIERRE en el hilo " + t.getName() + ":\n" + sw);
                app.getSharedPreferences("instalador", Context.MODE_PRIVATE).edit()
                    .putString("cierre", e.toString()).commit();
            } catch (Throwable ignored) {
            }
            if (prev != null) prev.uncaughtException(t, e);
        });
        anotar("inicio del proceso, Android " + Build.VERSION.RELEASE + " (SDK " + Build.VERSION.SDK_INT + "), " +
               Build.MANUFACTURER + " " + Build.MODEL + ", app " + Herramientas.version(app));
    }

    static synchronized void anotar(String s) {
        String l = new SimpleDateFormat("MM-dd HH:mm:ss", Locale.ROOT).format(new Date()) + " " + s + "\n";
        byte[] b = l.getBytes(java.nio.charset.StandardCharsets.UTF_8);
        escribir(new File(PUBLICO), b);
        if (app != null) escribir(new File(app.getFilesDir(), "instalador.log"), b);
    }

    private static void escribir(File f, byte[] b) {
        try (FileOutputStream o = new FileOutputStream(f, true)) {
            o.write(b);
        } catch (Throwable ignored) {
        }
    }
}
