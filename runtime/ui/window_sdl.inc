// Window, presentation and input on SDL2 (Linux, Termux:X11, Android). Included by window.cpp when
// built with -DTTT_SDL=1 outside Windows. Same entry points as the Win32 version; the PC-only tools
// (native editors, second monitor, mod manager windows) are not part of this build.
//
// Threads: the window is created on the main thread and psp_window_paint runs there too (scheduler hook),
// so SDL events, the main GL context and presentation never leave it. Guest threads only read the
// input values the hook last computed.

#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <thread>
#include <condition_variable>
#define TTT_GL_IMPL
#include "gpu/gl.h"
#define TTT_VK_IMPL
#include "gpu/vk.h"
#include "gpu/vk_ubo.h"
#include "ui/window_vk.inc"
// TTT_NATIVE_EGL: the pbuffer has its own size; Vulkan uses its swapchain/headless drawable
static void gl_drawable(SDL_Window* w, int* a, int* b) {
    if (vk_ready()) { vk_drawable(w, a, b); return; }
    if (ne_on() && ne_w > 0) { *a = ne_w; *b = ne_h; } else SDL_GL_GetDrawableSize(w, a, b);
}

// ---- getenv with a cache. The runtime reads its TTT_* settings with getenv in hot paths on purpose (the settings menu
// changes them while the game runs), tens of thousands of times per frame; bionic's getenv compares the name against
// every variable (~2% of the emulation thread). Each name keeps its answer until any variable is set again: setenv,
// unsetenv and putenv are wrapped to bump a generation number. No locks: an entry is published whole through an atomic
// pointer, entries come from a fixed pool that is never recycled (no malloc inside getenv), a full pool falls back to
// the plain call.
#include <dlfcn.h>
// built with -fno-emulated-tls (native thread_local): Bionic refuses an ARM64 executable whose TLS segment is aligned
// to less than 64 bytes, so one 64-aligned variable sets the segment's alignment
alignas(64) __attribute__((used)) static thread_local char tls_align64;
namespace envc {
struct Rec { char name[48]; uint32_t gen; const char* val; };
static std::atomic<uint32_t> gen{1};
static std::atomic<Rec*> tab[1024];
static Rec pool[32768];   // never reused (a reader may hold any entry); ~70 setenv bursts of the menu before it runs out
static std::atomic<uint32_t> used{0};
// the C library's own function (libmain.so of the APK is dlopen'ed, so RTLD_NEXT is not relied on)
template <class F> static F real(const char* n) {
    static F f = [n] { void* lc = dlopen("libc.so", RTLD_NOW | RTLD_NOLOAD); void* p = lc ? dlsym(lc, n) : nullptr; return (F)(p ? p : dlsym(RTLD_NEXT, n)); }();
    return f;
}
}
extern "C" char* getenv(const char* k) {
    typedef char* (*G)(const char*);
    G rg = envc::real<G>("getenv");
    if (!k) return rg(k);
    size_t n = strnlen(k, 48);
    if (n >= 48) return rg(k);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ (uint8_t)k[i]) * 16777619u;
    std::atomic<envc::Rec*>& slot = envc::tab[h & 1023];
    uint32_t g = envc::gen.load(std::memory_order_acquire);
    envc::Rec* r = slot.load(std::memory_order_acquire);
    if (r && r->gen == g && !memcmp(r->name, k, n + 1)) return (char*)r->val;
    char* v = rg(k);
    uint32_t u = envc::used.fetch_add(1, std::memory_order_relaxed);
    if (u < sizeof(envc::pool) / sizeof(envc::pool[0])) {
        envc::Rec* w = &envc::pool[u];
        memcpy(w->name, k, n + 1); w->gen = g; w->val = v;
        slot.store(w, std::memory_order_release);
    }
    return v;
}
extern "C" int setenv(const char* k, const char* v, int o) {
    typedef int (*S)(const char*, const char*, int);
    int r = envc::real<S>("setenv")(k, v, o);
    envc::gen.fetch_add(1, std::memory_order_acq_rel);
    return r;
}
extern "C" int unsetenv(const char* k) {
    typedef int (*U)(const char*);
    int r = envc::real<U>("unsetenv")(k);
    envc::gen.fetch_add(1, std::memory_order_acq_rel);
    return r;
}
extern "C" int putenv(char* s) {
    typedef int (*P)(char*);
    int r = envc::real<P>("putenv")(s);
    envc::gen.fetch_add(1, std::memory_order_acq_rel);
    return r;
}

static SDL_Window* ventana = nullptr;
static int cli_w = 480 * 2, cli_h = 272 * 2;
static bool usar_gl = false;
static bool completa = false;
static int vista_var = -1;

#if defined(__aarch64__)
static double raw_clock() { return (double)perf_clock() * 1e-9; }   // the CPU counter (perf.h): SDL's goes through clock_gettime, and the waits poll it a lot
#else
static double raw_clock() { return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }
#endif

// TTT_FIT: 0 black bars without distortion, 1 stretch to the window, 2 fill by widening the 3D field
static int modo_vista() {
    if (vista_var < 0) { const char* e = getenv("TTT_FIT"); vista_var = e ? atoi(e) : 2; }
    return vista_var;
}
// android.cfg: on-screen controls and the widest picture, set from the menu (Controls, Graphics > Display). The
// environment variables give the starting values; the file, once written, wins
enum { TG_FACE, TG_STICK, TG_DPAD, TG_L, TG_R, TG_SELECT, TG_START, TG_MENU, TG_PD, TG_N };   // android.cfg saves the numbers: add at the end
struct TouchCfg {
    int show = 2;              // TTT_TOUCH: 2 after the first touch, 1 always, 0 never
    float scale = 1.0f;        // TTT_TOUCH_SCALE
    float alpha = 1.0f;        // TTT_TOUCH_ALPHA
    int floating = 1;          // TTT_TOUCH_FLOAT
    int vibrate = 1;           // TTT_TOUCH_VIBRATE
    float aspect = 16.0f / 9.0f;   // TTT_MAX_ASPECT
    int pd_btn = 1;            // the switch button of PD battles (drawn only during one); removed or added in the editor
    float off[TG_N][2] = {};   // where each group was moved to (screen height units)
};
static TouchCfg tcfg;
static bool tcfg_read = false;
static void tcfg_load() {
    if (tcfg_read) return;
    tcfg_read = true;
    auto env = [](const char* k, float def) { const char* e = getenv(k); return e && *e ? (float)atof(e) : def; };
    tcfg.show = (int)env("TTT_TOUCH", 2); tcfg.scale = env("TTT_TOUCH_SCALE", 1.0f); tcfg.alpha = env("TTT_TOUCH_ALPHA", 1.0f);
    tcfg.floating = env("TTT_TOUCH_FLOAT", 1) != 0; tcfg.vibrate = env("TTT_TOUCH_VIBRATE", 1) != 0;
    tcfg.aspect = env("TTT_MAX_ASPECT", 16.0f / 9.0f);
    if (FILE* f = fopen("android.cfg", "r")) {
        char l[256]; int g; float a, b;
        while (fgets(l, sizeof(l), f)) {
            if (sscanf(l, "pos %d %f %f", &g, &a, &b) == 3) { if (g >= 0 && g < TG_N) { tcfg.off[g][0] = a; tcfg.off[g][1] = b; } }
            else if (sscanf(l, "show %d", &g) == 1) tcfg.show = g;
            else if (sscanf(l, "scale %f", &a) == 1) tcfg.scale = a;
            else if (sscanf(l, "alpha %f", &a) == 1) tcfg.alpha = a;
            else if (sscanf(l, "float %d", &g) == 1) tcfg.floating = g != 0;
            else if (sscanf(l, "vibrate %d", &g) == 1) tcfg.vibrate = g != 0;
            else if (sscanf(l, "pd %d", &g) == 1) tcfg.pd_btn = g != 0;
            else if (sscanf(l, "max_aspect %f", &a) == 1) tcfg.aspect = a;
        }
        fclose(f);
    }
    tcfg.scale = std::max(0.5f, std::min(1.6f, tcfg.scale));
    tcfg.alpha = std::max(0.2f, std::min(2.0f, tcfg.alpha));
    if (tcfg.aspect < 0.0f) tcfg.aspect = 0.0f;
}
static void tcfg_save() {
    FILE* f = fopen("android.cfg", "w");
    if (!f) return;
    fprintf(f, "show %d\nscale %.2f\nalpha %.2f\nfloat %d\nvibrate %d\nmax_aspect %.4f\n", tcfg.show, tcfg.scale, tcfg.alpha, tcfg.floating, tcfg.vibrate, tcfg.aspect);
    fprintf(f, "pd %d\n", tcfg.pd_btn);
    for (int g = 0; g < TG_N; g++) if (tcfg.off[g][0] != 0.0f || tcfg.off[g][1] != 0.0f) fprintf(f, "pos %d %.4f %.4f\n", g, tcfg.off[g][0], tcfg.off[g][1]);
    fclose(f);
}

// widest picture fit 2 widens to. The game's widened backgrounds and menus are drawn for about 16:9 (a PC monitor); on a
// phone (~2.1:1) the extra width showed black and white corners with panels floating in them, so past this the sides
// become plain black bars. 0 = no limit
static double max_aspect() { tcfg_load(); return tcfg.aspect; }
static void destino_en(int cw, int ch, int* dx, int* dy, int* dw, int* dh) {
    double a = 480.0 / 272.0;
    if (modo_vista() == 2 && ch > 0 && max_aspect() > 0.0 && (double)cw / ch > max_aspect()) a = max_aspect();
    else if (modo_vista() != 0) { *dx = 0; *dy = 0; *dw = cw; *dh = ch; return; }
    int w = cw, h = (int)(cw / a + 0.5);
    if (h > ch) { h = ch; w = (int)(ch * a + 0.5); }
    *dw = w; *dh = h;
    *dx = (cw - w) / 2; *dy = (ch - h) / 2;
}
static void destino(int* dx, int* dy, int* dw, int* dh) { destino_en(cli_w, cli_h, dx, dy, dw, dh); }

// ---- presentation: the frame (renderer texture or software canvas) drawn as one triangle over the window
static GLuint tex_gl = 0, prog_gl = 0, vao_gl = 0;
static GLuint prog_cr0 = 0, prog_cr1 = 0, prog_bil = 0;
static GLint u_cr0_sc = -1, u_cr0_it = -1, u_cr0_mx = -1;
static GLint u_cr1_sc = -1, u_cr1_it = -1, u_cr1_mx = -1, u_cr1_d = -1, u_cr1_n = -1;
static GLint u_bil_sc = -1, u_bil_it = -1, u_bil_mx = -1, u_bil_d = -1, u_bil_n = -1;
static bool opt_pres_on() {
    static int abv = -1, v = -1;
    if (abv < 0) { const char* e = getenv("TTT_AB"); abv = e && *e ? 1 : 0; }
    if (v < 0 || abv) { const char* e = getenv("TTT_OPT_PRES"); v = e && *e ? atoi(e) : 1; }
    return v > 0;
}
static int tex_w = 0, tex_h = 0, filtro_var = -1;
static GLuint tex_ext = 0;
static float ext_su = 1.0f, ext_sv = 1.0f;
static int ext_tw = 0, ext_th = 0;
static GLsync valla_ext = nullptr;
static int repetir_n = 1;
static double t_rep = 0;
static GLuint tex_mid = 0; static int mid_mode = 0; static bool mid_pend = false, mid_show = false;
// Mailbox for the frame the GL side hands over (psp_window_texture/_mid between psp_window_present_begin and _end). With the
// asynchronous present (B5, android/PLAN_HILO_GE.md) the GL thread publishes from its own thread while this one may be
// painting: a paint and a present never overlap (mb_paint / mb_pres), and the GL thread's GPU waits for the last paint's
// fence (mb_used) before it rewrites the textures that paint sampled (present targets, FXAA, smooth-motion frame).
static std::mutex mb_mx; static std::condition_variable mb_cv;
static bool mb_new = false, mb_paint = false, mb_pres = false;
static GLuint mb_t = 0, mb_mid = 0; static int mb_tw = 0, mb_th = 0, mb_mmode = 0; static float mb_su = 1.0f, mb_sv = 1.0f;
static GLsync mb_v = nullptr, mb_used = nullptr;
static void mb_apply() {   // with mb_mx held and no present in progress: the newest published frame becomes the window's
    if (!mb_new) return;
    mb_new = false;
    tex_ext = mb_t; ext_tw = mb_tw; ext_th = mb_th; ext_su = mb_su; ext_sv = mb_sv;
    if (valla_ext && !vk_ready()) glDeleteSync(valla_ext);
    valla_ext = mb_v; mb_v = nullptr;
    tex_mid = mb_mid; mid_mode = mb_mmode;
}
static void mb_pull() { std::unique_lock<std::mutex> lk(mb_mx); mb_cv.wait(lk, [] { return !mb_pres; }); mb_apply(); }
static double mid_due = 0, mid_prev = 0, mid_per = 1.0 / 30.0, mid_lat = 0, mid_lmax = 0; static int mid_n = 0;
static GLint u_escuv = -1, u_tamtex = -1, u_razon = -1, u_nitidez = -1, u_modo = -1, u_tramo = -1, u_velo = -1, u_bgr = -1;

