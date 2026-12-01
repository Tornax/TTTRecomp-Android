package local.tttrecomp.instalador;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * Builds the game in a foreground service (the build takes many minutes; Android stops background work otherwise):
 * runs tools/build_from_iso.py in app mode with the app's own Python and clang, and reads its "@" lines
 * (@paso K N clave, @avance a b, @error clave texto, @fin). The activity reads the static state below.
 */
public class CompilarService extends Service {
    static final String EXTRA_ISO = "iso", EXTRA_EBOOT = "eboot", EXTRA_DATOS = "datos", EXTRA_HILOS = "hilos";
    private static final String CANAL = "compilar";

    // state for the activity (same process); written by the build thread, read on the main thread
    static volatile boolean corriendo, listo, cancelado;
    private static volatile boolean enMarcha;   // a build thread exists (set only by the service)
    static volatile String clave = "", error;
    static volatile int pasoK, pasoN, avA, avB;
    static volatile long inicio, fin;
    static final ArrayDeque<String> ultimas = new ArrayDeque<>();
    static volatile Runnable oyente;
    private static volatile Process proc;

    private final Handler h = new Handler(Looper.getMainLooper());
    private PowerManager.WakeLock wl;
    private NotificationManager nm;
    private long ultimaNotif;

    @Override
    public IBinder onBind(Intent i) {
        return null;
    }

