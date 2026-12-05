// Mod library in the Android / SDL menu (included by ui/menu_sdl.inc). The library of the Windows settings menu
// (ui/overlay_lib.h, drawn in the 480x272 frame of ui/overlay.h, and ui/library_ui.h) runs unchanged on top of the ov_*
// names it uses, defined here over the menu's mn_* drawing; touch, controller, keyboard and mouse become its OvIn.
// The menu enters it with lib_open (mn_mode 2) and leaves with ov_close.
#include "ui/mods_sdl.h"

typedef MnImg OvImg;
typedef MnTex OvTex;
enum { OP_PANEL = MP_PANEL, OP_DIALOG = MP_DIALOG, OP_TITLE = MP_TITLE, OP_TAB_OFF = MP_TAB_OFF, OP_TAB_ON = MP_TAB_ON, OP_ROW_OFF = MP_ROW_OFF, OP_ROW_ON = MP_ROW_ON,
       OP_ARROW_L = MP_ARROW_L, OP_ARROW_R = MP_ARROW_R, OP_CURSOR = MP_CURSOR, OP_BUTTON = MP_BUTTON, OP_SB_TRACK = MP_SB_TRACK, OP_SB_KNOB = MP_SB_KNOB };
static const int OV_PX = 40, OV_PY = 8, OV_PW = 400, OV_PH = 256, OV_TY = OV_PY + 26, OV_TH = 13, OV_SY = OV_PY + 43, OV_SH = 12;
static const int OV_BX = OV_PX + OV_PW - 128, OV_BY = OV_PY + OV_PH - 21, OV_BW = 116, OV_BH = 15;
static const float OV_TS = 0.62f, OV_DS = 0.55f;

static bool ov_open = false, ov_net = false, ov_mouse = true, ov_mods_changed = false, ov_mods_read = false;
enum { OV_TAB_MODS = 5 };   // the PC menu's Mods tab (ui/overlay.h): the library page is its second subtab
static int ov_tab = OV_TAB_MODS, ov_sub = 1, ov_row = -5, ov_hover = -2, ov_confirm = 0, ov_yes = 0;
static int ov_dev = 2;   // device the library shows prompts for: 0 keyboard and mouse, 1 controller, 2 touch
static uint32_t ov_kprev = 0;
static unsigned ov_t0 = 0, ov_note_t = 0;
static std::string ov_note;
static float ov_fx = 0, ov_fy = 0, ov_fs = 1;   // the 480x272 frame on screen (pixels)
static int ov_ch = 1;
static std::map<std::string, OvTex> ov_cache;
static GLuint ov_white = 0;

static bool ov_es() { return mn_es(); }
static const char* ov_s(const char* en, const char* es) { return mn_s(en, es); }
static bool ov_pad() { return ov_dev == 1; }
static uint32_t ov_keys() { return 0; }
static OvTex ov_upload(const OvImg& im) { return mn_upload(im); }
static float ov_ox() { return ov_fx / mn_fs; }
static float ov_oy() { return ov_fy / mn_fs; }
static void ov_quad(GLuint t, float x, float y, float w, float h, uint32_t rgb, float a) { mn_quad(t, x + ov_ox(), y + ov_oy(), w, h, rgb, a); }
static void ov_spr(int i, float x, float y, int w, int h, float a = 1.0f) { mn_spr(i, x + ov_ox(), y + ov_oy(), (float)w, (float)h, a); }
static void ov_txt(int style, float size, const std::string& s, float x, float y, int w, int h, int align, uint32_t rgb, float a = 1.0f) {
    mn_txt(style, size, s, x + ov_ox(), y + ov_oy(), (float)w, (float)h, align, rgb, a);
}
static void ov_notice(const std::string& t) { ov_note = t; ov_note_t = GetTickCount() + 5000; }
static std::vector<std::string> ov_wrap(const std::string& s0, float size, float maxw, size_t maxl = 2) {
    static std::map<std::string, std::vector<std::string>> done;
    std::string s = s0;
    for (char& c : s) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    std::string key = std::to_string((int)maxw) + "|" + std::to_string(maxl) + "|" + std::to_string((int)(size * 100)) + "|" + s;
    auto it = done.find(key);
    if (it != done.end()) return it->second;
    std::vector<std::string> out;
    std::string line;
    for (size_t i = 0; i <= s.size();) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        std::string w = s.substr(i, j - i), t = line.empty() ? w : line + " " + w;
        if (!line.empty() && psp_ui_text_w(0, size, t) > maxw) { out.push_back(line); line = w; }
        else line = t;
        i = j + 1;
    }
    if (!line.empty()) out.push_back(line);
    if (maxl == 2) while (out.size() > 2) { out[out.size() - 2] += " " + out.back(); out.pop_back(); }
    else if (out.size() > maxl) { out.resize(maxl); out.back() += "..."; }
    return done[key] = out;
}