// TTT_FILTER: 0 nearest, 1 bilinear, 2 box when shrinking and Catmull-Rom when enlarging
static int filtro_modo() {
    static int abv = -1; if (abv < 0) { const char* e = getenv("TTT_AB"); abv = e && *e ? 1 : 0; }
    if (filtro_var < 0 || (abv && filtro_var > 0)) { const char* e = getenv("TTT_FILTER"); filtro_var = e ? atoi(e) : 2; if (abv && filtro_var < 1) filtro_var = 1; }   // A/B: 1 (bilinear) or 2, same texture filter
    return filtro_var;
}
static int filtro_gl() { return filtro_modo() == 0 ? GL_NEAREST : GL_LINEAR; }
static float nitidez_var = -1.0f;
static float sharpness() {
    static int abv = -1; if (abv < 0) { const char* e = getenv("TTT_AB"); abv = e && *e ? 1 : 0; }
    if (nitidez_var < 0.0f || abv) { const char* e = getenv("TTT_SHARPNESS"); nitidez_var = e ? (float)atof(e) : 0.0f; }
    return nitidez_var;
}

static const char* VS_PRES =
    "#version 330 core\n"
    "out vec2 uv;\n"
    "void main(){\n"
    "  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
    "  uv = vec2(p.x, 1.0 - p.y);\n"
    "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

// same filter as the Win32 build; bgr = 1 when the source is the software canvas (BGRA words uploaded as RGBA)
static const char* FS_PRES =
    "#version 330 core\n"
    "in vec2 uv;\n"
    "uniform sampler2D lienzo;\n"
    "uniform vec2 esc_uv;\n"
    "uniform vec2 tam_tex;\n"
    "uniform vec2 razon;\n"
    "uniform float nitidez;\n"
    "uniform int modo;\n"
    "uniform vec2 tramo;\n"
    "uniform float velo;\n"
    "uniform int bgr;\n"
    "out vec4 salida;\n"
    "vec3 tap(vec2 t){ return texture(lienzo, clamp(t, vec2(0.5), esc_uv * tam_tex - vec2(0.5)) / tam_tex).rgb; }\n"
    "void main(){\n"
    "  vec2 u2 = vec2(tramo.x + uv.x * tramo.y, uv.y);\n"
    "  vec2 tc = u2 * esc_uv * tam_tex;\n"
    "  vec3 c;\n"
    "  if (modo < 2) { c = texture(lienzo, u2 * esc_uv).rgb; }\n"
    "  else if (razon.x > 1.25 || razon.y > 1.25) {\n"
    "    int nx = int(min(ceil(razon.x), 4.0)), ny = int(min(ceil(razon.y), 4.0));\n"
    "    vec2 paso = razon / vec2(float(nx), float(ny));\n"
    "    vec2 base = tc - razon * 0.5 + paso * 0.5;\n"
    "    c = vec3(0.0);\n"
    "    for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++)\n"
    "      c += tap(base + vec2(float(x), float(y)) * paso);\n"
    "    c /= float(nx * ny);\n"
    "  } else {\n"
    // the same Catmull-Rom with 9 bilinear reads: per axis the weights of the 4 texels (cr at 1+f, f, 1-f, 2-f, they add up to 1), the
    // two middle ones (both positive) read together at their weighted position
    "    vec2 p = tc - 0.5; vec2 f = fract(p); vec2 b = floor(p) + 0.5;\n"
    "    vec2 w0 = f*(-0.5 + f*(1.0 - 0.5*f)), w1 = 1.0 + f*f*(-2.5 + 1.5*f), w2 = f*(0.5 + f*(2.0 - 1.5*f)), w3 = f*f*(-0.5 + 0.5*f);\n"
    "    vec2 w12 = w1 + w2, t0 = b - 1.0, t12 = b + w2/w12, t3 = b + 2.0;\n"
    "    c = (tap(vec2(t0.x, t0.y))*w0.x + tap(vec2(t12.x, t0.y))*w12.x + tap(vec2(t3.x, t0.y))*w3.x)*w0.y\n"
    "      + (tap(vec2(t0.x, t12.y))*w0.x + tap(vec2(t12.x, t12.y))*w12.x + tap(vec2(t3.x, t12.y))*w3.x)*w12.y\n"
    "      + (tap(vec2(t0.x, t3.y))*w0.x + tap(vec2(t12.x, t3.y))*w12.x + tap(vec2(t3.x, t3.y))*w3.x)*w3.y;\n"
    "  }\n"
    "  if (nitidez > 0.0) {\n"
    "    vec2 d = max(razon, vec2(1.0));\n"
    "    vec3 n = (tap(tc + vec2(d.x, 0.0)) + tap(tc - vec2(d.x, 0.0))\n"
    "            + tap(tc + vec2(0.0, d.y)) + tap(tc - vec2(0.0, d.y))) * 0.25;\n"
    "    c = clamp(c + (c - n) * nitidez, 0.0, 1.0);\n"
    "  }\n"
    "  if (velo > 0.0) {\n"
    "    vec2 d = vec2(esc_uv.x * tam_tex.x * 0.0025);\n"
    "    vec3 b = vec3(0.0);\n"
    "    for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) b += tap(tc + vec2(float(x), float(y)) * d);\n"
    "    c = mix(c, b / 81.0 * 0.4, velo);\n"
    "  }\n"
    "  if (bgr == 1) c = c.bgr;\n"
    "  salida = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
    "}\n";

static const char* FS_PRES_CR0 =
    "#version 330 core\n"
    "in vec2 uv;\n"
    "uniform sampler2D lienzo;\n"
    "uniform vec2 tc_scale;\n"
    "uniform vec2 inv_tex;\n"
    "uniform vec2 tc_max;\n"
    "out mediump vec4 salida;\n"
    "void main(){\n"
    "  vec2 tc = uv * tc_scale;\n"
    "  vec2 p = tc - 0.5; vec2 f = fract(p); vec2 b = floor(p) + 0.5;\n"
    "  vec2 w0 = f*(-0.5 + f*(1.0 - 0.5*f)), w1 = 1.0 + f*f*(-2.5 + 1.5*f), w2 = f*(0.5 + f*(2.0 - 1.5*f)), w3 = f*f*(-0.5 + 0.5*f);\n"
    "  vec2 w12 = w1 + w2;\n"
    "  vec2 u0 = clamp(b - 1.0, vec2(0.5), tc_max) * inv_tex;\n"
    "  vec2 u12 = clamp(b + w2 / w12, vec2(0.5), tc_max) * inv_tex;\n"
    "  vec2 u3 = clamp(b + 2.0, vec2(0.5), tc_max) * inv_tex;\n"
    "  mediump vec2 mw0 = w0, mw12 = w12, mw3 = w3;\n"
    "  mediump vec3 c = (texture(lienzo, vec2(u0.x, u0.y)).rgb*mw0.x + texture(lienzo, vec2(u12.x, u0.y)).rgb*mw12.x + texture(lienzo, vec2(u3.x, u0.y)).rgb*mw3.x)*mw0.y\n"
    "                 + (texture(lienzo, vec2(u0.x, u12.y)).rgb*mw0.x + texture(lienzo, vec2(u12.x, u12.y)).rgb*mw12.x + texture(lienzo, vec2(u3.x, u12.y)).rgb*mw3.x)*mw12.y\n"
    "                 + (texture(lienzo, vec2(u0.x, u3.y)).rgb*mw0.x + texture(lienzo, vec2(u12.x, u3.y)).rgb*mw12.x + texture(lienzo, vec2(u3.x, u3.y)).rgb*mw3.x)*mw3.y;\n"
    "  salida = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
    "}\n";

static const char* FS_PRES_CR1 =
    "#version 330 core\n"
    "in vec2 uv;\n"
    "uniform sampler2D lienzo;\n"
    "uniform vec2 tc_scale;\n"
    "uniform vec2 inv_tex;\n"
    "uniform vec2 tc_max;\n"
    "uniform vec2 sharp_d;\n"
    "uniform mediump float nitidez;\n"
    "out mediump vec4 salida;\n"
    "void main(){\n"
    "  vec2 tc = uv * tc_scale;\n"
    "  vec2 p = tc - 0.5; vec2 f = fract(p); vec2 b = floor(p) + 0.5;\n"
    "  vec2 w0 = f*(-0.5 + f*(1.0 - 0.5*f)), w1 = 1.0 + f*f*(-2.5 + 1.5*f), w2 = f*(0.5 + f*(2.0 - 1.5*f)), w3 = f*f*(-0.5 + 0.5*f);\n"
    "  vec2 w12 = w1 + w2;\n"
    "  vec2 u0 = clamp(b - 1.0, vec2(0.5), tc_max) * inv_tex;\n"
    "  vec2 u12 = clamp(b + w2 / w12, vec2(0.5), tc_max) * inv_tex;\n"
    "  vec2 u3 = clamp(b + 2.0, vec2(0.5), tc_max) * inv_tex;\n"
    "  mediump vec2 mw0 = w0, mw12 = w12, mw3 = w3;\n"
    "  mediump vec3 c = (texture(lienzo, vec2(u0.x, u0.y)).rgb*mw0.x + texture(lienzo, vec2(u12.x, u0.y)).rgb*mw12.x + texture(lienzo, vec2(u3.x, u0.y)).rgb*mw3.x)*mw0.y\n"
    "                 + (texture(lienzo, vec2(u0.x, u12.y)).rgb*mw0.x + texture(lienzo, vec2(u12.x, u12.y)).rgb*mw12.x + texture(lienzo, vec2(u3.x, u12.y)).rgb*mw3.x)*mw12.y\n"
    "                 + (texture(lienzo, vec2(u0.x, u3.y)).rgb*mw0.x + texture(lienzo, vec2(u12.x, u3.y)).rgb*mw12.x + texture(lienzo, vec2(u3.x, u3.y)).rgb*mw3.x)*mw3.y;\n"
    "  vec2 sm = clamp(tc - sharp_d, vec2(0.5), tc_max) * inv_tex;\n"
    "  vec2 sp = clamp(tc + sharp_d, vec2(0.5), tc_max) * inv_tex;\n"
    "  vec2 sc = clamp(tc, vec2(0.5), tc_max) * inv_tex;\n"
    "  mediump vec3 n = (texture(lienzo, vec2(sp.x, sc.y)).rgb + texture(lienzo, vec2(sm.x, sc.y)).rgb\n"
    "                  + texture(lienzo, vec2(sc.x, sp.y)).rgb + texture(lienzo, vec2(sc.x, sm.y)).rgb) * 0.25;\n"
    "  salida = vec4(clamp(c + (c - n) * nitidez, 0.0, 1.0), 1.0);\n"
    "}\n";

