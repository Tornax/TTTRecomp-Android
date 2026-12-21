// Native Vulkan window presentation, touch controls, loading wheel and F1 menu UI helpers.
// Included by window_sdl.inc (SDL2 / Android / Termux / Linux) and window.cpp (Win32) after
// #define TTT_VK_IMPL + #include "gpu/vk.h" + #include "gpu/vk_ubo.h".
#pragma once

static uint32_t vkw_sw_tex = 0;
static int vkw_sw_w = 0, vkw_sw_h = 0;

// UI pass state on the window command recorder
static int vkw_ui_cw = 1, vkw_ui_ch = 1;
static bool vkw_ui_sc_on = false;
static int vkw_ui_sc[4] = {0, 0, 1, 1};

// Upload software BGRA canvas (0x00RRGGBB host words -> little-endian B,G,R,A bytes) into a Vulkan RGBA8 texture.
// VKP_PRES draws it with bgr=1 to swizzle B<->R cleanly.
static uint32_t vk_win_sw_upload(const uint32_t* px, int w, int h) {
    if (!px || w < 1 || h < 1) return vk_dummy_black();
    if (!vkw_sw_tex) vkw_sw_tex = vk_tex_alloc_id();
    if (w != vkw_sw_w || h != vkw_sw_h) {
        vkw_sw_w = w; vkw_sw_h = h;
        vk_tex_create(vkw_sw_tex, w, h, 1, VKF_RGBA8,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1, false);
    }
    vk_tex_upload(vk_rec_win(), vkw_sw_tex, 0, 0, 0, w, h, px, w, false, true);
    return vkw_sw_tex;
}

// Upload a BGRA Win32 DIB (OSK / busy panel) into a Vulkan RGBA8 texture (converting B<->R and premultiplying alpha).
static void vk_win_upload_bgra_pm(uint32_t* texId, const uint32_t* bgra, int w, int h) {
    if (!texId || !bgra || w < 1 || h < 1) return;
    if (!*texId) *texId = vk_tex_alloc_id();
    VkTexObj* t = vk_tex_get(*texId);
    if (!t || !t->img || t->w != w || t->h != h) {
        vk_tex_create(*texId, w, h, 1, VKF_RGBA8,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1, false);
        vk_tex_sampler_set(*texId, 1, 1, 0, 0, 0, 1.0f, 0.0f, 0);
    }
    size_t n = (size_t)w * (size_t)h;
    std::vector<uint32_t> pm(n);
    for (size_t i = 0; i < n; i++) {
        uint32_t v = bgra[i], a = v >> 24;
        uint32_t r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
        pm[i] = (r * a / 255) | ((g * a / 255) << 8) | ((b * a / 255) << 16) | (a << 24);
    }
    vk_tex_upload(vk_rec_win(), *texId, 0, 0, 0, w, h, pm.data(), w, false, true);
}

static bool opt_vk_pres_on() {
    static int abv = -1, v = -1;
    if (abv < 0) { const char* e = getenv("TTT_AB"); abv = e && *e ? 1 : 0; }
    if (v < 0 || abv) { const char* e = getenv("TTT_VK_OPT_PRES"); v = e && *e ? atoi(e) : 1; }
    return v > 0;
}