// button prompts with the port's icons (as ui/overlay.h); none on touch, where everything is tapped
static const OvTex* ov_icon(uint32_t code) {
    if (!code) return nullptr;
    int fam = pad_family;
    std::string k = "i" + std::to_string(code) + "|" + std::to_string(fam);
    auto it = ov_cache.find(k);
    if (it != ov_cache.end()) return it->second.t ? &it->second : nullptr;
    std::lock_guard<std::recursive_mutex> lock_(icon_mx);
    int om = ic_mode, of = ic_fam;
    ic_mode = (code >> 24) == 5; ic_fam = fam;
    const int H = 40;
    int W = H;
    uint32_t t = code >> 24, v = code & 0xFFFFFF;
    wchar_t lab[64]; icon_label(code, lab, 64);
    if (t == 1) W = std::max(H, (int)(icon_text_w(lab, (int)(H * 0.62f)) + H * 0.45f) + 2);
    else if (t == 5 && ((v >= P_L1 && v <= P_R2) || v == P_SELECT || v == P_START)) W = std::max((int)(H * 1.5f), (int)(icon_text_w(lab, (int)(H * 0.6f)) + H * 0.7f) + 2);
    OvImg im; im.w = W; im.h = H; im.px.assign((size_t)W * H, 0);
    Cv c{W, H, im.px.data()};
    icon_draw(c, 0, 0, (float)W, (float)H, code, IM_ICON);
    ic_mode = om; ic_fam = of;
    return &(ov_cache[k] = ov_upload(im));
}
static uint32_t ov_bind(int a, bool pad) {
    const uint32_t* l = binds_of(a, pad);
    uint32_t any = 0;
    for (int k = 0; k < N_BINDS; k++) {
        if (!l[k]) continue;
        uint32_t t = l[k] >> 24;
        if (pad ? t == 5 : t == 1) return l[k];
        if (!pad && t == 2 && !any) any = l[k];
    }
    return any;
}
static float ov_ico(uint32_t code, float x, float y, float h, float a = 1.0f) {
    if (ov_dev == 2) return 0;
    const OvTex* t = ov_icon(code);
    if (!t || !t->h) return 0;
    float w = h * t->w / t->h;
    ov_quad(t->t, x, y, w, h, 0xFFFFFF, a);
    return w;
}
static float ov_ico_w(uint32_t code, float h) { if (ov_dev == 2) return 0; const OvTex* t = ov_icon(code); return t && t->h ? h * t->w / t->h : 0; }
static float ov_prompt(uint32_t code, const char* label, float x, float y) {
    if (ov_dev == 2) return x;
    float tw = ceilf(psp_ui_text_w(0, OV_DS, label)) + 2;
    x -= tw;
    ov_txt(0, OV_DS, label, x, y, (int)tw + 2, 12, 0, 0xFFFFFF);
    float iw = ov_ico_w(code, 11);
    if (iw > 0) { x -= iw + 2; ov_ico(code, x, y + 0.5f, 11); }
    return x - 10;
}

static void ol_leave();
static void ov_close();
static void ov_restart();
static void ov_sub_set(int) { ov_open = true; ov_tab = OV_TAB_MODS; ov_sub = 1; mn_mode = 2; }
static bool lib_need_restart() { return ov_mods_changed; }

#include "ui/overlay_lib.h"

// ---- library mode of the menu
static bool lib_text = false;           // the system keyboard is up for ol_typing
static float lib_mx = -1, lib_my = -1, lib_wheel_acc = 0;
struct LibTouch { SDL_FingerID id; float x0, y0, y; bool moved; };
static std::vector<LibTouch> lib_touch;
static uint32_t lib_pr = 0;
static bool lib_click = false, lib_moved = false;

