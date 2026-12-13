// SDL builds (Android, Termux:X11, Linux): settings menu, player-name keyboard, on-screen controls editor and FPS
// counter. Included by window_sdl.inc after the touch controls.
//
// The menu is the PC's F1 menu (ui/overlay.h) rebuilt for touch screens: the same pieces of the game's own UI and the
// same settings (graphics.cfg through ui/graphics.h, settings.cfg), with larger rows that are tapped and dragged. The
// game is frozen while it is open. Opened with the touch menu button, the Android back button, F1, the
// controller's Guide button or Start + Select. The Controls tab has the on-screen controls and the key and button
// bindings of controls.cfg (the PC menu's Controls pages); the PC-only pages (mod manager, modding tools) are not part of it.

#include <functional>
#include <map>
#include "disc/mods.h"
#include "ui/action_names.h"

static int _putenv_s(const char* k, const char* v) { return *v ? setenv(k, v, 1) : unsetenv(k); }
#include "ui/graphics.h"

bool psp_ui_piece(const char* name, int ent, int tex, int rw, int rh, int* w, int* h, std::vector<uint32_t>* px);
bool psp_ui_text(int style, float size, const std::string& s, int cw, int ch, int q, int align, int* w, int* h, std::vector<uint32_t>* px);
float psp_ui_text_w(int style, float size, const std::string& s);
static bool eventos();

// ---- settings.cfg (shared with the PC build): language, image fit and 3D sound; other lines are kept as they are
extern int snd_3d;
static int language = 0, lang_boot = 0;   // 1 English, 3 Spanish (game codes)
static std::string set_rest;
static const char* settings_path() { const char* e = getenv("TTT_SETTINGS"); return e && *e ? e : "settings.cfg"; }
static void settings_load() {
    if (language) return;
    language = 1;
    FILE* f = fopen(settings_path(), "r");
    if (!f) return;
    char l[512];
    int v;
    while (fgets(l, sizeof(l), f)) {
        if (sscanf(l, "language %d", &v) == 1) { if (v == 1 || v == 3) language = v; }
        else if (sscanf(l, "fit %d", &v) == 1) { if (v >= 0 && v <= 2 && !getenv("TTT_FIT")) vista_var = v; }
        else if (sscanf(l, "sound_3d %d", &v) == 1) { if (v >= 0 && v <= 2 && !getenv("TTT_SFX_3D")) snd_3d = v; }
        else if (l[0] && l[0] != '\n' && l[0] != '\r') { set_rest += l; if (set_rest.back() != '\n') set_rest += '\n'; }
    }
    fclose(f);
    printf("settings: idioma %d, encaje %d, sonido 3d %d\n", language, modo_vista(), snd_3d);
}
static void settings_save() {
    FILE* f = fopen(settings_path(), "w");
    if (!f) return;
    fprintf(f, "language %d\nfit %d\nsound_3d %d\n%s", language, modo_vista(), snd_3d, set_rest.c_str());
    fclose(f);
}

// ---- drawing: pieces of the game's UI and text with the app's fonts, as textures (same method as ui/overlay.h)
struct MnImg { int w = 0, h = 0; std::vector<uint32_t> px; };
struct MnTex { GLuint t = 0; int w = 0, h = 0; };
struct MnPiece { const char* pk; int ent, tex, x, y, w, h; uint32_t fb; };
enum { MP_PANEL, MP_DIALOG, MP_TITLE, MP_TAB_OFF, MP_TAB_ON, MP_ROW_OFF, MP_ROW_ON, MP_ARROW_L, MP_ARROW_R, MP_CURSOR, MP_BUTTON, MP_SB_TRACK, MP_SB_KNOB, MP_N };
static const char* MN_BUI = "battle_ui_en.pak";
static const char* MN_MP = "menu_multiplayer.pak";
static const MnPiece MN_P[MP_N] = {
    {MN_BUI, 172, 1, 0, 0, 32, 154, 0xE0802010u}, {MN_MP, 60, 0, 2, 4, 60, 141, 0xE0802010u}, {MN_BUI, 170, 1, 0, 0, 64, 21, 0xFFC06020u},
    {MN_MP, 25, 0, 0, 40, 256, 24, 0xFF904018u}, {MN_MP, 25, 0, 0, 16, 256, 24, 0xFF20B0F0u}, {MN_BUI, 178, 1, 0, 0, 433, 23, 0xFF904018u},
    {MN_BUI, 178, 1, 0, 25, 433, 23, 0xFF20B0F0u}, {MN_MP, 31, 0, 0, 0, 16, 16, 0xFFFFFFFFu}, {MN_MP, 31, 0, 16, 0, 16, 16, 0xFFFFFFFFu},
    {MN_BUI, 174, 0, 1, 1, 62, 20, 0x8040E0FFu}, {MN_MP, 66, 0, 0, 34, 64, 20, 0xFF20B0F0u},
    {MN_BUI, 184, 0, 2, 0, 4, 32, 0xFF904018u}, {MN_BUI, 184, 0, 8, 0, 8, 24, 0xFF20B0F0u}};
static MnImg mn_src[MP_N];
static bool mn_src_done[MP_N];
static std::map<std::string, MnTex> mn_cache;
static GLuint mn_prog = 0, mn_white = 0;
static GLint mn_u_r = -1, mn_u_k = -1;
static int mn_cw = 1, mn_ch = 1;
static float mn_fs = 1, mn_vw = 480, mn_vh = 272;   // pixels per game pixel; the screen in game pixels