// Present a game frame texture (or software canvas) onto the current swapchain / headless render pass.
static void vk_pres_draw(uint32_t texId, int tw, int th, float su, float sv,
                         int dx, int dy, int dw, int dh, int cw, int ch,
                         int filtroModo, float sharp, float tramo0, float tramo1,
                         float veil, bool bgr) {
    if (!vk_ready() || dw < 1 || dh < 1) return;
    VkRec& rec = vk_rec_win();
    if (!texId) texId = vk_dummy_black();

    // Update sampler filter for presentation (0 = nearest, 1/2 = linear)
    uint8_t flt = (filtroModo == 0) ? 0 : 1;
    vk_tex_sampler_set(texId, flt, flt, 0, 0, 0, 1.0f, 0.0f, 0);

    // Ensure source texture is readable (no-op if already SHADER_READ_ONLY_OPTIMAL, avoiding pass split)
    vk_prepare_sampled(rec, &texId, 1);
    vk_ensure_pass_swap(rec);
    if (!rec.inPass) return;

    float ftw = (float)std::max(1, tw), fth = (float)std::max(1, th);
    float rx = su * ftw * tramo1 / (float)dw;
    float ry = sv * fth / (float)dh;

    VkProgId prog = VKP_PRES;
    VkBuffer uboBuf = VK_NULL_HANDLE;
    uint32_t uboOff = 0;
    size_t uboSz = 0;

    bool fastOk = opt_vk_pres_on() && veil <= 0.0f && !bgr && (filtroModo < 2 || (rx <= 1.25f && ry <= 1.25f));
    if (fastOk) {
        prog = (filtroModo < 2) ? VKP_PRES_BIL : (sharp > 0.0f ? VKP_PRES_CR1 : VKP_PRES_CR0);
        VkUboPresFast uf{};
        uf.tc_off[0] = tramo0 * su * ftw; uf.tc_off[1] = 0.0f;
        uf.tc_scale[0] = tramo1 * su * ftw; uf.tc_scale[1] = sv * fth;
        uf.inv_tex[0] = 1.0f / ftw; uf.inv_tex[1] = 1.0f / fth;
        uf.tc_max[0] = su * ftw - 0.5f; uf.tc_max[1] = sv * fth - 0.5f;
        uf.sharp_d[0] = std::max(rx, 1.0f); uf.sharp_d[1] = std::max(ry, 1.0f);
        uf.nitidez = sharp;
        uboSz = sizeof(uf);
        if (!vk_upload_ubo(rec, &uf, uboSz, &uboBuf, &uboOff)) return;
    } else {
        VkUboPres u{};
        u.esc_uv[0] = su; u.esc_uv[1] = sv;
        u.tam_tex[0] = ftw; u.tam_tex[1] = fth;
        u.razon[0] = rx; u.razon[1] = ry;
        u.tramo[0] = tramo0; u.tramo[1] = tramo1;
        u.nitidez = sharp;
        u.velo = veil;
        u.modo = filtroModo;
        u.bgr = bgr ? 1 : 0;
        uboSz = sizeof(u);
        if (!vk_upload_ubo(rec, &u, uboSz, &uboBuf, &uboOff)) return;
    }

    VkPipeKey pk{};
    pk.prog = (uint16_t)prog;
    pk.vtxType = VKV_NONE;
    pk.topology = 0;
    pk.colorFmt = (uint8_t)rec.curColFmtId;
    pk.depthFmt = VKF_NONE;
    pk.samples = 1;
    pk.colorMask = 0xF;
    pk.blendEn = 0;

    VkPipeline pipe = vk_pipe_get_rec(rec, pk, rec.curRp);
    if (!pipe) return;
    VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;
    if (rec.curPipe != pipe) {
        vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        rec.curPipe = pipe;
        rec.curProg = (uint16_t)prog;
    }
    vk_desc_bind(rec, prog, &texId, 1, uboSz, uboOff, uboBuf);
    int sx = std::max(0, dx), sy = std::max(0, dy);
    int sw = std::min(cw, dx + dw) - sx, sh = std::min(ch, dy + dh) - sy;
    if (sw < 1 || sh < 1) return;
    vk_bind_dyn_state_rec(rec, (float)dx, (float)dy, (float)dw, (float)dh, sx, sy, sw, sh);
    vkf::vkCmdDraw(cmd, 3, 1, 0, 0);
}