static void lib_open() {
    ov_open = true; ov_tab = OV_TAB_MODS; ov_sub = 1; ov_confirm = 0; ov_t0 = GetTickCount();
    mn_mode = 2;
    lib_touch.clear(); lib_pr = 0; lib_click = lib_moved = false; lib_wheel_acc = 0;
    ol_enter();
    printf("menu: biblioteca de mods\n"); fflush(stdout);
}
static void ov_close() {   // leave the library, back to the menu page
    if (lb_dl.st == 1) lb_dl_cancel = true;
    ol_leave();
    if (lib_text) { SDL_StopTextInput(); lib_text = false; }
    ov_open = false; ov_confirm = 0;
    if (mn_mode == 2) mn_mode = 0;
    printf("menu: biblioteca cerrada\n"); fflush(stdout);
}
// Android has no in-place restart: the menu offers to close the game, which is opened again
static void ov_restart() { ov_close(); mn_confirm = 2; mn_yes = 0; }
// the player is in the browser or a picker for the library: leaving the app must not stack the pause menu
static bool lib_browser_wait() { return lb_ext_wait != 0 || (lb_overlay == 1 && lb_login_st == 2); }

static void lib_pos(float fx, float fy, float* x, float* y) { *x = (fx * mn_cw - ov_fx) / ov_fs; *y = (fy * mn_ch - ov_fy) / ov_fs; }
static void lib_utf8(const char* s) {
    for (size_t i = 0; s[i];) {
        unsigned char c = (unsigned char)s[i];
        uint32_t u = c, n = 0;
        if (c >= 0xF0) { u = c & 7; n = 3; } else if (c >= 0xE0) { u = c & 15; n = 2; } else if (c >= 0xC0) { u = c & 31; n = 1; }
        i++;
        for (uint32_t k = 0; k < n && s[i]; k++, i++) u = u << 6 | ((unsigned char)s[i] & 63);
        if (u >= 32) ol_char((wchar_t)u);
    }
}

static bool lib_capture(const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_TEXTINPUT: if (ol_wants_chars() && ol_typing) lib_utf8(ev.text.text); return true;
    case SDL_KEYDOWN: {
        SDL_Scancode s = ev.key.keysym.scancode;
        if (ol_typing) {
            if (s == SDL_SCANCODE_BACKSPACE) ol_char(8);
            else if (s == SDL_SCANCODE_RETURN || s == SDL_SCANCODE_KP_ENTER) ol_char(13);
            else if (s == SDL_SCANCODE_ESCAPE || s == SDL_SCANCODE_AC_BACK) ol_char(27);
            else if (s == SDL_SCANCODE_V && (ev.key.keysym.mod & KMOD_CTRL)) { if (char* t = SDL_GetClipboardText()) { lib_utf8(t); SDL_free(t); } }
            return true;
        }
        ov_dev = 0;
        if (ev.key.repeat && !(s == SDL_SCANCODE_UP || s == SDL_SCANCODE_DOWN || s == SDL_SCANCODE_LEFT || s == SDL_SCANCODE_RIGHT)) return true;
        switch (s) {
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: lib_pr |= PB_CRO; break;
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_AC_BACK: case SDL_SCANCODE_BACKSPACE: lib_pr |= PB_CIR; break;
        case SDL_SCANCODE_UP: lib_pr |= PB_UP; break;
        case SDL_SCANCODE_DOWN: lib_pr |= PB_DOWN; break;
        case SDL_SCANCODE_LEFT: lib_pr |= PB_LEFT; break;
        case SDL_SCANCODE_RIGHT: lib_pr |= PB_RIGHT; break;
        case SDL_SCANCODE_F1: ov_close(); mn_close(); break;
        default: break;
        }
        return true;
    }
    case SDL_KEYUP: case SDL_TEXTEDITING: return true;
    case SDL_CONTROLLERBUTTONDOWN:
        ov_dev = 1;
        switch (ev.cbutton.button) {
        case SDL_CONTROLLER_BUTTON_A: lib_pr |= PB_CRO; break;
        case SDL_CONTROLLER_BUTTON_B: lib_pr |= PB_CIR; break;
        case SDL_CONTROLLER_BUTTON_X: lib_pr |= PB_SQU; break;
        case SDL_CONTROLLER_BUTTON_Y: lib_pr |= PB_TRI; break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: lib_pr |= PB_L; break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: lib_pr |= PB_R; break;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: lib_pr |= PB_UP; break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: lib_pr |= PB_DOWN; break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: lib_pr |= PB_LEFT; break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: lib_pr |= PB_RIGHT; break;
        case SDL_CONTROLLER_BUTTON_START: case SDL_CONTROLLER_BUTTON_GUIDE: ov_close(); mn_close(); break;
        default: break;
        }
        return true;
    case SDL_CONTROLLERBUTTONUP: case SDL_CONTROLLERAXISMOTION: return true;
    case SDL_FINGERDOWN: {
        ov_dev = 2; ov_mouse = true;
        float x, y; lib_pos(ev.tfinger.x, ev.tfinger.y, &x, &y);
        lib_touch.push_back({ev.tfinger.fingerId, x, y, y, false});
        lib_mx = x; lib_my = y; lib_moved = true;
        return true;
    }
    case SDL_FINGERMOTION: {
        float x, y; lib_pos(ev.tfinger.x, ev.tfinger.y, &x, &y);
        for (auto& t : lib_touch) if (t.id == ev.tfinger.fingerId) {
            if (fabsf(y - t.y0) > 6 || fabsf(x - t.x0) > 10) t.moved = true;
            if (t.moved) { lib_wheel_acc += y - t.y; }   // dragging scrolls: 30 frame pixels make one wheel step
            t.y = y;
        }
        return true;
    }
    case SDL_FINGERUP: {
        float x, y; lib_pos(ev.tfinger.x, ev.tfinger.y, &x, &y);
        for (size_t i = 0; i < lib_touch.size(); i++) if (lib_touch[i].id == ev.tfinger.fingerId) {
            bool tap = !lib_touch[i].moved;
            lib_touch.erase(lib_touch.begin() + i);
            if (tap) { lib_mx = x; lib_my = y; lib_click = true; lib_moved = true; }
            break;
        }
        return true;
    }
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEMOTION: {
        if ((ev.type == SDL_MOUSEMOTION ? ev.motion.which : ev.button.which) == SDL_TOUCH_MOUSEID) return true;
        int ww = 1, wh = 1;
        SDL_GetWindowSize(ventana, &ww, &wh);
        int px = ev.type == SDL_MOUSEMOTION ? ev.motion.x : ev.button.x, py = ev.type == SDL_MOUSEMOTION ? ev.motion.y : ev.button.y;
        lib_pos((float)px / std::max(1, ww), (float)py / std::max(1, wh), &lib_mx, &lib_my);
        ov_dev = 0; ov_mouse = true; lib_moved = true;
        if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) lib_click = true;
        if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_RIGHT) lib_pr |= PB_CIR;
        return true;
    }
    case SDL_MOUSEWHEEL: ov_dev = 0; lib_wheel_acc += ev.wheel.y * 30.0f; return true;
    default: return false;
    }
}

