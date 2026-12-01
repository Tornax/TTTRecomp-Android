package local.tttrecomp.instalador;

import android.Manifest;
import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.StatFs;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.text.Editable;
import android.text.TextWatcher;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileInputStream;
import java.util.ArrayList;
import java.util.List;

import local.tttrecomp.port.TTTActivity;

/**
 * Launcher of the installer app. Once the game is built for this app version it goes straight to the game; otherwise
 * (or from the "TTTRecomp: install" icon, or the build notification) it shows the installer: early-stage and legal
 * notices, the user's ISO and decrypted EBOOT, the data folder, and the build progress (CompilarService).
 */
public class InstaladorActivity extends Activity {
    private static final int REQ_ISO = 1, REQ_EBOOT = 2;
    private static final String DATOS_DEF = "/storage/emulated/0/TTTRecomp";
    private static final long FALTA_PRIMERA = 7L << 30;

    private SharedPreferences prefs;
    private TextView tvPermiso, tvIso, tvEboot, tvEspacio, tvPaso, tvLog, tvError, tvEstado;
    private EditText etIso, etEboot, etDatos;
    private Button btPermiso, btCompilar, btCancelar, btJugar, btBuscar;
    private ProgressBar pb;
    private final List<View> entradas = new ArrayList<>();

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Diag.iniciar(this);
        prefs = getSharedPreferences("instalador", MODE_PRIVATE);
        String comp = getIntent().getComponent() != null ? getIntent().getComponent().getClassName() : "";
        boolean forzar = comp.endsWith(".Instalar") || getIntent().getBooleanExtra("instalador", false);
        if (!forzar && listo() && !CompilarService.corriendo) {
            jugar();
            return;
        }
        construir();
    }

    @Override
    protected void onNewIntent(Intent i) {
        super.onNewIntent(i);
        setIntent(i);
    }

    /** Data folder from the field: a bare name ("TTTRecomp_PRUEBA") goes in internal storage, no trailing slash. */
    private String datos() {
        String d = etDatos.getText().toString().trim();
        while (d.length() > 1 && d.endsWith("/")) d = d.substring(0, d.length() - 1);
        if (d.isEmpty()) return DATOS_DEF;
        if (d.startsWith("sdcard/") || d.equals("sdcard")) d = "/" + d;
        if (d.equals("/sdcard") || d.startsWith("/sdcard/")) d = "/storage/emulated/0" + d.substring(7);
        if (!d.startsWith("/")) d = "/storage/emulated/0/" + d;
        return d;
    }

    private boolean listo() {
        return Herramientas.version(this).equals(prefs.getString("listo", "")) && new File(getFilesDir(), "game/libmain.so").isFile();
    }

    private void jugar() {
        startActivity(new Intent(this, TTTActivity.class));
        finish();
    }

    // ---- interface (built in code: the APK has no resources besides the manifest)

    private int dp(int v) {
        return (int) (v * getResources().getDisplayMetrics().density + 0.5f);
    }

    private TextView texto(LinearLayout l, String s, int sp, boolean negrita) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(Color.rgb(230, 230, 230));
        if (negrita) t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, dp(6), 0, dp(2));
        l.addView(t);
        return t;
    }

    private TextView caja(LinearLayout l, String s, int color) {
        TextView t = texto(l, s, 14, false);
        t.setBackgroundColor(color);
        t.setPadding(dp(12), dp(10), dp(12), dp(10));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.setMargins(0, dp(8), 0, dp(4));
        t.setLayoutParams(lp);
        return t;
    }

    private Button boton(LinearLayout l, String s, View.OnClickListener c) {
        Button bt = new Button(this);
        bt.setText(s);
        bt.setAllCaps(false);
        bt.setOnClickListener(c);
        l.addView(bt);
        return bt;
    }

    private EditText campo(LinearLayout l, String valor, String pista) {
        EditText e = new EditText(this);
        e.setText(valor);
        e.setHint(pista);
        e.setSingleLine(true);
        e.setTextSize(13);
        e.setTextColor(Color.WHITE);
        e.setHintTextColor(Color.GRAY);
        e.addTextChangedListener(new TextWatcher() {
            public void beforeTextChanged(CharSequence s, int a, int b, int c) {}
            public void onTextChanged(CharSequence s, int a, int b, int c) {}
            public void afterTextChanged(Editable s) { comprobar(); }
        });
        l.addView(e);
        entradas.add(e);
        return e;
    }

    private LinearLayout fila(LinearLayout l) {
        LinearLayout f = new LinearLayout(this);
        f.setOrientation(LinearLayout.HORIZONTAL);
        l.addView(f);
        return f;
    }

    private void construir() {
        ScrollView sv = new ScrollView(this);
        sv.setBackgroundColor(Color.rgb(24, 26, 32));
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setPadding(dp(18), dp(18), dp(18), dp(28));
        sv.addView(l);
        setContentView(sv);

        texto(l, "TTTRecomp", 26, true);
        texto(l, T.t("Port nativo de Dragon Ball Z: Tenkaichi Tag Team (PSP, ULUS10537) para Android",
                     "Native port of Dragon Ball Z: Tenkaichi Tag Team (PSP, ULUS10537) for Android"), 14, false);
        caja(l, T.t("⚠ Fase muy temprana. Solo se ha probado en un teléfono (Snapdragon 8 Elite). Habrá fallos, cierres y calor. " +
                    "Si algo falla, abre un issue en GitHub con tu modelo de teléfono y los archivos install.log o run_android.log.",
                    "⚠ Very early stage. Tested on a single phone so far (Snapdragon 8 Elite). Expect bugs, crashes and heat. " +
                    "If something fails, open an issue on GitHub with your phone model and the install.log or run_android.log files."),
             Color.rgb(90, 60, 10));
        caja(l, T.t("Esta app no incluye nada del juego. Necesitas tu propia copia: la ISO de la versión de EE. UU. y su EBOOT " +
                    "descifrado. El juego se arma en tu teléfono a partir de tus archivos y es solo para ti.",
                    "This app contains nothing from the game. You need your own copy: the ISO of the USA version and its decrypted " +
                    "EBOOT. The game is built on your phone from your files, and it is for you only."),
             Color.rgb(40, 50, 70));

        texto(l, T.t("1. Permiso", "1. Permission"), 18, true);
        tvPermiso = texto(l, "", 13, false);
        btPermiso = boton(l, T.t("Dar «Acceso a todos los archivos»", "Grant \"All files access\""), v -> pedirPermiso());

        texto(l, T.t("2. Tu ISO del juego", "2. Your game ISO"), 18, true);
        etIso = campo(l, prefs.getString("iso", ""), "/storage/emulated/0/…/Tenkaichi Tag Team.iso");
        tvIso = texto(l, "", 12, false);
        LinearLayout f = fila(l);
        entradas.add(boton(f, T.t("Elegir…", "Choose…"), v -> elegir(REQ_ISO)));
        btBuscar = boton(f, T.t("Buscar en el teléfono", "Search the phone"), v -> buscar());
        entradas.add(btBuscar);

        texto(l, T.t("3. EBOOT descifrado", "3. Decrypted EBOOT"), 18, true);
        texto(l, T.t("El EBOOT de la ISO viene cifrado. Con PPSSPP: Ajustes → Herramientas → Herramientas de desarrollador → " +
                     "«Volcar EBOOT.BIN descifrado al iniciar el juego»; arranca el juego una vez y el archivo queda en " +
                     "PSP/SYSTEM/DUMP (ULUS10537.BIN o similar).",
                     "The EBOOT inside the ISO is encrypted. In PPSSPP: Settings → Tools → Developer tools → \"Dump decrypted " +
                     "EBOOT.BIN on game boot\"; start the game once and the file appears in PSP/SYSTEM/DUMP (ULUS10537.BIN or similar)."),
              12, false).setTextColor(Color.LTGRAY);
        etEboot = campo(l, prefs.getString("eboot", ""), "/storage/emulated/0/PSP/SYSTEM/DUMP/ULUS10537.BIN");
        tvEboot = texto(l, "", 12, false);
        entradas.add(boton(fila(l), T.t("Elegir…", "Choose…"), v -> elegir(REQ_EBOOT)));

        texto(l, T.t("4. Carpeta de datos", "4. Data folder"), 18, true);
        etDatos = campo(l, prefs.getString("datos", DATOS_DEF), DATOS_DEF);
        tvEspacio = texto(l, "", 12, false);

        texto(l, T.t("5. Compilar", "5. Build"), 18, true);
        texto(l, T.t("Traduce el código del juego a C++, lo compila y extrae los gráficos y el sonido. La primera vez tarda bastante " +
                     "(sigue en segundo plano, con una notificación); mantén el teléfono cargando y fresco.",
                     "Translates the game code to C++, compiles it and extracts graphics and sound. The first time takes a while " +
                     "(it keeps going in the background, with a notification); keep the phone charging and cool."),
              12, false).setTextColor(Color.LTGRAY);
        btCompilar = boton(l, T.t("Compilar el juego", "Build the game"), v -> compilar());
        btCancelar = boton(l, T.t("Cancelar", "Cancel"), v -> CompilarService.cancelar());
        tvPaso = texto(l, "", 15, true);
        pb = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        l.addView(pb);
        tvEstado = texto(l, "", 12, false);
        tvError = texto(l, "", 14, true);
        tvError.setTextColor(Color.rgb(255, 120, 120));
        btJugar = boton(l, T.t("Jugar", "Play"), v -> jugar());
        tvLog = texto(l, "", 10, false);
        tvLog.setTypeface(Typeface.MONOSPACE);
        tvLog.setTextColor(Color.rgb(170, 200, 170));
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (tvPaso == null) return;
        CompilarService.oyente = () -> runOnUiThread(this::refrescar);
        if (etIso.getText().length() == 0) {
            File c = new File(datos(), "game/game.iso");
            if (c.isFile()) etIso.setText(c.getAbsolutePath());
        }
        comprobar();
        refrescar();
    }

    @Override
    protected void onPause() {
        super.onPause();
        CompilarService.oyente = null;
    }

    private void pedirPermiso() {
        try {
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName())));
        } catch (Exception e) {
            startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
        }
    }

    // ---- checks

    private static String cabecera(File f) {
        byte[] b = new byte[4];
        try (FileInputStream in = new FileInputStream(f)) {
            if (in.read(b) != 4) return "";
        } catch (Exception e) {
            return null;
        }
        return new String(b, java.nio.charset.StandardCharsets.ISO_8859_1);
    }

    private boolean isoOk, ebootOk;

    private void comprobar() {
        if (tvPermiso == null) return;
        boolean perm = Environment.isExternalStorageManager();
        tvPermiso.setText(perm ? T.t("✓ Concedido", "✓ Granted")
                               : T.t("Hace falta para leer tu ISO y escribir los datos del juego.", "Needed to read your ISO and write the game data."));
        btPermiso.setVisibility(perm ? View.GONE : View.VISIBLE);

        File iso = new File(etIso.getText().toString().trim());
        isoOk = false;
        String sinPermiso = T.t("✗ No puedo leerlo: falta el permiso del paso 1", "✗ Cannot read it: the permission of step 1 is missing");
        if (etIso.getText().length() == 0) tvIso.setText("");
        else if (!perm) tvIso.setText(sinPermiso);
        else if (!iso.isFile()) tvIso.setText(T.t("✗ No existe (o falta el permiso)", "✗ Not found (or no permission)"));
        else if (iso.length() < (500L << 20)) tvIso.setText(T.t("✗ Demasiado pequeña para ser la ISO", "✗ Too small to be the ISO"));
        else {
            isoOk = true;
            tvIso.setText(String.format("✓ %.2f GB", iso.length() / 1073741824.0));
        }

        File eb = new File(etEboot.getText().toString().trim());
        String h = etEboot.getText().length() == 0 ? "" : cabecera(eb);
        ebootOk = false;
        if (etEboot.getText().length() == 0) tvEboot.setText("");
        else if (!perm) tvEboot.setText(sinPermiso);
        else if (h == null) tvEboot.setText(T.t("✗ No existe (o falta el permiso)", "✗ Not found (or no permission)"));
        else if (h.equals("~PSP")) tvEboot.setText(T.t("✗ Está cifrado: hace falta el volcado descifrado de PPSSPP", "✗ Encrypted: the decrypted PPSSPP dump is needed"));
        else if (!h.equals("\u007fELF")) tvEboot.setText(T.t("✗ No es un EBOOT descifrado (ELF)", "✗ Not a decrypted EBOOT (ELF)"));
        else {
            ebootOk = true;
            tvEboot.setText(T.t("✓ ELF descifrado (la versión se comprueba al compilar)", "✓ Decrypted ELF (the version is checked when building)"));
        }

        File d = new File(datos());
        File e = d;
        while (e != null && !e.exists()) e = e.getParentFile();
        if (e != null) {
            long libre = new StatFs(e.getAbsolutePath()).getAvailableBytes();
            boolean hecho = new File(d, "assets/Packfile").isDirectory();
            tvEspacio.setText((d.getPath().equals(etDatos.getText().toString().trim()) ? "" : "→ " + d.getPath() + "\n") +
                              String.format(T.t("Libre: %.1f GB", "Free: %.1f GB"), libre / 1073741824.0) +
                              (hecho ? T.t(" (ya hay gráficos extraídos: se conservan)", " (graphics already extracted: kept)")
                                     : T.t(" — la primera vez hacen falta unos 7 GB", " — the first build needs about 7 GB")));
            tvEspacio.setTextColor(!hecho && libre < FALTA_PRIMERA ? Color.rgb(255, 160, 100) : Color.LTGRAY);
        }
        refrescar();
    }

    // ---- choosing files

    private void elegir(int req) {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
        try {
            startActivityForResult(i, req);
        } catch (Exception e) {
            Toast.makeText(this, e.toString(), Toast.LENGTH_LONG).show();
        }
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        if (res != RESULT_OK || data == null || data.getData() == null) return;
        String p = ruta(data.getData());
        if (p == null) {
            new AlertDialog.Builder(this).setMessage(T.t("No puedo leer ese archivo por su ruta. Elígelo desde «Almacenamiento interno» " +
                                                         "(no desde Recientes o Descargas), o escribe la ruta a mano.",
                                                         "I cannot read that file by its path. Choose it from \"Internal storage\" " +
                                                         "(not Recent or Downloads), or type the path."))
                .setPositiveButton("OK", null).show();
            return;
        }
        (req == REQ_ISO ? etIso : etEboot).setText(p);
    }

    /** File path of a picked document (the build reads files by path, with "All files access"). */
    private String ruta(Uri u) {
        try {
            if (DocumentsContract.isDocumentUri(this, u)) {
                String id = DocumentsContract.getDocumentId(u);
                String auth = u.getAuthority();
                if ("com.android.externalstorage.documents".equals(auth)) {
                    int c = id.indexOf(':');
                    String vol = id.substring(0, c), rel = id.substring(c + 1);
                    return ("primary".equalsIgnoreCase(vol) ? "/storage/emulated/0" : "/storage/" + vol) + "/" + rel;
                }
                if (id.startsWith("raw:")) return id.substring(4);
            }
            try (Cursor c = getContentResolver().query(u, new String[] {"_data"}, null, null, null)) {
                if (c != null && c.moveToFirst() && c.getString(0) != null && new File(c.getString(0)).isFile()) return c.getString(0);
            }
            try (Cursor c = getContentResolver().query(u, new String[] {android.provider.OpenableColumns.DISPLAY_NAME}, null, null, null)) {
                if (c != null && c.moveToFirst()) {
                    File f = new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), c.getString(0));
                    if (f.isFile()) return f.getAbsolutePath();
                }
            }
        } catch (Exception ignored) {
        }
        return null;
    }

    /** Looks for ISOs and decrypted EBOOTs in shared storage (a few levels deep, Android/ skipped). */
    private void buscar() {
        if (!Environment.isExternalStorageManager()) {
            pedirPermiso();
            return;
        }
        btBuscar.setEnabled(false);
        btBuscar.setText(T.t("Buscando…", "Searching…"));
        new Thread(() -> {
            List<String> isos = new ArrayList<>(), eboots = new ArrayList<>();
            recorrer(new File("/storage/emulated/0"), 0, isos, eboots);
            runOnUiThread(() -> {
                btBuscar.setEnabled(true);
                btBuscar.setText(T.t("Buscar en el teléfono", "Search the phone"));
                escoger(isos, etIso, T.t("ISO", "ISO"), () -> escoger(eboots, etEboot, "EBOOT", null));
            });
        }, "buscar").start();
    }

    private void recorrer(File d, int nivel, List<String> isos, List<String> eboots) {
        File[] l = d.listFiles();
        if (l == null) return;
        for (File f : l) {
            String n = f.getName();
            if (f.isDirectory()) {
                if (nivel < 5 && !n.startsWith(".") && !(nivel == 0 && n.equals("Android"))) recorrer(f, nivel + 1, isos, eboots);
            } else if (n.toLowerCase().endsWith(".iso") && f.length() > (500L << 20)) {
                isos.add(f.getAbsolutePath());
            } else if (f.length() > (2L << 20) && f.length() < (8L << 20) && (n.toUpperCase().endsWith(".BIN") || n.toUpperCase().startsWith("EBOOT")) &&
                       "\u007fELF".equals(cabecera(f))) {
                eboots.add(f.getAbsolutePath());
            }
        }
    }

    private void escoger(List<String> l, EditText destino, String que, Runnable luego) {
        if (l.isEmpty()) {
            Toast.makeText(this, T.t("No encontré ningún archivo de tipo ", "No file found of type ") + que, Toast.LENGTH_LONG).show();
            if (luego != null) luego.run();
            return;
        }
        if (l.size() == 1) {
            destino.setText(l.get(0));
            if (luego != null) luego.run();
            return;
        }
        new AlertDialog.Builder(this).setTitle(que).setItems(l.toArray(new String[0]), (dl, i) -> {
            destino.setText(l.get(i));
            if (luego != null) luego.run();
        }).setNegativeButton(T.t("Ninguno", "None"), (dl, i) -> { if (luego != null) luego.run(); }).show();
    }

    // ---- build

    private int hilos() {
        ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
        getSystemService(ActivityManager.class).getMemoryInfo(mi);
        double gb = mi.totalMem / 1073741824.0;
        int porRam = (int) Math.floor((gb - 3) / 1.5);
        return Math.max(1, Math.min(4, Math.min(porRam, Runtime.getRuntime().availableProcessors() - 2)));
    }

    private void compilar() {
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 3);
        String iso = etIso.getText().toString().trim(), eboot = etEboot.getText().toString().trim();
        String datos = datos();
        prefs.edit().putString("iso", iso).putString("eboot", eboot).putString("datos", datos).remove("cierre").apply();
        Diag.anotar("compilar: iso=" + iso + " eboot=" + (ebootOk ? eboot : "-") + " datos=" + datos + " hilos=" + hilos());
        // the data folder must be writable before the service starts (its install.log goes there)
        File dd = new File(datos), prueba = new File(dd, ".tttrecomp_prueba");
        dd.mkdirs();
        boolean escribe = false;
        try (java.io.FileOutputStream o = new java.io.FileOutputStream(prueba)) {
            o.write('x');
            escribe = true;
        } catch (Exception ex) {
            Diag.anotar("compilar: no se puede escribir en " + datos + ": " + ex);
        }
        prueba.delete();
        if (!escribe) {
            CompilarService.error = T.t("No puedo crear ni escribir la carpeta de datos ", "Cannot create or write the data folder ") + datos;
            CompilarService.inicio = 0;
            refrescar();
            return;
        }
        Intent i = new Intent(this, CompilarService.class).putExtra(CompilarService.EXTRA_ISO, iso)
            .putExtra(CompilarService.EXTRA_EBOOT, ebootOk ? eboot : "").putExtra(CompilarService.EXTRA_DATOS, datos)
            .putExtra(CompilarService.EXTRA_HILOS, hilos());
        try {
            startForegroundService(i);
        } catch (Exception ex) {
            Diag.anotar("compilar: startForegroundService falló: " + ex);
            CompilarService.error = T.t("Android no dejó arrancar la compilación: ", "Android refused to start the build: ") + ex;
            refrescar();
            return;
        }
        CompilarService.corriendo = true;   // until the service takes over, so the buttons change at once
        CompilarService.inicio = System.currentTimeMillis();   // the elapsed time counts from 0 until the service sets it
        CompilarService.pasoK = CompilarService.pasoN = CompilarService.avA = CompilarService.avB = 0;
        CompilarService.error = null;
        CompilarService.listo = false;
        refrescar();
    }

    private void refrescar() {
        if (tvPaso == null) return;
        boolean corr = CompilarService.corriendo, perm = Environment.isExternalStorageManager();
        // a rebuild after an app update can use the copy in the data folder and needs no EBOOT (the patches are kept)
        boolean previo = new File(datos(), "build_state.json").isFile();
        btCompilar.setEnabled(!corr && perm && isoOk && (ebootOk || previo));
        btCompilar.setVisibility(corr ? View.GONE : View.VISIBLE);
        btCancelar.setVisibility(corr ? View.VISIBLE : View.GONE);
        for (View v : entradas) v.setEnabled(!corr);
        boolean ok = !corr && (CompilarService.listo || listo());
        btJugar.setVisibility(ok ? View.VISIBLE : View.GONE);
        if (corr || CompilarService.inicio > 0) {
            tvPaso.setText(corr ? T.paso(CompilarService.pasoK, CompilarService.pasoN, CompilarService.clave)
                                : CompilarService.listo ? T.t("✓ Juego listo", "✓ Game ready") : "");
            long t = ((corr ? System.currentTimeMillis() : CompilarService.fin) - CompilarService.inicio) / 1000;
            tvEstado.setText(String.format("%d:%02d", t / 60, t % 60) +
                             (CompilarService.avB > 0 ? String.format("  ·  %d / %d", CompilarService.avA, CompilarService.avB) : "") +
                             "  ·  " + datos() + "/install.log");
            pb.setVisibility(corr ? View.VISIBLE : View.GONE);
            if (CompilarService.avB > 0) {
                pb.setIndeterminate(false);
                pb.setMax(CompilarService.avB);
                pb.setProgress(CompilarService.avA);
            } else {
                pb.setIndeterminate(true);
            }
            StringBuilder sb = new StringBuilder();
            synchronized (CompilarService.ultimas) {
                for (String s : CompilarService.ultimas) sb.append(s).append('\n');
            }
            tvLog.setText(sb.toString());
        } else {
            tvPaso.setText(listo() ? T.t("✓ El juego ya está compilado para esta versión de la app", "✓ The game is already built for this app version")
                                   : prefs.contains("listo") ? T.t("La app se actualizó: vuelve a compilar (solo rehace lo que cambió)",
                                                                   "The app was updated: build again (only what changed is redone)") : "");
            pb.setVisibility(View.GONE);
        }
        String cierre = prefs.getString("cierre", null);
        if (!corr && CompilarService.error != null) tvError.setText("✗ " + CompilarService.error);
        else if (!corr && cierre != null)
            tvError.setText(T.t("✗ La app se cerró por un error: ", "✗ The app closed because of an error: ") + cierre +
                            T.t("\nDetalles en ", "\nDetails in ") + Diag.PUBLICO);
        else tvError.setText("");
    }
}