// Draw a touch control disc (dark shadow + colored ring/glyph) with tight top-left Vulkan scissor.
static void vk_touch_disc(int cw, int ch, float aspect, float x, float y, float r, int sym,
                          float cr, float cg, float cb, float al, float ka) {
    if (!vk_ready() || cw < 1 || ch < 1) return;
    VkRec& rec = vk_rec_win();
    vk_ensure_pass_swap(rec);
    if (!rec.inPass) return;

    VkPipeKey pk{};
    pk.prog = VKP_TOUCH;
    pk.vtxType = VKV_NONE;
    pk.topology = 0;
    pk.colorFmt = (uint8_t)rec.curColFmtId;
    pk.depthFmt = VKF_NONE;
    pk.samples = 1;
    pk.colorMask = 0xF;
    pk.blendEn = 1;
    pk.srcCol = VK_BLEND_FACTOR_SRC_ALPHA;
    pk.dstCol = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    pk.colOp = VK_BLEND_OP_ADD;
    pk.srcAlp = VK_BLEND_FACTOR_SRC_ALPHA;
    pk.dstAlp = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    pk.alpOp = VK_BLEND_OP_ADD;

    VkPipeline pipe = vk_pipe_get(pk, rec.curRp);
    if (!pipe) return;
    VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;

    float sr = r * 1.05f;
    float hx = sr * (sym == 5 ? 1.6f : 1.0f) + 0.004f;
    float hy = sr + 0.004f;
    float kx = (float)cw / std::max(0.001f, aspect), ky = (float)ch;
    int sx = (int)floorf((x - hx) * kx) - 1;
    int sy = (int)floorf((y - hy) * ky) - 1; // Top-left Vulkan origin!
    int sw = (int)ceilf(2.0f * hx * kx) + 3;
    int sh = (int)ceilf(2.0f * hy * ky) + 3;
    int x0 = std::max(0, sx), y0 = std::max(0, sy);
    int x1 = std::min(cw, sx + sw), y1 = std::min(ch, sy + sh);
    if (x1 <= x0 || y1 <= y0) return;

    auto emit = [&](float rad, int s, float r0, float g0, float b0, float a0) {
        VkUboTouch u{};
        u.c[0] = x; u.c[1] = y; u.r = rad; u.aspect = aspect;
        u.col[0] = r0; u.col[1] = g0; u.col[2] = b0; u.col[3] = a0;
        u.sym = s;
        VkBuffer uboBuf = VK_NULL_HANDLE;
        uint32_t uboOff = 0;
        if (!vk_upload_ubo(rec, &u, sizeof(u), &uboBuf, &uboOff)) return;
        if (rec.curPipe != pipe) {
            vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
            rec.curPipe = pipe;
            rec.curProg = VKP_TOUCH;
        }
        vk_desc_bind(rec, VKP_TOUCH, nullptr, 0, sizeof(u), uboOff, uboBuf);
        vk_bind_dyn_state(cmd, 0.0f, 0.0f, (float)cw, (float)ch, x0, y0, x1 - x0, y1 - y0);
        vkf::vkCmdDraw(cmd, 3, 1, 0, 0);
    };

    emit(sr, sym == 5 ? 5 : 0, 0.0f, 0.0f, 0.0f, std::min(1.0f, 0.3f * ka));
    emit(r, sym, cr, cg, cb, std::min(1.0f, al * ka));
}

// Upload premultiplied RGBA8 texture (with mipmaps) for F1 menu / overlay / FPS UI.
static uint32_t vk_ui_upload_pm(const uint32_t* straightRgba, int w, int h) {
    if (!vk_ready() || !straightRgba || w < 1 || h < 1) return 0;
    uint32_t id = vk_tex_alloc_id();
    if (!id) return 0;
    int mips = 1, m = std::max(w, h);
    while (m > 1) { m >>= 1; mips++; }
    if (!vk_tex_create(id, w, h, mips, VKF_RGBA8,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 1, false)) {
        vk_tex_free(id);
        return 0;
    }
    vk_tex_sampler_set(id, 1, 1, mips > 1 ? 2 : 0, 0, 0, 1.0f, 0.0f, mips - 1);
    size_t n = (size_t)w * (size_t)h;
    std::vector<uint32_t> pm(n);
    for (size_t i = 0; i < n; i++) {
        uint32_t v = straightRgba[i], a = v >> 24;
        pm[i] = ((v & 255) * a / 255) | (((v >> 8) & 255) * a / 255) << 8 | (((v >> 16) & 255) * a / 255) << 16 | (a << 24);
    }
    vk_tex_upload(vk_rec_win(), id, 0, 0, 0, w, h, pm.data(), w, mips > 1, true);
    return id;
}