// held directions with repeat (keyboard arrows, d-pad, left stick), as the menu's
static uint32_t lib_dirs() {
    static int prev = 0;
    static unsigned next = 0;
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    int d = 0;
    if (!ol_typing) {
        if (k[SDL_SCANCODE_UP]) d = 1; else if (k[SDL_SCANCODE_DOWN]) d = 2; else if (k[SDL_SCANCODE_LEFT]) d = 3; else if (k[SDL_SCANCODE_RIGHT]) d = 4;
    }
    for (auto* p : pads) {
        if (!p || d) continue;
        auto B = [&](SDL_GameControllerButton x) { return SDL_GameControllerGetButton(p, x) != 0; };
        float ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f, ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
        if (B(SDL_CONTROLLER_BUTTON_DPAD_UP) || ay < -0.6f) d = 1; else if (B(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ay > 0.6f) d = 2;
        else if (B(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || ax < -0.6f) d = 3; else if (B(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || ax > 0.6f) d = 4;
    }
    unsigned now = mn_ms();
    bool fire = d && d == prev && now >= next;   // the first press comes from the button event
    if (d != prev) next = now + 380; else if (fire) next = now + 90;
    prev = d;
    static const uint32_t B[5] = {0, PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT};
    return fire ? B[d] : 0;
}

// one step of the library: input as the overlay's ov_step does it for the library page
static void lib_step() {
    uint32_t pr = lib_pr | lib_dirs();
    lib_pr = 0;
    int wheel = 0;
    if (fabsf(lib_wheel_acc) >= 30) { wheel = (int)(lib_wheel_acc / 30); lib_wheel_acc -= wheel * 30.0f; }
    bool click = lib_click, moved = lib_moved;
    lib_click = lib_moved = false;
    if (pr) ov_mouse = false;
    if (click || wheel) ov_mouse = true;
    // the system keyboard follows the library's typing state (touch and mouse; the controller uses the library's own)
    bool want = ol_typing && ov_dev != 1;
    if (want != lib_text) { lib_text = want; if (want) SDL_StartTextInput(); else SDL_StopTextInput(); }
    if (ov_confirm) {
        bool in0 = lib_my >= 152 && lib_my < 167 && lib_mx >= 156 && lib_mx < 236, in1 = lib_my >= 152 && lib_my < 167 && lib_mx >= 244 && lib_mx < 324;
        if (pr & (PB_LEFT | PB_RIGHT)) ov_yes = !ov_yes;
        if ((pr & PB_CRO) || (click && (in0 || in1))) { bool yes = click ? in0 : ov_yes != 0; int c = ov_confirm; ov_confirm = 0; if (yes && c >= 7 && c <= 9) ol_confirm(c); }
        else if (pr & PB_CIR) ov_confirm = 0;
        return;
    }
    OvIn in = {pr, click, false, moved, !lib_touch.empty(), lib_mx, lib_my, wheel};
    if (ol_modal_step(in)) return;
    // touch: the Back button of the title row (drawn by lib_draw) leaves
    if (click && lib_my >= OV_PY + 4 && lib_my < OV_PY + 22 && lib_mx >= OV_PX + OV_PW - 86 && lib_mx < OV_PX + OV_PW - 10) { ov_close(); return; }
    ol_step(in);
}

static void lib_draw(int cw, int ch) {
    ov_fs = std::min(cw / 480.0f, ch / 272.0f);
    ov_fx = (cw - 480 * ov_fs) * 0.5f; ov_fy = (ch - 272 * ov_fs) * 0.5f; ov_ch = ch;
    ov_white = mn_white;
    mn_rect(0, 0, mn_vw, mn_vh, 0x002757, 0.65f);
    ov_spr(OP_PANEL, OV_PX, OV_PY, OV_PW, OV_PH);
    ov_spr(OP_TITLE, OV_PX + 6, OV_PY + 5, 180, 16);
    ov_txt(1, 0.72f, ov_s("MOD LIBRARY", "BIBLIOTECA"), OV_PX + 14, OV_PY + 5, 150, 16, 0, 0xFFFFFF);
    bool pad = ov_pad();
    {
        float x = OV_PX + OV_PW - 12;
        if (ov_dev == 2) {   // touch: a Back button where the prompts go
            ov_spr(OP_BUTTON, x - 70, OV_PY + 6, 70, 14, 0.8f);
            ov_txt(0, 0.5f, ov_s("Back", "Volver"), x - 70, OV_PY + 6, 70, 14, 1, 0xFFFFFF);
        } else {
            x = ov_prompt(ov_bind(A_M_BACK, pad), ov_s("Back", "Volver"), x, OV_PY + 7);
            ov_prompt(ov_bind(A_M_ACCEPT, pad), ov_s("Accept", "Aceptar"), x, OV_PY + 7);
        }
    }
    float pulse = 0.55f + 0.45f * sinf((GetTickCount() - ov_t0) * 0.006f);
    ol_draw(pad);
    bool need = ov_mods_changed, bon = !ov_confirm && (ov_mouse ? ov_hover == 0 : ov_row == 0);
    if (need && !(GetTickCount() < ov_note_t)) ov_txt(0, OV_TS * 0.9f, ov_s("Restart required", "Reinicio requerido"), OV_PX + 12, OV_BY, 150, OV_BH, 0, 0xFFA300, pulse);
    ov_spr(OP_BUTTON, OV_BX, OV_BY, OV_BW, OV_BH, bon || need ? 1.0f : 0.45f);
    ov_txt(0, OV_TS, ov_s("Restart", "Reiniciar"), OV_BX, OV_BY, OV_BW, OV_BH, 1, bon ? 0xEF3300 : need ? 0xFFA300 : 0xFFFFFF);
    ol_draw_modal();
    if (ov_confirm) {
        ov_spr(OP_DIALOG, 140, 92, 200, 80);
        std::string q, sub, yes = ov_s("Yes", "Sí");
        ol_confirm_text(ov_confirm, q, sub, yes);
        float qy = 99;
        for (const std::string& l : ov_wrap(q, OV_TS, 180, 3)) { ov_txt(0, OV_TS, l, 150, qy, 180, 12, 1, 0xFFFFFF); qy += 12; }
        if (!sub.empty()) for (const std::string& l : ov_wrap(sub, 0.5f, 180, 3)) { ov_txt(0, 0.5f, l, 150, qy + 1, 180, 10, 1, 0x9DB4D6); qy += 10; }
        for (int k = 0; k < 2; k++) {
            bool on = (k == 0) == (ov_yes != 0);
            float x = k == 0 ? 156.0f : 244.0f;
            ov_spr(OP_BUTTON, x, 152, 80, 15, on ? 1.0f : 0.35f);
            ov_txt(0, OV_TS, k == 0 ? yes : ov_s("No", "No"), x, 152, 80, 15, 1, on ? 0xEF3300 : 0xFFFFFF);
        }
    }
}