static const char* FS_PRES_BIL =
    "#version 330 core\n"
    "in vec2 uv;\n"
    "uniform sampler2D lienzo;\n"
    "uniform vec2 tc_scale;\n"
    "uniform vec2 inv_tex;\n"
    "uniform vec2 tc_max;\n"
    "uniform vec2 sharp_d;\n"
    "uniform mediump float nitidez;\n"
    "out mediump vec4 salida;\n"
    "void main(){\n"
    "  vec2 tc = uv * tc_scale;\n"
    "  mediump vec3 c = texture(lienzo, tc * inv_tex).rgb;\n"
    "  if (nitidez > 0.0) {\n"
    "    vec2 sm = clamp(tc - sharp_d, vec2(0.5), tc_max) * inv_tex;\n"
    "    vec2 sp = clamp(tc + sharp_d, vec2(0.5), tc_max) * inv_tex;\n"
    "    vec2 sc = clamp(tc, vec2(0.5), tc_max) * inv_tex;\n"
    "    mediump vec3 n = (texture(lienzo, vec2(sp.x, sc.y)).rgb + texture(lienzo, vec2(sm.x, sc.y)).rgb\n"
    "                    + texture(lienzo, vec2(sc.x, sp.y)).rgb + texture(lienzo, vec2(sc.x, sm.y)).rgb) * 0.25;\n"
    "    c = clamp(c + (c - n) * nitidez, 0.0, 1.0);\n"
    "  }\n"
    "  salida = vec4(c, 1.0);\n"
    "}\n";

static bool gl_recursos() {
    prog_gl = gl_program(VS_PRES, FS_PRES);
    if (!prog_gl) return false;
    glGenVertexArrays(1, &vao_gl);
    glGenTextures(1, &tex_gl);
    glBindTexture(GL_TEXTURE_2D, tex_gl);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filtro_gl());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filtro_gl());
    glUseProgram(prog_gl);
    glUniform1i(glGetUniformLocation(prog_gl, "lienzo"), 0);
    u_escuv = glGetUniformLocation(prog_gl, "esc_uv");
    u_tamtex = glGetUniformLocation(prog_gl, "tam_tex");
    u_razon = glGetUniformLocation(prog_gl, "razon");
    u_nitidez = glGetUniformLocation(prog_gl, "nitidez");
    u_modo = glGetUniformLocation(prog_gl, "modo");
    u_tramo = glGetUniformLocation(prog_gl, "tramo");
    u_velo = glGetUniformLocation(prog_gl, "velo");
    u_bgr = glGetUniformLocation(prog_gl, "bgr");
    glUniform1f(u_velo, 0.0f);
    glUniform2f(u_escuv, 1.0f, 1.0f);
    glUniform2f(u_tramo, 0.0f, 1.0f);
    prog_cr0 = gl_program(VS_PRES, FS_PRES_CR0);
    if (prog_cr0) { glUseProgram(prog_cr0); glUniform1i(glGetUniformLocation(prog_cr0, "lienzo"), 0); u_cr0_sc = glGetUniformLocation(prog_cr0, "tc_scale"); u_cr0_it = glGetUniformLocation(prog_cr0, "inv_tex"); u_cr0_mx = glGetUniformLocation(prog_cr0, "tc_max"); }
    prog_cr1 = gl_program(VS_PRES, FS_PRES_CR1);
    if (prog_cr1) { glUseProgram(prog_cr1); glUniform1i(glGetUniformLocation(prog_cr1, "lienzo"), 0); u_cr1_sc = glGetUniformLocation(prog_cr1, "tc_scale"); u_cr1_it = glGetUniformLocation(prog_cr1, "inv_tex"); u_cr1_mx = glGetUniformLocation(prog_cr1, "tc_max"); u_cr1_d = glGetUniformLocation(prog_cr1, "sharp_d"); u_cr1_n = glGetUniformLocation(prog_cr1, "nitidez"); }
    prog_bil = gl_program(VS_PRES, FS_PRES_BIL);
    if (prog_bil) { glUseProgram(prog_bil); glUniform1i(glGetUniformLocation(prog_bil, "lienzo"), 0); u_bil_sc = glGetUniformLocation(prog_bil, "tc_scale"); u_bil_it = glGetUniformLocation(prog_bil, "inv_tex"); u_bil_mx = glGetUniformLocation(prog_bil, "tc_max"); u_bil_d = glGetUniformLocation(prog_bil, "sharp_d"); u_bil_n = glGetUniformLocation(prog_bil, "nitidez"); }
    glUseProgram(prog_gl);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    return true;
}

static void mn_draw_all(int cw, int ch);

static void dibujar(int cw, int ch, GLuint fuente, bool canvas) {
    int dx, dy, dw, dh;
    destino_en(cw, ch, &dx, &dy, &dw, &dh);
    if (dw < 1 || dh < 1) return;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(1, 1, 1, 1);
    glViewport(0, 0, cw, ch);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport(dx, ch - dy - dh, dw, dh);
    float su = tex_ext ? ext_su : 1.0f, sv = tex_ext ? ext_sv : 1.0f;
    float tw = tex_ext ? (float)ext_tw : (float)tex_w, th = tex_ext ? (float)ext_th : (float)tex_h;
    float rx = su * tw / (float)dw, ry = sv * th / (float)dh;
    float nit = sharpness();
    int fm = filtro_modo();
    bool fast_ok = opt_pres_on() && !canvas && tw > 0.0f && th > 0.0f;
    if (fast_ok && fm < 2 && prog_bil) {
        glUseProgram(prog_bil);
        glUniform2f(u_bil_sc, su * tw, sv * th);
        glUniform2f(u_bil_it, 1.0f / tw, 1.0f / th);
        glUniform2f(u_bil_mx, su * tw - 0.5f, sv * th - 0.5f);
        glUniform2f(u_bil_d, std::max(rx, 1.0f), std::max(ry, 1.0f));
        glUniform1f(u_bil_n, nit);
    } else if (fast_ok && fm >= 2 && rx <= 1.25f && ry <= 1.25f && (nit > 0.0f ? prog_cr1 : prog_cr0)) {
        if (nit > 0.0f) {
            glUseProgram(prog_cr1);
            glUniform2f(u_cr1_sc, su * tw, sv * th);
            glUniform2f(u_cr1_it, 1.0f / tw, 1.0f / th);
            glUniform2f(u_cr1_mx, su * tw - 0.5f, sv * th - 0.5f);
            glUniform2f(u_cr1_d, std::max(rx, 1.0f), std::max(ry, 1.0f));
            glUniform1f(u_cr1_n, nit);
        } else {
            glUseProgram(prog_cr0);
            glUniform2f(u_cr0_sc, su * tw, sv * th);
            glUniform2f(u_cr0_it, 1.0f / tw, 1.0f / th);
            glUniform2f(u_cr0_mx, su * tw - 0.5f, sv * th - 0.5f);
        }
    } else {
        glUseProgram(prog_gl);
        glUniform2f(u_escuv, su, sv);
        glUniform2f(u_tamtex, tw, th);
        glUniform2f(u_tramo, 0.0f, 1.0f);
        glUniform2f(u_razon, rx, ry);
        glUniform1f(u_nitidez, nit);
        glUniform1i(u_modo, fm);
        glUniform1f(u_velo, 0.0f);
        glUniform1i(u_bgr, canvas ? 1 : 0);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fuente);
    if (tex_ext) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filtro_gl());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filtro_gl());
    }
    glBindVertexArray(vao_gl);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (const char* dp = getenv("TTT_GL_DUMP_PPM")) {
        static int gl_dc = 0, gl_done = 0;
        const char* df = getenv("TTT_GL_DUMP_FRAME");
        int target = df && *df ? atoi(df) : 300;
        if (!gl_done && ++gl_dc == target && dw > 0 && dh > 0) {
            gl_done = 1;
            std::vector<uint8_t> px((size_t)dw * dh * 4);
            glReadPixels(dx, ch - dy - dh, dw, dh, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            if (FILE* f = fopen(dp, "wb")) {
                fprintf(f, "P6\n%d %d\n255\n", dw, dh);
                std::vector<uint8_t> row((size_t)dw * 3);
                for (int y = dh - 1; y >= 0; y--) {
                    const uint8_t* s = px.data() + (size_t)y * dw * 4;
                    for (int x = 0; x < dw; x++) { row[3 * x] = s[4 * x]; row[3 * x + 1] = s[4 * x + 1]; row[3 * x + 2] = s[4 * x + 2]; }
                    fwrite(row.data(), 1, row.size(), f);
                }
                fclose(f);
                printf("gl: captura PPM %dx%d guardada en %s (cuadro %d)\n", dw, dh, dp, gl_dc);
            }
        }
    }
    mn_draw_all(cw, ch);
}

static bool swap_late = false, swap_pending = false;
static void pintar_gl() {
    if (vk_ready()) {
        if (!psp_gpu_gl_thread()) psp_ge_idle();
        { std::unique_lock<std::mutex> lk(mb_mx); mb_cv.wait(lk, [] { return !mb_pres; }); mb_apply(); mb_paint = true; }
        uint32_t fuente = (uint32_t)tex_ext;
        bool canvas = false;
        if (fuente && mid_show && tex_mid) fuente = (uint32_t)tex_mid;
        valla_ext = nullptr;   // single-queue FIFO ordering already sequences GPU submit before window submit
        int cw = 0, ch = 0;
        if (!vk_frame_begin(&cw, &ch, true)) {
            std::lock_guard<std::mutex> g(mb_mx);
            mb_paint = false; mb_cv.notify_all();
            return;
        }
        cli_w = cw; cli_h = ch;
        if (!fuente) {
            canvas = true;
            tex_w = lien_w; tex_h = lien_h;
            fuente = vk_win_sw_upload(pixeles, tex_w, tex_h);
        }
        int dx, dy, dw, dh;
        destino_en(cli_w, cli_h, &dx, &dy, &dw, &dh);
        if (dw >= 1 && dh >= 1) {
            float su = tex_ext ? ext_su : 1.0f, sv = tex_ext ? ext_sv : 1.0f;
            int tw = tex_ext ? ext_tw : tex_w, th = tex_ext ? ext_th : tex_h;
            vk_pres_draw(fuente, tw, th, su, sv, dx, dy, dw, dh, cli_w, cli_h,
                         filtro_modo(), sharpness(), 0.0f, 1.0f, 0.0f, canvas);
            mn_draw_all(cli_w, cli_h);
        }
        uint64_t serWin = vk_frame_submit();
        vk_headless_dump_maybe();
        {
            std::lock_guard<std::mutex> g(mb_mx);
            mb_used = (GLsync)(uintptr_t)serWin;
            mb_paint = false; mb_cv.notify_all();
        }
        if (swap_late) { swap_pending = true; return; }
        { PERF(PZ_SWAP); vk_frame_present(); }
        return;
    }
    // the window visits happen every few ms during the game's logic, and the GE thread may be drawing the next frame
    // right then: a repeated or intermediate frame painted over that showed black flashes on Adreno (the cut-scenes at 30).
    // With the GL thread (TTT_GE_SPLIT) the GE thread draws nothing: the mailbox and the fences order a paint against the
    // GL thread instead, and waiting here for the GE thread made the game wait in the hook while it read the next frame
    if (!psp_gpu_gl_thread()) psp_ge_idle();
    { std::unique_lock<std::mutex> lk(mb_mx); mb_cv.wait(lk, [] { return !mb_pres; }); mb_apply(); mb_paint = true; }
    GLuint fuente = tex_ext;
    bool canvas = false;
    if (fuente && mid_show && tex_mid) fuente = tex_mid;
    if (!fuente) {
        fuente = tex_gl; canvas = true;
        glBindTexture(GL_TEXTURE_2D, tex_gl);
        if (lien_w != tex_w || lien_h != tex_h) {
            tex_w = lien_w; tex_h = lien_h;
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, tex_w, tex_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filtro_gl());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filtro_gl());
        }
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tex_w, tex_h, GL_RGBA, GL_UNSIGNED_BYTE, pixeles);
    }
    if (valla_ext) { glWaitSync(valla_ext, 0, GL_TIMEOUT_IGNORED); glDeleteSync(valla_ext); valla_ext = nullptr; }
    gl_drawable(ventana, &cli_w, &cli_h);
    dibujar(cli_w, cli_h, fuente, canvas);
    {   // before the swap (it may wait for the display): the GL thread may rewrite what this paint read once the GPU is past it
        GLsync u = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); glFlush();
        std::lock_guard<std::mutex> g(mb_mx);
        if (mb_used) glDeleteSync(mb_used);
        mb_used = u; mb_paint = false; mb_cv.notify_all();
    }
    if (swap_late) { swap_pending = true; return; }   // psp_window_paint swaps after letting the game thread go
    { PERF(PZ_SWAP); gl_swap(); }
}