static void vk_ui_begin(int cw, int ch) {
    vkw_ui_cw = std::max(1, cw);
    vkw_ui_ch = std::max(1, ch);
    vkw_ui_sc_on = false;
    vkw_ui_sc[0] = 0; vkw_ui_sc[1] = 0; vkw_ui_sc[2] = vkw_ui_cw; vkw_ui_sc[3] = vkw_ui_ch;
}

static void vk_ui_scissor(int x, int y, int w, int h) {
    vkw_ui_sc_on = true;
    int x0 = std::max(0, x), y0 = std::max(0, y);
    int x1 = std::min(vkw_ui_cw, x + w), y1 = std::min(vkw_ui_ch, y + h);
    vkw_ui_sc[0] = x0;
    vkw_ui_sc[1] = y0;
    vkw_ui_sc[2] = std::max(0, x1 - x0);
    vkw_ui_sc[3] = std::max(0, y1 - y0);
}

static void vk_ui_scissor_off() {
    vkw_ui_sc_on = false;
    vkw_ui_sc[0] = 0; vkw_ui_sc[1] = 0; vkw_ui_sc[2] = vkw_ui_cw; vkw_ui_sc[3] = vkw_ui_ch;
}

static void vk_ui_end() {
    vk_ui_scissor_off();
}

// Draw a premultiplied UI quad at window pixel rect (X0, Y0) .. (X1, Y1) with top-left origin.
static void vk_ui_quad_px(uint32_t texId, float X0, float Y0, float X1, float Y1, uint32_t rgb, float a) {
    if (!vk_ready() || vkw_ui_cw < 1 || vkw_ui_ch < 1) return;
    if (vkw_ui_sc_on && (vkw_ui_sc[2] < 1 || vkw_ui_sc[3] < 1)) return;
    VkRec& rec = vk_rec_win();
    if (!texId) texId = vk_dummy_white();
    vk_prepare_sampled(rec, &texId, 1);
    vk_ensure_pass_swap(rec);
    if (!rec.inPass) return;

    VkUboUi u{};
    // Vulkan NDC: x in [-1, 1] left->right, y in [-1, 1] top->bottom
    u.r[0] = X0 / (float)vkw_ui_cw * 2.0f - 1.0f;
    u.r[1] = Y0 / (float)vkw_ui_ch * 2.0f - 1.0f;
    u.r[2] = X1 / (float)vkw_ui_cw * 2.0f - 1.0f;
    u.r[3] = Y1 / (float)vkw_ui_ch * 2.0f - 1.0f;
    u.k[0] = ((rgb >> 16) & 255) / 255.0f;
    u.k[1] = ((rgb >> 8) & 255) / 255.0f;
    u.k[2] = (rgb & 255) / 255.0f;
    u.k[3] = a;

    VkBuffer uboBuf = VK_NULL_HANDLE;
    uint32_t uboOff = 0;
    if (!vk_upload_ubo(rec, &u, sizeof(u), &uboBuf, &uboOff)) return;

    VkPipeKey pk{};
    pk.prog = VKP_UI;
    pk.vtxType = VKV_NONE;
    pk.topology = 0;
    pk.colorFmt = (uint8_t)rec.curColFmtId;
    pk.depthFmt = VKF_NONE;
    pk.samples = 1;
    pk.colorMask = 0xF;
    pk.blendEn = 1;
    pk.srcCol = VK_BLEND_FACTOR_ONE;
    pk.dstCol = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    pk.colOp = VK_BLEND_OP_ADD;
    pk.srcAlp = VK_BLEND_FACTOR_ONE;
    pk.dstAlp = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    pk.alpOp = VK_BLEND_OP_ADD;

    VkPipeline pipe = vk_pipe_get(pk, rec.curRp);
    if (!pipe) return;
    VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;
    if (rec.curPipe != pipe) {
        vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        rec.curPipe = pipe;
        rec.curProg = VKP_UI;
    }
    vk_desc_bind(rec, VKP_UI, &texId, 1, sizeof(u), uboOff, uboBuf);
    int sx = vkw_ui_sc_on ? vkw_ui_sc[0] : 0;
    int sy = vkw_ui_sc_on ? vkw_ui_sc[1] : 0;
    int sw = vkw_ui_sc_on ? vkw_ui_sc[2] : vkw_ui_cw;
    int sh = vkw_ui_sc_on ? vkw_ui_sc[3] : vkw_ui_ch;
    vk_bind_dyn_state(cmd, 0.0f, 0.0f, (float)vkw_ui_cw, (float)vkw_ui_ch, sx, sy, sw, sh);
    vkf::vkCmdDraw(cmd, 6, 1, 0, 0);
}