static const MnImg& mn_piece(int i) {
    if (mn_src_done[i]) return mn_src[i];
    mn_src_done[i] = true;
    const MnPiece& p = MN_P[i];
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    MnImg& o = mn_src[i];
    o.w = p.w; o.h = p.h;
    if (psp_ui_piece(p.pk, p.ent, p.tex, p.x + p.w, p.y + p.h, &w, &h, &px)) {
        o.px.resize((size_t)p.w * p.h);
        for (int y = 0; y < p.h; y++) memcpy(&o.px[(size_t)y * p.w], &px[(size_t)(p.y + y) * w + p.x], (size_t)p.w * 4);
    } else {
        printf("menu: pieza %d no disponible (%s entrada %d textura %d), color plano\n", i, p.pk, p.ent, p.tex);
        o.px.assign((size_t)p.w * p.h, p.fb);
    }
    return o;
}
// stretch to W x H: l/r columns kept (mirror: right = left flipped, centre = columns c0..c1), t/b rows kept, middle rows tiled
static MnImg mn_slice(const MnImg& s, int W, int H, int l, int t, int r, int b, bool mirror, int c0, int c1) {
    MnImg o; o.w = W; o.h = H; o.px.assign((size_t)W * H, 0);
    if (!s.w || !s.h || W < 1 || H < 1) return o;
    if (mirror) r = l;
    if (l + r > W) { l = W / 2; r = W - l; }
    if (t + b > H) { t = H / 2; b = H - t; }
    int mh = s.h - t - b;
    for (int X = 0; X < W; X++) {
        int sx;
        if (X < l) sx = X;
        else if (X >= W - r) sx = mirror ? W - 1 - X : s.w - (W - X);
        else if (mirror) sx = c0 + (int)((long long)(X - l) * (c1 - c0 + 1) / std::max(1, W - l - r));
        else sx = l + (int)((long long)(X - l) * std::max(1, s.w - l - r) / std::max(1, W - l - r));
        sx = sx < 0 ? 0 : sx >= s.w ? s.w - 1 : sx;
        for (int Y = 0; Y < H; Y++) {
            int sy = Y < t ? Y : Y >= H - b ? s.h - (H - Y) : mh > 0 ? t + (Y - t) % mh : t;
            sy = sy < 0 ? 0 : sy >= s.h ? s.h - 1 : sy;
            o.px[(size_t)Y * W + X] = s.px[(size_t)sy * s.w + sx];
        }
    }
    return o;
}
static MnTex mn_upload(const MnImg& im) {
    MnTex t; t.w = im.w; t.h = im.h;
    if (vk_ready()) {
        t.t = (GLuint)vk_ui_upload_pm(im.px.data(), im.w, im.h);
        return t;
    }
    glGenTextures(1, &t.t);
    glBindTexture(GL_TEXTURE_2D, t.t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    std::vector<uint32_t> pm(im.px.size());   // premultiplied: the white of transparent texels never bleeds into the edges
    for (size_t i = 0; i < pm.size(); i++) {
        uint32_t v = im.px[i], a = v >> 24;
        pm[i] = ((v & 255) * a / 255) | ((v >> 8 & 255) * a / 255) << 8 | ((v >> 16 & 255) * a / 255) << 16 | a << 24;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, im.w, im.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pm.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    return t;
}
static const MnTex& mn_sprite(int i, int w, int h) {
    std::string k = "p" + std::to_string(i) + "|" + std::to_string(w) + "x" + std::to_string(h);
    auto it = mn_cache.find(k);
    if (it != mn_cache.end()) return it->second;
    const MnImg& s = mn_piece(i);
    MnImg o;
    int nw = h > 0 && s.h > 0 ? std::max(1, (int)lroundf((float)w * s.h / h)) : w;   // strips: composed at their own height, drawn scaled
    switch (i) {
        case MP_PANEL: o = mn_slice(s, w, h, 15, 15, 4, 4, false, 0, 0); break;
        case MP_DIALOG: o = mn_slice(s, w, h, 14, 15, 4, 6, false, 0, 0); break;
        case MP_TITLE: o = mn_slice(s, nw, s.h, 61, 0, 0, 0, true, 61, 63); break;
        case MP_TAB_OFF: case MP_TAB_ON: o = mn_slice(s, nw, s.h, 28, 0, 16, 0, false, 0, 0); break;
        case MP_ROW_OFF: case MP_ROW_ON: o = mn_slice(s, nw, s.h, 24, 0, 40, 0, false, 0, 0); break;
        case MP_CURSOR: o = mn_slice(s, nw, s.h, 51, 0, 0, 0, true, 52, 61); break;
        case MP_BUTTON: o = mn_slice(s, nw, s.h, 64, 0, 0, 0, true, 63, 63); break;
        default: o = s; break;
    }
    return mn_cache[k] = mn_upload(o);
}
static int mn_q() { int q = (int)ceilf(mn_fs); return q < 1 ? 1 : q > 6 ? 6 : q; }
static const MnTex* mn_text(int style, float size, const std::string& s, int cw, int ch, int align) {
    int q = mn_q();
    std::string k = "t" + std::to_string(style) + "|" + std::to_string((int)(size * 100)) + "|" + std::to_string(align) + "|" + std::to_string(cw) + "x" + std::to_string(ch) + "|" + std::to_string(q) + "|" + s;
    auto it = mn_cache.find(k);
    if (it != mn_cache.end()) return it->second.t ? &it->second : nullptr;
    MnImg im;
    if (!psp_ui_text(style, size, s, cw, ch, q, align, &im.w, &im.h, &im.px)) { mn_cache[k] = MnTex(); return nullptr; }
    return &(mn_cache[k] = mn_upload(im));
}

static const char* MN_VS =
    "#version 330 core\n"
    "uniform vec4 r;\n"
    "out vec2 uv;\n"
    "void main(){\n"
    "  int i = gl_VertexID;\n"
    "  vec2 c = vec2(i == 1 || i == 2 || i == 4 ? 1.0 : 0.0, i == 2 || i == 4 || i == 5 ? 1.0 : 0.0);\n"
    "  uv = c;\n"
    "  gl_Position = vec4(mix(r.x, r.z, c.x), mix(r.y, r.w, c.y), 0.0, 1.0);\n"
    "}\n";
static const char* MN_FS =
    "#version 330 core\n"
    "in vec2 uv;\n"
    "uniform sampler2D t;\n"
    "uniform vec4 k;\n"
    "out vec4 o;\n"
    "void main(){ o = texture(t, uv) * vec4(k.rgb * k.a, k.a); }\n";

// GL/Vulkan state for the menu pieces; the layout is in game pixels over the whole screen (mn_vw x mn_vh, 272 high or more)
static bool mn_gl_begin(int cw, int ch) {
    if (vk_ready()) {
        if (!mn_white) mn_white = (GLuint)vk_dummy_white();
        mn_cw = cw; mn_ch = ch;
        mn_fs = std::max(0.25f, std::min(cw / 480.0f, ch / 272.0f));
        mn_vw = cw / mn_fs; mn_vh = ch / mn_fs;
        vk_ui_begin(cw, ch);
        return true;
    }
    if (!mn_prog) {
        mn_prog = gl_program(MN_VS, MN_FS);
        if (!mn_prog) return false;
        mn_u_r = glGetUniformLocation(mn_prog, "r"); mn_u_k = glGetUniformLocation(mn_prog, "k");
        MnImg w; w.w = w.h = 1; w.px.assign(1, 0xFFFFFFFFu);
        mn_white = mn_upload(w).t;
    }
    mn_cw = cw; mn_ch = ch;
    mn_fs = std::max(0.25f, std::min(cw / 480.0f, ch / 272.0f));
    mn_vw = cw / mn_fs; mn_vh = ch / mn_fs;
    glViewport(0, 0, cw, ch);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(mn_prog);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(mn_prog, "t"), 0);
    glBindVertexArray(vao_gl);
    return true;
}
static void mn_gl_end() {
    if (vk_ready()) { vk_ui_end(); return; }
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glUseProgram(prog_gl);
}
static void mn_quad(GLuint t, float x, float y, float w, float h, uint32_t rgb, float a) {
    float X0 = x * mn_fs, Y0 = y * mn_fs, X1 = X0 + w * mn_fs, Y1 = Y0 + h * mn_fs;
    if (vk_ready()) { vk_ui_quad_px((uint32_t)t, X0, Y0, X1, Y1, rgb, a); return; }
    glUniform4f(mn_u_r, X0 / mn_cw * 2 - 1, 1 - Y0 / mn_ch * 2, X1 / mn_cw * 2 - 1, 1 - Y1 / mn_ch * 2);
    glUniform4f(mn_u_k, ((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, a);
    glBindTexture(GL_TEXTURE_2D, t);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}
static void mn_rect(float x, float y, float w, float h, uint32_t rgb, float a) { mn_quad(mn_white, x, y, w, h, rgb, a); }
static void mn_spr(int i, float x, float y, float w, float h, float a = 1.0f) { mn_quad(mn_sprite(i, (int)lroundf(w), (int)lroundf(h)).t, x, y, w, h, 0xFFFFFF, a); }
static void mn_txt(int style, float size, const std::string& s, float x, float y, float w, float h, int align, uint32_t rgb, float a = 1.0f) {
    if (s.empty()) return;
    const MnTex* t = mn_text(style, size, s, (int)lroundf(w), (int)lroundf(h), align);
    if (t) mn_quad(t->t, x, y, w, h, rgb, a);
}
static std::vector<std::string> mn_wrap(const std::string& s0, float size, float maxw, size_t maxl) {
    static std::map<std::string, std::vector<std::string>> done;
    std::string key = std::to_string((int)maxw) + "|" + std::to_string(maxl) + "|" + std::to_string((int)(size * 100)) + "|" + s0;
    auto it = done.find(key);
    if (it != done.end()) return it->second;
    std::vector<std::string> out;
    std::string line;
    for (size_t i = 0; i <= s0.size();) {
        size_t j = s0.find(' ', i);
        if (j == std::string::npos) j = s0.size();
        std::string w = s0.substr(i, j - i), t = line.empty() ? w : line + " " + w;
        if (!line.empty() && psp_ui_text_w(0, size, t) > maxw) { out.push_back(line); line = w; }
        else line = t;
        i = j + 1;
    }
    if (!line.empty()) out.push_back(line);
    if (out.size() > maxl) { out.resize(maxl); out.back() += "..."; }
    return done[key] = out;
}
static unsigned mn_ms() { return SDL_GetTicks(); }

// ---- menu state
static bool mn_open = false, mn_req = false, mn_mask = false;
static int mn_mode = 0;          // 0 settings, 1 on-screen controls editor, 2 mod library (ui/library_menu_sdl.inc)
static int mn_tab = 0, mn_sub = 0, mn_row = -1, mn_confirm = 0, mn_yes = 1;   // confirm: 1 quit, 2 restart needed
static int mn_subs_t[8];
static float mn_scroll = 0;
static unsigned mn_t0 = 0;
static GwValues mn_warned;
static int mn_warned_lang = 0;
static bool mn_warned_set = false;
struct MnTab { const char* en; const char* es; };
// same tabs as the PC menu (ui/overlay.h) without Mods and Developer
static const MnTab MN_TABS[] = {{"System", "Sistema"}, {"Graphics", "Gráficos"}, {"Game", "Juego"}, {"Sound", "Sonido"}, {"Controls", "Controles"}};
static const MnTab MN_SUBS[] = {{"Display", "Pantalla"}, {"Effects", "Efectos"}, {"Characters", "Personajes"}, {"Renders", "Renders"}, {"Performance", "Rendimiento"}};
static const MnTab MN_GSUBS[] = {{"Gameplay", "Jugabilidad"}, {"HUD", "HUD"}, {"Menus", "Menús"}};
static const MnTab MN_CSUBS[] = {{"Touch", "Táctil"}, {"Battle", "Combate"}, {"Special", "Especiales"}, {"Menus", "Menús"}, {"Story", "Historia"}};
enum { MN_NTABS = 5, MN_TAB_GFX = 1, MN_TAB_GAME = 2, MN_TAB_SND = 3, MN_TAB_CTL = 4 };

static bool mn_es() { settings_load(); return language == 3; }
static const char* mn_s(const char* en, const char* es) { return mn_es() ? es : en; }
#ifdef TTT_CURL
static void lib_open();
static bool lib_capture(const SDL_Event& ev);
static void lib_step();
static void lib_draw(int cw, int ch);
static bool lib_need_restart();
static void ov_close();
#else
static bool lib_need_restart() { return false; }
#endif
static bool mn_need_restart() { return (gw_loaded && gw_needs_restart()) || (lang_boot && language != lang_boot) || lib_need_restart(); }

enum { MK_HEAD, MK_VALUE, MK_ACTION, MK_BIND };
struct MnRow {
    int kind = MK_VALUE;
    const char* en = "";
    const char* es = "";
    std::function<int()> get;
    std::function<void(int)> set;
    std::vector<std::string> names;
    std::function<void()> act;
    bool restart = false, on = true;
    int action = -1;   // MK_BIND: the input action (input.h ACT)
};
static std::vector<std::string> mn_names(std::initializer_list<std::pair<const char*, const char*>> l) {
    std::vector<std::string> v;
    for (auto& p : l) v.push_back(mn_s(p.first, p.second));
    return v;
}
static std::vector<std::string> mn_onoff() { return mn_names({{"Off", "No"}, {"On", "Sí"}}); }
static MnRow mn_head(const char* en, const char* es) { MnRow r; r.kind = MK_HEAD; r.en = en; r.es = es; return r; }
static MnRow mn_val(const char* en, const char* es, std::function<int()> get, std::function<void(int)> set, std::vector<std::string> names, bool restart = false, bool on = true) {
    MnRow r; r.en = en; r.es = es; r.get = get; r.set = set; r.names = std::move(names); r.restart = restart; r.on = on;
    return r;
}
static MnRow mn_gw(const char* en, const char* es, int* p, std::vector<std::string> names, bool restart = false, bool on = true) {
    return mn_val(en, es, [p] { return *p; }, [p](int v) { *p = v; gw_save(); }, std::move(names), restart, on);
}
// ---- graphics presets: one row that sets the whole look. Only Graphics tab options (never gameplay or the Performance page) ----
struct MnPresetKey { int GwValues::*f; int psp, hd, bt3; };   // -1: the preset leaves that option alone
static const MnPresetKey MN_PRESET[] = {
    //                    PSP  HD  BT3
    {&GwValues::scale,     1,  0,  0}, {&GwValues::msaa,      0,  2,  2}, {&GwValues::texf,      0,  1,  1},
    {&GwValues::filter,    1,  2,  2}, {&GwValues::sharpness, 0,  1,  1},
    {&GwValues::bloom,     0,  2,  2}, {&GwValues::vfxmap,   -1,  2,  2}, {&GwValues::bt3fx,    -1, -1,  1}, {&GwValues::bolts,     0,  0,  0},
    {&GwValues::storm,     0,  1,  1}, {&GwValues::bubbles,   0,  1,  1}, {&GwValues::haze,      0,  1,  1},
    {&GwValues::atm,       0,  2,  1}, {&GwValues::sun,       0,  2,  1}, {&GwValues::mblur,     0,  2,  2},
    {&GwValues::water,     0,  3,  2}, {&GwValues::rain,      0,  1,  0}, {&GwValues::wet,       0,  1,  0}, {&GwValues::impact,    0,  2,  2},
    {&GwValues::cel,       0,  0,  2}, {&GwValues::smooth,   -1, -1,  2}, {&GwValues::celglow,  -1, -1,  1}, {&GwValues::soft,      0,  1,  0},
    {&GwValues::outline,   2,  2,  2}, {&GwValues::olmode,    0,  1,  1}, {&GwValues::lod,       0,  1,  1}, {&GwValues::glow,      1,  0,  0},
    {&GwValues::lip,       0,  1,  1}, {&GwValues::blink,     0,  1,  1},
};
static const int MN_NPRESET = 3;
static int mn_preset_val(const MnPresetKey& k, int p) { return p == 0 ? k.psp : p == 1 ? k.hd : k.bt3; }
static int mn_preset_now() {   // MN_NPRESET: custom
    for (int p = 0; p < MN_NPRESET; p++) {
        bool same = true;
        for (const MnPresetKey& k : MN_PRESET) { int v = mn_preset_val(k, p); if (v >= 0 && gw_v.*k.f != v) { same = false; break; } }
        if (same) return p;
    }
    return MN_NPRESET;
}
// the player's own setup, kept in a file so it survives the restart a preset may ask for
static bool mn_custom_file(bool write) {
    FILE* f = fopen("graphics_custom.cfg", write ? "w" : "r");
    if (!f) return false;
    const int n = (int)(sizeof(MN_PRESET) / sizeof(MN_PRESET[0]));
    bool ok = true;
    if (write) { fprintf(f, "%d\n", n); for (const MnPresetKey& k : MN_PRESET) fprintf(f, "%d\n", gw_v.*k.f); }
    else {
        int m = 0, v[sizeof(MN_PRESET) / sizeof(MN_PRESET[0])];
        ok = fscanf(f, "%d", &m) == 1 && m == n;
        for (int i = 0; ok && i < n; i++) ok = fscanf(f, "%d", &v[i]) == 1 && v[i] >= 0 && v[i] <= 10;
        for (int i = 0; ok && i < n; i++) gw_v.*MN_PRESET[i].f = v[i];
    }
    fclose(f);
    return ok;
}
static void mn_preset_set(int p) {
    if (mn_preset_now() == MN_NPRESET) mn_custom_file(true);
    if (p >= MN_NPRESET) { if (!mn_custom_file(false)) return; }
    else for (const MnPresetKey& k : MN_PRESET) { int v = mn_preset_val(k, p); if (v >= 0) gw_v.*k.f = v; }
    filtro_var = gw_v.filter; nitidez_var = GW_SHARP[gw_v.sharpness];
    gw_save();
}
static MnRow mn_preset_row() {
    std::vector<std::string> n = mn_names({{"PSP original", "PSP original"}, {"Enhanced HD", "Mejorado HD"}, {"BT3 style", "Estilo BT3"}});
    FILE* f = fopen("graphics_custom.cfg", "r");
    if (f) fclose(f);
    if (f || mn_preset_now() == MN_NPRESET) n.push_back(mn_s("Custom", "Personalizado"));
    return mn_val("Graphics preset", "Preajuste gráfico", [] { return mn_preset_now(); }, [](int v) { mn_preset_set(v); }, std::move(n), true);
}
static MnRow mn_act(const char* en, const char* es, std::function<void()> act, bool on = true) {
    MnRow r; r.kind = MK_ACTION; r.en = en; r.es = es; r.act = act; r.on = on;
    return r;
}
static void mn_close();
static void mn_edit_begin();
static int mn_nsubs() { return mn_tab == MN_TAB_GFX || mn_tab == MN_TAB_CTL ? 5 : mn_tab == MN_TAB_GAME ? 3 : 0; }
static const MnTab& mn_subname(int i) { return mn_tab == MN_TAB_GAME ? MN_GSUBS[i] : mn_tab == MN_TAB_CTL ? MN_CSUBS[i] : MN_SUBS[i]; }

// ---- key and button bindings (controls.cfg), as the PC menu's Controls pages (ui/overlay.h): one page per section, for
// the controller or for the keyboard and mouse. A row tapped (or Accept) waits for the button that replaces its binding;
// "+" (or Right) adds one more, "-" (or Left) removes the last. 5 s without a press, a tap or Esc cancel
static void mn_input_poll();   // window_sdl.inc: copies the devices (the game's input step does not run while the menu is open)
static int mn_cdev = -1;       // device edited: 0 keyboard and mouse, 1 controller (-1: the controller when one is connected)
static bool mn_pad() { if (mn_cdev < 0) mn_cdev = xi_present ? 1 : 0; return mn_cdev == 1; }
static std::string mn_u8(const wchar_t* w) {
    std::string o;
    for (; *w; w++) {
        uint32_t c = (uint32_t)*w;
        if (c < 0x80) o += (char)c;
        else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
        else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    }
    return o;
}
static std::string mn_code(uint32_t c) { wchar_t b[64]; code_name(c, b, 64, true); return mn_u8(b); }
static const OvActTxt* mn_acttxt(int a) {
    for (const OvActTxt& t : OV_ACTS) if (!strcmp(t.id, ACT[a].id)) return &t;
    return nullptr;
}
static bool mn_editable(int a, bool pad) { return pad ? pad_editable(a) : kb_editable(a); }
// what a row shows (the PC menu's ov_seq, as text): 1 its own bindings, 0 made of other actions' (not edited here),
// -1 nothing on this device (no row)
static int mn_seq(int a, bool pad, std::string& s) {
    const Action& A = ACT[a];
    s.clear();
    auto first = [&](int b) { const uint32_t* l = binds_of(b, pad); for (int k = 0; k < N_BINDS; k++) if (l[k]) return mn_code(l[k]); return std::string(mn_s("(none)", "(nada)")); };
    if (pad && a >= A_S_SK1 && a <= A_S_DETR) {   // the controller's special moves are combinations of the battle buttons
        int m = a <= A_S_DEX ? A_B_GUARD : a <= A_S_AT3 ? A_B_BLAST : a <= A_S_FU3 ? A_B_FUSION : -1;
        if (m >= 0) { s = first(A_B_CHARGE); if (A.dir) s += " + " + mn_code(C_PAD(P_RSU + A.dir - 1)); s += " + " + first(m); }
        else { s = first(A_B_TRANSF); if (A.dir) s += " + " + mn_code(C_PAD(P_LSU + A.dir - 1)); }
        return 0;
    }
    if (pad && a == A_B_GRAB) { s = first(A_B_DASH) + " x2"; return 0; }
    int kind = pad ? A.k_pad : A.k_kb, from = pad ? A.from_pad : A.from_kb, mod = pad ? A.mod_pad : A.mod_kb;
    if (kind == K_NONE && from < 0) return -1;
    if (from >= 0) { s = first(from); if (kind == K_DOUBLE) s += " x2"; return 0; }
    if (mod >= 0) s = first(mod) + " + ";
    const uint32_t* l = binds_of(a, pad);
    bool any = false;
    for (int k = 0; k < N_BINDS; k++) {
        if (!l[k]) continue;
        if (any) s += " / ";
        s += mn_code(l[k]);
        any = true;
    }
    if (!any) s += mn_s("(none)", "(nada)");
    return 1;
}
static MnRow mn_bindrow(int a, bool pad) {
    MnRow r; r.kind = MK_BIND; r.action = a; r.en = ACT[a].id; r.es = ACT[a].id;
    if (const OvActTxt* t = mn_acttxt(a)) { r.en = t->en; r.es = t->es; }
    r.on = mn_editable(a, pad);
    return r;
}

static int mn_cap = -1;                  // action waiting for its button
static bool mn_cap_pad = false, mn_cap_add = false;
static unsigned mn_cap_until = 0;
static std::vector<uint32_t> mn_cap_cand;
static std::vector<float> mn_cap_base;
static void mn_cfg_done(int a, bool pad) {   // as the PC menu's ov_cfg_done
    static const int KEEP[6] = {A_M_UP, A_M_DOWN, A_M_LEFT, A_M_RIGHT, A_M_ACCEPT, A_M_BACK};   // the menus can always be navigated
    for (int b : KEEP) {
        uint32_t* l = pad ? cfg.pad[b] : cfg.kb[b];
        bool any = false;
        for (int k = 0; k < N_BINDS; k++) if (l[k]) any = true;
        if (!any) { memcpy(l, pad ? ACT[b].pad_def : ACT[b].kb_def, sizeof(uint32_t) * N_BINDS); printf("ajustes: control %s sin asignar, vuelve al predeterminado\n", ACT[b].id); }
    }
    cfg_save();
    if (a >= 0) {
        const uint32_t* l = pad ? cfg.pad[a] : cfg.kb[a];
        printf("ajustes: control %s (%s):", ACT[a].id, pad ? "mando" : "teclado");
        for (int k = 0; k < N_BINDS; k++) if (l[k]) printf(" %08X", l[k]);
        printf("\n");
    }
}
static void mn_cap_cancel() { if (mn_cap >= 0) printf("ajustes: asignacion de %s cancelada\n", ACT[mn_cap].id); mn_cap = -1; }
static void mn_cap_assign(uint32_t c) {
    if (mn_cap < 0) return;
    uint32_t* l = mn_cap_pad ? cfg.pad[mn_cap] : cfg.kb[mn_cap];
    if (!mn_cap_add) memset(l, 0, sizeof(uint32_t) * N_BINDS);
    bool dup = false;
    for (int k = 0; k < N_BINDS; k++) if (l[k] == c) dup = true;
    if (!dup) {
        int k = 0;
        while (k < N_BINDS && l[k]) k++;
        if (k == N_BINDS) { memmove(l, l + 1, sizeof(uint32_t) * (N_BINDS - 1)); k = N_BINDS - 1; }
        l[k] = c;
    }
    int a = mn_cap;
    mn_cap = -1;
    mn_cfg_done(a, mn_cap_pad);
}
static bool mn_cap_key_ok(int v) {   // keys that can be bound (the PC menu's list: Esc cancels, F1 opens this menu)
    return !(v == VK_SHIFT || v == VK_CONTROL || v == VK_MENU || v == VK_ESCAPE || v == VK_DELETE || (v >= VK_F1 && v <= VK_F1 + 23) ||
             v == VK_LBUTTON || v == VK_RBUTTON || v == VK_MBUTTON || v == VK_XBUTTON1 || v == VK_XBUTTON2 || v == 0x5B || v == 0x5C);
}
static void mn_cap_start(int a, bool add) {
    bool pad = mn_pad();
    if (!mn_editable(a, pad)) return;
    mn_cap_cand.clear();
    if (!pad) {
        for (int v = 0x08; v < 0xFF; v++) if (mn_cap_key_ok(v)) mn_cap_cand.push_back(C_KEY(v));
        for (int v = 1; v <= 5; v++) mn_cap_cand.push_back(C_MOUSE(v));   // the wheel (6, 7) comes as an event
    } else for (int v = 0; v < N_PADCODES; v++) mn_cap_cand.push_back(C_PAD(v));
    mn_input_poll();
    pad_update_locked(true);
    mn_cap_base.resize(mn_cap_cand.size());
    for (size_t i = 0; i < mn_cap_cand.size(); i++) mn_cap_base[i] = code_strength(mn_cap_cand[i], true, true);   // held now: only after a release
    mn_cap = a; mn_cap_pad = pad; mn_cap_add = add;
    mn_cap_until = mn_ms() + 5000;
    printf("ajustes: esperando %s para %s\n", pad ? "un boton del mando" : "una tecla", ACT[a].id);
}
// every frame of the menu: sticks, triggers and mouse buttons (keys and controller buttons also come as events, below)
static void mn_cap_step() {
    if (mn_cap < 0) return;
    if (mn_ms() > mn_cap_until) { mn_cap_cancel(); return; }
    mn_input_poll();
    pad_update_locked(true);
    for (size_t i = 0; i < mn_cap_cand.size(); i++) {
        float v = code_strength(mn_cap_cand[i], true, true);
        if (v >= 0.6f && mn_cap_base[i] < 0.3f) { mn_cap_assign(mn_cap_cand[i]); return; }
        if (v < mn_cap_base[i]) mn_cap_base[i] = v;
    }
}
static void mn_unbind(int a) {
    bool pad = mn_pad();
    if (!mn_editable(a, pad)) return;
    uint32_t* l = pad ? cfg.pad[a] : cfg.kb[a];
    for (int k = N_BINDS - 1; k >= 0; k--) if (l[k]) { l[k] = 0; break; }
    mn_cfg_done(a, pad);
}
static void mn_bind_page(std::vector<MnRow>& r, int sub) {
    static const int TABS[4] = {TAB_BATTLE, TAB_SPECIAL, TAB_MENU, TAB_STORY};
    int tab = TABS[std::max(0, std::min(3, sub - 1))];
    bool pad = mn_pad();
    r.push_back(mn_val("Bindings of", "Asignaciones de", [] { return mn_pad() ? 0 : 1; }, [](int v) { mn_cdev = v == 0 ? 1 : 0; },
                       mn_names({{pad_family == 2 ? "Controller (PlayStation)" : pad_family == 3 ? "Controller (generic)" : "Controller (Xbox)",
                                  pad_family == 2 ? "Mando (PlayStation)" : pad_family == 3 ? "Mando (genérico)" : "Mando (Xbox)"},
                                 {"Keyboard and mouse", "Teclado y ratón"}})));
    std::string t;
    for (int a = 0; a < N_ACTIONS; a++) {
        if (ACT[a].tab != tab || a == A_B_RISEF || a == A_B_FALLF || a == A_M_ACCSTART) continue;
        if (mn_seq(a, pad, t) < 0) continue;   // nothing for this device
        r.push_back(mn_bindrow(a, pad));
    }
    r.push_back(mn_act("Restore defaults", "Restaurar predeterminados", [tab] {
        bool pd = mn_pad();
        for (int a = 0; a < N_ACTIONS; a++) if (ACT[a].tab == tab) memcpy(pd ? cfg.pad[a] : cfg.kb[a], pd ? ACT[a].pad_def : ACT[a].kb_def, sizeof(uint32_t) * N_BINDS);
        printf("ajustes: controles predeterminados (seccion %d, %s)\n", tab, pd ? "mando" : "teclado");
        mn_cfg_done(-1, pd);
    }));
}

int psp_cr_pak();   // Character Reference mod installed (hooks/char_ref.inc)
static std::vector<MnRow> mn_page() {
    if (!gw_loaded) { gw_read(); gw_start = gw_v; gw_loaded = true; }
    std::vector<MnRow> r;
    GwValues& g = gw_v;
    auto lv = [](std::initializer_list<std::pair<const char*, const char*>> l) { return mn_names(l); };
    auto OFF = []() { return mn_onoff(); };
    if (mn_tab == 0) {
        r.push_back(mn_act("Resume", "Volver al juego", [] { mn_close(); }));
#ifdef TTT_CURL
        r.push_back(mn_act("Mod library", "Biblioteca de mods", [] { lib_open(); }));
#endif
        r.push_back(mn_val("Language", "Idioma", [] { return language == 3 ? 1 : 0; }, [](int v) { language = v ? 3 : 1; settings_save(); }, {"English", "Español"}, true));
        r.push_back(mn_gw("Skip intro credits", "Saltar créditos iniciales", &g.skipcr, OFF()));
        r.push_back(mn_act("Quit game", "Cerrar el juego", [] { mn_confirm = 1; mn_yes = 0; }));
    } else if (mn_tab == MN_TAB_SND) {
        r.push_back(mn_val("Sound", "Sonido", [] { return snd_3d < 0 ? 0 : snd_3d > 2 ? 2 : snd_3d; }, [](int v) { snd_3d = v; settings_save(); },
                           lv({{"Original stereo", "Estéreo original"}, {"3D stereo", "Estéreo 3D"}, {"Wide 3D stereo", "Estéreo 3D amplio"}})));
        r.push_back(mn_gw("Underwater sound", "Sonido bajo el agua", &g.sndw, OFF()));
        if (psp_cr_pak() >= 0) r.push_back(mn_gw("Voice on character select", "Voz al elegir personaje", &g.selv, OFF()));
    } else if (mn_tab == MN_TAB_CTL && mn_sub > 0) {
        mn_bind_page(r, mn_sub);
    } else if (mn_tab == MN_TAB_CTL) {
        r.push_back(mn_head("On-screen controls", "Controles en pantalla"));
        r.push_back(mn_val("Show controls", "Mostrar controles", [] { return tcfg.show == 1 ? 1 : tcfg.show == 0 ? 2 : 0; },
                           [](int v) { tcfg.show = v == 1 ? 1 : v == 2 ? 0 : 2; tcfg_save(); }, lv({{"When touched", "Al tocar la pantalla"}, {"Always", "Siempre"}, {"Never", "Nunca"}})));
        r.push_back(mn_val("Control size", "Tamaño de los controles", [] { return std::max(0, std::min(6, (int)lroundf((tcfg.scale - 0.7f) / 0.1f))); },
                           [](int v) { tcfg.scale = 0.7f + v * 0.1f; tcfg_save(); touch_layout.clear(); }, {"70 %", "80 %", "90 %", "100 %", "110 %", "120 %", "130 %"}));
        r.push_back(mn_val("Opacity", "Opacidad", [] { return std::max(0, std::min(4, (int)lroundf((tcfg.alpha - 0.4f) / 0.3f))); },
                           [](int v) { tcfg.alpha = 0.4f + v * 0.3f; tcfg_save(); }, {"40 %", "70 %", "100 %", "130 %", "160 %"}));
        r.push_back(mn_val("Floating stick", "Stick flotante", [] { return tcfg.floating; }, [](int v) { tcfg.floating = v; tcfg_save(); }, OFF()));
        r.push_back(mn_val("Tap vibration", "Vibración al pulsar", [] { return tcfg.vibrate; }, [](int v) { tcfg.vibrate = v; tcfg_save(); }, OFF()));
        r.push_back(mn_act("Move controls...", "Mover controles...", [] { mn_edit_begin(); }));
        r.push_back(mn_act("Reset positions", "Restablecer posiciones", [] { memset(tcfg.off, 0, sizeof(tcfg.off)); tcfg_save(); touch_layout.clear(); }));
        r.push_back(mn_head("Controller", "Mando"));
        r.push_back(mn_val("Rumble intensity", "Intensidad de la vibración", [] { return std::min(4, (cfg.rumble + 12) / 25); },
                           [](int v) { cfg.rumble = v * 25; rumble_pct = cfg.rumble; cfg_save(); }, lv({{"Off", "No"}, {"25 %", "25 %"}, {"50 %", "50 %"}, {"75 %", "75 %"}, {"100 %", "100 %"}})));
        r.push_back(mn_act("Test rumble", "Probar vibración", [] { psp_window_rumble(1.0f, 1.0f, 300); }, cfg.rumble > 0));
    } else if (mn_tab == MN_TAB_GAME && mn_sub == 0) {   // Game tab: as the PC menu's ov_game_page
        r.push_back(mn_head("Battle", "Combate"));
        r.push_back(mn_gw("Mid-air floating", "Flotar en el aire", &g.floating, OFF()));
        r.push_back(mn_gw("Transform wait", "Espera de transformación", &g.trwait, lv({{"Off", "No"}, {"Until loaded", "Hasta cargar"}, {"Loaded + 1 s", "Cargado + 1 s"}, {"Loaded + 2 s", "Cargado + 2 s"}, {"Loaded + 3 s", "Cargado + 3 s"}})));
        r.push_back(mn_gw("Quick blast recovery (fix)", "Recuperación rápida de ráfaga (fix)", &g.blastend, OFF()));
        r.push_back(mn_gw("Aerial clash", "Choque aéreo", &g.aclash, OFF()));
        r.push_back(mn_gw("Kaio-ken by levels", "Kaio-ken por niveles", &g.kaioken, OFF()));
        r.push_back(mn_gw("Real body change", "Cambio de cuerpos real", &g.bodych, OFF()));
        r.push_back(mn_gw("Two-phase charge (SZ)", "Carga en dos fases (SZ)", &g.chg2, OFF()));
        r.push_back(mn_head("SZ mechanics", "Mecánicas SZ"));
        r.push_back(mn_gw("Revenge Counter", "Revenge Counter", &g.szrev, OFF()));
        r.push_back(mn_gw("Super Perception", "Super Perception", &g.szper, OFF()));
        r.push_back(mn_gw("Smash reflect", "Devolver con golpetazo", &g.szsmash, OFF()));
        r.push_back(mn_gw("Power Impact", "Power Impact", &g.szpow, OFF()));
        r.push_back(mn_head("Camera", "Cámara"));
        r.push_back(mn_gw("BT3 camera", "Cámara BT3", &g.bt3cam, OFF()));
        r.push_back(mn_gw("Original close-cam silhouette", "Silueta original en cámara cercana", &g.camsil, OFF()));
    } else if (mn_tab == MN_TAB_GAME && mn_sub == 1) {
        std::vector<std::string> bars;
        static const char* BAR_ES[4] = {"Original", "Original (completa)", "BT3", "Sparking Zero"};
        for (int i = 0; i < gw_bars_n; i++) bars.push_back(mn_es() ? BAR_ES[gw_bars_v[i]] : (gw_bars_v[i] == 1 ? "Original (Full)" : BAR_ES[gw_bars_v[i]]));
        r.push_back(mn_head("Battle interface", "Interfaz de combate"));
        r.push_back(mn_gw("Battle HUD", "HUD de combate", &g.hud, OFF()));
        r.push_back(mn_val("Life bars", "Barras de vida", [] { return gw_bars_sel(); }, [](int v) { if (v >= 0 && v < gw_bars_n) gw_v.bars = gw_bars_v[v]; gw_save(); }, bars));
        r.push_back(mn_gw("Life bar names", "Nombres en las barras", &g.names, OFF()));
        r.push_back(mn_gw("Bars behind fighters", "Barras detrás de los luchadores", &g.barsback, OFF()));
        r.push_back(mn_gw("Technique list (SZ)", "Lista de técnicas (SZ)", &g.charge, OFF()));
        r.push_back(mn_gw("Transformation wheel (SZ)", "Rueda de transformación (SZ)", &g.trwheel, OFF()));
    } else if (mn_tab == MN_TAB_GAME) {
        r.push_back(mn_head("Select screens", "Pantallas de selección"));
        r.push_back(mn_gw("Character select style", "Estilo de la selección de personajes", &g.selstyle, lv({{"Original", "Original"}, {"BT3", "BT3"}, {"Sparking", "Sparking"}})));
        r.push_back(mn_gw("3D model in select", "Modelo 3D en la selección", &g.sel3d, OFF(), true));
        if (g.sel3d) r.push_back(mn_gw("3D view entrance", "Entrada en la vista 3D", &g.selentry, lv({{"Fall", "Caída"}, {"Teleport", "Teletransporte"}})));
        r.push_back(mn_gw("3D map in select", "Mapa 3D en la selección", &g.map3d, OFF()));
        r.push_back(mn_gw("Names as text", "Nombres como texto", &g.textn, OFF()));
    } else if (mn_sub == 0) {
        std::vector<std::string> scales = {mn_s("Auto", "Auto")};
        for (int i = 1; i <= 4; i++) scales.push_back("x" + std::to_string(i) + " (" + std::to_string(480 * i) + " x " + std::to_string(272 * i) + ")");
        r.push_back(mn_head("Quick setup", "Ajuste rápido"));
        r.push_back(mn_preset_row());
        r.push_back(mn_head("Screen", "Pantalla"));
        r.push_back(mn_val("Image fit", "Ajuste de imagen", [] { return modo_vista(); }, [](int v) { vista_var = v; touch_layout.clear(); settings_save(); },
                           lv({{"Black bars", "Bandas negras"}, {"Stretch", "Estirar"}, {"Widen 3D view", "Ampliar vista 3D"}})));
        r.push_back(mn_val("Widest image", "Imagen más ancha", [] { return tcfg.aspect <= 0 ? 2 : tcfg.aspect > 1.9f ? 1 : 0; },
                           [](int v) { tcfg.aspect = v == 0 ? 16.0f / 9.0f : v == 1 ? 2.0f : 0.0f; tcfg_save(); touch_layout.clear(); },
                           lv({{"16:9", "16:9"}, {"2:1", "2:1"}, {"Whole screen", "Toda la pantalla"}}), false, modo_vista() == 2));
        r.push_back(mn_head("Image", "Imagen"));
        if (g.scale > 4) scales.push_back("x" + std::to_string(g.scale));
        r.push_back(mn_val("Internal resolution", "Resolución interna", [] { return gw_v.scale > 4 ? 5 : gw_v.scale; }, [](int v) { gw_v.scale = v > 4 ? gw_start.scale : v; gw_save(); }, scales, true));
        r.push_back(mn_gw("Antialiasing", "Antialiasing", &g.msaa, lv({{"Off", "No"}, {"FXAA", "FXAA"}, {"MSAA 2x", "MSAA 2x"}, {"MSAA 4x", "MSAA 4x"}, {"MSAA 8x", "MSAA 8x"}, {"MSAA 4x + FXAA", "MSAA 4x + FXAA"}}), true, g.gpu != 0));
        r.push_back(mn_gw("Texture filter", "Filtro de texturas", &g.texf, lv({{"Original", "Original"}, {"xBR 2x", "xBR 2x"}, {"xBR 4x", "xBR 4x"}}), true, g.gpu != 0));
        r.push_back(mn_val("Screen filter", "Filtro de pantalla", [] { return gw_v.filter; }, [](int v) { gw_v.filter = v; filtro_var = v; gw_save(); },
                           lv({{"Sharp pixels", "Píxeles nítidos"}, {"Smooth", "Suave"}, {"High quality", "Alta calidad"}})));
        r.push_back(mn_val("Sharpness", "Nitidez", [] { return gw_v.sharpness; }, [](int v) { gw_v.sharpness = v; nitidez_var = GW_SHARP[v]; gw_save(); },
                           lv({{"Off", "No"}, {"Low", "Baja"}, {"Medium", "Media"}, {"High", "Alta"}, {"Maximum", "Máxima"}})));
    } else if (mn_sub == 1) {
        auto lvl = lv({{"Very low", "Muy baja"}, {"Low", "Baja"}, {"Medium", "Media"}, {"High", "Alta"}, {"Very high", "Muy alta"}});
        r.push_back(mn_head("Light", "Luz"));
        r.push_back(mn_gw("Bloom", "Resplandor", &g.bloom, lv({{"Off", "No"}, {"Classic", "Clásico"}, {"Soft", "Suave"}})));
        r.push_back(mn_gw("Effects light", "Luz de los efectos", &g.vfxmap, lvl, false, g.bloom != 0));
        r.push_back(mn_gw("VFX light on Cel BT3", "Luz de VFX en Cel BT3", &g.bt3fx, OFF()));
        r.push_back(mn_gw("Storm flashes", "Destellos de tormenta", &g.bolts, OFF()));
        r.push_back(mn_head("Map effects", "Efectos de mapa"));
        r.push_back(mn_gw("Storm", "Tormenta", &g.storm, OFF()));
        r.push_back(mn_gw("Bubbles", "Burbujas", &g.bubbles, OFF()));
        r.push_back(mn_gw("Heat haze", "Calima", &g.haze, OFF()));
        r.push_back(mn_head("Scene", "Escena"));
        r.push_back(mn_gw("Atmosphere", "Atmósfera", &g.atm, lv({{"Off", "No"}, {"BT3", "BT3"}, {"Enhanced", "Mejorada"}})));
        r.push_back(mn_gw("Sun glare", "Reflejo del sol", &g.sun, lv({{"Off", "No"}, {"BT3", "BT3"}, {"Full", "Completo"}})));
        r.push_back(mn_gw("Motion blur", "Desenfoque de movimiento", &g.mblur, lv({{"Off", "No"}, {"Low", "Bajo"}, {"Medium", "Medio"}, {"High", "Alto"}})));
        r.push_back(mn_val("Water effects", "Efectos de agua", [] { int w = gw_v.water; return w == 3 ? 3 : w == 2 ? 1 : w == 1 ? 2 : 0; }, [](int v) { gw_v.water = GW_WATER_V[std::min(v, 3)]; gw_save(); },
                           lv({{"Off", "No"}, {"BT3", "BT3"}, {"Full", "Completo"}, {"Enhanced", "Mejorado"}})));
        r.push_back(mn_gw("Rain", "Lluvia", &g.rain, lv({{"BT3", "BT3"}, {"Enhanced", "Mejorada"}})));
        r.push_back(mn_gw("Wet surfaces", "Superficies mojadas", &g.wet, OFF()));
        r.push_back(mn_gw("Impact effects", "Efectos de impacto", &g.impact, lv({{"Off", "No"}, {"Shake", "Temblor"}, {"Lines + shake", "Líneas + temblor"}, {"Flash frames + shake", "Destellos + temblor"}})));
        r.push_back(mn_head("Animation effects", "Efectos de animación"));
        r.push_back(mn_gw("Impact frame", "Cuadro de impacto", &g.afximp, OFF()));
        r.push_back(mn_gw("Aura outline", "Contorno de aura", &g.afxol, OFF()));
        r.push_back(mn_gw("Afterimage trail", "Estela de imágenes", &g.afxtr, OFF()));
        r.push_back(mn_gw("Metallic body", "Cuerpo metálico", &g.afxmt, OFF()));
    } else if (mn_sub == 2) {
        r.push_back(mn_head("Shading", "Sombreado"));
        r.push_back(mn_gw("Cel shading", "Cel shading", &g.cel, lv({{"Off", "No"}, {"Cel shading", "Cel shading"}, {"Cel BT3", "Cel BT3"}, {"Mixed", "Mixto"}, {"Mixed BT3", "Mixto BT3"}})));
        r.push_back(mn_gw("Cel smoothing", "Suavizado del cel", &g.smooth, lv({{"Off", "No"}, {"Low", "Bajo"}, {"Medium", "Medio"}, {"High", "Alto"}, {"Maximum", "Máximo"}}), false, g.cel != 0));
        r.push_back(mn_gw("BT3 glow", "Brillo BT3", &g.celglow, OFF()));
        r.push_back(mn_gw("Soft shadows", "Sombras suaves", &g.soft, OFF()));
        r.push_back(mn_gw("Outline", "Contorno", &g.outline, lv({{"No outline", "Sin contorno"}, {"Thin", "Fino"}, {"Normal", "Normal"}, {"Thick", "Grueso"}}), true));
        r.push_back(mn_gw("Outline style", "Estilo del contorno", &g.olmode, lv({{"Original", "Original"}, {"Absolute", "Absoluto"}}), false, g.outline != 0));
        r.push_back(mn_head("Model", "Modelo"));
        r.push_back(mn_gw("Distance quality", "Calidad a distancia", &g.lod, OFF(), true));
        r.push_back(mn_gw("Colors from files", "Colores desde archivos", &g.dyncol, OFF(), true));
        r.push_back(mn_gw("Partner glow", "Brillo del compañero", &g.glow, OFF()));
        r.push_back(mn_head("Faces", "Caras"));
        r.push_back(mn_gw("Lip sync", "Sincronía labial", &g.lip, OFF()));
        r.push_back(mn_gw("Blinking", "Parpadeo", &g.blink, OFF()));
    } else if (mn_sub == 3) {
        r.push_back(mn_head("Generated renders", "Renders generados"));
        r.push_back(mn_gw("Renders from 3D", "Renders desde el 3D", &g.genr, OFF()));
        r.push_back(mn_gw("Quality", "Calidad", &g.genq, lv({{"Original", "Original"}, {"x2", "x2"}, {"x4", "x4"}}), false, g.genr != 0 || g.genm != 0));
        r.push_back(mn_gw("Map renders from 3D", "Renders de mapas desde el 3D", &g.genm, OFF()));
    } else {
        r.push_back(mn_head("Performance", "Rendimiento"));
        r.push_back(mn_gw("GPU rendering", "Dibujo por GPU", &g.gpu, OFF(), true));
        r.push_back(mn_gw("Graphics API", "API gráfica", &g.vk, lv({{"OpenGL", "OpenGL"}, {"Vulkan", "Vulkan"}}), true));
        r.push_back(mn_gw("Frame rate", "Cuadros por segundo", &g.fps, lv({{"30 (original)", "30 (original)"}, {"60 (experimental)", "60 (experimental)"}}), true));
        r.push_back(mn_gw("Smooth motion", "Movimiento suave", &g.smotion, lv({{"Off", "No"}, {"On", "Sí"}, {"On (low latency)", "Sí (baja latencia)"}})));
        r.push_back(mn_gw("FPS counter", "Contador de FPS", &g.fpsc, lv({{"Off", "No"}, {"Top left", "Arriba izquierda"}, {"Top right", "Arriba derecha"}, {"Bottom left", "Abajo izquierda"}, {"Bottom right", "Abajo derecha"}})));
    }
    return r;
}

// short description of each row (key = the row's English name)
struct MnDesc { const char* key; const char* en; const char* es; };
static const MnDesc MN_DESC[] = {
    {"Resume", "Closes this menu and returns to the game.", "Cierra este menú y vuelve al juego."},
    {"Language", "Language of the game texts and of this menu. The game texts change after restarting.", "Idioma de los textos del juego y de este menú. Los del juego cambian al reiniciar."},
    {"Skip intro credits", "Skips the logos and credits shown when the game starts.", "Omite los logos y créditos que aparecen al iniciar el juego."},
    {"Quit game", "Closes the game.", "Cierra el juego."},
    {"Show controls", "When the on-screen buttons are shown: after the first touch, always or never (with a controller).", "Cuándo se ven los botones en pantalla: tras el primer toque, siempre o nunca (con mando)."},
    {"Control size", "Size of the on-screen buttons.", "Tamaño de los botones en pantalla."},
    {"Opacity", "How visible the on-screen buttons are.", "Qué tan visibles son los botones en pantalla."},
    {"Floating stick", "The stick centres where the thumb lands. Off: it stays in its place.", "El stick se centra donde apoyas el pulgar. Desactivado: se queda en su sitio."},
    {"Tap vibration", "A short vibration on every press of an on-screen button.", "Una vibración corta al pulsar cada botón en pantalla."},
    {"Move controls...", "Drag the on-screen controls to where they suit your hands, and add or remove the PD switch button.", "Arrastra los controles a tu gusto y añade o quita el botón de cambio de las batallas PD."},
    {"Reset positions", "Puts every on-screen control back in its original place.", "Devuelve cada control en pantalla a su lugar original."},
    {"Image fit", "How the image fills the screen: black bars keep the original shape, stretch fills it and widen shows more of the 3D scene.", "Cómo llena la imagen la pantalla: bandas negras conserva la forma original, estirar la llena y ampliar muestra más de la escena 3D."},
    {"Widest image", "How wide the widened view gets. Past 16:9 some menus show empty corners.", "Hasta dónde se ensancha la vista ampliada. Más allá de 16:9 algunos menús muestran esquinas vacías."},
    {"Graphics preset", "Sets the whole look at once: as on the PSP, sharper with more effects, or in the style of BT3. Only changes the Graphics options; Custom brings your own setup back.", "Cambia todo el aspecto de una vez: como en PSP, más nítido y con efectos, o al estilo BT3. Solo cambia las opciones de Gráficos; Personalizado recupera tu configuración."},
    {"Internal resolution", "Resolution the game is drawn at. Higher is sharper but needs a stronger graphics chip.", "Resolución a la que se dibuja el juego. Más alta se ve más nítida pero exige más a la gráfica."},
    {"Antialiasing", "Smooths jagged edges. MSAA is cleaner, FXAA is lighter. Needs GPU rendering.", "Suaviza los bordes dentados. MSAA es más limpio, FXAA es más ligero. Requiere dibujo por GPU."},
    {"Texture filter", "Scales the textures with xBR so they look smoother. Needs GPU rendering.", "Escala las texturas con xBR para que se vean más suaves. Requiere dibujo por GPU."},
    {"Screen filter", "How the final image is scaled to the screen.", "Cómo se escala la imagen final a la pantalla."},
    {"Sharpness", "Adds sharpness to the final image.", "Agrega nitidez a la imagen final."},
    {"Bloom", "Glow around lights and bright effects.", "Resplandor alrededor de las luces y los efectos brillantes."},
    {"Effects light", "How much the effects light up the map and the fighters. Needs Bloom.", "Cuánto iluminan los efectos al mapa y a los luchadores. Requiere Resplandor."},
    {"VFX light on Cel BT3", "The effects also light the fighters when Cel BT3 is in use.", "Los efectos también iluminan a los luchadores cuando se usa Cel BT3."},
    {"Storm flashes", "Lightning flashes light up the scene on stormy maps.", "Los relámpagos iluminan la escena en los mapas con tormenta."},
    {"Storm", "Storm clouds and lightning on the maps that have them.", "Nubes de tormenta y relámpagos en los mapas que los tienen."},
    {"Bubbles", "Bubbles under the water like in BT3.", "Burbujas bajo el agua como en BT3."},
    {"Heat haze", "Heat distortion on hot maps.", "Distorsión por calor en los mapas calurosos."},
    {"Atmosphere", "Distance fog and sky colour like in BT3. Enhanced adds more depth.", "Niebla a distancia y color del cielo como en BT3. Mejorada agrega más profundidad."},
    {"Sun glare", "Glare when the camera looks at the sun.", "Reflejo cuando la cámara mira hacia el sol."},
    {"Motion blur", "Blur during fast camera movements.", "Desenfoque durante los movimientos rápidos de la cámara."},
    {"Water effects", "Reflections and waves on the water.", "Reflejos y olas en el agua."},
    {"Rain", "Style of the rain on rainy maps.", "Estilo de la lluvia en los mapas lluviosos."},
    {"Wet surfaces", "Floors and models look wet when it rains.", "El suelo y los modelos se ven mojados cuando llueve."},
    {"Impact effects", "Screen shake, lines or flashes on strong hits.", "Temblor de pantalla, líneas o destellos en los golpes fuertes."},
    {"Cel shading", "Anime style shading on the fighters. Mixed combines it with the original lighting.", "Sombreado estilo anime en los luchadores. Mixto lo combina con la iluminación original."},
    {"Cel smoothing", "Softens the edge between light and shadow of the cel shading.", "Suaviza el borde entre luz y sombra del cel shading."},
    {"BT3 glow", "Glow of Cel BT3 on the bright parts of the fighters.", "Brillo de Cel BT3 en las partes luminosas de los luchadores."},
    {"Soft shadows", "Shadows with soft edges instead of hard ones.", "Sombras con bordes suaves en lugar de duros."},
    {"Outline", "Black outline around the fighters and its thickness.", "Contorno negro alrededor de los luchadores y su grosor."},
    {"Outline style", "Original changes with the distance, absolute keeps the same thickness.", "Original cambia con la distancia, absoluto mantiene el mismo grosor."},
    {"Distance quality", "Keeps the full detail models when the fighters are far away.", "Mantiene los modelos con todo su detalle cuando los luchadores están lejos."},
    {"Colors from files", "The number of colors in the menu comes straight from the colors in the files, mods included.", "La cantidad de colores en el menú se define por la cantidad de colores en los archivos, mods incluidos."},
    {"Partner glow", "Original pulsing glow on the partner of your team.", "Brillo pulsante original sobre el compañero de tu equipo."},
    {"Lip sync", "Moves the mouth of the fighters with their voice.", "Mueve la boca de los luchadores con su voz."},
    {"Blinking", "The fighters blink from time to time.", "Los luchadores parpadean de vez en cuando."},
    {"Battle HUD", "Shows the life bars and the rest of the battle interface.", "Muestra las barras de vida y el resto de la interfaz de combate."},
    {"Life bars", "Style of the life bars.", "Estilo de las barras de vida."},
    {"Life bar names", "Shows the name of each fighter or player on the bars.", "Muestra el nombre de cada luchador o jugador en las barras."},
    {"Bars behind fighters", "Draws the life bars behind the fighters.", "Dibuja las barras de vida detrás de los luchadores."},
    {"Technique list (SZ)", "List of the techniques, based on Sparking Zero.", "Lista de técnicas, basada en Sparking Zero."},
    {"Transformation wheel (SZ)", "Wheel to choose transformations and fusions, based on Sparking Zero.", "Rueda para elegir transformaciones y fusiones, basada en Sparking Zero."},
    {"BT3 camera", "Battle camera that behaves like the one of BT3. Experimental.", "Cámara de combate que se comporta como la de BT3. Experimental."},
    {"Original close-cam silhouette", "Original flat silhouette when the camera gets inside a fighter.", "Silueta plana original cuando la cámara entra en un luchador."},
    {"Mid-air floating", "The fighters float softly while they stay still in the air.", "Los luchadores flotan suavemente mientras están quietos en el aire."},
    {"Transform wait", "Wait time of the transformation loop.", "Tiempo de espera del loop de transformación."},
    {"Quick blast recovery (fix)", "Recover quickly after a blast attack. Fixes an error of the original game.", "Recuperarse rápido tras un ataque blast. Corrige un error del juego original."},
    {"Two-phase charge (SZ)", "Ki charge in two phases with its own effects, based on Sparking Zero. Experimental.", "Carga de ki en dos fases con sus propios efectos, basada en Sparking Zero. Experimental."},
    {"Voice on character select", "The character says one of its lines when you choose it (Character Reference mod).", "El personaje dice una de sus frases al elegirlo (mod Character Reference)."},
    {"Aerial clash", "Two fighters in Sparking mode colliding in a dash start BT3's aerial clash.", "Dos luchadores en modo Sparking que chocan en acometida inician el choque aéreo de BT3."},
    {"Real body change", "Ginyu's Body Change really swaps both fighters when he wins or ties the struggle.", "El Cambio de cuerpo de Ginyu intercambia de verdad a ambos luchadores si gana o empata el forcejeo."},
    {"Kaio-ken by levels", "Using Kaio-ken again raises it up to x20: stronger at every level, with a higher cost.", "Usar el Kaio-ken otra vez lo sube hasta x20: más fuerte en cada nivel, con un costo mayor."},
    {"Revenge Counter", "Transform button while taking a combo: counterattack for 2 energy. Always on online.", "Botón de transformar mientras recibes un combo: contraataque por 2 de energía. Siempre activo en línea."},
    {"Super Perception", "Hold Guard + Ki blast: dodges the next melee hit or sends a ki blast back, for 1 energy. Drains ki.", "Mantén Guardia + Ráfaga: esquiva el siguiente golpe o devuelve una ráfaga, por 1 de energía. Consume ki."},
    {"Smash reflect", "A charged smash attack sends back ki blasts that hit it from the front. Always on online.", "El golpetazo (golpe cargado) devuelve las ráfagas que le llegan de frente. Siempre activo en línea."},
    {"Power Impact", "Both fighters grabbing at once start a struggle; the winner lands a stunning blow. Always on online.", "Si los dos agarran a la vez, forcejean y el ganador da un golpe que aturde. Siempre activo en línea."},
    {"Impact frame", "Animations can turn the screen into a manga style frame or leave only the effects on black.", "Las animaciones pueden volver la pantalla un cuadro estilo manga o dejar solo los efectos sobre negro."},
    {"Aura outline", "Animations can surround the fighter with a soft colored outline.", "Las animaciones pueden rodear al luchador con un contorno suave de color."},
    {"Afterimage trail", "Animations can leave translucent copies of the fighter while moving.", "Las animaciones pueden dejar copias translúcidas del luchador al moverse."},
    {"Metallic body", "Animations can give the fighter a shiny metallic look.", "Las animaciones pueden dar al luchador un aspecto metálico brillante."},
    {"Character select style", "Layout of the select. BT3: both sides on one screen. Sparking: map first.", "Diseño de la selección. BT3: ambos lados en una sola pantalla. Sparking: primero el mapa."},
    {"3D view entrance", "How the fighter enters the 3D view of the select: falling from above or by teleport.", "Cómo entra el luchador en la vista 3D de la selección: cayendo desde arriba o por teletransporte."},
    {"Renders from 3D", "Creates the character pictures of the menus from their 3D models.", "Crea las imágenes de los personajes en los menús a partir de sus modelos 3D."},
    {"Quality", "Size of the generated pictures.", "Tamaño de las imágenes generadas."},
    {"Map renders from 3D", "Creates the map pictures of the menus from the 3D maps.", "Crea las imágenes de los mapas en los menús a partir de los mapas 3D."},
    {"3D model in select", "Shows the 3D model of the character in the character select.", "Muestra el modelo 3D del personaje en la selección de personajes."},
    {"3D map in select", "Shows the 3D map in the map select.", "Muestra el mapa 3D en la selección de mapa."},
    {"Names as text", "Draws the names in the select screens as text instead of pictures.", "Dibuja los nombres en las pantallas de selección como texto en lugar de imágenes."},
    {"GPU rendering", "Draws the game with the graphics chip. Needed by most effects.", "Dibuja el juego con la gráfica. La necesitan la mayoría de los efectos."},
    {"Graphics API", "Graphics API used to draw the game (OpenGL or Vulkan). Changing it requires a restart.", "API gráfica usada para dibujar el juego (OpenGL o Vulkan). Cambiarla requiere reiniciar."},
    {"Frame rate", "60 makes the game smoother. Experimental: some actions may still behave differently.", "60 hace el juego más fluido. Experimental: algunas acciones aún pueden comportarse distinto."},
    {"Smooth motion", "Interpolates the movement between frames. Low latency answers faster.", "Interpola el movimiento entre cuadros. Baja latencia responde más rápido."},
    {"FPS counter", "Shows the frames per second in a corner of the screen.", "Muestra los cuadros por segundo en una esquina de la pantalla."},
    {"Sound", "Original stereo or 3D stereo that places the sounds around you.", "Estéreo original o estéreo 3D que ubica los sonidos a tu alrededor."},
    {"Underwater sound", "Muffles the sound when the camera is under the water.", "Amortigua el sonido cuando la cámara está bajo el agua."},
    {"Bindings of", "Which bindings this page shows and changes: the controller's or the keyboard and mouse's.", "Qué asignaciones muestra y cambia esta página: las del mando o las del teclado y el ratón."},
    {"Rumble intensity", "Strength of the controller's vibration.", "Fuerza de la vibración del mando."},
    {"Test rumble", "Makes the controller vibrate with the chosen intensity.", "Hace vibrar el mando con la intensidad elegida."},
    {"Restore defaults", "Puts back the default bindings of this section for the device shown.", "Vuelve a las asignaciones predeterminadas de esta sección para el dispositivo mostrado."},
};
static const MnDesc* mn_desc(const char* en) {
    for (const MnDesc& d : MN_DESC) if (!strcmp(d.key, en)) return &d;
    return nullptr;
}

// ---- layout, in game pixels: a panel as wide as the screen allows (rows tall enough for a thumb)
struct MnLay { float px, py, pw, ph, ty, th, sy, sh, top, bot, lx, lw, dy, bx, bw; };
static const float MN_RH = 20, MN_RS = 22, MN_HS = 16, MN_TS = 0.8f, MN_DS = 0.6f;
static MnLay mn_lay() {
    MnLay L;
    L.pw = std::min(mn_vw - 12, 560.0f); L.px = (mn_vw - L.pw) * 0.5f;
    L.ph = std::min(mn_vh - 8, 264.0f); L.py = (mn_vh - L.ph) * 0.5f;
    L.ty = L.py + 26; L.th = 18;
    L.sy = L.ty + L.th + 3; L.sh = 16;
    L.top = mn_nsubs() ? L.sy + L.sh + 5 : L.ty + L.th + 6;
    L.dy = L.py + L.ph - 30;
    L.bot = L.dy - 5;
    L.lx = L.px + 10; L.lw = L.pw - 20 - 10;
    L.bw = 74; L.bx = L.px + L.pw - L.bw - 10;
    return L;
}
static void mn_tab_rect(const MnLay& L, int i, float* x, float* w) { float tw = (L.pw - 24 - (MN_NTABS - 1) * 3) / MN_NTABS; *x = L.px + 12 + i * (tw + 3); *w = tw; }
static void mn_sub_rect(const MnLay& L, int i, float* x, float* w) { float tw = (L.pw - 24) / std::max(1, mn_nsubs()); *x = L.px + 12 + i * tw; *w = tw; }
static float mn_layout(const std::vector<MnRow>& rows, std::vector<float>& ys) {
    float y = 0;
    ys.clear();
    for (const MnRow& r : rows) { if (r.kind == MK_HEAD && y > 0) y += 3; ys.push_back(y); y += r.kind == MK_HEAD ? MN_HS : MN_RS; }
    return y;
}
static int mn_first(const std::vector<MnRow>& rows) { for (size_t i = 0; i < rows.size(); i++) if (rows[i].kind != MK_HEAD) return (int)i; return -1; }
static void mn_tab_set(int t) { mn_subs_t[mn_tab] = mn_sub; mn_tab = (t + MN_NTABS) % MN_NTABS; mn_sub = mn_subs_t[mn_tab]; mn_scroll = 0; mn_row = mn_first(mn_page()); }
static void mn_sub_set(int i) { int n = std::max(1, mn_nsubs()); mn_sub = (i + n) % n; mn_scroll = 0; mn_row = mn_first(mn_page()); }
static void mn_cap_start(int a, bool add);
static void mn_unbind(int a);
static void mn_change(const MnRow& r, int d) {
    if (r.kind == MK_BIND) { if (r.on) { if (d > 0) mn_cap_start(r.action, true); else mn_unbind(r.action); } return; }
    if (!r.on || r.kind != MK_VALUE || r.names.empty()) return;
    int n = (int)r.names.size(), v = ((r.get() + d) % n + n) % n;
    r.set(v);
    printf("menu: %s -> %s\n", r.en, r.names[v].c_str());
}
static void mn_press(const MnRow& r) {
    if (!r.on) return;
    if (r.kind == MK_ACTION && r.act) r.act();
    else if (r.kind == MK_VALUE) mn_change(r, 1);
    else if (r.kind == MK_BIND) mn_cap_start(r.action, false);
}

// ---- pause: the clock the game reads stops while the menu holds the thread
static int pause_n = 0;
static double pause_t0 = 0, pause_total = 0;
static void pause_begin() { if (pause_n++ == 0) { pause_t0 = raw_clock(); watchdog_pause.store(1); } }
static void pause_end() { if (pause_n <= 0 || --pause_n > 0) return; pause_total += raw_clock() - pause_t0; watchdog_pause.store(0); }

static void mn_close() {
    bool need = mn_need_restart();
    if (need && !(mn_warned_set && !memcmp(&mn_warned, &gw_v, sizeof(gw_v)) && mn_warned_lang == language)) {
        mn_warned = gw_v; mn_warned_lang = language; mn_warned_set = true;
        mn_confirm = 2; mn_yes = 0;
        return;
    }
    mn_open = false; mn_confirm = 0;
}
static void mn_confirm_do(bool yes) {
    int c = mn_confirm;
    mn_confirm = 0;
    if (c == 1 && yes) { mn_open = false; abierta = false; printf("menu: cerrar el juego\n"); }
    else if (c == 2) { if (yes) { mn_open = false; abierta = false; printf("menu: cerrar el juego para aplicar cambios\n"); } else mn_open = false; }
}

// ---- on-screen controls editor: every group of controls is dragged to its place
static float mn_edit_saved[TG_N][2];
static int mn_edit_saved_pd = 1;
static int mn_edit_grp = -1;
static float mn_edit_fx = 0, mn_edit_fy = 0, mn_edit_ox = 0, mn_edit_oy = 0;
static SDL_FingerID mn_edit_fid = 0;
static void mn_edit_begin() { memcpy(mn_edit_saved, tcfg.off, sizeof(tcfg.off)); mn_edit_saved_pd = tcfg.pd_btn; mn_mode = 1; mn_edit_grp = -1; touch_layout.clear(); }
static void mn_edit_end(bool keep) {
    if (keep) tcfg_save(); else { memcpy(tcfg.off, mn_edit_saved, sizeof(tcfg.off)); tcfg.pd_btn = mn_edit_saved_pd; }
    touch_layout.clear(); mn_mode = 0; mn_edit_grp = -1;
}
// editor bar: three buttons centred at the top of the screen and, under them, add / remove the PD switch (game pixels)
static void mn_edit_btn(int i, float* x, float* y, float* w, float* h) {
    *w = i < 3 ? 78 : 246; *h = 18; *x = mn_vw * 0.5f - 123 + (i < 3 ? i * 84 : 0); *y = i < 3 ? 30 : 51;
}

// ---- player-name keyboard (the game's Osk dialog): the system keyboard types into a field drawn over the game
static std::mutex osk_mx;
static std::string osk_text;      // guarded by osk_mx (the game reads it from its own thread)
static int osk_cap = 16;
static std::atomic<int> osk_st{1};   // 0 open, 1 accepted, 2 cancelled
static std::atomic<bool> osk_want{false};
static bool osk_on = false;
static unsigned osk_t0 = 0;
static void osk_begin() {
    osk_on = true; osk_t0 = mn_ms();
    SDL_StartTextInput();
    printf("teclado: abierto (\"%s\")\n", osk_text.c_str());
}
static void osk_finish(int st) {
    SDL_StopTextInput();
    osk_on = false; mn_mask = true;
    { std::lock_guard<std::mutex> g(osk_mx); if (st == 1 && osk_text.empty()) st = 2; }
    osk_st.store(st);
    printf("teclado: %s (\"%s\")\n", st == 1 ? "aceptado" : "cancelado", osk_text.c_str());
}
static void osk_type(const char* s) {
    std::lock_guard<std::mutex> g(osk_mx);
    for (const unsigned char* p = (const unsigned char*)s; *p; p++)
        if (*p >= 0x20 && *p < 0x7F && (int)osk_text.size() < osk_cap) osk_text += (char)*p;   // the game stores one byte per letter
}
static void osk_btn(int i, float* x, float* y, float* w, float* h) { *w = 70; *h = 18; *x = mn_vw * 0.5f - 112 + i * 77; *y = 66; }

void psp_window_osk_open(const char*, const char* initial, int cap) {
    std::lock_guard<std::mutex> g(osk_mx);
    osk_cap = cap > 0 && cap < 64 ? cap : 16;
    osk_text = initial ? initial : "";
    if ((int)osk_text.size() > osk_cap) osk_text.resize(osk_cap);
    osk_st.store(0);
    osk_want.store(true);   // the keyboard is shown from the main thread (Java must not be called from a fiber)
}
int psp_window_osk_state(char* s, int cap) {
    if (s && cap > 0) { std::lock_guard<std::mutex> g(osk_mx); snprintf(s, (size_t)cap, "%s", osk_text.c_str()); }
    return osk_st.load();
}

// ---- input while the menu, the editor or the keyboard is up
struct MnTouch { SDL_FingerID id; float x0, y0, x, y, scroll0; bool moved; };
static std::vector<MnTouch> mn_touches;
static bool mn_in(float x, float y, float rx, float ry, float rw, float rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; }

static void mn_tap(float x, float y) {
    MnLay L = mn_lay();
    if (mn_confirm) {
        float dx = mn_vw * 0.5f - 115, dy = mn_vh * 0.5f - 48;
        for (int k = 0; k < 2; k++) if (mn_in(x, y, dx + 12 + k * 113, dy + 68, 92, 20)) { mn_yes = k == 0; mn_confirm_do(k == 0); }
        return;
    }
    if (mn_in(x, y, L.bx, L.py + 4, L.bw, 19)) { mn_close(); return; }
    for (int i = 0; i < MN_NTABS; i++) { float tx, tw; mn_tab_rect(L, i, &tx, &tw); if (mn_in(x, y, tx, L.ty - 2, tw, L.th + 4)) { if (i != mn_tab) mn_tab_set(i); return; } }
    if (mn_nsubs()) for (int i = 0; i < mn_nsubs(); i++) { float sx, sw; mn_sub_rect(L, i, &sx, &sw); if (mn_in(x, y, sx, L.sy - 2, sw, L.sh + 3)) { if (i != mn_sub) mn_sub_set(i); return; } }
    if (y < L.top || y > L.bot || x < L.lx || x > L.lx + L.lw) return;
    std::vector<MnRow> rows = mn_page();
    std::vector<float> ys;
    mn_layout(rows, ys);
    for (size_t r = 0; r < rows.size(); r++) {
        float ry = L.top + ys[r] - mn_scroll;
        if (rows[r].kind == MK_HEAD || y < ry || y >= ry + MN_RH) continue;
        mn_row = (int)r;
        const MnRow& it = rows[r];
        float vx = L.lx + L.lw - 170;
        if (it.kind == MK_VALUE && x >= vx) mn_change(it, x < vx + 85 ? -1 : 1);
        else if (it.kind == MK_BIND && x >= L.lx + L.lw - 44) mn_change(it, x < L.lx + L.lw - 22 ? 1 : -1);   // "+" adds, "-" removes the last
        else mn_press(it);
        return;
    }
}

static void mn_edit_down(SDL_FingerID id, float x, float y) {
    for (int i = 0; i < 4; i++) {
        float bx, by, bw, bh; mn_edit_btn(i, &bx, &by, &bw, &bh);
        if (mn_in(x, y, bx, by, bw, bh)) {
            if (i == 3) { tcfg.pd_btn = !tcfg.pd_btn; mn_edit_grp = -1; }
            else if (i == 0) mn_edit_end(true);
            else if (i == 1) { memset(tcfg.off, 0, sizeof(tcfg.off)); touch_layout.clear(); }
            else mn_edit_end(false);
            return;
        }
    }
    if (touch_layout.empty()) touch_build(mn_cw, mn_ch);
    float hx = x * mn_fs / mn_ch, hy = y * mn_fs / mn_ch;   // height units, like the layout
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < (int)touch_layout.size(); i++) {
        const TouchBtn& b = touch_layout[i];
        if (b.kind == TC_PD && !tcfg.pd_btn) continue;
        float reach = b.kind == TC_FACE ? b.r + face_s * 0.6f : b.kind == TC_BTN ? b.r * 1.8f : b.r * 1.2f;
        float d = hypotf(hx - b.x, hy - b.y);
        if (d < reach && d / reach < bd) { bd = d / reach; best = i; }
    }
    if (best < 0) return;
    mn_edit_grp = touch_layout[best].grp; mn_edit_fid = id;
    mn_edit_fx = hx; mn_edit_fy = hy; mn_edit_ox = tcfg.off[mn_edit_grp][0]; mn_edit_oy = tcfg.off[mn_edit_grp][1];
}
static void mn_edit_move(SDL_FingerID id, float x, float y) {
    if (mn_edit_grp < 0 || id != mn_edit_fid) return;
    float hx = x * mn_fs / mn_ch, hy = y * mn_fs / mn_ch;
    tcfg.off[mn_edit_grp][0] = mn_edit_ox + hx - mn_edit_fx;
    tcfg.off[mn_edit_grp][1] = mn_edit_oy + hy - mn_edit_fy;
    touch_layout.clear();
}

static void osk_tap(float x, float y) {
    for (int i = 0; i < 3; i++) {
        float bx, by, bw, bh; osk_btn(i, &bx, &by, &bw, &bh);
        if (!mn_in(x, y, bx, by, bw, bh)) continue;
        if (i == 0) osk_finish(1);
        else if (i == 1) { std::lock_guard<std::mutex> g(osk_mx); osk_text.clear(); }
        else osk_finish(2);
        return;
    }
    SDL_StartTextInput();   // a tap anywhere else brings the system keyboard back if it was hidden
}

// game pixels of an event position
static void mn_pos_finger(const SDL_TouchFingerEvent& f, float* x, float* y) { *x = f.x * mn_cw / mn_fs; *y = f.y * mn_ch / mn_fs; }
static void mn_pos_mouse(int mx, int my, float* x, float* y) {
    int ww = 1, wh = 1;
    SDL_GetWindowSize(ventana, &ww, &wh);
    *x = (float)mx * mn_cw / std::max(1, ww) / mn_fs; *y = (float)my * mn_ch / std::max(1, wh) / mn_fs;
}

static void mn_nav(int dy) {
    std::vector<MnRow> rows = mn_page();
    int n = (int)rows.size();
    if (!n) return;
    int r = mn_row < 0 || mn_row >= n ? (dy > 0 ? -1 : n) : mn_row;
    for (int k = 0; k < n; k++) {
        r = ((r + dy) % n + n) % n;
        if (rows[r].kind != MK_HEAD) break;
    }
    mn_row = r;
    std::vector<float> ys;
    mn_layout(rows, ys);
    MnLay L = mn_lay();
    float area = L.bot - L.top;
    if (ys[r] < mn_scroll) mn_scroll = ys[r] - (r > 0 && rows[r - 1].kind == MK_HEAD ? MN_HS + 3 : 0);
    if (ys[r] + MN_RS > mn_scroll + area) mn_scroll = ys[r] + MN_RS - area;
}
static void mn_key(int what) {   // 0 accept 1 back 2/3 tab left/right 4/5 sub-tab left/right 6/7 value left/right
    if (mn_mode == 1) { if (what == 0) mn_edit_end(true); else if (what == 1) mn_edit_end(false); return; }
    if (mn_confirm) {
        if (what == 0) mn_confirm_do(mn_yes != 0);
        else if (what == 1) mn_confirm_do(false);
        else if (what == 6 || what == 7) mn_yes = !mn_yes;
        return;
    }
    if (what == 1) { mn_close(); return; }
    if (what == 2 || what == 3) { mn_tab_set(mn_tab + (what == 2 ? -1 : 1)); return; }
    if ((what == 4 || what == 5) && mn_nsubs()) { mn_sub_set(mn_sub + (what == 4 ? -1 : 1)); return; }
    std::vector<MnRow> rows = mn_page();
    if (mn_row < 0 || mn_row >= (int)rows.size()) return;
    if (what == 0) mn_press(rows[mn_row]);
    else if (what == 6 || what == 7) mn_change(rows[mn_row], what == 6 ? -1 : 1);
}

// a key or controller button pressed while waiting (a quick tap can fall between two polls)
static bool mn_cap_event(const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_FINGERUP: mn_cap_cancel(); mn_touches.clear(); return true;
    case SDL_KEYDOWN:
        if (ev.key.repeat) return true;
        if (ev.key.keysym.scancode == SDL_SCANCODE_ESCAPE || ev.key.keysym.scancode == SDL_SCANCODE_AC_BACK) { mn_cap_cancel(); return true; }
        if (!mn_cap_pad)
            for (int v = 0x08; v < 0xFF; v++)
                if (mn_cap_key_ok(v) && vk_scancode(v) == ev.key.keysym.scancode) { mn_cap_assign(C_KEY(v)); break; }
        return true;
    case SDL_CONTROLLERBUTTONDOWN: {
        static const int MAP[SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1] = {P_SOUTH, P_EAST, P_WEST, P_NORTH, P_SELECT, -1, P_START, P_L3, P_R3, P_L1, P_R1, P_DUP, P_DDOWN, P_DLEFT, P_DRIGHT};
        int b = ev.cbutton.button;
        if (mn_cap_pad && b >= 0 && b <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT && MAP[b] >= 0) mn_cap_assign(C_PAD(MAP[b]));
        return true;
    }
    case SDL_MOUSEWHEEL:
        if (!mn_cap_pad && ev.wheel.y) mn_cap_assign(C_MOUSE(ev.wheel.y > 0 ? 6 : 7));
        return true;
    case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_KEYUP: case SDL_TEXTINPUT: case SDL_TEXTEDITING: case SDL_CONTROLLERBUTTONUP:
    case SDL_CONTROLLERAXISMOTION: case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEMOTION:
        return true;
    default: return false;
    }
}
// true when the event belongs to the menu, the editor or the keyboard (eventos() skips it)
static bool mn_capture(const SDL_Event& ev) {
    if (osk_on && !mn_open) {
        switch (ev.type) {
        case SDL_TEXTINPUT: osk_type(ev.text.text); return true;
        case SDL_KEYDOWN: {
            SDL_Scancode s = ev.key.keysym.scancode;
            if (s == SDL_SCANCODE_BACKSPACE) { std::lock_guard<std::mutex> g(osk_mx); if (!osk_text.empty()) osk_text.pop_back(); }
            else if (s == SDL_SCANCODE_RETURN || s == SDL_SCANCODE_KP_ENTER) osk_finish(1);
            else if (s == SDL_SCANCODE_ESCAPE || s == SDL_SCANCODE_AC_BACK) osk_finish(2);
            return true;
        }
        case SDL_KEYUP: case SDL_TEXTEDITING: return true;
        case SDL_CONTROLLERBUTTONDOWN:
            if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_A) osk_finish(1);
            else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_B) osk_finish(2);
            return true;
        case SDL_FINGERDOWN: return true;
        case SDL_FINGERUP: { float x, y; mn_pos_finger(ev.tfinger, &x, &y); osk_tap(x, y); return true; }
        case SDL_FINGERMOTION: return true;
        case SDL_MOUSEBUTTONUP:
            if (ev.button.which != SDL_TOUCH_MOUSEID && ev.button.button == SDL_BUTTON_LEFT) { float x, y; mn_pos_mouse(ev.button.x, ev.button.y, &x, &y); osk_tap(x, y); }
            return true;
        default: return false;
        }
    }
    if (!mn_open) return false;