// ---- input: keyboard, mouse and game controllers through the PC's action engine (input/input.h: actions per context,
// taps, double taps, sequences, controls.cfg, button icons), plus the on-screen buttons of touch screens, which are
// the PSP's own buttons and reach the game as they are
#include "input/input.h"
#include "input/icons.h"
static int rumble_pct = 100;   // controls.cfg "rumble" (percent)
static std::atomic<uint32_t> botones{0};
static std::atomic<uint8_t> stick_x{128}, stick_y{128};
static SDL_GameController* pads[4] = {nullptr, nullptr, nullptr, nullptr};

// Controllers SDL does not know (generic Bluetooth pads): mappings in gamecontrollerdb.txt next to android.cfg (SDL's own
// format, one line per pad, https://github.com/mdqinc/SDL_GameControllerDB) are loaded first; a joystick still without
// a mapping gets a guessed one (buttons 0-3 face, 4-5 shoulders, 6-7 back/start, axes 0-1 left stick, 2-3 right stick,
// hat 0 d-pad) so it plays at all. Every pad is logged with its GUID and mapping, to write a proper line if the guess is off
static void pads_db() {
    static bool done = false;
    if (done) return;
    done = true;
    int n = SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");
    if (n > 0) printf("input: %d mapeos de mando de gamecontrollerdb.txt\n", n);
}
static void pads_guess(int i) {
    SDL_Joystick* j = SDL_JoystickOpen(i);
    if (!j) return;
    int nb = SDL_JoystickNumButtons(j), na = SDL_JoystickNumAxes(j), nh = SDL_JoystickNumHats(j);
    char guid[40];
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(j), guid, sizeof(guid));
    const char* name = SDL_JoystickName(j);
    printf("input: joystick sin mapeo: %s (guid %s, %d botones, %d ejes, %d crucetas)\n", name ? name : "?", guid, nb, na, nh);
    static const char* BTN[] = {"a", "b", "x", "y", "leftshoulder", "rightshoulder", "back", "start", "leftstick", "rightstick", "guide"};
    std::string m = std::string(guid) + ",TTT generico,";
    for (int b = 0; b < nb && b < 11; b++) m += std::string(BTN[b]) + ":b" + std::to_string(b) + ",";
    if (na >= 2) m += "leftx:a0,lefty:a1,";
    if (na >= 4) m += "rightx:a2,righty:a3,";
    if (na >= 6) m += "lefttrigger:a4,righttrigger:a5,";
    if (nh >= 1) m += "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,";
    SDL_JoystickClose(j);
    // not a game pad: the phone's accelerometer (Android SDL lists it as a 3-axis joystick with no buttons; tilting the
    // phone would move the stick), other sensors, remotes
    if (nb < 4 || (name && (strstr(name, "Accelerometer") || strstr(name, "Sensor")))) return;
    if (SDL_GameControllerAddMapping(m.c_str()) >= 0) printf("input: mapeo supuesto: %s\n", m.c_str());
}
static void pads_open() {
    pads_db();
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i)) pads_guess(i);
        if (!SDL_IsGameController(i)) continue;
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        bool have = false;
        for (auto* p : pads) if (p && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(p)) == id) have = true;
        if (have) continue;
        for (auto& p : pads) if (!p) {
            p = SDL_GameControllerOpen(i);
            if (p) {
                static const char* TIPO[] = {"desconocido", "Xbox 360", "Xbox One", "PS3", "PS4", "Switch Pro", "virtual", "PS5", "Amazon Luna", "Google Stadia", "NVIDIA Shield", "Joy-Con izq.", "Joy-Con der.", "Joy-Con par"};
                int t = (int)SDL_GameControllerGetType(p);
                char* map = SDL_GameControllerMapping(p);
                printf("input: mando %s (tipo %s, vibracion %s)\n", SDL_GameControllerName(p), t >= 0 && t < 14 ? TIPO[t] : "?", SDL_GameControllerHasRumble(p) ? "si" : "no");
                printf("input: mapeo %s\n", map ? map : "?");
                if (map) SDL_free(map);
            }
            break;
        }
    }
}
static void pads_close(SDL_JoystickID id) {
    for (auto& p : pads)
        if (p && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(p)) == id) { SDL_GameControllerClose(p); p = nullptr; }
}

// on-screen controls: shown once the screen is touched (always with TTT_TOUCH=1, never with 0). Laid out in units of
// the screen height (x measured from the left edge in the same units), so they keep their shape on any aspect.
// Every finger is given to one control when it lands and keeps it: the stick floats (it centres where the thumb
// lands and follows it anywhere), a finger on the face buttons slides between them (between two it presses both, as
// PPSSPP does), the d-pad has 8 directions. When the picture leaves black bars at the sides, L and R and the menu button
// go into them, off the game's HUD. Size, opacity, positions and the rest come from android.cfg (tcfg), set in the menu
enum { TC_BTN = 0, TC_STICK = 1, TC_DPAD = 2, TC_FACE = 3, TC_MENU = 4, TC_PD = 5 };
struct TouchBtn { float x, y, r; uint32_t bit; int kind; int sym; int grp; };   // sym: 1 tri 2 circle 3 cross 4 square 5 pill 6 menu
static bool touch_seen = false;
static bool mn_req_touch = false;   // the menu button was pressed (window_sdl.inc opens the menu)
static std::vector<TouchBtn> touch_layout;
struct Finger { SDL_FingerID id; float x, y; float x0, y0; int on; bool out = false, swiped = false; };   // on: the control (index in touch_layout) or -1
// the PD switch button: what it does now (psp_pd_touch_mode, 0 = hidden) and whether a finger is on it
static int touch_pd_mode = 0;
static bool touch_pd_down = false, touch_pd_swiped = false;
static void touch_pd_cancel() { touch_pd_down = false; pd_tc_held = 0; }
static std::vector<Finger> fingers;
static float t_stick_x = 0, t_stick_y = 0, t_stick_cx = -1, t_stick_cy = -1;
static uint32_t touch_bits = 0, touch_prev = 0;
static float touch_a = 16.0f / 9.0f;
static float face_cx = 0, face_cy = 0, face_s = 0;
static SDL_Haptic* touch_hap = nullptr;
static int touch_hap_state = 0;   // 0 not tried, 1 ready, 2 none

static bool touch_on() {
    tcfg_load();
    return tcfg.show == 1 || (tcfg.show == 2 && touch_seen);
}

static void touch_build(int cw, int ch) {
    tcfg_load();
    touch_layout.clear();
    float a = ch > 0 ? (float)cw / (float)ch : 16.0f / 9.0f, W = a;
    touch_a = a;
    float k = tcfg.scale;
    int dx = 0, dy = 0, dw = cw, dh = ch;
    destino_en(cw, ch, &dx, &dy, &dw, &dh);
    float bar = ch > 0 ? (float)dx / (float)ch : 0.0f;          // width of the black bars at the sides, height units
    float rb = 0.068f * k, s = 0.112f * k;                     // face button radius and spacing
    face_s = s;
    face_cx = W - 0.05f - s - rb; face_cy = 0.66f;
    touch_layout.push_back({face_cx, face_cy - s, rb, PB_TRI, TC_FACE, 1, TG_FACE});
    touch_layout.push_back({face_cx + s, face_cy, rb, PB_CIR, TC_FACE, 2, TG_FACE});
    touch_layout.push_back({face_cx, face_cy + s, rb, PB_CRO, TC_FACE, 3, TG_FACE});
    touch_layout.push_back({face_cx - s, face_cy, rb, PB_SQU, TC_FACE, 4, TG_FACE});
    float rs = 0.13f * k;                                         // stick: resting place bottom left
    touch_layout.push_back({0.06f + rs + 0.04f, 0.68f, rs, 0, TC_STICK, 0, TG_STICK});
    float rd = 0.115f * k;                                        // d-pad above the stick
    touch_layout.push_back({0.06f + rd + 0.02f, 0.68f - rs - rd - 0.07f * k, rd, 0, TC_DPAD, 0, TG_DPAD});
    float rl = 0.06f * k, lx = 0.05f + rl * 1.6f, ly = 0.06f + rl;
    float rmn = 0.042f * k, mx = W * 0.5f, my = 0.025f + rmn;   // menu button: top centre
    if (bar >= 0.12f) {   // black bars wide enough: L / R and the menu button in them, clear of the HUD
        rl = std::min(rl, bar * 0.44f / 1.6f); lx = bar * 0.5f; ly = 0.1f + rl;
        rmn = std::min(rmn, bar * 0.3f); mx = W - bar * 0.5f; my = ly + rl + 0.07f + rmn;
    }
    touch_layout.push_back({lx, ly, rl, PB_L, TC_BTN, 5, TG_L});
    touch_layout.push_back({W - lx, ly, rl, PB_R, TC_BTN, 5, TG_R});
    float rm = 0.05f * k;
    touch_layout.push_back({W * 0.5f - 0.11f, 1.0f - 0.035f - rm, rm, PB_SELECT, TC_BTN, 5, TG_SELECT});
    touch_layout.push_back({W * 0.5f + 0.11f, 1.0f - 0.035f - rm, rm, PB_START, TC_BTN, 5, TG_START});
    touch_layout.push_back({mx, my, rmn, 0, TC_MENU, 6, TG_MENU});
    // PD switch (only during a PD battle): in the right bar under the menu button, else above the face buttons
    float rp = 0.055f * k, ppx = face_cx + s, ppy = 0.66f - s - rb - rp - 0.03f;
    if (bar >= 0.12f) { rp = std::min(rp, bar * 0.44f); ppx = W - bar * 0.5f; ppy = my + rmn + rp + 0.035f; }
    touch_layout.push_back({ppx, ppy, rp, 0, TC_PD, 0, TG_PD});
    for (auto& b : touch_layout) {   // moved by the player (menu > Controls > Move controls), kept on screen
        b.x = std::max(b.r * 0.5f, std::min(W - b.r * 0.5f, b.x + tcfg.off[b.grp][0]));
        b.y = std::max(b.r * 0.5f, std::min(1.0f - b.r * 0.5f, b.y + tcfg.off[b.grp][1]));
    }
    face_cx = touch_layout[0].x; face_cy = touch_layout[0].y + s;
}

// which control a finger landing at (hx, hy) (height units) takes, -1 none
static int touch_pick(float hx, float hy) {
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < (int)touch_layout.size(); i++) {
        const TouchBtn& b = touch_layout[i];
        if (b.kind == TC_PD && !touch_pd_mode) continue;
        float d = hypotf(hx - b.x, hy - b.y);
        float reach = b.kind == TC_FACE ? b.r + face_s * 0.55f : b.kind == TC_STICK ? b.r * 1.5f : b.kind == TC_DPAD ? b.r * 1.35f : b.kind == TC_MENU ? b.r * 1.5f : b.r * 1.6f;
        if (d < reach && d / reach < bd) { bd = d / reach; best = i; }
    }
    if (best < 0) {   // anywhere on the lower left: the stick (around wherever it was moved to)
        for (int i = 0; i < (int)touch_layout.size(); i++) {
            const TouchBtn& b = touch_layout[i];
            if (b.kind == TC_STICK && fabsf(hx - b.x) < touch_a * 0.22f && hy > b.y - 0.28f) best = i;
        }
    }
    return best;
}