// Loading wheel: 8 spinning orange dots at the bottom-right corner.
static void vk_wait_wheel(int cw, int ch, unsigned ticksMs) {
    if (!vk_ready() || cw < 1 || ch < 1) return;
    vk_ui_begin(cw, ch);
    int s = ch / 90 < 3 ? 3 : ch / 90, r = s * 3;
    int cx = cw - r - s * 5, cy = ch - r - s * 5;
    unsigned p = (ticksMs / 100u) % 8u;
    for (int i = 0; i < 8; i++) {
        float a = 1.5707963f - 6.2831853f * (float)i / 8.0f;
        float v = 1.0f - 0.11f * (float)((p - (unsigned)i + 8u) % 8u);
        uint32_t R = (uint32_t)std::clamp((int)(v * 255.0f), 0, 255);
        uint32_t G = (uint32_t)std::clamp((int)(v * 0.55f * 255.0f), 0, 255);
        uint32_t B = (uint32_t)std::clamp((int)(v * 0.10f * 255.0f), 0, 255);
        float x0 = (float)(cx + (int)(cosf(a) * (float)r) - s / 2);
        float y0 = (float)(cy - (int)(sinf(a) * (float)r) - s / 2);
        vk_ui_quad_px(vk_dummy_white(), x0, y0, x0 + (float)s, y0 + (float)s, (R << 16) | (G << 8) | B, 1.0f);
    }
    vk_ui_end();
}

// Optional headless screenshot capture (TTT_VK_DUMP_PPM=/path/to/out.ppm, TTT_VK_DUMP_FRAME=N). N counts frames of combat
// (win_game_frames), not window paints: loading takes a different time on each run, the fight does not.
static int win_game_frames = 0;
static void vk_headless_dump_maybe() {
    static int st = -1, target = 180;
    static const char* path = nullptr;
    if (st < 0) {
        path = getenv("TTT_VK_DUMP_PPM");
        st = (path && *path && vk_native_headless()) ? 1 : 0;
        if (st) {
            const char* fe = getenv("TTT_VK_DUMP_FRAME");
            if (fe && atoi(fe) > 0) target = atoi(fe);
        }
    }
    if (st != 1) return;
    if (win_game_frames < target) return;
    st = 2; // dump once
    uint32_t hid = vk_headless_tex();
    VkTexObj* t = vk_tex_get(hid);
    if (!t || !t->img || t->w < 1 || t->h < 1) return;
    std::vector<uint8_t> rgba((size_t)t->w * (size_t)t->h * 4);
    vk_copy_img_to_buf(vk_rec_win(), hid, 0, 0, t->w, t->h, rgba.data());
    FILE* f = fopen(path, "wb");
    if (!f) { printf("vk: no pude abrir %s para volcado\n", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", t->w, t->h);
    std::vector<uint8_t> rgb((size_t)t->w * (size_t)t->h * 3);
    for (size_t i = 0, n = (size_t)t->w * (size_t)t->h; i < n; i++) {
        rgb[i * 3 + 0] = rgba[i * 4 + 0];
        rgb[i * 3 + 1] = rgba[i * 4 + 1];
        rgb[i * 3 + 2] = rgba[i * 4 + 2];
    }
    fwrite(rgb.data(), 1, rgb.size(), f);
    fclose(f);
    printf("vk: volcado headless guardado en %s (%dx%d, cuadro %d)\n", path, t->w, t->h, win_game_frames);
    fflush(stdout);
}
