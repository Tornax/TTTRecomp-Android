package local.tttrecomp.port;

import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.os.Environment;
import android.provider.OpenableColumns;
import android.provider.Settings;
import android.system.Os;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import org.libsdl.app.SDL;
import org.libsdl.app.SDLActivity;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

// SDLActivity with the port's libraries and arguments. The game data lives in /storage/emulated/0/TTTRecomp,
// so the first launch asks for "All files access" (the native side explains what is missing if it cannot read it).
public class TTTActivity extends SDLActivity {
    @Override
    protected void onCreate(Bundle state) {
        if (!Environment.isExternalStorageManager()) {
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName())));
            } catch (Exception e) {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
        }
        // the online account (name and session key) stays in the app's private storage, not in the shared data folder
        try {
            Os.setenv("TTT_ONLINE_CFG", new File(getFilesDir(), "online.cfg").getAbsolutePath(), false);
        } catch (Exception ignored) {
        }
        super.onCreate(state);
        hideSystemBars();
    }

    // full screen game: status and navigation bars hidden (a swipe from the edge shows them for a moment), and the
    // picture also covers the camera cutout
    private void hideSystemBars() {
        Window w = getWindow();
        WindowManager.LayoutParams lp = w.getAttributes();
        lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        w.setAttributes(lp);
        w.setDecorFitsSystemWindows(false);
        WindowInsetsController c = w.getInsetsController();
        if (c != null) {
            c.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        }
    }

    // SDL restores its own window style on focus changes; the bars are hidden again after it
    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemBars();
        lanLock(true);
    }

    @Override
    protected void onPause() {
        lanLock(false);
        super.onPause();
    }

    // LAN play finds the other players by UDP broadcast: many Wi-Fi drivers drop broadcast and multicast packets to save
    // power unless an app holds this lock. Held only while the game is in the foreground.
    private WifiManager.MulticastLock lan;

    private void lanLock(boolean on) {
        try {
            if (lan == null) {
                WifiManager wm = (WifiManager) getApplicationContext().getSystemService(WIFI_SERVICE);
                if (wm == null) return;
                lan = wm.createMulticastLock("TTTRecomp LAN");
                lan.setReferenceCounted(false);
            }
            if (on) lan.acquire(); else lan.release();
        } catch (Exception ignored) {
        }
    }

    // Mod library (ui/library_sdl.inc): the system document picker for a .mkpak (kind 0) or an image (kind 1). The chosen
    // document is copied into the app's cache (a content:// document has no path) off the UI thread, then handed to the
    // game; null when cancelled. Called from the game's thread through JNI.
    private static final int PICK_REQ = 0x7700;

    public void pickFile(final int kind) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType(kind == 1 ? "image/*" : "*/*");
                try {
                    startActivityForResult(i, PICK_REQ + kind);
                } catch (Exception e) {
                    nativePicked(null);
                }
            }
        });
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        if (req != PICK_REQ && req != PICK_REQ + 1) {
            super.onActivityResult(req, res, data);
            return;
        }
        final Uri u = res == RESULT_OK && data != null ? data.getData() : null;
        if (u == null) {
            nativePicked(null);
            return;
        }
        new Thread(new Runnable() {
            @Override
            public void run() {
                nativePicked(copyPicked(u));
            }
        }).start();
    }

    private String copyPicked(Uri u) {
        String name = "archivo";
        try (Cursor c = getContentResolver().query(u, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst() && c.getString(0) != null) name = c.getString(0);
        } catch (Exception ignored) {
        }
        name = name.replaceAll("[^A-Za-z0-9._ -]", "_");
        File dir = new File(getCacheDir(), "pick");
        dir.mkdirs();
        File out = new File(dir, name);
        try (InputStream in = getContentResolver().openInputStream(u); OutputStream os = new FileOutputStream(out)) {
            if (in == null) return null;
            byte[] b = new byte[1 << 16];
            for (int n; (n = in.read(b)) > 0;) os.write(b, 0, n);
            return out.getAbsolutePath();
        } catch (Exception e) {
            return null;
        }
    }

    public static native void nativePicked(String path);

    @Override
    protected String[] getLibraries() {
        // dependencies first: Termux's libc++ and execinfo travel inside the APK
        return new String[] { "c++_shared", "android-execinfo", "SDL2", "main" };
    }

    // Installer app (android/instalador): the game's libmain.so is not in the APK but built on the phone into
    // files/game/, and the data folder is the one chosen in the installer. The personal APK has neither.
    private File builtMain() {
        File f = new File(getFilesDir(), "game/libmain.so");
        return f.isFile() ? f : null;
    }

    @Override
    public void loadLibraries() {
        File f = builtMain();
        if (f == null) {
            super.loadLibraries();
            return;
        }
        String datos = getSharedPreferences("instalador", MODE_PRIVATE).getString("datos", null);
        if (datos != null) {
            try {
                Os.setenv("TTT_DATA_DIR", datos, true);
            } catch (Exception ignored) {
            }
        }
        for (String lib : new String[] { "c++_shared", "android-execinfo", "SDL2" }) SDL.loadLibrary(lib, this);
        System.load(f.getAbsolutePath());
    }

    @Override
    protected String getMainSharedObject() {
        File f = builtMain();
        return f != null ? f.getAbsolutePath() : super.getMainSharedObject();
    }

    @Override
    protected String[] getArguments() {
        return new String[] { "../../game/EBOOT.OLD", "--window" };
    }
}