static void touch_eval(int cw, int ch) {
    if (touch_layout.empty()) touch_build(cw, ch);
    float a = touch_a;
    uint32_t bits = 0; float sx = 0, sy = 0; bool stick = false, pd = false;
    for (auto& f : fingers) {
        float hx = f.x * a, hy = f.y;
        if (f.on == -2) {
            f.on = touch_pick(hx, hy);
            if (f.on >= 0 && (touch_layout[f.on].kind == TC_STICK || touch_layout[f.on].kind == TC_PD)) { f.x0 = hx; f.y0 = hy; }
            if (f.on >= 0 && touch_layout[f.on].kind == TC_MENU) { mn_req_touch = true; f.on = -1; }
        }
        if (f.on < 0) continue;
        const TouchBtn& b = touch_layout[f.on];
        if (b.kind == TC_STICK) {
            float cx = tcfg.floating ? f.x0 : b.x, cy = tcfg.floating ? f.y0 : b.y;
            float vx = (hx - cx) / b.r, vy = (hy - cy) / b.r, m = hypotf(vx, vy);
            if (m > 1.0f) { vx /= m; vy /= m; m = 1.0f; }
            if (m < 0.12f) vx = vy = 0;                            // dead zone
            sx = vx; sy = vy; stick = true; t_stick_cx = cx; t_stick_cy = cy;
        } else if (b.kind == TC_PD) {
            if (!touch_pd_mode) continue;
            // a tap switches; sliding off the spot where the finger landed picks: a slot of the team panel (SZ bars:
            // left, up, right, down) or the previous / next candidate (up / down)
            float dx = hx - f.x0, dy = hy - f.y0, m = std::max(fabsf(dx), fabsf(dy));
            if (!f.out && m > 0.055f) {
                f.out = f.swiped = true;
                bool side = fabsf(dx) > fabsf(dy);
                if (touch_pd_mode == 1) pd_tc_slot = side ? (dx < 0 ? 1 : 3) : (dy < 0 ? 2 : 4);
                else if (!side) pd_tc_pick = dy < 0 ? -1 : 1;
            } else if (m < 0.03f) f.out = false;
            pd = true; touch_pd_swiped = f.swiped;
        } else if (b.kind == TC_DPAD) {
            float dx = hx - b.x, dy = hy - b.y;
            if (hypotf(dx, dy) > b.r * 0.22f) {
                float ang = atan2f(dy, dx);                         // 8 sectors of 45 degrees
                int sct = (int)floorf((ang + 3.14159265f) / (3.14159265f / 4.0f) + 0.5f) & 7;   // 0 left, going clockwise via up
                static const uint32_t DIR[8] = {PB_LEFT, PB_LEFT | PB_UP, PB_UP, PB_UP | PB_RIGHT, PB_RIGHT, PB_RIGHT | PB_DOWN, PB_DOWN, PB_DOWN | PB_LEFT};
                bits |= DIR[sct];
            }
        } else if (b.kind == TC_FACE) {
            // the nearest face button; a second one too when the finger sits between them
            int n1 = -1, n2 = -1; float d1 = 1e9f, d2 = 1e9f;
            for (int i = 0; i < (int)touch_layout.size(); i++) {
                if (touch_layout[i].kind != TC_FACE) continue;
                float d = hypotf(hx - touch_layout[i].x, hy - touch_layout[i].y);
                if (d < d1) { n2 = n1; d2 = d1; n1 = i; d1 = d; } else if (d < d2) { n2 = i; d2 = d; }
            }
            if (n1 >= 0 && d1 < face_s * 1.6f) bits |= touch_layout[n1].bit;
            if (n2 >= 0 && d2 - d1 < face_s * 0.18f && d2 < face_s * 0.95f) bits |= touch_layout[n2].bit;
        } else if (hypotf(hx - b.x, hy - b.y) < b.r * 2.2f) bits |= b.bit;   // slid far away: let go
    }
    if (!stick) t_stick_cx = t_stick_cy = -1;
    // a short tap of the phone's vibrator on every new press (main thread: SDL's haptics go through Java)
    uint32_t fresh = bits & ~touch_prev;
    touch_prev = bits;
    // the switch button sends no PSP button: held (opens the panel) with SZ bars, a switch on release otherwise
    bool pd_new = pd && !touch_pd_down;
    if (!pd && touch_pd_down && !touch_pd_swiped && touch_pd_mode == 2) pd_tc_tap = 1;
    touch_pd_down = pd;
    pd_tc_held = pd && touch_pd_mode == 1;
    if (fresh || pd_new) {
        if (touch_hap_state == 0 && tcfg.vibrate) {
            touch_hap_state = 2;
            if (SDL_InitSubSystem(SDL_INIT_HAPTIC) == 0 && SDL_NumHaptics() > 0) {
                touch_hap = SDL_HapticOpen(0);
                if (touch_hap && SDL_HapticRumbleInit(touch_hap) == 0) touch_hap_state = 1;
            }
        }
        if (touch_hap_state == 1 && tcfg.vibrate) SDL_HapticRumblePlay(touch_hap, 0.35f, 12);
    }
    touch_bits = bits; t_stick_x = sx; t_stick_y = sy;
}

static GLuint prog_touch = 0;
static GLint u_t_c = -1, u_t_col = -1, u_t_r = -1, u_t_a = -1, u_t_sym = -1;
static const char* VS_TOUCH =
    "#version 330 core\n"
    "out vec2 uv;\n"
    "void main(){\n"
    "  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
    "  uv = vec2(p.x, 1.0 - p.y);\n"
    "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
// c and r in height units (c.x from the left edge); sym draws the PlayStation shapes inside the ring
static const char* FS_TOUCH =
    "#version 330 core\n"
    "in vec2 uv;\n"
    "uniform vec2 c; uniform float r; uniform float aspect; uniform vec4 col; uniform int sym;\n"
    "out vec4 salida;\n"
    "float band(float d, float w){ return 1.0 - smoothstep(w - 0.0025, w + 0.0025, abs(d)); }\n"
    "void main(){\n"
    "  vec2 d = vec2(uv.x * aspect - c.x, uv.y - c.y); float l = length(d);\n"
    "  if (sym == 5) { d.x = max(abs(d.x) - r * 0.6, 0.0); l = length(d); }\n"
    "  float edge = smoothstep(r + 0.002, r - 0.002, l);\n"
    "  if (edge <= 0.0) discard;\n"
    "  float a = 0.28 * edge + 0.72 * band(l - r * 0.93, r * 0.07);\n"
    "  float t = r * 0.075, g = 0.0;\n"
    "  if (sym == 1) { vec2 q = d / r; float k = max(max(q.y, dot(q, vec2(0.866, -0.5))), dot(q, vec2(-0.866, -0.5))) - 0.24; g = band(k * r, t); }\n"
    "  else if (sym == 2) g = band(l - r * 0.4, t);\n"
    "  else if (sym == 3) { vec2 q = abs(d); g = (max(q.x, q.y) < r * 0.42) ? max(band((q.x - q.y) * 0.7071, t), 0.0) : 0.0; }\n"
    "  else if (sym == 4) { vec2 q = abs(d); g = band(max(q.x, q.y) - r * 0.34, t); }\n"
    "  else if (sym == 6) { vec2 q = abs(d); g = q.x < r * 0.45 && (q.y < t * 1.3 || abs(q.y - r * 0.28) < t * 1.3) ? 1.0 : 0.0; }\n"
    "  a = max(a, g);\n"
    "  salida = vec4(col.rgb, col.a * a);\n"
    "}\n";

static void touch_labels(int cw, int ch, float alpha);
static int touch_hl = -1;   // group highlighted by the controls editor
// force: drawn even before the first touch (editor); editing: every control at full strength, the dragged group lit
static void touch_draw_all(int cw, int ch, bool force, bool editing) {
    if (!force && !touch_on()) return;
    const bool use_vk = vk_ready();
    if (!use_vk && !prog_touch) {
        prog_touch = gl_program(VS_TOUCH, FS_TOUCH);
        if (!prog_touch) { tcfg.show = 0; return; }
        u_t_c = glGetUniformLocation(prog_touch, "c"); u_t_r = glGetUniformLocation(prog_touch, "r");
        u_t_a = glGetUniformLocation(prog_touch, "aspect"); u_t_col = glGetUniformLocation(prog_touch, "col");
        u_t_sym = glGetUniformLocation(prog_touch, "sym");
    }
    if (touch_layout.empty()) touch_build(cw, ch);
    if (!use_vk) {
        glViewport(0, 0, cw, ch);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(prog_touch);
        glUniform1f(u_t_a, touch_a);
    }
    uint32_t held = editing ? 0 : botones.load();
    float ka = editing ? 1.6f : tcfg.alpha;
    // only the pixels around each disc are shaded (the shader discards the rest anyway): with the whole screen per disc the
    // phone shaded 32 full screens a frame for the buttons. Same triangle as before, cut by the scissor: same pixels
    auto box = [&](float x, float y, float r, int sym) {
        float hx = r * (sym == 5 ? 1.6f : 1.0f) + 0.004f, hy = r + 0.004f, kx = (float)cw / touch_a, ky = (float)ch;
        glScissor((int)floorf((x - hx) * kx) - 1, (int)floorf((1.0f - y - hy) * ky) - 1, (int)ceilf(2.0f * hx * kx) + 3, (int)ceilf(2.0f * hy * ky) + 3);
    };
    if (!use_vk) glEnable(GL_SCISSOR_TEST);
    auto disc = [&](float x, float y, float r, int sym, float cr, float cg, float cb, float al) {
        if (use_vk) { vk_touch_disc(cw, ch, touch_a, x, y, r, sym, cr, cg, cb, al, ka); return; }
        // a dark shadow first, so the white rings also read over bright menus
        box(x, y, r * 1.05f, sym);   // the shadow is the larger one
        glUniform2f(u_t_c, x, y); glUniform1f(u_t_r, r * 1.05f); glUniform1i(u_t_sym, sym == 5 ? 5 : 0); glUniform4f(u_t_col, 0, 0, 0, std::min(1.0f, 0.3f * ka));
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glUniform2f(u_t_c, x, y); glUniform1f(u_t_r, r); glUniform1i(u_t_sym, sym); glUniform4f(u_t_col, cr, cg, cb, std::min(1.0f, al * ka));
        glDrawArrays(GL_TRIANGLES, 0, 3);
    };
    for (auto& b : touch_layout) {
        if (b.kind == TC_PD && !(tcfg.pd_btn && (editing || touch_pd_mode))) continue;
        float r = 1, g = 1, bl = 1;
        if (b.bit == PB_TRI) { r = 0.3f; g = 0.9f; bl = 0.6f; }
        else if (b.bit == PB_CIR) { r = 1.0f; g = 0.35f; bl = 0.4f; }
        else if (b.bit == PB_CRO) { r = 0.45f; g = 0.6f; bl = 1.0f; }
        else if (b.bit == PB_SQU) { r = 1.0f; g = 0.5f; bl = 0.9f; }
        if (editing && b.grp == touch_hl) { r = 1.0f; g = 0.75f; bl = 0.2f; }
        if (b.kind == TC_STICK) {
            bool act = t_stick_cx >= 0 && !editing;
            float cx = act ? t_stick_cx : b.x, cy = act ? t_stick_cy : b.y;
            disc(cx, cy, b.r, 0, r, g, bl, act ? 0.5f : 0.3f);
            disc(cx + (editing ? 0 : t_stick_x) * b.r * 0.6f, cy + (editing ? 0 : t_stick_y) * b.r * 0.6f, b.r * 0.42f, 0, r, g, bl, act ? 0.75f : 0.4f);
        } else if (b.kind == TC_DPAD) {
            disc(b.x, b.y, b.r, 0, r, g, bl, 0.3f);
            static const uint32_t D[4] = {PB_UP, PB_RIGHT, PB_DOWN, PB_LEFT};
            static const float DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
            for (int i = 0; i < 4; i++) disc(b.x + DX[i] * b.r * 0.6f, b.y + DY[i] * b.r * 0.6f, b.r * 0.26f, 0, r, g, bl, (held & D[i]) ? 0.85f : 0.4f);
        } else disc(b.x, b.y, b.r, b.sym, r, g, bl, ((b.bit && (held & b.bit)) || (b.kind == TC_PD && touch_pd_down && !editing)) ? 0.85f : 0.4f);
    }
    if (!use_vk) {
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glUseProgram(prog_gl);
    }
    touch_labels(cw, ch, ka);
}

#include "ui/menu_sdl.inc"

