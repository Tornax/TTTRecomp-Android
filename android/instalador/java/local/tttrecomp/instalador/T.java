package local.tttrecomp.instalador;

import java.util.Locale;

/** Texts of the installer: Spanish on Spanish phones, English otherwise. */
final class T {
    private static final boolean ES = "es".equals(Locale.getDefault().getLanguage());

    static String t(String es, String en) {
        return ES ? es : en;
    }

    /** Name of a step of tools/build_from_iso.py (its @paso keys). */
    static String nombrePaso(String clave) {
        switch (clave) {
            case "iso": return t("Leer la ISO", "Reading the ISO");
            case "juego": return t("Copiar los archivos del juego", "Copying the game files");
            case "parches": return t("Aplicar los parches del port", "Applying the port's patches");
            case "traducir": return t("Traducir el código del juego (MIPS → C++)", "Translating the game code (MIPS → C++)");
            case "compilar": return t("Compilar y enlazar", "Compiling and linking");
            case "assets": return t("Extraer gráficos, textos y sonido", "Extracting graphics, texts and sound");
            default: return clave;
        }
    }

    static String paso(int k, int n, String clave) {
        if (n == 0) return t("Preparando…", "Preparing…");
        return t("Paso ", "Step ") + k + "/" + n + ": " + nombrePaso(clave);
    }
}