    static void cancelar() {
        cancelado = true;
        Process p = proc;
        if (p != null) p.destroy();
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        Diag.iniciar(this);
        Diag.anotar("servicio: onStartCommand (corriendo=" + corriendo + ", intent=" + (intent != null) + ")");
        if (intent == null) return START_NOT_STICKY;
        nm = getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel(CANAL, T.t("Compilación", "Build"), NotificationManager.IMPORTANCE_LOW));
        try {
            startForeground(1, notif(T.t("Preparando…", "Preparing…"), 0, 0), ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
        } catch (RuntimeException e) {
            Diag.anotar("servicio: startForeground falló: " + e);
            error = T.t("Android no dejó arrancar la compilación: ", "Android refused to start the build: ") + e;
            corriendo = false;
            avisar();
            stopSelf();
            return START_NOT_STICKY;
        }
        Diag.anotar("servicio: en primer plano");
        // startForeground above is required after every startForegroundService, even when a build is already running
        // (the activity sets `corriendo` itself before the service starts, so it cannot be the guard: that was the crash)
        if (enMarcha) return START_NOT_STICKY;
        enMarcha = true;
        wl = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "tttrecomp:compilar");
        wl.acquire(6 * 3600 * 1000L);
        corriendo = true;
        listo = false;
        cancelado = false;
        error = null;
        clave = "";
        pasoK = pasoN = avA = avB = 0;
        inicio = System.currentTimeMillis();
        synchronized (ultimas) {
            ultimas.clear();
        }
        final String iso = intent.getStringExtra(EXTRA_ISO), eboot = intent.getStringExtra(EXTRA_EBOOT);
        final String datos = intent.getStringExtra(EXTRA_DATOS);
        final int hilos = intent.getIntExtra(EXTRA_HILOS, 2);
        Diag.anotar("servicio: arranca la compilación en " + datos);
        new Thread(() -> compilar(iso, eboot, datos, hilos), "compilar").start();
        return START_NOT_STICKY;
    }

    private void compilar(String iso, String eboot, String datos, int hilos) {
        OutputStream log = null;
        try {
            new File(datos).mkdirs();
            log = new FileOutputStream(new File(datos, "install.log"));
            final OutputStream lg = log;
            Herramientas hr = new Herramientas(this);
            linea(lg, "TTTRecomp instalador " + Herramientas.version(this) + ", " + hilos + " hilos, datos en " + datos);
            hr.preparar(this, s -> linea(lg, s));
            List<String> cmd = new ArrayList<>(Arrays.asList(hr.python(), hr.repo + "/tools/build_from_iso.py", "--iso", iso, "--root", datos,
                                                             "--jobs", String.valueOf(hilos), "--resume"));
            if (eboot != null && !eboot.isEmpty()) cmd.addAll(Arrays.asList("--eboot", eboot));
            ProcessBuilder pb = new ProcessBuilder(cmd);
            pb.directory(new File(datos));
            pb.redirectErrorStream(true);
            pb.environment().putAll(hr.entorno(this));
            proc = pb.start();
            boolean vistoFin = false;
            try (BufferedReader r = new BufferedReader(new InputStreamReader(proc.getInputStream(), "UTF-8"))) {
                String l;
                while ((l = r.readLine()) != null) {
                    if (l.startsWith("@paso ")) {
                        String[] p = l.split(" ");
                        pasoK = Integer.parseInt(p[1]);
                        pasoN = Integer.parseInt(p[2]);
                        clave = p.length > 3 ? p[3] : "";
                        avA = avB = 0;
                    } else if (l.startsWith("@avance ")) {
                        String[] p = l.split(" ");
                        avA = Integer.parseInt(p[1]);
                        avB = Integer.parseInt(p[2]);
                    } else if (l.startsWith("@error ")) {
                        String[] p = l.split(" ", 3);
                        error = p.length > 2 ? p[2] : l;
                    } else if (l.equals("@fin")) {
                        vistoFin = true;
                    }
                    linea(lg, l);
                }
            }
            int rc = proc.waitFor();
            proc = null;
            File so = new File(hr.libmain);
            if (rc == 0 && vistoFin && so.isFile()) {
                so.setReadOnly();   // Android 14+: code loaded at run time must not be writable
                getSharedPreferences("instalador", MODE_PRIVATE).edit().putString("listo", Herramientas.version(this))
                    .putString("datos", datos).apply();
                listo = true;
                linea(lg, "instalacion terminada");
            } else if (error == null) {
                error = cancelado ? T.t("Cancelado.", "Cancelled.")
                                  : T.t("La compilación terminó con el código ", "The build ended with code ") + rc +
                                        (so.isFile() ? "" : T.t(" (sin libmain.so)", " (no libmain.so)"));
            }
        } catch (Throwable e) {
            error = e.toString();
            Diag.anotar("servicio: FALLO " + e);
            if (log != null) linea(log, "FALLO: " + e);
        } finally {
            enMarcha = false;
            Diag.anotar("servicio: fin, listo=" + listo + (error != null ? ", error=" + error : ""));
            corriendo = false;
            fin = System.currentTimeMillis();
            try {
                if (log != null) log.close();
            } catch (Exception ignored) {
            }
            if (wl.isHeld()) wl.release();
            h.post(() -> {
                stopForeground(STOP_FOREGROUND_REMOVE);
                nm.notify(2, notif(listo ? T.t("Juego listo: toca para jugar", "Game ready: tap to play")
                                         : T.t("La compilación falló", "The build failed"), 0, 0));
                avisar();
                stopSelf();
            });
        }
    }

    private void linea(OutputStream log, String l) {
        try {
            log.write((l + "\n").getBytes("UTF-8"));
        } catch (Exception ignored) {
        }
        if (!l.startsWith("@avance")) {
            synchronized (ultimas) {
                ultimas.addLast(l.length() > 300 ? l.substring(0, 300) + "…" : l);
                while (ultimas.size() > 14) ultimas.removeFirst();
            }
        }
        long t = System.currentTimeMillis();
        if (t - ultimaNotif > 1000) {
            ultimaNotif = t;
            h.post(() -> {
                if (corriendo) nm.notify(1, notif(T.paso(pasoK, pasoN, clave), avA, avB));
                avisar();
            });
        }
    }

    private static void avisar() {
        Runnable r = oyente;
        if (r != null) r.run();
    }

    private Notification notif(String texto, int a, int b) {
        Intent i = new Intent(this, InstaladorActivity.class).putExtra("instalador", true).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP);
        PendingIntent pi = PendingIntent.getActivity(this, 0, i, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        Notification.Builder nb = new Notification.Builder(this, CANAL).setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle("TTTRecomp").setContentText(texto).setContentIntent(pi).setOnlyAlertOnce(true);
        if (b > 0) nb.setProgress(b, Math.min(a, b), false);
        else if (corriendo) nb.setProgress(0, 0, true);
        return nb.build();
    }
}