#ifdef TTT_CURL
    if (mn_mode == 2) return lib_capture(ev);
#endif
    if (mn_cap >= 0 && mn_mode == 0) return mn_cap_event(ev);
    switch (ev.type) {
    case SDL_KEYDOWN:
        switch (ev.key.keysym.scancode) {
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: case SDL_SCANCODE_K: mn_key(0); break;
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_AC_BACK: case SDL_SCANCODE_F1: case SDL_SCANCODE_BACKSPACE: case SDL_SCANCODE_L: mn_key(1); break;
        case SDL_SCANCODE_Q: mn_key(2); break;
        case SDL_SCANCODE_E: mn_key(3); break;
        case SDL_SCANCODE_Z: mn_key(4); break;
        case SDL_SCANCODE_C: mn_key(5); break;
        default: break;
        }
        return true;
    case SDL_KEYUP: case SDL_TEXTINPUT: case SDL_TEXTEDITING: return true;
    case SDL_CONTROLLERBUTTONDOWN:
        switch (ev.cbutton.button) {
        case SDL_CONTROLLER_BUTTON_A: mn_key(0); break;
        case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_START: case SDL_CONTROLLER_BUTTON_GUIDE: mn_key(1); break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: mn_key(2); break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: mn_key(3); break;
        default: break;
        }
        return true;
    case SDL_CONTROLLERBUTTONUP: case SDL_CONTROLLERAXISMOTION: return true;
    case SDL_FINGERDOWN: {
        float x, y; mn_pos_finger(ev.tfinger, &x, &y);
        if (mn_mode == 1) { mn_edit_down(ev.tfinger.fingerId, x, y); return true; }
        mn_touches.push_back({ev.tfinger.fingerId, x, y, x, y, mn_scroll, false});
        return true;
    }
    case SDL_FINGERMOTION: {
        float x, y; mn_pos_finger(ev.tfinger, &x, &y);
        if (mn_mode == 1) { mn_edit_move(ev.tfinger.fingerId, x, y); return true; }
        for (auto& t : mn_touches) if (t.id == ev.tfinger.fingerId) {
            t.x = x; t.y = y;
            if (fabsf(y - t.y0) > 6 || fabsf(x - t.x0) > 10) t.moved = true;
            if (t.moved && !mn_confirm) mn_scroll = t.scroll0 - (y - t.y0);
        }
        return true;
    }
    case SDL_FINGERUP: {
        float x, y; mn_pos_finger(ev.tfinger, &x, &y);
        if (mn_mode == 1) { if (ev.tfinger.fingerId == mn_edit_fid) mn_edit_grp = -1; return true; }
        for (size_t i = 0; i < mn_touches.size(); i++) if (mn_touches[i].id == ev.tfinger.fingerId) {
            bool tap = !mn_touches[i].moved;
            mn_touches.erase(mn_touches.begin() + i);
            if (tap) mn_tap(x, y);
            break;
        }
        return true;
    }
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEMOTION: {
        if ((ev.type == SDL_MOUSEMOTION ? ev.motion.which : ev.button.which) == SDL_TOUCH_MOUSEID) return true;
        // the mouse acts as one finger (Termux:X11, desktop)
        static bool down = false;
        float x, y;
        if (ev.type == SDL_MOUSEMOTION) mn_pos_mouse(ev.motion.x, ev.motion.y, &x, &y); else mn_pos_mouse(ev.button.x, ev.button.y, &x, &y);
        SDL_Event f = {};
        f.tfinger.fingerId = 0x7FFF0001; f.tfinger.x = x * mn_fs / mn_cw; f.tfinger.y = y * mn_fs / mn_ch;
        if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) { down = true; f.type = SDL_FINGERDOWN; }
        else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT && down) { down = false; f.type = SDL_FINGERUP; }
        else if (ev.type == SDL_MOUSEMOTION && down) f.type = SDL_FINGERMOTION;
        else return true;
        return mn_capture(f);
    }
    case SDL_MOUSEWHEEL: mn_scroll -= ev.wheel.y * MN_RS; return true;
    default: return false;
    }
}