// The engine runs when the game reads the pad (psp_window_sample, from the sceCtrl HLE, as on Windows: its timed
// sequences land inside the game's input windows) and from the frame hook while the game is not reading. The main
// thread copies the devices (input_sdl_poll) and the on-screen buttons; the result is published to botones/stick.
static bool foco = true, cursor_dentro = true;
static bool raton_visto = false;   // a real mouse sent an event (touch screens also move SDL's mouse state)
static bool input_listo = false;
static unsigned game_sample_ms = 0;
static std::atomic<uint32_t> touch_b_out{0};
static std::atomic<uint16_t> touch_s_out{0x8080};   // x | y << 8, 0x8080 = centred (the devices keep the stick)
static std::atomic<bool> in_block{false};            // menu, name keyboard or the wait for release after them
static std::atomic<uint32_t> raw_b{0};               // last value before the block
static std::atomic<uint16_t> raw_s{0x8080};
static void input_publish(uint32_t b, uint8_t x, uint8_t y) {
    b |= touch_b_out.load(std::memory_order_relaxed);
    uint16_t ts = touch_s_out.load(std::memory_order_relaxed);
    if (ts != 0x8080) { x = (uint8_t)(ts & 0xFF); y = (uint8_t)(ts >> 8); }
    raw_b = b; raw_s = (uint16_t)(x | y << 8);
    if (in_block.load()) { b = 0; x = y = 128; }
    botones = b; stick_x = x; stick_y = y;
}
static void input_sample() {
    uint32_t b; uint8_t x, y;
    input_read(&b, &x, &y, foco);
    input_publish(b, x, y);
}
static void input_compute() {
    if (!input_listo) { input_init(); rumble_pct = cfg.rumble; input_listo = true; }
    // the mouse is a mouse while the on-screen controls are hidden; with them shown it works them as a finger
    bool mouse_real = raton_visto && foco && cursor_dentro && !touch_on();
    input_sdl_poll(pads, 4, foco ? ventana : nullptr, mouse_real);
    bool ton = touch_on();
    touch_b_out = ton ? touch_bits : 0u;
    touch_pd_mode = ton && tcfg.pd_btn && ctx_last == CTX_BATTLE ? psp_pd_touch_mode() : 0;
    if (!touch_pd_mode) touch_pd_cancel();
    if (ton && (t_stick_x != 0 || t_stick_y != 0)) {
        float sx = std::max(-1.0f, std::min(1.0f, t_stick_x)), sy = std::max(-1.0f, std::min(1.0f, t_stick_y));
        touch_s_out = (uint16_t)(std::lround(128.0f + sx * 127.0f) | std::lround(128.0f + sy * 127.0f) << 8);
    } else touch_s_out = 0x8080;
    // the game is not reading the pad (loading, paused thread): the hook keeps the engine going
    if (SDL_GetTicks() - game_sample_ms > 250 || in_block.load()) input_sample();
    uint32_t b = raw_b.load();
    uint16_t s = raw_s.load();
    // Start + Select together open the menu (as F1 / Start + Select on PC)
    static bool combo_prev = true;
    bool combo = (b & (PB_START | PB_SELECT)) == (PB_START | PB_SELECT);
    if (combo && !combo_prev && !mn_mask) mn_req = true;
    combo_prev = combo;
    // the menu's and the keyboard's buttons never reach the game: nothing until everything is released
    if (mn_mask && !b && abs((int)(s & 0xFF) - 128) < 26 && abs((int)(s >> 8) - 128) < 26) mn_mask = false;
    bool blk = mn_mask || osk_on || mn_req;
    in_block = blk;
    if (blk) { botones = 0; stick_x = 128; stick_y = 128; }
}

// the menu's binding pages (menu_sdl.inc): the devices copied while the menu holds the game (input_compute does not run)
static void mn_input_poll() {
    if (!input_listo) { input_init(); rumble_pct = cfg.rumble; input_listo = true; }
    input_sdl_poll(pads, 4, foco ? ventana : nullptr, raton_visto && foco && cursor_dentro && !touch_on());
}

static void alternar_completa() {
    if (!ventana) return;
    completa = !completa;
    SDL_SetWindowFullscreen(ventana, completa ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

static void rumble_apply();
bool net_account_browser_wait();   // net/online.cpp
// Android: while the app is in the background SDL blocks the event loop on the main thread, so no frames are
// presented; the watchdog must not take that for a hang. The watch runs when the event is pushed (Java thread),
// before the loop blocks
static int SDLCALL app_state_watch(void*, SDL_Event* e) {
    if (e->type == SDL_APP_WILLENTERBACKGROUND || e->type == SDL_APP_DIDENTERBACKGROUND) watchdog_pause.store(1);
    else if (e->type == SDL_APP_DIDENTERFOREGROUND && !mn_open) watchdog_pause.store(0);
    // the log tells "Android closed the app in the background" (ends after "en segundo plano", or with "memoria baja" /
    // "el sistema cierra") from "stuck coming back" ("volviendo" without "de vuelta")
    const char* que = e->type == SDL_APP_DIDENTERBACKGROUND ? "en segundo plano" : e->type == SDL_APP_WILLENTERFOREGROUND ? "volviendo"
                    : e->type == SDL_APP_LOWMEMORY ? "memoria baja" : e->type == SDL_APP_TERMINATING ? "el sistema cierra la app" : nullptr;
    if (que) { printf("ciclo: %s (aviso del sistema)\n", que); fflush(stdout); }
    return 0;
}
// SDL events; false when the window was closed
void psp_disc_sig_stale();   // disc/sig_walk.inc
static bool eventos() {
    SDL_Event ev;
    int cw = cli_w, ch = cli_h;
    bool touched = false;
    rumble_apply();
    while (SDL_PollEvent(&ev)) {
        if (mn_capture(ev)) continue;   // menu, controls editor or name keyboard
        switch (ev.type) {
        case SDL_QUIT: abierta = false; break;
        case SDL_KEYDOWN:
            if (!ev.key.repeat) ck_key(ev.key.keysym.sym);   // main menu code
            if (ev.key.keysym.scancode == SDL_SCANCODE_F11 || (ev.key.keysym.scancode == SDL_SCANCODE_RETURN && (ev.key.keysym.mod & KMOD_ALT))) alternar_completa();
            if (ev.key.keysym.scancode == SDL_SCANCODE_ESCAPE && (ev.key.keysym.mod & KMOD_SHIFT)) abierta = false;
            // the menu: Android back button or F1 (Esc is Back in the game's menus, controls.cfg, as on PC)
            else if (!ev.key.repeat && (ev.key.keysym.scancode == SDL_SCANCODE_AC_BACK || ev.key.keysym.scancode == SDL_SCANCODE_F1)) mn_req = true;
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) mn_req = true;
            break;
        // Android: leaving the app pauses the game in the menu, so it does not go on alone after coming back
        // (not while a sign-in waits in the browser: the press that closes the menu would cancel it, net/online.cpp)
        case SDL_APP_WILLENTERBACKGROUND:
        {
            if (vk_ready()) vk_surface_suspend();
#ifdef TTT_CURL
            bool fuera = net_account_browser_wait() || lib_browser_wait();   // sign-in in the browser, library picker
#else
            bool fuera = net_account_browser_wait();
#endif
            if (!fuera) mn_req = true;
            printf("ciclo: a segundo plano%s\n", fuera ? " (en el navegador o el selector, sin menu)" : ""); fflush(stdout);
        }
            break;
        case SDL_APP_DIDENTERFOREGROUND: {
            if (vk_ready()) vk_surface_resume(ventana);
            int dw = 0, dh = 0;
            gl_drawable(ventana, &dw, &dh);
            printf("ciclo: de vuelta, superficie %dx%d, contexto %s\n", dw, dh, vk_ready() ? "Vulkan activo" : (gl_is_current_main() ? "activo" : "NO ACTIVO"));
            touch_layout.clear(); fflush(stdout);
            psp_disc_sig_stale();   // files may have changed while away
            break;
        }
        // Android restores the window's context after the pause; when the driver lost it SDL makes a new one that does not
        // share anything with the game's contexts (textures, buffers): nothing drawn would show, so say it and stop cleanly
        // (with Vulkan there is no GL context to restore: SDL sends it on every return and vk_surface_resume already did the job)
        case SDL_RENDER_DEVICE_RESET:
            if (vk_ready()) break;
            printf("ciclo: el driver perdio el contexto GL al volver; hay que reiniciar el juego\n"); fflush(stdout);
            abierta = false;
            break;
        case SDL_JOYDEVICEADDED: pads_open(); break;   // a joystick SDL has no mapping for gets one here
        case SDL_CONTROLLERDEVICEADDED: pads_open(); break;
        case SDL_CONTROLLERDEVICEREMOVED: pads_close(ev.cdevice.which); break;
        case SDL_WINDOWEVENT:
            if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) touch_layout.clear();
            else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) foco = true;
            else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) foco = false;
            else if (ev.window.event == SDL_WINDOWEVENT_ENTER) cursor_dentro = true;
            else if (ev.window.event == SDL_WINDOWEVENT_LEAVE) cursor_dentro = false;
            break;
        case SDL_MOUSEWHEEL:
            if (ev.wheel.which != SDL_TOUCH_MOUSEID && ev.wheel.y && !touch_on()) input_wheel(ev.wheel.y);
            break;
        case SDL_FINGERDOWN: {
            touch_seen = true; touched = true;
            if (input_mode != 2) { printf("input: modo tactil\n"); input_mode = 2; }
            fingers.push_back({ev.tfinger.fingerId, ev.tfinger.x, ev.tfinger.y, ev.tfinger.x, ev.tfinger.y, -2});   // control picked in touch_eval
            break;
        }
        case SDL_FINGERMOTION:
            for (auto& f : fingers) if (f.id == ev.tfinger.fingerId) { f.x = ev.tfinger.x; f.y = ev.tfinger.y; }
            touched = true;
            break;
        case SDL_FINGERUP:
            fingers.erase(std::remove_if(fingers.begin(), fingers.end(), [&](const Finger& f) { return f.id == ev.tfinger.fingerId; }), fingers.end());
            touched = true;
            break;
        // a mouse (Termux:X11, desktop, Samsung DeX) works the on-screen controls as one more finger while they are shown
        // (after a real touch, or always with TTT_TOUCH=1); otherwise its buttons are the engine's mouse bindings
        case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEMOTION: {
            const SDL_FingerID MID = 0x7FFF0001;
            bool down = ev.type == SDL_MOUSEBUTTONDOWN, up = ev.type == SDL_MOUSEBUTTONUP;
            if ((down || up ? ev.button.which : ev.motion.which) == SDL_TOUCH_MOUSEID) break;
            raton_visto = true;
            if ((down || up) && ev.button.button != SDL_BUTTON_LEFT) break;
            if (down && !touch_on()) break;
            int ww = 1, wh = 1;
            SDL_GetWindowSize(ventana, &ww, &wh);
            float fx = (float)(down || up ? ev.button.x : ev.motion.x) / std::max(1, ww), fy = (float)(down || up ? ev.button.y : ev.motion.y) / std::max(1, wh);
            if (down) { touch_seen = true; fingers.push_back({MID, fx, fy, fx, fy, -2}); touched = true; if (input_mode != 2) { printf("input: modo tactil\n"); input_mode = 2; } }
            else if (up) { fingers.erase(std::remove_if(fingers.begin(), fingers.end(), [&](const Finger& f) { return f.id == MID; }), fingers.end()); touched = true; }
            else for (auto& f : fingers) if (f.id == MID) { f.x = fx; f.y = fy; touched = true; }
            break;
        }
        default: break;
        }
    }
    if (mn_open || osk_on) { fingers.clear(); touch_bits = 0; t_stick_x = t_stick_y = 0; touch_pd_cancel(); return abierta; }
    if (touched || !fingers.empty()) touch_eval(cw, ch);
    else if (touch_bits || t_stick_x || t_stick_y) { touch_bits = 0; t_stick_x = t_stick_y = 0; }
    if (mn_req_touch) { mn_req_touch = false; mn_req = true; }
    return abierta;
}

// ---- entry points

static std::atomic<bool> cuadro_nuevo{false};   // set by the GL thread with the asynchronous present
static std::atomic<int> n_fps{0};
static unsigned t_fps = 0;
static double fps_ultimo = 0;

