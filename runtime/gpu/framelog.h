// Per-frame record to find what makes frames heavy (port addition, off unless the game folder has medir.txt or TTT_MEDIR=1):
// GPU work of the frame (kgsl busy counter), screen area covered by each kind of draw and which screen effects ran. One CSV
// line per presented frame in medicion_cuadros.csv, appended every 5 s by a side thread. GL thread only
// Included by gpu_gl.h after the GQ_ categories
#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static bool flg_on = false;
static double flg_px[GQ_N], flg_addpx[GQ_N];   // pixels drawn, and the part of them with additive blending
static long flg_dn = 0, flg_rt[GQ_N];          // draws; triangles of GPU resident draws (their area is not known here)
static int flg_ki = 0, flg_atk = -1;           // ki lights on the map; atmosphere shader variant

// area as gq_area computes it: each corner clamped to the target, triangles behind the camera skipped
template <class V> static void flg_draw(int cat, const V* v, const uint32_t* idx, size_t n, int tw, int th, int blend) {
    double W = tw * 0.5, H = th * 0.5, a = 0;
    for (size_t i = 0; i + 2 < n; i += 3) {
        const V* t[3] = {&v[idx ? idx[i] : i], &v[idx ? idx[i + 1] : i + 1], &v[idx ? idx[i + 2] : i + 2]};
        if (!(t[0]->w > 1e-4f && t[1]->w > 1e-4f && t[2]->w > 1e-4f)) continue;
        double x[3], y[3];
        for (int k = 0; k < 3; k++) {
            x[k] = std::max(-W, std::min(W, (double)t[k]->x / t[k]->w * W));
            y[k] = std::max(-H, std::min(H, (double)t[k]->y / t[k]->w * H));
        }
        a += std::fabs((x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])) * 0.5;
    }
    flg_px[cat] += a;
    if (blend >= 0 && ((blend >> 4) & 15) == 10) flg_addpx[cat] += a;
    flg_dn++;
}
static void flg_resident(int cat, size_t indices) { flg_rt[cat] += (long)(indices / 3); flg_dn++; }

struct FlgFx { uint32_t frame; double screen_px; int battle, bloom, imode, spark, flames, afx, glow, wave; float rush, dash, lines, ab, shake, charge; };

static void flg_frame(const FlgFx& f) {
#ifndef _WIN32
    static int state = -1, fd = -1, nl = 0;
    static int mhz[32];
    static long long prev[32];
    static double t0 = 0, last = 0;
    static std::string buf;
    static long frames = 0;
    auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    if (state < 0) {
        const char* e = getenv("TTT_MEDIR");
        struct stat st;
        state = e && *e ? atoi(e) != 0 : stat("medir.txt", &st) == 0;
        if (state && !stat("medicion_cuadros.csv", &st) && st.st_size > 200 * 1000 * 1000) state = 0;   // left on and forgotten
        if (!state) return;
        if (FILE* h = fopen("/sys/class/kgsl/kgsl-3d0/freq_table_mhz", "r")) { while (nl < 32 && fscanf(h, "%d", &mhz[nl]) == 1) nl++; fclose(h); }
        fd = open("/sys/class/kgsl/kgsl-3d0/gpu_clock_stats", O_RDONLY);
        flg_on = true;
        t0 = now();
        buf = "t,cuadro,ms,gpu_ms,gpu_Mc,combate,a_mapa,a_fx,a_fx_adit,a_2d,a_2d_adit,a_luch,a_sombra,a_peq,a_otros,r_mapa,r_fx,r_luch,r_sombra,r_otros,"
              "dibujos,ki,atm,bloom,rush,dash,lineas,aberr,sacudida,impacto,carga,spark,llamas,afx,brillo_cel,ola\n";
        printf("medicion: registro por cuadro en medicion_cuadros.csv (contador de GPU %s)\n", fd >= 0 && nl ? "disponible" : "no disponible");
    }
    if (!state) return;
    double t = now(), busy = 0, cyc = 0;
    if (fd >= 0 && nl) {
        char s[512];
        ssize_t n = pread(fd, s, sizeof s - 1, 0);
        if (n > 0) {
            s[n] = 0;
            char* p = s;
            for (int i = 0; i < nl; i++) {
                char* end;
                long long v = strtoll(p, &end, 10);
                if (end == p) break;
                p = end;
                if (last > 0) { busy += (double)(v - prev[i]); cyc += (double)(v - prev[i]) * mhz[i]; }
                prev[i] = v;
            }
        }
    }
    if (last > 0 && f.screen_px > 0) {
        double luch = flg_px[GQ_FIG] + flg_px[GQ_FIGP] + flg_px[GQ_FIGR] + flg_px[GQ_FIGRC];
        long rluch = flg_rt[GQ_FIG] + flg_rt[GQ_FIGP] + flg_rt[GQ_FIGR] + flg_rt[GQ_FIGRC];
        double other = 0; long rother = 0;
        for (int k = 0; k < GQ_N; k++) { other += flg_px[k]; rother += flg_rt[k]; }
        other -= flg_px[GQ_MAP] + flg_px[GQ_FX3] + flg_px[GQ_2D] + flg_px[GQ_SHD] + flg_px[GQ_SMALL] + luch;
        rother -= flg_rt[GQ_MAP] + flg_rt[GQ_FX3] + flg_rt[GQ_SHD] + rluch;
        double k = 1.0 / f.screen_px;
        char s[640];
        snprintf(s, sizeof s, "%.3f,%u,%.2f,%.2f,%.3f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%ld,%ld,%ld,%ld,%ld,%ld,%d,%d,%d,%.2f,%.2f,%.2f,%.3f,%.2f,%d,%.2f,%d,%d,%d,%d,%d\n",
                 t - t0, f.frame, (t - last) * 1000.0, busy / 1000.0, cyc / 1e6, f.battle,
                 flg_px[GQ_MAP] * k, flg_px[GQ_FX3] * k, flg_addpx[GQ_FX3] * k, flg_px[GQ_2D] * k, flg_addpx[GQ_2D] * k, luch * k, flg_px[GQ_SHD] * k, flg_px[GQ_SMALL] * k, other * k,
                 flg_rt[GQ_MAP], flg_rt[GQ_FX3], rluch, flg_rt[GQ_SHD], rother, flg_dn, flg_ki, flg_atk, f.bloom, f.rush, f.dash, f.lines, f.ab, f.shake, f.imode, f.charge, f.spark, f.flames, f.afx, f.glow, f.wave);
        buf += s;
    }
    last = t;
    for (int k = 0; k < GQ_N; k++) { flg_px[k] = 0; flg_addpx[k] = 0; flg_rt[k] = 0; }
    flg_dn = 0; flg_ki = 0; flg_atk = -1;
    if (++frames % 300 == 0 && !buf.empty()) {
        std::thread([s = std::move(buf)] {
            if (FILE* h = fopen("medicion_cuadros.csv", "ab")) { fwrite(s.data(), 1, s.size(), h); fclose(h); }
        }).detach();
        buf.clear();
    }
#else
    (void)f;
#endif
}