// held directions (keyboard arrows, d-pad, left stick) with repeat
static void mn_dirs() {
    if (mn_mode == 2) return;   // the library reads its own
    static int prev = 0;
    static unsigned next = 0;
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    int d = 0;   // 1 up 2 down 3 left 4 right
    if (k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W]) d = 1; else if (k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S]) d = 2;
    else if (k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A]) d = 3; else if (k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) d = 4;
    for (auto* p : pads) {
        if (!p || d) continue;
        auto B = [&](SDL_GameControllerButton x) { return SDL_GameControllerGetButton(p, x) != 0; };
        float ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f, ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
        if (B(SDL_CONTROLLER_BUTTON_DPAD_UP) || ay < -0.6f) d = 1; else if (B(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ay > 0.6f) d = 2;
        else if (B(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || ax < -0.6f) d = 3; else if (B(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || ax > 0.6f) d = 4;
    }
    unsigned now = mn_ms();
    if (mn_cap >= 0) { prev = d; next = now + 380; return; }   // waiting for a binding: the d-pad and stick are being assigned
    bool fire = d && (d != prev || now >= next);
    if (d != prev) next = now + 380; else if (fire) next = now + 90;
    prev = d;
    if (!fire || mn_mode == 1) return;
    if (mn_confirm) { if (d >= 3) mn_key(6); return; }
    if (d <= 2) mn_nav(d == 1 ? -1 : 1); else mn_key(d == 3 ? 6 : 7);
}

// ---- drawing
static void mn_dim(float a) { mn_rect(0, 0, mn_vw, mn_vh, 0x002757, a); }
static void mn_draw_panel() {
    MnLay L = mn_lay();
    float pulse = 0.55f + 0.45f * sinf((mn_ms() - mn_t0) * 0.006f);
    mn_dim(0.65f);
    mn_spr(MP_PANEL, L.px, L.py, L.pw, L.ph);
    mn_spr(MP_TITLE, L.px + 6, L.py + 5, 180, 16);
    mn_txt(1, 0.72f, mn_s("SETTINGS", "AJUSTES"), L.px + 14, L.py + 5, 150, 16, 0, 0xFFFFFF);
    mn_spr(MP_BUTTON, L.bx, L.py + 5, L.bw, 17, 1.0f);
    mn_txt(0, MN_TS, mn_s("Back", "Volver"), L.bx, L.py + 5, L.bw, 17, 1, 0xFFFFFF);
    if (mn_need_restart()) mn_txt(0, MN_DS, mn_s("Restart to apply", "Se aplica al reiniciar"), L.bx - 136, L.py + 7, 130, 14, 2, 0xFFA300, pulse);
    for (int i = 0; i < MN_NTABS; i++) {
        float x, w; mn_tab_rect(L, i, &x, &w);
        bool on = i == mn_tab;
        mn_spr(on ? MP_TAB_ON : MP_TAB_OFF, x, L.ty, w, L.th);
        mn_txt(0, MN_TS, mn_s(MN_TABS[i].en, MN_TABS[i].es), x, L.ty, w, L.th, 1, on ? 0xFFFFFF : 0xC8D8F0);
    }
    std::vector<MnRow> rows = mn_page();
    std::vector<float> ys;
    float content = mn_layout(rows, ys);
    float area = L.bot - L.top;
    bool scroll = content > area;
    mn_scroll = std::max(0.0f, std::min(mn_scroll, std::max(0.0f, content - area)));
    if (mn_nsubs()) {
        const float ss = MN_TS * 0.86f;
        mn_rect(L.px + 12, L.sy + L.sh, L.pw - 24, 1, 0x95F1FF, 0.22f);
        for (int i = 0; i < mn_nsubs(); i++) {
            float x, w; mn_sub_rect(L, i, &x, &w);
            bool on = i == mn_sub;
            const char* t = mn_s(mn_subname(i).en, mn_subname(i).es);
            mn_txt(0, ss, t, x, L.sy, w, L.sh - 1, 1, on ? 0xFFF379 : 0x9DB4D6);
            if (on) { float uw = std::min(w - 4, psp_ui_text_w(0, ss, t) + 8); mn_rect(x + (w - uw) * 0.5f, L.sy + L.sh - 1, uw, 2, 0xFFA300, 1.0f); }
        }
    }
    float lx = L.lx, lw = L.lw;
    if (vk_ready()) vk_ui_scissor((int)(lx * mn_fs), (int)(L.top * mn_fs), (int)(lw * mn_fs + 1), (int)(area * mn_fs + 1));
    else { glEnable(GL_SCISSOR_TEST); glScissor((int)(lx * mn_fs), (int)(mn_ch - L.bot * mn_fs), (int)(lw * mn_fs + 1), (int)(area * mn_fs + 1)); }
    for (int r = 0; r < (int)rows.size(); r++) {
        float y = L.top + ys[r] - mn_scroll;
        if (y + MN_RS < L.top || y > L.bot) continue;
        const MnRow& it = rows[r];
        if (it.kind == MK_HEAD) { mn_txt(1, 0.66f, mn_s(it.en, it.es), lx + 4, y, 260, MN_HS, 0, 0xFFFFFF); continue; }
        bool on = r == mn_row && !mn_confirm;
        float a = it.on ? 1.0f : 0.45f, vx = lx + lw - 170;
        mn_spr(on ? MP_ROW_ON : MP_ROW_OFF, lx, y, lw, MN_RH, a);
        if (on) mn_spr(MP_CURSOR, lx, y + 1, lw, MN_RH - 2, pulse * 0.6f);
        float lend = it.kind == MK_ACTION ? lx + lw - 6 : it.kind == MK_BIND ? vx - 56 : vx - 6;
        mn_txt(0, MN_TS, mn_s(it.en, it.es), lx + 14, y, lend - lx - 14, MN_RH, 0, on ? 0xFFF379 : 0xFFFFFF, a);
        if (it.kind == MK_BIND) {   // bindings on the right, then "+" and "-"
            float bx = lx + lw - 44;
            bool cap = it.action == mn_cap;
            std::string t;
            if (cap) {
                int left = std::max(0, (int)((mn_cap_until - mn_ms() + 999) / 1000));
                t = std::string(mn_cap_pad ? mn_s("Press a button...", "Pulsa un botón...") : mn_s("Press a key...", "Pulsa una tecla...")) + " " + std::to_string(left) + " s";
            } else mn_seq(it.action, mn_pad(), t);
            mn_txt(0, MN_TS * 0.9f, t, vx - 50, y, bx - (vx - 50) - 4, MN_RH, 2, cap ? 0xFFFFFF : 0x95F1FF, cap ? 0.6f + 0.4f * pulse : a);
            if (it.on && !cap) for (int k = 0; k < 2; k++) {
                mn_spr(MP_BUTTON, bx + k * 22, y + 2, 20, MN_RH - 4, 0.85f);
                mn_txt(0, MN_TS, k == 0 ? "+" : "-", bx + k * 22, y + 2, 20, MN_RH - 4, 1, 0xFFFFFF);
            }
            continue;
        }
        if (it.kind != MK_VALUE) continue;
        if (it.on) { mn_spr(MP_ARROW_L, vx + 4, y + 3, 14, 14); mn_spr(MP_ARROW_R, lx + lw - 30, y + 3, 14, 14); }
        int v = it.get();
        mn_txt(0, MN_TS, v >= 0 && v < (int)it.names.size() ? it.names[v] : "", vx + 20, y, 124, MN_RH, 1, 0x95F1FF, a);
    }
    if (vk_ready()) vk_ui_scissor_off(); else glDisable(GL_SCISSOR_TEST);
    if (scroll) {
        float sx = lx + lw + 4, kh = 26;
        mn_spr(MP_SB_TRACK, sx + 1, L.top, 4, area, 0.8f);
        mn_spr(MP_SB_KNOB, sx - 1, L.top + (area - kh) * (mn_scroll / (content - area)), 8, kh);
    }
    mn_rect(L.px + 12, L.dy - 3, L.pw - 24, 1, 0x95F1FF, 0.22f);
    const char* d = nullptr;
    std::string bd;
    if (mn_cap >= 0) d = mn_cap_pad ? mn_s("Press the controller button to assign. Wait 5 s or tap the screen to cancel.", "Pulsa el botón del mando que quieres asignar. Espera 5 s o toca la pantalla para cancelar.")
                                    : mn_s("Press the key or mouse button to assign. Esc, waiting 5 s or a tap cancel.", "Pulsa la tecla o el botón del ratón que quieres asignar. Esc, esperar 5 s o tocar la pantalla cancelan.");
    else if (mn_row >= 0 && mn_row < (int)rows.size() && rows[mn_row].kind == MK_BIND) {
        const MnRow& b = rows[mn_row];
        const OvActTxt* t = mn_acttxt(b.action);
        bd = t ? mn_s(t->den, t->des) : "";
        bd += b.on ? mn_s(" Tap to change, + to add another, - to remove the last.", " Toca para cambiar, + para añadir otra, - para quitar la última.")
                   : mn_s(" Made of other bindings: change those.", " Se forma con otras asignaciones: cambia esas.");
        d = bd.c_str();
    }
    else if (mn_row >= 0 && mn_row < (int)rows.size() && rows[mn_row].kind != MK_HEAD) { const MnDesc* od = mn_desc(rows[mn_row].en); if (od) d = mn_s(od->en, od->es); }
    if (d) {
        std::vector<std::string> ls = mn_wrap(d, MN_DS, L.pw - 30, 2);
        for (size_t i = 0; i < ls.size(); i++) mn_txt(0, MN_DS, ls[i], L.px + 14, L.dy + i * 12, L.pw - 28, 12, 0, 0xD8E4F4);
    }
    if (mn_confirm) {
        float dx = mn_vw * 0.5f - 115, dy = mn_vh * 0.5f - 48;
        mn_spr(MP_DIALOG, dx, dy, 230, 96);
        std::string q = mn_confirm == 1 ? mn_s("Quit the game?", "¿Cerrar el juego?")
                                        : mn_s("Some changes apply after restarting. Close the game now? Open it again to see them.", "Algunos cambios se aplican al reiniciar. ¿Cerrar el juego ahora? Al abrirlo de nuevo se verán.");
        float qy = dy + 8;
        for (const std::string& l : mn_wrap(q, MN_TS, 205, 4)) { mn_txt(0, MN_TS, l, dx + 12, qy, 206, 14, 1, 0xFFFFFF); qy += 14; }
        const char* yes = mn_confirm == 1 ? mn_s("Yes", "Sí") : mn_s("Close game", "Cerrar juego");
        const char* no = mn_confirm == 1 ? mn_s("No", "No") : mn_s("Later", "Más tarde");
        for (int k = 0; k < 2; k++) {
            bool on = (k == 0) == (mn_yes != 0);
            float x = dx + 12 + k * 113;
            mn_spr(MP_BUTTON, x, dy + 68, 92, 20, on ? 1.0f : 0.4f);
            mn_txt(0, MN_TS, k == 0 ? yes : no, x, dy + 68, 92, 20, 1, on ? 0xEF3300 : 0xFFFFFF);
        }
    }
}
static void touch_draw_all(int cw, int ch, bool force, bool editing);
static void mn_draw_editor() {
    mn_dim(0.35f);
    touch_hl = mn_edit_grp;
    touch_draw_all(mn_cw, mn_ch, true, true);
    mn_gl_begin(mn_cw, mn_ch);
    float w = 270, x = mn_vw * 0.5f - w * 0.5f;
    mn_spr(MP_DIALOG, x, 4, w, 73);
    mn_txt(0, MN_DS, mn_s("Drag each control to its place", "Arrastra cada control a su sitio"), x + 8, 10, w - 16, 14, 1, 0xFFFFFF);
    static const char* B[3][2] = {{"Done", "Listo"}, {"Reset", "Restablecer"}, {"Cancel", "Cancelar"}};
    for (int i = 0; i < 3; i++) {
        float bx, by, bw, bh; mn_edit_btn(i, &bx, &by, &bw, &bh);
        mn_spr(MP_BUTTON, bx, by, bw, bh, i == 0 ? 1.0f : 0.6f);
        mn_txt(0, MN_TS, mn_s(B[i][0], B[i][1]), bx, by, bw, bh, 1, i == 0 ? 0xEF3300 : 0xFFFFFF);
    }
    float bx, by, bw, bh; mn_edit_btn(3, &bx, &by, &bw, &bh);
    mn_spr(MP_BUTTON, bx, by, bw, bh, 0.6f);
    mn_txt(0, MN_DS, tcfg.pd_btn ? mn_s("Remove the switch button (PD battles)", "Quitar el botón de cambio (batallas PD)")
                                 : mn_s("Add the switch button (PD battles)", "Añadir el botón de cambio (batallas PD)"), bx, by, bw, bh, 1, 0xFFFFFF);
}
static void osk_draw() {
    float w = 250, x = mn_vw * 0.5f - w * 0.5f, y = 8;
    mn_spr(MP_DIALOG, x, y, w, 84);
    mn_txt(0, MN_TS, mn_s("Player name", "Nombre del jugador"), x + 10, y + 6, w - 20, 16, 1, 0xFFF379);
    std::string t;
    { std::lock_guard<std::mutex> g(osk_mx); t = osk_text; }
    mn_rect(x + 16, y + 28, w - 32, 22, 0x0A1A33, 0.9f);
    mn_rect(x + 16, y + 49, w - 32, 1, 0x95F1FF, 0.8f);
    float tw = t.empty() ? 0 : psp_ui_text_w(0, 0.9f, t);
    mn_txt(0, 0.9f, t, x + 22, y + 28, w - 44, 22, 0, 0xFFFFFF);
    if ((mn_ms() - osk_t0) / 500 % 2 == 0) mn_rect(x + 23 + std::min(tw, w - 46), y + 32, 1.5f, 14, 0xFFA300, 1.0f);
    static const char* B[3][2] = {{"Accept", "Aceptar"}, {"Clear", "Borrar"}, {"Cancel", "Cancelar"}};
    for (int i = 0; i < 3; i++) {
        float bx, by, bw, bh; osk_btn(i, &bx, &by, &bw, &bh);
        mn_spr(MP_BUTTON, bx, by, bw, bh, i == 0 ? 1.0f : 0.6f);
        mn_txt(0, MN_TS, mn_s(B[i][0], B[i][1]), bx, by, bw, bh, 1, i == 0 ? 0xEF3300 : 0xFFFFFF);
    }
}

// FPS counter (Graphics > Performance): frames presented per second, refreshed every 0.5 s, in the chosen corner
static void fps_draw() {
    static int shown = 0, n = 0, corner = -1;
    static double t0 = 0;
    double t = raw_clock();
    if (t0 <= 0) t0 = t;
    n++;
    if (t - t0 >= 0.5) { shown = (int)(n / (t - t0) + 0.5); n = 0; t0 = t; }
    if (corner < 0) corner = std::max(0, std::min(4, gw_env("TTT_FPS_COUNTER", 0)));
    int c = gw_loaded ? gw_v.fpsc : corner;
    if (c <= 0 || !shown) return;
    const float W = 40, H = 12, M = 3;
    float x = c == 1 || c == 3 ? M : mn_vw - W - M, y = c <= 2 ? M : mn_vh - H - M;
    mn_rect(x, y, W, H, 0x000000, 0.35f);
    mn_txt(0, 0.52f, std::to_string(shown) + " FPS", x, y, W, H, 1, 0xFFFFFF);
}

// GTA style code (PC: ui/overlay.h ck_key): losijue30s typed on a keyboard (Bluetooth, USB, Termux:X11) on the main menu with
// a game loaded unlocks every character and map of that game; the main menu hook (hooks/char_ref.inc) applies it
static std::atomic<unsigned> ck_menu_t{0}, ck_shown{0};
static std::atomic<int> ck_pend{0};
void psp_cheat_menu() { ck_menu_t = SDL_GetTicks() | 1; }
int psp_cheat_take() { return ck_pend.exchange(0); }
void psp_cheat_done() { ck_shown = SDL_GetTicks() | 1; }
static void ck_key(SDL_Keycode k) {
    static std::string b;
    char ch = k >= SDLK_a && k <= SDLK_z ? (char)('a' + (k - SDLK_a)) : k >= SDLK_0 && k <= SDLK_9 ? (char)('0' + (k - SDLK_0))
            : k >= SDLK_KP_1 && k <= SDLK_KP_9 ? (char)('1' + (k - SDLK_KP_1)) : k == SDLK_KP_0 ? '0' : 0;
    if (!ch) return;
    b += ch;
    if (b.size() > 10) b.erase(0, b.size() - 10);
    if (b != "losijue30s") return;
    b.clear();
    if (mn_open || SDL_GetTicks() - ck_menu_t > 500) return;
    ck_pend = 1;
}
static void ck_draw() {
    unsigned t = ck_shown;
    if (!t || SDL_GetTicks() - t > 3000) return;
    float w = 240, x = (mn_vw - w) * 0.5f;
    mn_rect(x, 8, w, 18, 0x000000, 0.6f);
    mn_txt(0, 0.6f, mn_s("Code activated: everything unlocked", "Clave activada: todo desbloqueado"), x, 8, w, 18, 1, 0xFFD040);
}

#ifdef TTT_CURL
#include "ui/library_menu_sdl.inc"
#endif

// on top of the frame: touch controls, FPS counter, then the menu or the keyboard
static void mn_draw_all(int cw, int ch) {
    if (!mn_open && !osk_on) touch_draw_all(cw, ch, false, false);
    if (!mn_gl_begin(cw, ch)) return;
    if (!mn_open) { fps_draw(); ck_draw(); }
    if (mn_open && mn_mode == 1) mn_draw_editor();
#ifdef TTT_CURL
    else if (mn_open && mn_mode == 2) lib_draw(cw, ch);
#endif
    else if (mn_open) mn_draw_panel();
    else if (osk_on) osk_draw();
    mn_gl_end();
}

// text labels of the on-screen buttons (L, R, SELECT, START), in the game's font
static void touch_labels(int cw, int ch, float alpha) {
    if (!mn_gl_begin(cw, ch)) return;
    for (const TouchBtn& b : touch_layout) {
        const char* s = b.bit == PB_L ? "L" : b.bit == PB_R ? "R" : b.bit == PB_SELECT ? "SELECT" : b.bit == PB_START ? "START" : nullptr;
        bool pd = b.kind == TC_PD && tcfg.pd_btn && ((mn_open && mn_mode == 1) || touch_pd_mode);
        if (pd) s = mn_s("SWAP", "CAMBIO");
        if (!s) continue;
        float h = b.r * 0.9f * ch / mn_fs, w = b.r * (pd ? 1.75f : 3.0f) * ch / mn_fs;   // game pixels
        float x = b.x * ch / mn_fs - w * 0.5f, y = b.y * ch / mn_fs - h * 0.5f;
        float size = std::min(h / 13.0f, s[1] ? 0.55f * h / 11.0f : h / 12.0f);
        bool held = pd ? touch_pd_down : (botones.load() & b.bit) != 0;
        mn_txt(0, size, s, x, y, w, h, 1, 0xFFFFFF, std::min(1.0f, (held ? 0.95f : 0.6f) * alpha));
    }
    mn_gl_end();
}

// ---- the menu loop: the game waits here (scheduler hook on the main thread), the last frame stays on screen
static void mn_run() {
    if (!usar_gl || !ventana) return;
    settings_load();
    if (!gw_loaded) { gw_read(); gw_start = gw_v; gw_loaded = true; }
    gw_bars_list();
    if (osk_on) { SDL_StopTextInput(); }
    mn_open = true; mn_mode = 0; mn_confirm = 0; mn_t0 = mn_ms();
    if (mn_row < 0) mn_row = mn_first(mn_page());
    mn_touches.clear(); fingers.clear(); touch_bits = 0; t_stick_x = t_stick_y = 0;
    botones = 0; stick_x = stick_y = 128;
    printf("menu: abierto\n"); fflush(stdout);
    pause_begin();
    while (mn_open && abierta) {
        if (!eventos()) break;
        mn_cap_step();
        mn_dirs();
#ifdef TTT_CURL
        if (mn_mode == 2) lib_step();
#endif
        pintar_gl();
        SDL_Delay(12);
    }
    pause_end();
    mn_cap = -1;
    if (mn_mode == 1) mn_edit_end(false);
#ifdef TTT_CURL
    if (mn_mode == 2) ov_close();
#endif
    mn_open = false; mn_mask = true;
    fingers.clear(); touch_bits = 0; t_stick_x = t_stick_y = 0;
    if (osk_on) SDL_StartTextInput();
    printf("menu: cerrado\n"); fflush(stdout);
}