static void refrescar_titulo() {
    unsigned ahora = SDL_GetTicks();
    if (!t_fps) { t_fps = ahora; n_fps = 0; return; }
    unsigned dt = ahora - t_fps;
    if (dt < 500) return;
    fps_ultimo = n_fps * 1000.0 / (double)dt;
    t_fps = ahora; n_fps = 0;
    char tit[96];
    snprintf(tit, sizeof(tit), "DBZ Tenkaichi Tag Team - %.1f fps", fps_ultimo);
    SDL_SetWindowTitle(ventana, tit);
}

void psp_boot_mark(const char* what);
bool psp_window_init(int esc) {
    escala = esc < 1 ? 1 : esc;
    SDL_SetHint(SDL_HINT_VIDEO_X11_FORCE_EGL, "1");          // EGL on X11 too: same path as Android
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");     // the accelerometer is not a game pad
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        printf("ventana: SDL_Init fallo: %s\n", SDL_GetError());
        return false;
    }
    // audio is started here, on the main thread: on Android SDL_AudioInit talks to Java, and the game's own threads
    // are fibers whose stacks Android's runtime refuses to attach (it aborts the process). sound.h opens the device later
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) printf("ventana: SDL audio no arranca: %s\n", SDL_GetError());
    SDL_AddEventWatch(app_state_watch, nullptr);
    settings_load();
    tcfg_load();
    int vw = 480 * escala, vh = 272 * escala;
    const char* tw = getenv("TTT_WINDOW");
    {   // TTT_WINDOW=WIDTHxHEIGHT sets the drawing area size
        const char* e = tw;
        int a = 0, b = 0;
        if (!e || !*e) e = "1280x720";
        if (sscanf(e, "%dx%d", &a, &b) == 2 && a > 63 && b > 63) { vw = a; vh = b; }
    }
    SDL_DisplayMode dm;
    bool have_dm = SDL_GetDesktopDisplayMode(0, &dm) == 0 && dm.w > 0;
    if (have_dm) {
        if (vw > dm.w) { vh = (int)((int64_t)vh * dm.w / vw); vw = dm.w; }
        if (vh > dm.h) { vw = (int)((int64_t)vw * dm.h / vh); vh = dm.h; }
    }
    bool want_vk = vk_wanted();
    if (!want_vk) gl_attributes();
    Uint32 base_fl = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    Uint32 fl = base_fl | (want_vk ? (vk_native_headless() ? 0 : SDL_WINDOW_VULKAN) : (ne_on() ? 0 : SDL_WINDOW_OPENGL));
    int px = SDL_WINDOWPOS_CENTERED, py = SDL_WINDOWPOS_CENTERED;
    // Termux builds define __ANDROID__ too, so the choice follows SDL's video driver: the APK (android driver) is always
    // fullscreen; Termux:X11 (x11, no window manager) ignores fullscreen requests and SDL keeps a size the window does not
    // have, so there the window covers the whole X screen from the start (resolution set in the Termux:X11 app)
    const char* vd = SDL_GetCurrentVideoDriver();
    const char* tx = getenv("TTT_TERMUX");
    Uint32 extra_fl = 0;
    if (vd && !strcmp(vd, "android")) extra_fl |= SDL_WINDOW_FULLSCREEN;
    else if (tx && *tx == '1' && have_dm) {
        vw = dm.w; vh = dm.h; px = 0; py = 0;
        extra_fl |= SDL_WINDOW_BORDERLESS;
    }
    fl |= extra_fl;
    ventana = SDL_CreateWindow("DBZ Tenkaichi Tag Team", px, py, vw, vh, fl);
    if (!ventana && want_vk) {
        printf("ventana: SDL_CreateWindow (Vulkan) fallo: %s; reintentando con OpenGL\n", SDL_GetError());
        want_vk = false;
        gl_attributes();
        ventana = SDL_CreateWindow("DBZ Tenkaichi Tag Team", px, py, vw, vh, base_fl | (ne_on() ? 0 : SDL_WINDOW_OPENGL) | extra_fl);
    }
    if (!ventana) { printf("ventana: SDL_CreateWindow fallo: %s\n", SDL_GetError()); return false; }
    if (want_vk) {
        if (vk_init(ventana)) {
            usar_gl = true;
            vk_drawable(ventana, &cli_w, &cli_h);
        } else {
            printf("ventana: Vulkan no disponible, volviendo a OpenGL\n");
            fflush(stdout);
            SDL_DestroyWindow(ventana);
            gl_attributes();
            ventana = SDL_CreateWindow("DBZ Tenkaichi Tag Team", px, py, vw, vh, base_fl | (ne_on() ? 0 : SDL_WINDOW_OPENGL) | extra_fl);
            if (!ventana) { printf("ventana: SDL_CreateWindow (fallback GL) fallo: %s\n", SDL_GetError()); return false; }
        }
    }
    if (!vk_ready()) {
        gl_drawable(ventana, &cli_w, &cli_h);
        usar_gl = gl_init(ventana) && gl_recursos();
        if (!usar_gl) { printf("ventana: sin OpenGL utilizable, no hay presentacion\n"); return false; }
    }
    {
        const char* e = getenv("TTT_FULLSCREEN");
        if (e && *e == '1') alternar_completa();
    }
    pads_open();
    if (vd && !strcmp(vd, "android")) input_mode = 2;   // phone: the on-screen PSP buttons until a key or a controller is used
    abierta = true;
    printf("ventana: SDL %dx%d (%s)\n", cli_w, cli_h, SDL_GetCurrentVideoDriver());
    return true;
}

// loading wheel: 8 dots at the bottom right, drawn with scissored clears
static void wait_wheel(int w, int h) {
    int s = h / 90 < 3 ? 3 : h / 90, r = s * 3, cx = w - r - s * 5, cy = r + s * 5;
    unsigned p = (unsigned)(SDL_GetTicks() / 100) % 8;
    glEnable(GL_SCISSOR_TEST);
    for (int i = 0; i < 8; i++) {
        float a = 1.5707963f - 6.2831853f * (float)i / 8.0f, v = 1.0f - 0.11f * (float)((p - (unsigned)i + 8) % 8);
        glScissor(cx + (int)(cosf(a) * (float)r) - s / 2, cy + (int)(sinf(a) * (float)r) - s / 2, s, s);
        glClearColor(v, v * 0.55f, v * 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glDisable(GL_SCISSOR_TEST);
}

void psp_window_wait(volatile bool* done) {
    SDL_SetWindowTitle(ventana, "DBZ Tenkaichi Tag Team - Loading...");
    while (!*done) {
        if (!eventos()) _Exit(0);
        if (vk_ready()) {
            int cw = 0, ch = 0;
            if (vk_frame_begin(&cw, &ch, true)) {
                cli_w = cw; cli_h = ch;
                vk_wait_wheel(cli_w, cli_h, SDL_GetTicks());
                vk_frame_end_and_present();
            }
            SDL_Delay(15);
            continue;
        }
        gl_drawable(ventana, &cli_w, &cli_h);
        glViewport(0, 0, cli_w, cli_h);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        wait_wheel(cli_w, cli_h);
        gl_swap();
        SDL_Delay(15);
    }
    SDL_SetWindowTitle(ventana, "DBZ Tenkaichi Tag Team");
}

static bool gancho_toca() {
    static double ult = 0;
    double t = raw_clock();
    if (ult > 0 && t - ult < 0.001) return false;
    ult = t;
    return true;
}

static void mid_begin() {
    double now = raw_clock();
    if (mid_prev > 0) { double d = now - mid_prev; if (d > 0.010 && d < 0.1) mid_per += (d - mid_per) * 0.2; }
    mid_prev = now;
    mid_pend = mid_mode && tex_ext && tex_mid && usar_gl;
    mid_show = mid_pend && mid_mode == 1;
    mid_due = now + mid_per * 0.5;
}

double psp_window_mid_due() { return mid_pend ? mid_due : 0.0; }
void psp_window_mid_paint() {
    if (!mid_pend) return;
    mid_pend = false;
    if (!ventana || !abierta || !usar_gl) return;
    double late = (raw_clock() - mid_due) * 1000.0;
    mid_n++; mid_lat += late; if (late > mid_lmax) mid_lmax = late;
    mid_show = !mid_show;
    pintar_gl();
}
void psp_window_mid_stats(int* n, double* avg, double* mx) {
    *n = mid_n; *avg = mid_n ? mid_lat / mid_n : 0.0; *mx = mid_lmax;
    mid_n = 0; mid_lat = mid_lmax = 0;
}
void psp_window_texture_mid(unsigned t, int mode) { std::lock_guard<std::mutex> g(mb_mx); mb_mid = (GLuint)t; mb_mmode = t ? mode : 0; }

static void paint_body();
static void lag_note();
// the swap comes last, outside the perf zones: the game thread is let go first (its next GL work was submitted after this
// frame's, the same order as before), so on Android the wait for a free buffer overlaps the emulation of the next frame
// TTT_AB=KEY=VAL: interleaved A/B in one run. Every TTT_AB_S seconds (4) KEY flips between its own value and VAL; the
// presented-frame time of each side is summed (the first 0.5 s after a flip skipped) and printed every 30 s. Both sides
// see the same heat and clocks, which separate runs on a phone do not.
static double ab_gpu_cycles() {   // GPU busy cycles so far (Qualcomm sysfs: busy us per clock level x MHz); 0 elsewhere
#if defined(__linux__)
    static int mhz[32], nl = -1;
    if (nl < 0) { nl = 0; FILE* h = fopen("/sys/class/kgsl/kgsl-3d0/freq_table_mhz", "r"); if (h) { while (nl < 32 && fscanf(h, "%d", &mhz[nl]) == 1) nl++; fclose(h); } }
    FILE* h = nl > 0 ? fopen("/sys/class/kgsl/kgsl-3d0/gpu_clock_stats", "r") : nullptr;
    if (!h) return 0;
    double c = 0; long long v; for (int i = 0; i < nl && fscanf(h, "%lld", &v) == 1; i++) c += (double)v * mhz[i];
    fclose(h); return c;
#else
    return 0;
#endif
}
static void ab_tick() {
    static double gc0 = 0, gcy[2] = {0, 0}; static long gfr[2] = {0, 0};
    static int st = -1; static std::string key, va, vb; static double per = 4, tph = 0, last = 0, trep = 0, acc[2] = {0, 0}; static long n[2] = {0, 0}; static int ph = 0;
    if (st < 0) {
        st = 0;
        const char* e = getenv("TTT_AB"); const char* q = e ? strchr(e, '=') : nullptr;
        if (!q) return;
        key.assign(e, q - e); vb = q + 1;
        const char* c = getenv(key.c_str()); va = c ? c : "";
        const char* ps = getenv("TTT_AB_S"); if (ps && atof(ps) > 0.5) per = atof(ps); else if (ps && *ps == 'f') per = 0;   // 'f': flips every frame (with TTT_NATIVE_SYNC=1 each frame's GPU cycles are its own)
        st = 1; tph = last = trep = raw_clock(); gc0 = ab_gpu_cycles();
        printf("ab: %s alterna entre '%s' y '%s' cada %.1f s\n", key.c_str(), va.c_str(), vb.c_str(), per);
    }
    if (!st) return;
    double t = raw_clock(), dt = t - last; last = t;
    if (per > 0 && t - tph > 0.5 && dt < 0.25) { acc[ph] += dt; n[ph]++; }
    static long fk = 0;
    if (per > 0) gfr[ph]++;
    if (per <= 0) {   // per frame: flips every 2 frames; only the second frame after a flip counts (the game may start a frame before the flip lands)
        double g = ab_gpu_cycles(), dg = g - gc0; gc0 = g;
        if (++fk & 1) {} else {
            gcy[ph] += dg; gfr[ph]++; acc[ph] += dt; n[ph]++;
            ph ^= 1; tph = t; const std::string& v = ph ? vb : va; if (v.empty()) unsetenv(key.c_str()); else setenv(key.c_str(), v.c_str(), 1);
        }
    } else if (t - tph >= per) { double g = ab_gpu_cycles(); gcy[ph] += g - gc0; gc0 = g; ph ^= 1; tph = t; const std::string& v = ph ? vb : va; if (v.empty()) unsetenv(key.c_str()); else setenv(key.c_str(), v.c_str(), 1); }
    static double rep = 0; if (rep <= 0) { const char* r = getenv("TTT_AB_R"); rep = r && atof(r) >= 1.0 ? atof(r) : 30.0; }
    if (t - trep >= rep && n[0] && n[1]) {
        printf("ab: %s='%s' %.2f ms por cuadro (%ld) | '%s' %.2f ms (%ld) | diferencia %.2f ms\n", key.c_str(), va.c_str(), acc[0] * 1000.0 / n[0], n[0],
               vb.c_str(), acc[1] * 1000.0 / n[1], n[1], (acc[1] / n[1] - acc[0] / n[0]) * 1000.0);
        if (gfr[0] && gfr[1] && gcy[0] > 0) printf("ab: GPU M ciclos por cuadro: '%s' %.2f | '%s' %.2f | diferencia %.1f%%\n", va.c_str(), gcy[0] / 1e6 / gfr[0], vb.c_str(), gcy[1] / 1e6 / gfr[1], 100.0 * (gcy[1] / gfr[1] / (gcy[0] / gfr[0]) - 1.0));
        gcy[0] = gcy[1] = 0; gfr[0] = gfr[1] = 0;
        fflush(stdout);
        acc[0] = acc[1] = 0; n[0] = n[1] = 0; trep = t;
    }
}
void psp_window_paint() {
    swap_late = true;
    paint_body();
    swap_late = false;
    if (!swap_pending) return;
    swap_pending = false;
    if (vk_ready()) {
        if (psp_hook_release()) { uint64_t t = perf_clock(); vk_frame_present(); perf_swap_par += perf_clock() - t; perf_swap_par_n++; }
        else { PERF(PZ_SWAP); PERF_SUB("ventana: intercambio"); vk_frame_present(); }
        ab_tick();
        return;
    }
    glFlush();
    if (psp_hook_release()) { uint64_t t = perf_clock(); gl_swap(); perf_swap_par += perf_clock() - t; perf_swap_par_n++; }
    else { PERF(PZ_SWAP); PERF_SUB("ventana: intercambio"); gl_swap(); }
    ab_tick();
}
static void paint_body() {
    if (!ventana) return;
    PERF_N(PC_HOOK, 1);
    if (mid_pend && !cuadro_nuevo && raw_clock() >= mid_due) { psp_window_mid_paint(); return; }
    if (!(cuadro_nuevo || gancho_toca())) return;
    // the "ventana:" parts of a "pico:" line: where a slow window visit (zone "planif" of the game thread) went
    bool ev_ok; { PERF_SUB("ventana: eventos"); ev_ok = eventos(); }
    if (!ev_ok) { psp_request_stop(); return; }
    if (osk_want.exchange(false)) osk_begin();
    if (mn_req) {
        mn_req = false;
        swap_late = false; mn_run(); swap_late = true;
        if (!abierta) { psp_request_stop(); return; }
    }
    { PERF_SUB("ventana: entrada"); input_compute(); }
    bool repite = false;
    if (repetir_n > 1 && !cuadro_nuevo && usar_gl && tex_ext) {
        double now = raw_clock();
        if (t_rep > 0 && now - t_rep >= 1.0 / (60.0 * repetir_n)) { repite = true; t_rep = now; }
    }
    if (cuadro_nuevo || repite) {
        { static int first = 0; if (cuadro_nuevo && first < 2) psp_boot_mark(first++ ? "segundo cuadro" : "primer cuadro"); }
        if (cuadro_nuevo) { t_rep = raw_clock(); lag_note(); PERF_SUB("ventana: espera al hilo GL"); mb_pull(); mid_begin(); }
        if (cuadro_nuevo) { uint32_t m = psp_l32(0x08A7D880u); if (m >= 0x08800000u && m < 0x10000000u && psp_l32(m) == 4) win_game_frames++; }   // capture clock: frames of combat
        cuadro_nuevo = false;
        PERF(PZ_PRES);
        PERF_SUB("ventana: pintar");
        pintar_gl();
    }
    { PERF_SUB("ventana: titulo"); refrescar_titulo(); }
}

static std::mutex fr_mx; static std::condition_variable fr_cv;   // wakes the game's waits (psp_window_sleep_wake)
void psp_window_frame_ready() { cuadro_nuevo = true; n_fps++; { std::lock_guard<std::mutex> g(fr_mx); } fr_cv.notify_all(); }
bool psp_window_frame_pending() { return ventana && cuadro_nuevo; }
int64_t psp_steady_ns() { return (int64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
// presentation latency (log line "presentacion:" every 600 frames): SetFrameBuf -> frame ready (GL work, the wait for it with
// the synchronous present) -> painted by the window (the asynchronous present has to wait for the next scheduler visit)
static std::atomic<int64_t> lg_sfb{0}, lg_ready{0};
void psp_window_frame_ready_lag(int64_t t_sfb_ns) { lg_sfb = t_sfb_ns; lg_ready = psp_steady_ns(); psp_window_frame_ready(); }
static void lag_note() {
    int64_t r = lg_ready.exchange(0), s0 = lg_sfb.load();
    if (!r) return;
    static double sa = 0, sb = 0, ma = 0, mb = 0; static int n = 0;
    double a = (r - s0) / 1e6, b = (psp_steady_ns() - r) / 1e6;
    sa += a; sb += b; ma = std::max(ma, a); mb = std::max(mb, b);
    if (++n < 600) return;
    printf("presentacion: listo %.2f ms tras SetFrameBuf (max %.2f), pintado %.2f ms despues (max %.2f), total %.2f ms\n", sa / n, ma, sb / n, mb, (sa + sb) / n);
    fflush(stdout);
    sa = sb = ma = mb = 0; n = 0;
}
void psp_window_sleep_wake(int ms) {
    if (ms <= 0) return;
    std::unique_lock<std::mutex> lk(fr_mx);
    fr_cv.wait_for(lk, std::chrono::milliseconds(ms), [] { return cuadro_nuevo.load(); });
}
bool psp_window_hook_due() { return ventana && (cuadro_nuevo || (mid_pend && raw_clock() >= mid_due)); }
void psp_window_repeat(int n) { repetir_n = n < 1 ? 1 : n; }

void psp_window_texture(unsigned t, int tw, int th, int uw, int uh, void* valla) {
    std::lock_guard<std::mutex> g(mb_mx);
    mb_t = (GLuint)t; mb_tw = tw; mb_th = th;
    mb_su = tw ? (float)uw / (float)tw : 1.0f;
    mb_sv = th ? (float)uh / (float)th : 1.0f;
    if (mb_v && !vk_ready()) glDeleteSync(mb_v);   // a frame published but never painted
    mb_v = (GLsync)valla;
    mb_new = true;
}
void* psp_window_present_begin() {
    std::unique_lock<std::mutex> lk(mb_mx);
    mb_cv.wait(lk, [] { return !mb_paint; });
    mb_pres = true;
    GLsync u = mb_used; mb_used = nullptr;
    return (void*)u;
}
void psp_window_present_end() { std::lock_guard<std::mutex> g(mb_mx); mb_pres = false; mb_cv.notify_all(); }
bool psp_window_async_ok() { return true; }
void psp_window_texture_dual(unsigned) {}

void psp_window_notice(const char* utf8) { if (utf8 && *utf8) printf("aviso: %s\n", utf8); }
void psp_link_queue(const char*) {}
void psp_window_target(int* w, int* h) { int dx, dy; destino(&dx, &dy, w, h); }
double psp_window_present_gpu(bool) { return -1.0; }   // benchmark: no GPU timer around the present here (Adreno timer queries come back wrong)
void psp_window_bm_end(const char* path) { if (path && *path) { printf("benchmark: informe en %s\n", path); fflush(stdout); } psp_request_stop(); }   // the report stays as a file; the game closes
#include <unistd.h>
uint32_t psp_window_ram_mb() { long pg = sysconf(_SC_PHYS_PAGES), sz = sysconf(_SC_PAGE_SIZE); return pg > 0 && sz > 0 ? (uint32_t)(((uint64_t)pg * (uint64_t)sz) >> 20) : 0; }
double psp_window_fps() { return fps_ultimo; }
double psp_window_aspect() {
    if (modo_vista() != 2 || cli_h < 1) return 480.0 / 272.0;
    double a = (double)cli_w / (double)cli_h;
    return max_aspect() > 0.0 && a > max_aspect() ? max_aspect() : a;
}
uint32_t psp_window_buttons() { return botones.load(); }
// the game reads the pad now (sceCtrl HLE, game thread): the engine answers with this moment's state
void psp_window_sample() {
    if (!ventana || !input_listo) return;
    game_sample_ms = SDL_GetTicks();
    input_sample();
}
void psp_window_lat(int, int) {}
int psp_window_language() {
    const char* e = getenv("TTT_LANGUAGE");   // 1 English, 3 Spanish (game codes); otherwise settings.cfg (menu)
    settings_load();
    if (!lang_boot) lang_boot = language;
    return e && *e ? atoi(e) : lang_boot;
}
void psp_window_busy(int, int, int) {}
// The game asks from its own threads (fibers); on Android SDL may route rumble through Java, which must not be entered
// from a fiber stack, so the request waits for the event loop on the main thread
static std::atomic<uint64_t> rumble_req{0};   // ms << 32 | strong << 16 | weak, 0 = nothing pending
void psp_window_rumble(float fuerte, float debil, int ms) {
    uint64_t f = (uint64_t)(fuerte * 65535.0f) & 0xFFFF, d = (uint64_t)(debil * 65535.0f) & 0xFFFF;
    rumble_req.store((uint64_t)(uint32_t)(ms > 0 ? ms : 1) << 32 | f << 16 | d);
}
static void rumble_apply() {
    uint64_t r = rumble_req.exchange(0);
    if (!r) return;
    if (rumble_pct <= 0) return;
    Uint16 d = (Uint16)((r & 0xFFFF) * rumble_pct / 100), f = (Uint16)((r >> 16 & 0xFFFF) * rumble_pct / 100);
    for (auto* p : pads) if (p) SDL_GameControllerRumble(p, d, f, (Uint32)(r >> 32));
}
void psp_window_rumble_player(int k, float fuerte, float debil, int ms) { if (k <= 0) psp_window_rumble(fuerte, debil, ms); }
// BT3 rumble (hooks/rumble.inc): replaces the strength and stops ms after the last call, which is what SDL_GameControllerRumble
// does with each call (0, 0 stops it); k -1 the single local pad, k >= 0 local player k (players 2-4: not yet on SDL)
void psp_window_rumble_set(int k, float fuerte, float debil, int ms) { if (k <= 0) psp_window_rumble(fuerte, debil, ms); }
void psp_window_stick(uint8_t* x, uint8_t* y) { *x = stick_x.load(); *y = stick_y.load(); }
bool psp_window_report_requested() { return false; }
bool psp_window_capture_requested() { return false; }
int psp_window_debug() { return 0; }
int psp_window_aniso() { return 2; }
int psp_window_bias() { return 0; }
bool psp_window_dump_requested() { return false; }
bool psp_window_scene_requested() { return false; }
bool psp_window_lod_toggle() { return false; }
// text entry: the player-name keyboard is in menu_sdl.inc (psp_window_osk_open / psp_window_osk_state)
void psp_window_text_capture(int) {}
int psp_window_text_pop() { return 0; }
bool psp_window_clock_requested() { return false; }
bool psp_window_rate_requested() { return false; }
bool psp_window_pos_requested() { return false; }
void psp_window_sleep(int ms) { if (ms > 0) SDL_Delay((Uint32)ms); }
unsigned psp_window_ms() { return SDL_GetTicks(); }
double psp_window_clock() { return (pause_n > 0 ? pause_t0 : raw_clock()) - pause_total; }   // stopped while the menu is open

// input and button icon services (psp_input_*, psp_local_*, icons_*) come from input/input.h and input/icons.h
int psp_ui_activity() { return 0; }
void psp_voice_want(const std::string& id);
void psp_voice_store(const std::string& id) { psp_voice_want(id); }
