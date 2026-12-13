#pragma once
// Native Vulkan 1.1+ PSP-GE & Post-Processing Renderer for TTTRecomp.
// Separate backend parallel to gpu_gl.h: makes ZERO OpenGL calls, uses vk.h + vk_ubo.h directly.
// Included inside gpu_gl.h (#if TTT_HAS_GL) so it shares pure-CPU GE/scene/cel/water/fx state cleanly.

#if TTT_HAS_GL

// ---- Helpers: IEEE-754 float32 -> float16 (for RGBA16F haze jitter upload) ----
static inline uint16_t vkr_f32_to_f16(float f) {
    uint32_t x;
    memcpy(&x, &f, 4);
    uint32_t s = (x >> 16) & 0x8000u;
    int32_t e = (int32_t)((x >> 23) & 0xFFu) - 127 + 15;
    uint32_t m = x & 0x7FFFFFu;
    if (e <= 0) {
        if (e < -10) return (uint16_t)s;
        m = (m | 0x800000u) >> (1 - e);
        return (uint16_t)(s | ((m + 0x1000u) >> 13));
    }
    if (e >= 31) return (uint16_t)(s | 0x7C00u);
    return (uint16_t)(s | ((uint32_t)e << 10) | ((m + 0x1000u) >> 13));
}

// ---- PSP/GL -> Vulkan enum translation ----
static inline uint8_t vkr_cmp(int f) {
    static const uint8_t T[8] = {
        VK_COMPARE_OP_NEVER, VK_COMPARE_OP_ALWAYS, VK_COMPARE_OP_EQUAL, VK_COMPARE_OP_NOT_EQUAL,
        VK_COMPARE_OP_LESS, VK_COMPARE_OP_LESS_OR_EQUAL, VK_COMPARE_OP_GREATER, VK_COMPARE_OP_GREATER_OR_EQUAL
    };
    return T[f & 7];
}
static inline uint8_t vkr_st_op(int o) {
    static const uint8_t T[8] = {
        VK_STENCIL_OP_KEEP, VK_STENCIL_OP_ZERO, VK_STENCIL_OP_REPLACE, VK_STENCIL_OP_INVERT,
        VK_STENCIL_OP_INCREMENT_AND_CLAMP, VK_STENCIL_OP_DECREMENT_AND_CLAMP, VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP
    };
    return T[o & 7];
}
static inline uint8_t vkr_bl_eq(int e) {
    static const uint8_t T[8] = {
        VK_BLEND_OP_ADD, VK_BLEND_OP_SUBTRACT, VK_BLEND_OP_REVERSE_SUBTRACT, VK_BLEND_OP_MIN,
        VK_BLEND_OP_MAX, VK_BLEND_OP_SUBTRACT, VK_BLEND_OP_ADD, VK_BLEND_OP_ADD
    };
    return T[e & 7];
}
static inline uint8_t vkr_bl_fac(int f, bool src, bool* doubled) {
    switch (f) {
    case 0: return src ? VK_BLEND_FACTOR_DST_COLOR : VK_BLEND_FACTOR_SRC_COLOR;
    case 1: return src ? VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR : VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case 2: return VK_BLEND_FACTOR_SRC_ALPHA;
    case 3: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case 4: return VK_BLEND_FACTOR_DST_ALPHA;
    case 5: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case 6: *doubled = true; return VK_BLEND_FACTOR_SRC_ALPHA;
    case 7: *doubled = true; return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case 8: glr_warning("factor alfa destino doble sin equivalente", f); return VK_BLEND_FACTOR_DST_ALPHA;
    case 9: glr_warning("factor alfa destino doble sin equivalente", f); return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    default: return VK_BLEND_FACTOR_CONSTANT_COLOR;
    }
}
static inline uint8_t vkr_s1(uint8_t f) {
    if (f == VK_BLEND_FACTOR_SRC_ALPHA) return VK_BLEND_FACTOR_SRC1_ALPHA;
    if (f == VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA) return VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
    return f;
}

static inline uint32_t vkr_col(const DestGL* d) { return d->mfbo ? d->mcol : d->tex; }
static inline uint32_t vkr_dep(const DestGL* d) { return d->mfbo ? d->mdep : d->dtex; }
static inline int vkr_h(const DestGL* d) { return d->mfbo ? d->mh : d->h; }

static const VkImageUsageFlags VKR_COL_USAGE =
    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
static const VkImageUsageFlags VKR_DEP_USAGE =
    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
static const VkImageUsageFlags VKR_TEX_USAGE =
    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

// ---- Persistent Vulkan GPU renderer state ----
static bool vkr_inited = false;
static uint32_t vkr_ramp = 0;      // 16x256 TPAL cel ramp
static uint32_t vkr_metal = 0;     // 1024x1024 BT3 metal atlas
static uint32_t vkr_copy = 0;      // screen copy texture (ABSDIFF / self-read / post-fx)
static int vkr_copy_w = 0, vkr_copy_h = 0;
static uint32_t vkr_mc_tex[4] = {};
static int vkr_mc_w[4] = {}, vkr_mc_h[4] = {}, vkr_mc_next = 0;

// Soft shadow occupancy map & silhouette pre-blur
static uint32_t vkr_occ_tex = 0;
static int vkr_occ_w = 0, vkr_occ_h = 0, vkr_occ_key[3] = {-1, -1, -1};
static uint32_t vkr_occ_fno = 0xFFFFFFFFu;
struct VkPfE { uint32_t src = 0, tex = 0; int cm = 0, sh = 0, tw = 0, th = 0, bw = 0, bh = 0; uint32_t gen = 0; };
static VkPfE vkr_pf_c[8];
static int vkr_pf_n = 0, vkr_pf_rr = 0;
static uint32_t vkr_pf_bind = 0;

// Helper copy textures: alpha keep, alternate views, 3D map select, water mask keep, bars behind fighters
static uint32_t vkr_ak_tex = 0; static int vkr_ak_w = 0, vkr_ak_h = 0; static bool vkr_ak_saved = false;
static uint32_t vkr_sv_tex = 0; static int vkr_sv_w = 0, vkr_sv_h = 0;
static uint32_t vkr_m3_tex[3] = {}; static int vkr_m3_w = 0, vkr_m3_h = 0;
static uint32_t vkr_wk_tex = 0; static int vkr_wk_w = 0, vkr_wk_h = 0; static uint32_t vkr_wk_f = 0xFFFFFFF0u;
static uint32_t vkr_bk_tex[4] = {}; static int vkr_bk_w = 0, vkr_bk_h = 0; static bool vkr_bk_ok = false; static DestGL* vkr_bk_d = nullptr;
static uint32_t vkr_kk_tex = 0, vkr_kk_dep = 0; static int vkr_kk_w = 0, vkr_kk_h = 0; static bool vkr_kk_ok = false;

// Bloom 4x & soft bloom pyramid
static uint32_t vkr_fx_btex[2] = {}; static int vkr_fx_bw = 0, vkr_fx_bh = 0;
static uint32_t vkr_fx_ptex[8] = {}; static int vkr_fx_pw[8] = {}, vkr_fx_ph[8] = {}, vkr_fx_plv = 0, vkr_fx_pvw = 0, vkr_fx_pvh = 0;

// Atmosphere & haze & animation effects trail ring
static uint32_t vkr_at_tex[8] = {}; static int vkr_at_w[8] = {}, vkr_at_h[8] = {};
static uint32_t vkr_at_stex[2] = {}; static int vkr_at_cur = 0;
static uint32_t vkr_hz_tex = 0; static int vkr_hz_w = 0, vkr_hz_h = 0;
static uint32_t vkr_afx_rtex[AFX_RN] = {}; static int vkr_afx_rw = 0, vkr_afx_rh = 0, vkr_afx_ri = 0;

// FXAA, smooth motion, planet burst
static uint32_t vkr_fxaa_tex[2] = {}; static int vkr_fxaa_w = 0, vkr_fxaa_h = 0, vkr_fxaa_k = 0;
static uint32_t vkr_sm_scn_tex = 0; static int vkr_sm_scn_w = 0, vkr_sm_scn_h = 0;
static uint32_t vkr_sm_mtex = 0; static int vkr_sm_mw = 0, vkr_sm_mh = 0, vkr_sm_mms = -1;
static uint32_t vkr_sm_otex[2] = {}; static int vkr_sm_ow = 0, vkr_sm_oh = 0, vkr_sm_ok = 0;
static uint32_t vkr_pb_ctex = 0, vkr_pb_dep = 0, vkr_pb_tex[9] = {};
static int vkr_pb_w = 0, vkr_pb_h = 0, vkr_pb_gen = 0;

// Live palette pool (16 x 256x1 RGBA8)
static uint32_t vkr_pal_pool[16] = {};
static uint32_t vkr_pal_h[16] = {};
static int vkr_pal_next = 0, vkr_pal_last = -1;

// Active GE draw state (replaces GL shadow state cleanly in Vulkan)
struct VkGeState {
    VkPipeKey pk{};
    VkUboGlrFull uFull{};
    VkUboGlrLite uLite{};
    VkUboGlrLitec uLitec{};
    uint32_t tex0 = 0;
    uint32_t pal0 = 0;
    uint32_t dst0 = 0;
    uint32_t occ0 = 0;
    uint32_t texm[7] = {};
    int scX = 0, scY = 0, scW = 0, scH = 0;
    float blendConst[4] = {0, 0, 0, 0};
    float biasConst = 0.0f, biasSlope = 0.0f;
    uint32_t stRef = 0, stCmpMask = 0xFF, stWriteMask = 0xFF;
    bool liteOk = false, litecOk = false, softOn = false;
    bool pendAbs = false, pendSelf = false;
    bool mzbOn = false;
    uint8_t mzbDf = 0;
    bool cleared = false;
    uint32_t clrMode = 0;
};
static VkGeState vks;

// ---- Ensure utility texture exists at desired size/format ----
static uint32_t vkr_ensure_tex(uint32_t& id, int w, int h, VkFmtId fmt, VkImageUsageFlags usage, int samples = 1, bool linear = false, bool isTarget = true) {
    if (!id) id = vk_tex_alloc_id();
    VkTexObj* t = vk_tex_get(id);
    if (!t) return 0;
    if (!t->img || t->w != w || t->h != h || t->fmtId != fmt || t->samples != samples) {
        vk_tex_create(id, w, h, 1, fmt, usage, samples, isTarget);
    }
    vk_tex_sampler_set(id, linear ? 1 : 0, linear ? 1 : 0, 0, 0, 0, 1.0f, 0.0f, 0);
    return id;
}

static bool vkr_init() {
    if (vkr_inited) return true;
    if (!vk_ready()) return false;
    VkRec& rec = vk_rec_gpu();
    // TPAL ramp 16x256
    vkr_ramp = vk_tex_alloc_id();
    vk_tex_create(vkr_ramp, 16, 256, 1, VKF_RGBA8, VKR_TEX_USAGE, 1, false);
    vk_tex_sampler_set(vkr_ramp, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
    std::vector<uint32_t> z1(16 * 256, 0);
    vk_tex_upload(rec, vkr_ramp, 0, 0, 0, 16, 256, z1.data(), 16, false, true);
    // BT3 metal atlas 1024x1024
    vkr_metal = vk_tex_alloc_id();
    vk_tex_create(vkr_metal, 1024, 1024, 1, VKF_RGBA8, VKR_TEX_USAGE, 1, false);
    vk_tex_sampler_set(vkr_metal, 1, 1, 0, 0, 0, 1.0f, 0.0f, 0);
    vk_rec_begin(rec);
    vk_tex_transition(rec.slots[rec.slotIdx].cmd, *vk_tex_get(vkr_metal), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    // Atmosphere state textures (2x1 RGBA16F ping-pong)
    for (int i = 0; i < 2; i++) {
        vkr_at_stex[i] = vk_tex_alloc_id();
        vk_tex_create(vkr_at_stex[i], 2, 1, 1, VKF_RGBA16F, VKR_COL_USAGE, 1, true);
        vk_tex_sampler_set(vkr_at_stex[i], 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
        uint16_t z[8] = {0};
        vk_tex_upload(rec, vkr_at_stex[i], 0, 0, 0, 2, 1, z, 2, false, true);
    }
    glr_mt_max = 7;
    if (!bm_gl_name[0]) snprintf(bm_gl_name, sizeof bm_gl_name, "Vulkan | %s | %s", vk_device_name(), vk_driver_info());
    vkr_inited = true;
    printf("vk: rasterizador Vulkan listo (2D multitextura %d ranuras)\n", glr_mt_max);
    fflush(stdout);
    return true;
}

// ---- Generic fullscreen triangle draw helper ----
static void vkr_fs_draw(uint32_t colId, uint32_t depId, int overrideH,
                        VkProgId prog, const void* uboData, size_t uboSize,
                        const uint32_t* texIds, int nTex,
                        int vx, int vy, int vw, int vh,
                        int sx, int sy, int sw, int sh,
                        uint8_t colorMask = 0xF,
                        bool blendEn = false, uint8_t srcC = VK_BLEND_FACTOR_ONE, uint8_t dstC = VK_BLEND_FACTOR_ZERO, uint8_t opC = VK_BLEND_OP_ADD,
                        uint8_t srcA = VK_BLEND_FACTOR_ONE, uint8_t dstA = VK_BLEND_FACTOR_ZERO, uint8_t opA = VK_BLEND_OP_ADD,
                        uint32_t specMask = 0, bool depthTest = false, bool depthWrite = false, uint8_t depthCmp = VK_COMPARE_OP_ALWAYS) {
    VkRec& rec = vk_rec_gpu();
    if (nTex > 0 && texIds) vk_prepare_sampled(rec, texIds, nTex);
    VkBuffer ubuf = VK_NULL_HANDLE;
    uint32_t uoff = 0;
    if (uboData && uboSize > 0) {
        if (!vk_upload_ubo(rec, uboData, uboSize, &ubuf, &uoff)) return;
    }
    vk_ensure_pass_tex(rec, colId, depId, overrideH);
    VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;

    VkPipeKey pk{};
    pk.prog = (uint16_t)prog;
    pk.vtxType = VKV_NONE;
    pk.topology = 0;
    pk.colorFmt = (uint8_t)rec.curColFmtId;
    pk.depthFmt = (uint8_t)rec.curDepFmtId;
    pk.samples = (uint8_t)rec.curSamples;
    pk.colorMask = colorMask;
    pk.blendEn = blendEn ? 1 : 0;
    pk.srcCol = srcC; pk.dstCol = dstC; pk.colOp = opC;
    pk.srcAlp = srcA; pk.dstAlp = dstA; pk.alpOp = opA;
    pk.depthTest = depthTest ? 1 : 0;
    pk.depthWrite = depthWrite ? 1 : 0;
    pk.depthCmp = depthCmp;
    pk.specMask = specMask;

    VkPipeline pipe = vk_pipe_get(pk, rec.curRp);
    if (!pipe) return;
    if (rec.curPipe != pipe) { vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); rec.curPipe = pipe; rec.curProg = (uint16_t)prog; }
    vk_desc_bind(rec, prog, texIds, nTex, uboSize, uoff, ubuf);
    vk_bind_dyn_state(cmd, (float)vx, (float)vy, (float)vw, (float)vh, sx, sy, sw, sh);
    vkf::vkCmdDraw(cmd, 3, 1, 0, 0);
}

// ---- Render target allocation & MSAA resolve ----
static void vkr_dest_make(DestGL& d) {
    uint64_t t0 = st_us();
    vk_tex_create(d.tex, d.w, d.h, 1, VKF_RGBA8, VKR_COL_USAGE, 1, true);
    vk_tex_sampler_set(d.tex, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
    d.dtex = vk_tex_alloc_id();
    vk_tex_create(d.dtex, d.w, d.h, 1, VKF_DEPTH, VKR_DEP_USAGE, 1, true);
    vk_tex_sampler_set(d.dtex, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
    d.fbo = d.tex;
    d.cfbo = d.tex;
    d.depth = d.dtex;
    d.mfbo = 0; d.mcol = 0; d.mdep = 0; d.dirty = false; d.mh = d.h;

    int ms = glr_msaa();
    if (ms && d.fmt == 3 && d.width >= 480 * scale_int()) {
        d.mh = std::min(d.h, 280 * scale_int());
        d.mcol = vk_tex_alloc_id();
        d.mdep = vk_tex_alloc_id();
        bool okC = vk_tex_create(d.mcol, d.w, d.mh, 1, VKF_RGBA8, VKR_COL_USAGE, ms, true);
        bool okD = okC && vk_tex_create(d.mdep, d.w, d.mh, 1, VKF_DEPTH, VKR_DEP_USAGE, ms, true);
        if (okC && okD) {
            vk_tex_sampler_set(d.mcol, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
            vk_tex_sampler_set(d.mdep, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
            d.mfbo = d.mcol;
            printf("vk: antialiasing %dx en destino 0x%08X %dx%d listo\n", ms, d.dir, d.w, d.mh);
        } else {
            if (d.mcol) vk_tex_free(d.mcol);
            if (d.mdep) vk_tex_free(d.mdep);
            d.mcol = d.mdep = d.mfbo = 0; d.mh = d.h;
            printf("vk: antialiasing %dx no soportado en destino 0x%08X, sin antialiasing\n", ms, d.dir);
        }
    }
    printf("vk: destino 0x%08X %dx%d fmt %d, profundidad directa\n", d.dir, d.w, d.h, d.fmt);
    if (t0) psp_stall_note(4, st_us() - t0, (uint32_t)d.w * d.h);
}

static void vkr_resolve(DestGL* d, const int* box = nullptr) {
    if (!d || !d->mfbo || !d->dirty) return;
    if (box && (box[2] <= box[0] || box[3] <= box[1])) return;
    if (!box) d->dirty = false;
    int x0 = box ? std::max(0, box[0]) : 0;
    int y0 = box ? std::max(0, box[1]) : 0;
    int x1 = box ? std::min(d->w, box[2]) : d->w;
    int y1 = box ? std::min(d->mh, box[3]) : d->mh;
    if (x1 <= x0 || y1 <= y0) return;

    // Resolve MSAA color (RGB averaged, sample-0 alpha preserved for PSP stencil/outline IDs)
    VkUboRs u{};
    u.n = glr_msaa();
    uint32_t s = d->mcol;
    vkr_fs_draw(d->tex, 0, d->h, VKP_RS, &u, sizeof(u), &s, 1,
                0, 0, d->w, d->mh, x0, y0, x1 - x0, y1 - y0);

    // Resolve MSAA depth -> single-sample d->dtex on full resolve
    if (!box && d->mdep && d->dtex) {
        uint32_t ds = d->mdep;
        vkr_fs_draw(0, d->dtex, d->h, VKP_RS_DEP, nullptr, 0, &ds, 1,
                    0, 0, d->w, d->mh, 0, 0, d->w, d->mh,
                    0, false, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD,
                    VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD,
                    0, true, true, VK_COMPARE_OP_ALWAYS);
    }
}

static void vkr_resolve_tex(uint32_t t) {
    for (int i = 0; i < glr_dest_made; i++)
        if (glr_dest[i].tex == t && glr_dest[i].mfbo) { vkr_resolve(&glr_dest[i]); return; }
}

// ---- Texture uploads & palettes ----
static void vkr_upload_chain_vk(const Chain& c, uint32_t t) {
    PERF(PZ_TEX);
    PERF_N(PC_TEXSUB, 1);
    VkRec& rec = vk_rec_gpu();
    int up = c.dyn ? 0 : glr_up_of(c.aw[0], c.ah[0]), px0 = c.aw[0] * c.ah[0];
    static std::vector<uint32_t> s1, s2;
    if (up == 2) { xbrz_scale(c.px[0], c.aw[0], c.ah[0], 4, s2); box_half(s2, c.aw[0] * 4, c.ah[0] * 4, s1); }
    else if (up == 1) xbrz_scale(c.px[0], c.aw[0], c.ah[0], 2, s1);

    int totalMips = up + c.nn;
    int topW = c.aw[0] << up, topH = c.ah[0] << up;
    if (!vk_tex_create(t, topW, topH, totalMips, VKF_RGBA8, VKR_TEX_USAGE, 1, false)) return;
    int lv = 0;
    if (up == 2) { vk_tex_upload(rec, t, lv++, 0, 0, c.aw[0] * 4, c.ah[0] * 4, s2.data(), c.aw[0] * 4, false, false); PERF_N(PC_TEXPX, (uint64_t)px0 * 16); }
    if (up >= 1) { vk_tex_upload(rec, t, lv++, 0, 0, c.aw[0] * 2, c.ah[0] * 2, s1.data(), c.aw[0] * 2, false, false); PERF_N(PC_TEXPX, (uint64_t)px0 * 4); }
    for (int i = 0; i < c.nn; i++) {
        bool last = (i + 1 == c.nn);
        vk_tex_upload(rec, t, lv + i, 0, 0, c.aw[i], c.ah[i], c.px[i].data(), c.aw[i], false, last);
        PERF_N(PC_TEXPX, (uint64_t)c.aw[i] * c.ah[i]);
    }
    if (VkTexObj* to = vk_tex_get(t)) to->maxLevel = totalMips - 1;
    { static int logs = 0; if (up && logs < 3) { logs++; printf("vk: filtro de texturas %dx en %dx%d\n", 1 << up, c.aw[0], c.ah[0]); } }
}

static unsigned vkr_upload_chain(const Chain& c, unsigned reuse, int* aw, int* ah) {
    uint32_t t = reuse;
    if (!t) t = vk_tex_alloc_id();
    *aw = c.aw[0]; *ah = c.ah[0];
    if (!gl_split_on()) vkr_upload_chain_vk(c, t);
    else { std::shared_ptr<Chain> cp = std::make_shared<Chain>(c); gl_post([cp, t] { vkr_upload_chain_vk(*cp, t); }); }
    return t;
}

static void vkr_upload_async(Chain& c, int slot) {
    PERF(PZ_TEX);
    PERF_N(PC_TEXSUB, 1);
    uint32_t t = c.gl;
    if (!t) t = vk_tex_alloc_id();
    c.gl = t;
    {
        auto up0 = [t](const uint32_t* px, int w, int h) {
            VkRec& rec = vk_rec_gpu();
            if (!vk_tex_create(t, w, h, 1, VKF_RGBA8, VKR_TEX_USAGE, 1, false)) return;
            vk_tex_upload(rec, t, 0, 0, 0, w, h, px, w, false, true);
            if (VkTexObj* to = vk_tex_get(t)) to->maxLevel = 0;
        };
        int w = c.aw[0], h = c.ah[0];
        if (!gl_split_on()) up0(c.px[0].data(), w, h);
        else { std::vector<uint32_t> v = c.px[0]; gl_post([up0, v = std::move(v), w, h] { up0(v.data(), w, h); }); }
    }
    PERF_N(PC_TEXPX, (uint64_t)c.aw[0] * c.ah[0]);
    c.glw = c.aw[0]; c.glh = c.ah[0];
    int up = c.dyn ? 0 : glr_up_of(c.aw[0], c.ah[0]), mm = c.dyn ? 0 : glr_mips();
    c.bytes = (size_t)c.aw[0] * c.ah[0] * 4 * (mm ? 4 : 3) / 3 + (size_t)c.aw[0] * c.ah[0] * 4 * (up == 2 ? 20 : up == 1 ? 4 : 0);
    if (!up && !mm) return;
    static bool started = false;
    if (!started) { started = true; std::thread(tj_worker).detach(); printf("tex: mipmaps y filtro en segundo plano activos\n"); }
    TexJob* j = new TexJob();
    j->slot = slot; j->gen = cache_gen[slot].load(); j->up = up; j->mm = mm; j->nn = 1;
    j->aw[0] = c.aw[0]; j->ah[0] = c.ah[0]; j->px[0] = c.px[0];
    if (!tj_batch_n && !tj_pending.load()) tj_batch_t0 = tj_now();
    tj_pending.fetch_add(1);
    { std::lock_guard<std::mutex> g(tj_mx); tj_in.push_back(j); tj_batch_max = std::max(tj_batch_max, (int)tj_in.size()); }
    tj_cv.notify_one();
}

static void vkr_tex_apply() {
    if (!tj_pending.load(std::memory_order_relaxed)) return;
    PERF_SUB("vaciado: texturas aplicadas");
    std::vector<TexJob*> v;
    { std::lock_guard<std::mutex> g(tj_mx); v.swap(tj_out); }
    uint64_t budget = 6u << 20, done_px = 0;
    size_t k = 0;
    for (; k < v.size() && done_px < budget; k++) {
        TexJob* j = v[k];
        tj_pending.fetch_sub(1);
        tj_batch_n++; tj_batch_ms += j->ms;
        Chain& c = cache[j->slot];
        if (cache_gen[j->slot].load() == j->gen && c.nn && c.gl && c.aw[0] == j->aw[0] && c.ah[0] == j->ah[0]) {
            int w0 = c.aw[0], h0 = c.ah[0];
            done_px += (uint64_t)w0 * h0 * (j->up == 2 ? 16 : 0) + (uint64_t)w0 * h0 * (j->up >= 1 ? 4 : 0);
            std::shared_ptr<TexJob> u = std::make_shared<TexJob>();
            u->up = j->up; u->nn = j->nn; u->s1.swap(j->s1); u->s2.swap(j->s2);
            u->aw[0] = w0; u->ah[0] = h0; u->px[0] = c.px[0];
            for (int i = 1; i < j->nn; i++) { c.px[i].swap(j->px[i]); c.aw[i] = j->aw[i]; c.ah[i] = j->ah[i]; u->px[i] = c.px[i]; u->aw[i] = c.aw[i]; u->ah[i] = c.ah[i]; }
            for (int i = 0; i < j->nn; i++) done_px += (uint64_t)c.aw[i] * c.ah[i];
            c.nn = j->nn;
            uint32_t t = c.gl;
            gl_post([u, t] {
                VkRec& rec = vk_rec_gpu();
                int w0 = u->aw[0], h0 = u->ah[0];
                int totalMips = u->up + u->nn;
                if (!vk_tex_create(t, w0 << u->up, h0 << u->up, totalMips, VKF_RGBA8, VKR_TEX_USAGE, 1, false)) return;
                int lv = 0;
                if (u->up == 2) vk_tex_upload(rec, t, lv++, 0, 0, w0 * 4, h0 * 4, u->s2.data(), w0 * 4, false, false);
                if (u->up >= 1) vk_tex_upload(rec, t, lv++, 0, 0, w0 * 2, h0 * 2, u->s1.data(), w0 * 2, false, false);
                for (int i = 0; i < u->nn; i++)
                    vk_tex_upload(rec, t, lv + i, 0, 0, u->aw[i], u->ah[i], u->px[i].data(), u->aw[i], false, i + 1 == u->nn);
                if (VkTexObj* to = vk_tex_get(t)) to->maxLevel = totalMips - 1;
                { static int logs = 0; if (u->up && logs < 3) { logs++; printf("vk: filtro de texturas %dx en %dx%d\n", 1 << u->up, w0, h0); } }
            });
        }
        delete j;
    }
    if (k < v.size()) { std::lock_guard<std::mutex> g(tj_mx); tj_out.insert(tj_out.begin(), v.begin() + k, v.end()); }
    if (!tj_pending.load() && tj_batch_n) {
        static int logs = 0;
        if (logs < 60) { logs++; printf("tex: segundo plano listo, %d texturas en %.0f ms (trabajo %.0f ms, cola max %d), cache %d entradas %.0f MB\n", tj_batch_n, tj_now() - tj_batch_t0, tj_batch_ms, tj_batch_max, (int)cache_map.size(), cache_bytes / 1048576.0); }
        tj_batch_n = 0; tj_batch_ms = 0; tj_batch_max = 0;
    }
}

static void vkr_tex_free(unsigned t) {
    if (!t) return;
    gl_post([t] { vk_tex_free(t); });
}

static unsigned vkr_palette() {
    std::array<uint32_t, 256> px;
    for (int i = 0; i < 256; i++) px[i] = clut_entry(i);
    uint32_t h = 2166136261u;
    for (int i = 0; i < 256; i++) h = (h ^ px[i]) * 16777619u;
    if (vkr_pal_last >= 0 && vkr_pal_h[vkr_pal_last] == h) return vkr_pal_pool[vkr_pal_last];
    for (int k = 0; k < 16; k++) if (vkr_pal_pool[k] && vkr_pal_h[k] == h) { vkr_pal_last = k; return vkr_pal_pool[k]; }
    PERF(PZ_TEX); PERF_N(PC_TEXSUB, 1); PERF_N(PC_TEXPX, 256);
    int k = vkr_pal_next; vkr_pal_next = (vkr_pal_next + 1) & 15;
    if (!vkr_pal_pool[k]) vkr_pal_pool[k] = vk_tex_alloc_id();
    uint32_t t = vkr_pal_pool[k];
    gl_post([t, px] {
        VkRec& rec = vk_rec_gpu();
        vk_tex_create(t, 256, 1, 1, VKF_RGBA8, VKR_TEX_USAGE, 1, false);
        vk_tex_sampler_set(t, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
        vk_tex_upload(rec, t, 0, 0, 0, 256, 1, px.data(), 256, false, true);
    });
    vkr_pal_h[k] = h; vkr_pal_last = k;
    return t;
}

// ---- Sampler parameter setup ----
static void vkr_tex_par(uint32_t texId, const TexState& e, int use, bool soft) {
    if (!texId) return;
    uint8_t wu = (e.wrap & 1) ? 0 : 1;       // 0 = clamp, 1 = repeat
    uint8_t wv = (e.wrap & 0x100) ? 0 : 1;
    int mm = glr_mips();
    bool mips = mm != 0 && use == 1 && e.chain != nullptr && e.ch_nn > 1 && (mm == 2 ? true : e.mip);
    bool upc = use == 1 && e.chain && !e.ch_dyn && glr_up_of(e.ch_aw, e.ch_ah);
    uint8_t mag = (e.bilinear || (soft && use == 1)) ? 1 : 0;
    uint8_t minF = mag, mipM = 0;
    if (mips) { minF = e.bilinear ? 1 : 0; mipM = 2; }
    else if (upc) { minF = e.bilinear ? 1 : 0; mipM = e.bilinear ? 2 : 1; }
    float aniso = 1.0f, bias = 0.0f;
    if (upc && !mips) { glr_aniso(); aniso = std::min(glr_aniso_max, 16.0f); bias = TF_BIAS; }
    else if (mips) { aniso = glr_aniso(); bias = glr_bias(); }
    int maxLvl = 15;
    if (VkTexObj* to = vk_tex_get(texId)) maxLvl = std::max(0, to->mips - 1);
    vk_tex_sampler_set(texId, minF, mag, mipM, wu, wv, aniso, bias, maxLvl);
}

// ---- Copy helpers ----
static uint32_t vkr_copy_fb(DestGL* d) {
    PERF_SUB("copia de pantalla");
    if (d->mfbo) vkr_resolve(d);
    vkr_ensure_tex(vkr_copy, d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
    vkr_copy_w = d->w; vkr_copy_h = d->h;
    int cw = d->w, ch = d->h, ke = scale_int();
    if (glr_copy_part() && d->w >= 480 * ke) { cw = std::min(cw, 480 * ke); ch = std::min(ch, 272 * ke); }
    vk_copy_tex_rect(vk_rec_gpu(), d->tex, vkr_copy, 0, 0, 0, 0, cw, ch);
    glr_copies++;
    glr_copy_px += (long long)cw * ch;
    return vkr_copy;
}

static void vkr_copy_box(DestGL* d, float x0, float y0, float x1, float y1) {
    int ke = scale_int(), vw = d->w >= 480 * ke ? std::min(d->w, 480 * ke) : d->w, vh = d->w >= 480 * ke ? std::min(d->h, 272 * ke) : d->h;
    int ix0 = std::max(0, (int)std::floor(x0) - 2), iy0 = std::max(0, (int)std::floor(y0) - 2);
    int ix1 = std::min(vw, (int)std::ceil(x1) + 2), iy1 = std::min(vh, (int)std::ceil(y1) + 2);
    if (ix1 <= ix0 || iy1 <= iy0) return;
    if (!vkr_copy || vkr_copy_w != d->w || vkr_copy_h != d->h) { vkr_copy_fb(d); return; }
    if (d->mfbo) {
        int bx[4] = {ix0, iy0, ix1, std::min(iy1, d->mh)};
        if (rb_on()) vkr_resolve(d, bx); else vkr_resolve(d);
    }
    vk_copy_tex_rect(vk_rec_gpu(), d->tex, vkr_copy, ix0, iy0, ix0, iy0, ix1 - ix0, iy1 - iy0);
    glr_copies++;
    glr_copy_px += (long long)(ix1 - ix0) * (iy1 - iy0);
}

static uint32_t vkr_copy_rect(DestGL* d, int x, int y, int w, int h) {
    int k = 0;
    while (k < 4 && !(vkr_mc_tex[k] && vkr_mc_w[k] == d->w && vkr_mc_h[k] == d->h)) k++;
    if (k == 4) {
        k = vkr_mc_next; vkr_mc_next = (vkr_mc_next + 1) & 3;
        vkr_ensure_tex(vkr_mc_tex[k], d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
        vkr_mc_w[k] = d->w; vkr_mc_h[k] = d->h;
    }
    if (d->mfbo) vkr_resolve(d);
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > d->w) w = d->w - x;
    if (y + h > d->h) h = d->h - y;
    if (w > 0 && h > 0) {
        vk_copy_tex_rect(vk_rec_gpu(), d->tex, vkr_mc_tex[k], x, y, x, y, w, h);
        glr_copies++;
        glr_copy_px += (long long)w * h;
    }
    return vkr_mc_tex[k];
}

static void vkr_ms_paste(DestGL* d, uint32_t src, int x0, int y0, int x1, int y1, uint8_t colorMask = 0xF) {
    vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_COPY, nullptr, 0, &src, 1,
                0, 0, d->w, vkr_h(d), x0, y0, x1 - x0, y1 - y0, colorMask);
    if (d->mfbo) d->dirty = true;
}

// ---- Alpha keep, alternate views, 3D map select, water mask keep ----
static void vkr_alpha_keep(bool save) {
    DestGL* d = glr_current;
    if (!d) { vkr_ak_saved = false; return; }
    if (save) {
        vkr_ensure_tex(vkr_ak_tex, d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
        vkr_ak_w = d->w; vkr_ak_h = d->h;
        vkr_resolve(d);
        vk_copy_tex_rect(vk_rec_gpu(), d->tex, vkr_ak_tex, 0, 0, 0, 0, d->w, d->h);
        vkr_ak_saved = true;
        return;
    }
    if (!vkr_ak_saved || vkr_ak_w != d->w || vkr_ak_h != d->h) return;
    vkr_ak_saved = false;
    vkr_ms_paste(d, vkr_ak_tex, 0, 0, d->w, vkr_h(d), VK_COLOR_COMPONENT_A_BIT);
    static int logs = 0;
    if (logs++ < 2) printf("vk: alfa del cuadro devuelto tras las barras (%dx%d)\n", d->w, d->h);
}

static bool vkr_view_copy(uint32_t dir, int width, int x0, int y0, int x1, int y1, bool save) {
    DestGL* d = nullptr;
    for (int i = 0; i < glr_dest_made; i++) if (glr_dest[i].dir == dir && glr_dest[i].width == width) d = &glr_dest[i];
    if (!d) return false;
    if (!vkr_sv_tex || vkr_sv_w != d->w || vkr_sv_h != d->h) {
        if (!save) return false;
        vkr_ensure_tex(vkr_sv_tex, d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
        vkr_sv_w = d->w; vkr_sv_h = d->h;
        printf("vk: copia de vistas %dx%d\n", d->w, d->h);
    }
    x0 = std::max(0, x0); y0 = std::max(0, y0);
    x1 = std::min(d->w, x1); y1 = std::min(d->h, y1);
    if (x1 <= x0 || y1 <= y0) return true;
    if (save) {
        vkr_resolve(d);
        vk_copy_tex_rect(vk_rec_gpu(), d->tex, vkr_sv_tex, x0, y0, x0, y0, x1 - x0, y1 - y0);
    } else if (d->mfbo) {
        vkr_ms_paste(d, vkr_sv_tex, x0, y0, x1, y1);
    } else {
        vk_copy_tex_rect(vk_rec_gpu(), vkr_sv_tex, d->tex, x0, y0, x0, y0, x1 - x0, y1 - y0);
    }
    return true;
}

static bool vkr_m3d_ready(DestGL* d) {
    if (vkr_m3_tex[2] && vkr_m3_w == d->w && vkr_m3_h == d->h) return true;
    for (int k = 0; k < 3; k++) vkr_ensure_tex(vkr_m3_tex[k], d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
    vkr_m3_w = d->w; vkr_m3_h = d->h;
    printf("vk: copias del mapa 3D %dx%d\n", d->w, d->h);
    return true;
}
static uint32_t vkr_cur_px(int x, int y) {
    DestGL* d = glr_current;
    if (!d || x < 0 || y < 0 || x >= d->w || y >= d->h) return 0;
    vkr_resolve(d);
    uint8_t p[4] = {};
    vk_copy_img_to_buf(vk_rec_gpu(), d->tex, x, y, 1, 1, p);
    return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
}
static uint32_t vkr_m3d_px(int k, int x, int y) {
    if (k < 0 || k > 2 || !vkr_m3_tex[k] || x < 0 || y < 0 || x >= vkr_m3_w || y >= vkr_m3_h) return 0;
    uint8_t p[4] = {};
    vk_copy_img_to_buf(vk_rec_gpu(), vkr_m3_tex[k], x, y, 1, 1, p);
    return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
}
static void vkr_m3d_copy(int k, int x0, int y0, int x1, int y1, bool cur) {
    DestGL* d = cur && glr_current ? glr_current : m3_dst ? m3_dst : glr_current;
    if (cur && d && vkr_m3_tex[2] && (vkr_m3_w != d->w || vkr_m3_h != d->h)) return;
    if (!d || !vkr_m3d_ready(d)) return;
    x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(d->w, x1); y1 = std::min(d->h, y1);
    if (x1 <= x0 || y1 <= y0) return;
    vkr_resolve(d);
    vk_copy_tex_rect(vk_rec_gpu(), d->tex, vkr_m3_tex[k], x0, y0, x0, y0, x1 - x0, y1 - y0);
}
static bool vkr_m3d_paste(int k, int x0, int y0, int x1, int y1, bool pin) {
    DestGL* d = pin && m3_dst ? m3_dst : glr_current;
    if (!d || !vkr_m3_tex[k] || vkr_m3_w != d->w || vkr_m3_h != d->h) return false;
    x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(d->w, x1); y1 = std::min(d->h, y1);
    if (x1 <= x0 || y1 <= y0) return false;
    if (d->mfbo) vkr_ms_paste(d, vkr_m3_tex[k], x0, y0, x1, y1);
    else vk_copy_tex_rect(vk_rec_gpu(), vkr_m3_tex[k], d->tex, x0, y0, x0, y0, x1 - x0, y1 - y0);
    return true;
}
static bool vkr_m3d_zoom(int k, int sx0, int sy0, int sx1, int sy1, float px, float py, float z, int ylim) {
    DestGL* d = glr_current;
    if (!d || !vkr_m3_tex[k] || vkr_m3_w != d->w || vkr_m3_h != d->h || z <= 1.0f || sx1 <= sx0 || sy1 <= sy0) return false;
    int x0 = std::max(0, (int)std::floor(px - (px - sx0) * z)), x1 = std::min(d->w, (int)std::ceil(px + (sx1 - px) * z));
    int y0 = std::max(0, (int)std::floor(py - (py - sy0) * z)), y1 = std::min(std::min(d->h, ylim), (int)std::ceil(py + (sy1 - py) * z));
    if (x1 <= x0 || y1 <= y0) return false;
    vk_tex_sampler_set(vkr_m3_tex[k], 1, 1, 0, 0, 0, 1.0f, 0.0f, 0);
    VkUboMzo u{};
    u.pz[0] = px; u.pz[1] = py; u.pz[2] = 1.0f / z; u.pz[3] = 0.0f;
    u.lim[0] = sx0 + 0.5f; u.lim[1] = sy0 + 0.5f; u.lim[2] = sx1 - 0.5f; u.lim[3] = sy1 - 0.5f;
    u.isz[0] = 1.0f / vkr_m3_w; u.isz[1] = 1.0f / vkr_m3_h;
    uint32_t s = vkr_m3_tex[k];
    vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_MZO, &u, sizeof(u), &s, 1,
                0, 0, d->w, vkr_h(d), x0, y0, x1 - x0, y1 - y0);
    if (d->mfbo) d->dirty = true;
    return true;
}
static bool vkr_m3d_under(int x0, int y0, int x1, int y1) {
    return vkr_m3d_paste(2, x0, y0, x1, y1, true);
}

static void vkr_wk_save(DestGL* d) {
    vkr_ensure_tex(vkr_wk_tex, d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
    vkr_wk_w = d->w; vkr_wk_h = d->h;
    vkr_resolve(d);
    vk_copy_tex_rect(vk_rec_gpu(), d->tex, vkr_wk_tex, 0, 0, 0, 0, d->w, d->h);
    vkr_wk_f = toon_fno;
}
static bool vkr_wk_put(DestGL* d) {
    if (!patch_water_mask_keep.val || !vkr_wk_tex || vkr_wk_w != d->w || vkr_wk_h != d->h || toon_fno - vkr_wk_f > 1u) return false;
    vkr_ms_paste(d, vkr_wk_tex, 0, 0, d->w, vkr_h(d), VK_COLOR_COMPONENT_A_BIT);
    return true;
}

// ---- Soft shadow occupancy & pre-blur ----
static bool vkr_sh_occ_build(uint32_t src, int w, int h, int rtfmt, int desp, int masc, int sg) {
    int ow = (w + 7) / 8, oh = (h + 7) / 8;
    if (src == occ_src && !occ_dirty && vkr_occ_fno == toon_fno_get() &&
        vkr_occ_key[0] == rtfmt && vkr_occ_key[1] == desp && vkr_occ_key[2] == masc &&
        ow == vkr_occ_w && oh == vkr_occ_h && vkr_occ_tex) return true;
    vkr_ensure_tex(vkr_occ_tex, ow, oh, VKF_R8, VKR_COL_USAGE, 1, false, true);
    vkr_occ_w = ow; vkr_occ_h = oh;
    VkUboOcc u{rtfmt, desp, masc, sg};
    vkr_fs_draw(vkr_occ_tex, 0, oh, VKP_OCC, &u, sizeof(u), &src, 1, 0, 0, ow, oh, 0, 0, ow, oh);
    occ_src = src; occ_dirty = false; vkr_occ_fno = toon_fno_get();
    vkr_occ_key[0] = rtfmt; vkr_occ_key[1] = desp; vkr_occ_key[2] = masc;
    occ_builds++;
    return true;
}

static void vkr_pf_prepare(const TexState& e) {
    vkr_pf_bind = 0;
    if (!e.texture || e.cleared || !e.gltex || !e.gltex_clut || e.gltex_rtfmt != 2 || e.t.fmt < 4 || e.t.w < 4 || e.t.h < 4) return;
    int cm = (e.clutf >> 8) & 0xFF, sh = (e.clutf >> 2) & 0x1F;
    if (!cm || (cm & (cm - 1)) || !glr_soft() || !pf_on()) return;
    int si = -1;
    for (int i = 0; i < glr_dest_made; i++) if (glr_dest[i].tex == e.gltex) { si = i; break; }
    if (si < 0) return;
    int ke = scale_int(), f = std::max(1, ke / 2), bw = std::max(1, e.t.w / f), bh = std::max(1, e.t.h / f);
    VkPfE* p = nullptr;
    for (int i = 0; i < vkr_pf_n; i++)
        if (vkr_pf_c[i].src == e.gltex && vkr_pf_c[i].cm == cm && vkr_pf_c[i].sh == sh && vkr_pf_c[i].tw == e.t.w && vkr_pf_c[i].th == e.t.h) { p = &vkr_pf_c[i]; break; }
    pf_kx = e.gltex_w / (float)e.t.w; pf_ky = e.gltex_h / (float)e.t.h;
    if (p && p->gen == glr_wg[si]) { vkr_pf_bind = p->tex; return; }
    if (!p) {
        if (vkr_pf_n < 8) p = &vkr_pf_c[vkr_pf_n++]; else p = &vkr_pf_c[vkr_pf_rr++ & 7];
        p->src = e.gltex; p->cm = cm; p->sh = sh; p->tw = e.t.w; p->th = e.t.h;
    }
    if (!p->tex || p->bw != bw || p->bh != bh) {
        vkr_ensure_tex(p->tex, bw, bh, VKF_R8, VKR_COL_USAGE, 1, true, true);
        p->bw = bw; p->bh = bh;
    }
    VkUboPf u{};
    u.fmt = e.gltex_rtfmt; u.desp = sh; u.masc = cm;
    u.bl = (SH_BL >= 2 || (SH_BL == 1 && ke < 2)) ? 1 : 0;
    u.rad = SH_R * (float)ke; u.f = (float)f;
    uint32_t s = e.gltex;
    vkr_fs_draw(p->tex, 0, bh, VKP_PF, &u, sizeof(u), &s, 1, 0, 0, bw, bh, 0, 0, bw, bh);
    vk_tex_sampler_set(p->tex, 1, 1, 0, 0, 0, 1.0f, 0.0f, 0);
    p->gen = glr_wg[si];
    vkr_pf_bind = p->tex;
}

// ---- Render pass attachment clear helper (respects scissor rect) ----
static void vkr_clear_rect(DestGL* d, int sx, int sy, int sw, int sh,
                           bool clrCol, const float rgba[4],
                           bool clrDep, float depVal,
                           bool clrSt, uint32_t stVal) {
    if (!d) return;
    int th = vkr_h(d);
    int x0 = std::max(0, sx), y0 = std::max(0, sy);
    int x1 = std::min(d->w, sx + sw), y1 = std::min(th, sy + sh);
    if (x1 <= x0 || y1 <= y0) return;
    VkRec& rec = vk_rec_gpu();
    vk_ensure_pass_tex(rec, vkr_col(d), vkr_dep(d), th);
    VkClearAttachment atts[2]{};
    uint32_t n = 0;
    if (clrCol) {
        atts[n].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        atts[n].colorAttachment = 0;
        if (rgba) memcpy(atts[n].clearValue.color.float32, rgba, 16);
        n++;
    }
    if (clrDep || clrSt) {
        atts[n].aspectMask = (clrDep ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) | (clrSt ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
        atts[n].clearValue.depthStencil = {depVal, stVal};
        n++;
    }
    if (!n) return;
    VkClearRect cr{};
    cr.rect = {{x0, y0}, {(uint32_t)(x1 - x0), (uint32_t)(y1 - y0)}};
    cr.baseArrayLayer = 0;
    cr.layerCount = 1;
    vkf::vkCmdClearAttachments(rec.slots[rec.slotIdx].cmd, n, atts, 1, &cr);
    if (d->mfbo) d->dirty = true;
}

// ---- Pending box copy before batch draw (ABSDIFF / self-read) ----
static void vkr_pend_copy(const VtxGL* v, const uint32_t* idx, size_t n) {
    if ((!vks.pendAbs && !vks.pendSelf) || !glr_current) { vks.pendAbs = vks.pendSelf = false; return; }
    float W = (float)glr_current->w, Hh = (float)glr_current->h;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f; bool all = false;
    for (size_t i = 0; i < n && !all; i++) {
        const VtxGL& g = idx ? v[idx[i]] : v[i];
        if (vks.pendAbs) {
            if (!(g.w > 1e-6f)) { all = true; break; }
            float x = (g.x / g.w + 1.0f) * 0.5f * W, y = (g.y / g.w + 1.0f) * 0.5f * Hh;
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
        if (vks.pendSelf) {
            if (!(g.u >= -0.001f && g.u <= 1.001f && g.v >= -0.001f && g.v <= 1.001f)) { all = true; break; }
            float x = g.u * W, y = g.v * Hh;
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
    }
    vks.pendAbs = vks.pendSelf = false;
    if (all) { x0 = y0 = 0; x1 = W; y1 = Hh; }
    vkr_copy_box(glr_current, x0, y0, x1, y1);
}

// ---- Main GE pipeline state setup ----
static void vkr_mzb_set(int on) {
    if (on && mzb_f == 0 && mzb_u == 0) on = 0;
    vks.mzbOn = on != 0;
    if (!on) { vks.pk.depthBias = 0; vks.biasConst = 0.0f; vks.biasSlope = 0.0f; return; }
    float s = (vks.pk.depthCmp == VK_COMPARE_OP_GREATER_OR_EQUAL || vks.pk.depthCmp == VK_COMPARE_OP_GREATER) ? -1.0f : 1.0f;
    vks.pk.depthBias = 1;
    vks.biasSlope = s * mzb_f;
    vks.biasConst = s * mzb_u;
    vks.mzbDf = vks.pk.depthCmp;
}

static void vkr_state(const TexState& e) {
    vks.pendSelf = false;
    DestGL* d = glr_find(e.f.dir, e.f.width, e.f.fmt);
    bool capd = gsn.cap_on && e.f.dir == gsn.cap_dir;
    if (capd) cap_main = d;
    if (e.texture && !e.cleared && e.gltex && e.gltex != d->tex) vkr_resolve_tex(e.gltex);
    vkr_pf_prepare(e);
    glr_wg[d - glr_dest]++;
    glr_current = d;

    if (capd && (gl_cap_fresh || (!gl_cap_zdone && !e.cleared && e.ztest))) {
        float col[4] = {1.0f / 255.0f, 0.0f, 1.0f / 255.0f, 0.0f};
        if (gsn.cap_map) { col[0] = 0; col[1] = 0; col[2] = 0; col[3] = 1; }
        bool cCol = gl_cap_fresh, cSt = gl_cap_fresh, cDep = (!gl_cap_zdone && !e.cleared && e.ztest);
        float dz = 1.0f;
        if (cDep) {
            int f = e.zfun & 7;
            dz = (f == 6 || f == 7) ? 0.0f : 1.0f;
            gl_cap_zdone = true;
            static int logs = 0;
            if (logs++ < 2) printf("render: prueba de profundidad %d, fondo a %s\n", f, dz == 0.0f ? "0" : "1");
        }
        gl_cap_fresh = false;
        vkr_clear_rect(d, 0, 0, d->w, vkr_h(d), cCol, col, cDep, dz, cSt, 0);
    }
    if (m3_zclr && e.ztest && !e.cleared && d->w >= 480 * scale_int()) {
        int ke = scale_int(), f = e.zfun & 7;
        m3_zclr = false;
        vkr_clear_rect(d, m3_r[0] * ke, m3_r[1] * ke, (m3_r[2] - m3_r[0]) * ke, (m3_r[3] - m3_r[1]) * ke,
                       false, nullptr, true, (f == 6 || f == 7) ? 0.0f : 1.0f, false, 0);
        static int logs = 0;
        if (logs++ < 2) printf("gpu: profundidad del panel 3D limpiada (prueba %d)\n", f);
    }

    int sx0 = e.sx0 < 0 ? 0 : e.sx0, sy0 = e.sy0 < 0 ? 0 : e.sy0;
    int sw = std::max(0, e.sx1 - sx0 + 1), sh = std::max(0, e.sy1 - sy0 + 1);
    vks.scX = sx0; vks.scY = sy0; vks.scW = sw; vks.scH = sh;

    bool cleared = e.cleared;
    vks.cleared = cleared;
    vks.clrMode = e.modo;
    bool st_reemp = !cleared && e.stest && e.szpass == 2;
    if (!cleared && e.stest && (e.sfail != 0 || e.szfail != 0 || (e.szpass != 0 && e.szpass != 2)))
        glr_warning("operacion de stencil sin reflejo en alfa", (int)(e.sfail | (e.szfail << 4) | (e.szpass << 8)));

    bool mr, mg, mb, ma;
    if (cleared) {
        mr = mg = mb = ((e.modo >> 8) & 1) != 0;
        ma = ((e.modo >> 9) & 1) != 0;
    } else {
        mr = (e.mrgb & 0xFF) != 0xFF;
        mg = ((e.mrgb >> 8) & 0xFF) != 0xFF;
        mb = ((e.mrgb >> 16) & 0xFF) != 0xFF;
        if (e.stest) ma = st_reemp;
        else ma = !(e.sbits && keep_alpha());
        if (e.ma == 0xFF) ma = false;
    }
    vks.pk.colorMask = (mr ? VK_COLOR_COMPONENT_R_BIT : 0) | (mg ? VK_COLOR_COMPONENT_G_BIT : 0) |
                       (mb ? VK_COLOR_COMPONENT_B_BIT : 0) | (ma ? VK_COLOR_COMPONENT_A_BIT : 0);
    glr_cm[0] = mr; glr_cm[1] = mg; glr_cm[2] = mb; glr_cm[3] = ma;

    bool pm = !cleared && patch_pixel_mask.val && glr_mask_partial(e.mrgb);
    bool pm_bl = pm && e.blend && ((e.bmode >> 8) & 7) != 5;
    if (pm && e.blend && !pm_bl) { pm = false; glr_warning("mascara de bits junto a mezcla ABSDIFF", (int)e.mrgb); }
    vks.uFull.bl_on = pm_bl ? 1 : 0;
    if (pm_bl) {
        vks.uFull.bl_a = e.bmode & 15; vks.uFull.bl_b = (e.bmode >> 4) & 15; vks.uFull.bl_eq = (e.bmode >> 8) & 7;
        vks.uFull.bl_fa[0] = (e.fixed_a & 0xFF) / 255.0f; vks.uFull.bl_fa[1] = ((e.fixed_a >> 8) & 0xFF) / 255.0f; vks.uFull.bl_fa[2] = ((e.fixed_a >> 16) & 0xFF) / 255.0f; vks.uFull.bl_fa[3] = 1.0f;
        vks.uFull.bl_fb[0] = (e.fixed_b & 0xFF) / 255.0f; vks.uFull.bl_fb[1] = ((e.fixed_b >> 8) & 0xFF) / 255.0f; vks.uFull.bl_fb[2] = ((e.fixed_b >> 16) & 0xFF) / 255.0f; vks.uFull.bl_fb[3] = 1.0f;
    }
    vks.uFull.pm_on = pm ? 1 : 0;
    vks.dst0 = 0;
    if (pm) {
        vks.uFull.pm_rgb = (int32_t)e.mrgb;
        vks.dst0 = vkr_copy_rect(d, sx0, sy0, sw, sh);
    }

    // Depth test
    vks.pk.depthClamp = 1;
    if (cleared) {
        vks.pk.depthTest = 1;
        vks.pk.depthCmp = VK_COMPARE_OP_ALWAYS;
        vks.pk.depthWrite = ((e.modo >> 10) & 1) ? 1 : 0;
    } else {
        vks.pk.depthTest = e.ztest ? 1 : 0;
        vks.pk.depthCmp = e.ztest ? vkr_cmp(e.zfun) : VK_COMPARE_OP_ALWAYS;
        vks.pk.depthWrite = e.zwrite ? 1 : 0;
    }
    if (vks.mzbOn) vkr_mzb_set(1);

    // Blend
    bool doubled = false;
    int eqp = (e.bmode >> 8) & 7;
    bool prog = !cleared && e.blend && eqp == 5;
    if (prog) {
        if (glr_copy_part() && vkr_copy && vkr_copy_w == d->w && vkr_copy_h == d->h) {
            vks.dst0 = vkr_copy;
            vks.pendAbs = true;
        } else {
            vks.dst0 = vkr_copy_fb(d);
            vks.pendAbs = false;
        }
    } else vks.pendAbs = false;
    vks.uFull.mezcla_prog = prog ? 1 : 0;

    if (!cleared && e.blend && !prog && !pm_bl) {
        int fs = e.bmode & 15, fd = (e.bmode >> 4) & 15;
        uint8_t gs = vkr_bl_fac(fs, true, &doubled), gd = vkr_bl_fac(fd, false, &doubled);
        if (fs == 10 && (e.fixed_a & 0xFFFFFF) == 0xFFFFFF) gs = VK_BLEND_FACTOR_ONE;
        if (fd == 10 && (e.fixed_b & 0xFFFFFF) == 0xFFFFFF) gd = VK_BLEND_FACTOR_ONE;
        if (gs == VK_BLEND_FACTOR_CONSTANT_COLOR || gd == VK_BLEND_FACTOR_CONSTANT_COLOR) {
            uint32_t fixed = (gs == VK_BLEND_FACTOR_CONSTANT_COLOR) ? e.fixed_a : e.fixed_b;
            vks.blendConst[0] = (fixed & 0xFF) / 255.0f;
            vks.blendConst[1] = ((fixed >> 8) & 0xFF) / 255.0f;
            vks.blendConst[2] = ((fixed >> 16) & 0xFF) / 255.0f;
            vks.blendConst[3] = 1.0f;
        }
        vks.pk.blendEn = 1;
        uint8_t eq = vkr_bl_eq(eqp);
        vks.pk.colOp = eq; vks.pk.alpOp = eq;
        if (st_reemp) {
            vks.pk.srcCol = vkr_s1(gs); vks.pk.dstCol = vkr_s1(gd);
            vks.pk.srcAlp = VK_BLEND_FACTOR_ONE; vks.pk.dstAlp = VK_BLEND_FACTOR_ZERO;
        } else {
            vks.pk.srcCol = gs; vks.pk.dstCol = gd;
            vks.pk.srcAlp = gs; vks.pk.dstAlp = gd;
        }
    } else {
        vks.pk.blendEn = 0;
        vks.pk.srcCol = VK_BLEND_FACTOR_ONE; vks.pk.dstCol = VK_BLEND_FACTOR_ZERO; vks.pk.colOp = VK_BLEND_OP_ADD;
        vks.pk.srcAlp = VK_BLEND_FACTOR_ONE; vks.pk.dstAlp = VK_BLEND_FACTOR_ZERO; vks.pk.alpOp = VK_BLEND_OP_ADD;
    }

    // Alpha test & stencil
    vks.uFull.at_on = (!cleared && e.atest) ? 1 : 0;
    vks.uFull.at_fn = (int32_t)(e.atst & 7);
    vks.uFull.at_ref = (int32_t)((e.atst >> 8) & 0xFF);
    vks.uFull.at_msk = (int32_t)((e.atst >> 16) & 0xFF);
    vks.uFull.st_on = st_reemp ? 1 : 0;
    vks.uFull.st_ref = ((e.stst >> 8) & 0xFF) / 255.0f;
    vks.uFull.alfa_doble = doubled ? 1 : 0;

    if (cleared) {
        vks.pk.stencilTest = 1;
        vks.pk.stCmp = VK_COMPARE_OP_ALWAYS;
        vks.pk.stFail = VK_STENCIL_OP_KEEP;
        vks.pk.stZFail = VK_STENCIL_OP_KEEP;
        vks.pk.stPass = ma ? VK_STENCIL_OP_REPLACE : VK_STENCIL_OP_KEEP;
        vks.stRef = 0; vks.stCmpMask = 0xFF; vks.stWriteMask = ma ? 0xFFu : 0u;
    } else if (e.stest) {
        vks.pk.stencilTest = 1;
        vks.pk.stCmp = vkr_cmp(e.stst & 7);
        vks.pk.stFail = vkr_st_op(e.sfail);
        vks.pk.stZFail = vkr_st_op(e.szfail);
        vks.pk.stPass = vkr_st_op(e.szpass);
        vks.stRef = (e.stst >> 8) & 0xFF;
        vks.stCmpMask = (e.stst >> 16) & 0xFF;
        vks.stWriteMask = (uint32_t)(~e.ma & 0xFF);
    } else {
        vks.pk.stencilTest = 0;
        vks.pk.stCmp = VK_COMPARE_OP_ALWAYS;
        vks.pk.stFail = vks.pk.stZFail = vks.pk.stPass = VK_STENCIL_OP_KEEP;
        vks.stRef = 0; vks.stCmpMask = 0xFF; vks.stWriteMask = 0;
    }

    // Texture, CLUT, soft shadows
    vks.softOn = false;
    vks.tex0 = 0; vks.pal0 = 0; vks.occ0 = 0;
    for (int i = 0; i < 7; i++) vks.texm[i] = 0;
    int use = 0;
    bool lite_ok = !pm && !prog && !glr_verlod();
    if (e.texture && !cleared) {
        use = e.gltex_clut ? 2 : 1;
        uint32_t tx = e.gltex;
        if (tx && tx == d->tex) {
            if (glr_copy_part() && vkr_copy && vkr_copy_w == d->w && vkr_copy_h == d->h) { tx = vkr_copy; vks.pendSelf = true; }
            else tx = vkr_copy_fb(d);
        }
        int cm = (e.clutf >> 8) & 0xFF;
        bool sh_rt = use == 2 && e.gltex_rtfmt == 2 && cm && !(cm & (cm - 1)) && e.t.fmt >= 4;
        bool soft = ((cm == 1 && e.t.fmt >= 4 && e.t.w == 64 && e.t.h == 64) || sh_rt) && glr_soft();
        bool lsoft = soft && sh_rt;
        if ((soft && !lsoft) || (use == 2 && !glr_lclut_on())) lite_ok = false;
        vks.softOn = soft;
        vkr_tex_par(tx, e, use, soft);
        bool pfb = soft && sh_rt && vkr_pf_bind != 0;
        vks.tex0 = pfb ? vkr_pf_bind : tx;
        if (use == 2) {
            vks.pal0 = e.glpal;
            vks.uFull.rt_fmt = e.gltex_rtfmt;
            vks.uFull.clut_desp = (int32_t)((e.clutf >> 2) & 0x1F);
            vks.uFull.clut_masc = (int32_t)((e.clutf >> 8) & 0xFF);
            vks.uLite.lt_fmt = e.gltex_rtfmt;
            vks.uLite.lt_desp = vks.uFull.clut_desp;
            vks.uLite.lt_masc = vks.uFull.clut_masc;
            vks.uLite.lt_soft = lsoft ? (pfb ? -1.0f : SH_R * (float)scale_int()) : 0.0f;
            vks.uLite.lt_pkx = pf_kx; vks.uLite.lt_pky = pf_ky;
            vks.uLite.lt_bl = (SH_BL >= 2 || (SH_BL == 1 && scale_int() < 2)) ? 1 : 0;
        }
        vks.uFull.soft_r = soft ? (pfb ? -1.0f : (use == 2 ? SH_R * (float)scale_int() : SH_R)) : 0.0f;
        vks.uFull.soft_pkx = pf_kx; vks.uFull.soft_pky = pf_ky;
        vks.uFull.soft_bl = (SH_BL >= 2 || (SH_BL == 1 && scale_int() < 2)) ? 1 : 0;
        int sgv = -1;
        if (soft && use == 2 && !pfb) {
            int b = (int)((e.clutf >> 2) & 0x1F), cmb = 0; while (cmb < 8 && !((cm >> cmb) & 1)) cmb++; b += cmb;
            int ch = -1, bit = 0;
            if (cm && !(cm & (cm - 1))) {
                if (e.gltex_rtfmt == 2 && b < 16) { ch = b >> 2; bit = 4 + (b & 3); }
                else if (e.gltex_rtfmt == 3 && b < 32) { ch = b >> 3; bit = b & 7; }
            }
            sgv = ch < 0 ? -1 : ch * 16 + bit;
            vks.uFull.soft_g = sgv;
        } else vks.uFull.soft_g = -1;
        int occ = 0;
        if (soft && use == 2 && !pfb && (e.wrap & 1) && (e.wrap & 0x100)) {
            int tw = 0, th = 0; for (int i = 0; i < glr_dest_made; i++) if (glr_dest[i].tex == tx) { tw = glr_dest[i].w; th = glr_dest[i].h; break; }
            if (tw > 0 && vkr_sh_occ_build(tx, tw, th, e.gltex_rtfmt, vks.uFull.clut_desp, vks.uFull.clut_masc, sgv)) { occ = 1; vks.occ0 = vkr_occ_tex; }
        }
        vks.uFull.occ_on = occ;
    } else {
        vks.uFull.soft_r = 0.0f; vks.uFull.occ_on = 0;
    }
    vks.uFull.usar_tex = use;
    vks.uFull.ver_lod = glr_verlod();
    vks.uFull.tf_modo = (int32_t)(e.tf & 7);
    vks.uFull.tf_alfa = (int32_t)((e.tf >> 8) & 1);
    vks.uFull.tf_dbl = (int32_t)((e.tf >> 16) & 1);

    // Mirror shared fields into uLite & uLitec
    vks.uLite.usar_tex = use;
    vks.uLite.tf_modo = vks.uFull.tf_modo; vks.uLite.tf_alfa = vks.uFull.tf_alfa; vks.uLite.tf_dbl = vks.uFull.tf_dbl;
    vks.uLite.at_on = vks.uFull.at_on; vks.uLite.at_fn = vks.uFull.at_fn; vks.uLite.at_ref = vks.uFull.at_ref; vks.uLite.at_msk = vks.uFull.at_msk;
    vks.uLite.st_on = vks.uFull.st_on; vks.uLite.st_ref = vks.uFull.st_ref; vks.uLite.alfa_doble = vks.uFull.alfa_doble;
    vks.uLite.lt_clut = (use == 2) ? 1 : 0;

    vks.litecOk = (use == 2 && !vks.softOn && !pm && !glr_verlod());
    if (vks.litecOk) {
        vks.uLitec.tf_modo = vks.uFull.tf_modo; vks.uLitec.tf_alfa = vks.uFull.tf_alfa; vks.uLitec.tf_dbl = vks.uFull.tf_dbl;
        vks.uLitec.at_on = vks.uFull.at_on; vks.uLitec.at_fn = vks.uFull.at_fn; vks.uLitec.at_ref = vks.uFull.at_ref; vks.uLitec.at_msk = vks.uFull.at_msk;
        vks.uLitec.st_on = vks.uFull.st_on; vks.uLitec.st_ref = vks.uFull.st_ref; vks.uLitec.alfa_doble = vks.uFull.alfa_doble;
        vks.uLitec.rt_fmt = vks.uFull.rt_fmt; vks.uLitec.clut_desp = vks.uFull.clut_desp; vks.uLitec.clut_masc = vks.uFull.clut_masc;
        vks.uLitec.mezcla_prog = vks.uFull.mezcla_prog;
    }
    vks.liteOk = lite_ok;
    glr_st_lite = lite_ok; glr_st_litec = vks.litecOk; glr_st_soft = (use && e.texture && !cleared && vks.softOn);
    glr_mt_n = 1; glr_mt_slot = 0.0f; glr_mt_tex[0] = (use == 1) ? e.gltex : 0;
    glr_mt_key[0] = (e.wrap & 0x101) | ((uint32_t)e.bilinear << 1) | ((uint32_t)e.mip << 2);
    glr_st_tdir = use ? e.t.dir : 0; glr_st_tw = use ? e.t.w : 0; glr_st_th = use ? e.t.h : 0;
    glr_st_bl = (!cleared && e.blend) ? (int)(e.bmode & 0xFFF) : -1;
}

static bool vkr_mt_try(uint32_t a, uint32_t b, const Job& t, int mainw, bool battle) {
    if (!glr_mt_on() || glr_mt_max <= 0 || glr_mt_n <= 0 || t.d3 || t.cls == 2 || a >= states.size() || b >= states.size() || glr_verlod()) return false;
    const TexState& x = states[a]; const TexState& y = states[b];
    if (int w = glr_mt_why(y)) { glr_mt_st[1]++; glr_mt_rs[w]++; return false; }
    if (glr_mtb_var < 0) { const char* ev = getenv("TTT_GL_MT_BASE"); glr_mtb_var = ev && *ev ? atoi(ev) : 1; }
    int xw = glr_mt_why(x);
    bool xb = glr_mt_tex[0] == x.gltex;
    for (int i = 1; i < glr_mt_n && !xb && glr_mtb_var > 0; i++) xb = glr_mt_tex[i] == x.gltex && x.gltex;
    if ((xw && !(xw == 3 && glr_mtb_var > 0)) || !xb) { glr_mt_st[1]++; glr_mt_rs[0]++; glr_mt_rb[!xb ? 0 : xw]++; return false; }
    if (x.f.dir != y.f.dir || x.f.width != y.f.width || x.f.fmt != y.f.fmt || x.sx0 != y.sx0 || x.sy0 != y.sy0 || x.sx1 != y.sx1 || x.sy1 != y.sy1) { glr_mt_st[1]++; glr_mt_rs[5]++; return false; }
    if (x.blend != y.blend || x.bmode != y.bmode || x.fixed_a != y.fixed_a || x.fixed_b != y.fixed_b || x.ztest != y.ztest || x.zwrite != y.zwrite || x.zfun != y.zfun) { glr_mt_st[1]++; glr_mt_rs[5]++; return false; }
    if (x.stest != y.stest || x.sfail != y.sfail || x.szfail != y.szfail || x.szpass != y.szpass || x.stst != y.stst || x.mrgb != y.mrgb || x.ma != y.ma || x.sbits != y.sbits || x.modo != y.modo) { glr_mt_st[1]++; glr_mt_rs[5]++; return false; }
    if (x.atest != y.atest || x.atst != y.atst || x.tf != y.tf) { glr_mt_st[1]++; glr_mt_rs[5]++; return false; }
    if (olb_on() && battle && olb_pass(y, mainw)) { glr_mt_st[1]++; glr_mt_rs[6]++; return false; }
    uint32_t key = (y.wrap & 0x101) | ((uint32_t)y.bilinear << 1) | ((uint32_t)y.mip << 2);
    int k = 0;
    while (k < glr_mt_n && glr_mt_tex[k] != y.gltex) k++;
    if (k < glr_mt_n) { if (glr_mt_key[k] != key) { glr_mt_st[1]++; glr_mt_rs[7]++; return false; } }
    else {
        if (glr_mt_n > glr_mt_max) { glr_mt_st[2]++; return false; }
        k = glr_mt_n++;
        vkr_tex_par(y.gltex, y, 1, false);
        vks.texm[k - 1] = y.gltex;
        glr_mt_tex[k] = y.gltex; glr_mt_key[k] = key;
    }
    glr_mt_slot = (float)k; glr_mt_st[0]++;
    glr_st_tdir = y.t.dir; glr_st_tw = y.t.w; glr_st_th = y.t.h;
    return true;
}

static void vkr_olb_apply(const TexState& e, int mainw, bool battle) {
    int p = olb_on() && battle ? olb_pass(e, mainw) : 0;
    if (!p) return;
    if (!olb_any) { olb_full++; return; }
    int m = 8 * scale_int() + 4;
    int sx0 = e.sx0 < 0 ? 0 : e.sx0, sy0 = e.sy0 < 0 ? 0 : e.sy0;
    int bx0 = std::max(sx0, (int)std::floor(olb_x0) - m), by0 = std::max(sy0, (int)std::floor(olb_y0) - m);
    int bx1 = std::min(e.sx1, (int)std::ceil(olb_x1) + m), by1 = std::min(e.sy1, (int)std::ceil(olb_y1) + m);
    if (p == 1 && olb_clr_f != toon_fno && glr_current) {
        olb_clr_f = toon_fno;
        float z4[4] = {0, 0, 0, 0};
        vkr_clear_rect(glr_current, 0, 0, glr_current->w, vkr_h(glr_current), true, z4, false, 1.0f, false, 0);
    }
    vks.scX = bx0; vks.scY = by0; vks.scW = std::max(0, bx1 - bx0 + 1); vks.scH = std::max(0, by1 - by0 + 1);
    olb_n++;
}

// ---- Core GE draw submission (handles both unindexed glr_vtx and indexed gv_vtx + kk_rec) ----
static VkBuffer vkr_gv_vbo = VK_NULL_HANDLE, vkr_gv_ibo = VK_NULL_HANDLE;
static VkDeviceSize vkr_gv_vbo_off = 0, vkr_gv_ibo_off = 0;

static void vkr_issue_ge_draw(bool indexed, const VtxGL* vdata, size_t vcount, size_t idxBase, size_t idxCount, bool lite, bool litec) {
    DestGL* d = glr_current;
    if (!d) return;
    VkRec& rec = vk_rec_gpu();

    VkProgId prog = litec ? VKP_GLR_LITEC : (lite ? VKP_GLR_LITE : VKP_GLR_FULL);
    uint32_t texs[16]{};
    int nTex = 0;
    const void* uboPtr = nullptr;
    size_t uboSz = 0;

    if (prog == VKP_GLR_FULL) {
        texs[0] = vks.tex0;
        for (int i = 0; i < 7; i++) texs[1 + i] = vks.texm[i] ? vks.texm[i] : vks.tex0;
        texs[8]  = vks.pal0;
        texs[9]  = vkr_ramp;
        texs[10] = vkr_metal;
        texs[11] = vks.dst0;
        texs[12] = vks.occ0;
        nTex = 13;
        uboPtr = &vks.uFull; uboSz = sizeof(vks.uFull);
    } else if (prog == VKP_GLR_LITE) {
        texs[0] = vks.tex0;
        for (int i = 0; i < 7; i++) texs[1 + i] = vks.texm[i] ? vks.texm[i] : vks.tex0;
        texs[8] = vks.pal0;
        nTex = 9;
        uboPtr = &vks.uLite; uboSz = sizeof(vks.uLite);
    } else {
        texs[0] = vks.tex0;
        texs[1] = vks.pal0;
        texs[2] = vks.dst0;
        nTex = 3;
        uboPtr = &vks.uLitec; uboSz = sizeof(vks.uLitec);
    }

    vk_prepare_sampled(rec, texs, nTex);

    VkBuffer ubuf = VK_NULL_HANDLE; uint32_t uoff = 0;
    if (!vk_upload_ubo(rec, uboPtr, uboSz, &ubuf, &uoff)) return;

    VkBuffer vbuf = VK_NULL_HANDLE; VkDeviceSize voff = 0;
    if (indexed) {
        vbuf = vkr_gv_vbo; voff = vkr_gv_vbo_off;
    } else {
        if (!vk_upload_vbo(rec, vdata, vcount * sizeof(VtxGL), &vbuf, &voff)) return;
    }

    auto drawInto = [&](uint32_t colId, uint32_t depId, int h) {
        vk_ensure_pass_tex(rec, colId, depId, h);
        VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;
        VkPipeKey pk = vks.pk;
        pk.prog = (uint16_t)prog;
        pk.vtxType = VKV_GE;
        pk.topology = 0;
        pk.colorFmt = (uint8_t)rec.curColFmtId;
        pk.depthFmt = (uint8_t)rec.curDepFmtId;
        pk.samples = (uint8_t)rec.curSamples;
        VkPipeline pipe = vk_pipe_get(pk, rec.curRp);
        if (!pipe) return;
        if (rec.curPipe != pipe) { vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); rec.curPipe = pipe; rec.curProg = (uint16_t)prog; }
        vk_desc_bind(rec, prog, texs, nTex, uboSz, uoff, ubuf);
        vk_bind_dyn_state(cmd, 0.0f, 0.0f, (float)d->w, (float)d->h, vks.scX, vks.scY, vks.scW, vks.scH,
                          vks.blendConst, vks.biasConst, vks.biasSlope, vks.stRef, vks.stCmpMask, vks.stWriteMask);
        vkf::vkCmdBindVertexBuffers(cmd, 0, 1, &vbuf, &voff);
        if (indexed) {
            vkf::vkCmdBindIndexBuffer(cmd, vkr_gv_ibo, vkr_gv_ibo_off + (VkDeviceSize)idxBase * 4, VK_INDEX_TYPE_UINT32);
            vkf::vkCmdDrawIndexed(cmd, (uint32_t)idxCount, 1, 0, 0, 0);
        } else {
            vkf::vkCmdDraw(cmd, (uint32_t)vcount, 1, 0, 0);
        }
    };

    drawInto(vkr_col(d), vkr_dep(d), vkr_h(d));
    occ_touch();
    if (kk_rec && d == kk_d && vkr_kk_tex && vkr_kk_dep) {
        drawInto(vkr_kk_tex, vkr_kk_dep, d->h);
    }
    if (d->mfbo) d->dirty = true;
}

static void vkr_draw_batch() {
    if (glr_vtx.empty()) return;
    vkr_pend_copy(glr_vtx.data(), nullptr, glr_vtx.size());
    bool lite = vks.liteOk && glr_lite_on() && glr_vtx_plain(glr_vtx.data(), glr_vtx.size());
    bool litec = !lite && vks.litecOk && glr_litec_on() && glr_vtx_plain(glr_vtx.data(), glr_vtx.size(), false);
    glr_draw_n++; if (lite) glr_lite_n++; else if (litec) glr_litec_n++;
    vkr_issue_ge_draw(false, glr_vtx.data(), glr_vtx.size(), 0, 0, lite, litec);
    glr_vtx.clear();
}

// ---- Bloom targets ----
static bool vkr_fx_bloom_make(int w, int h) {
    if (vkr_fx_bw != w || vkr_fx_bh != h || !vkr_fx_btex[0]) {
        for (int k = 0; k < 2; k++) vkr_ensure_tex(vkr_fx_btex[k], w, h, VKF_RGBA8, VKR_COL_USAGE, 1, true, true);
        vkr_fx_bw = w; vkr_fx_bh = h;
    }
    return true;
}
static bool vkr_fx_pyr_make(int w, int h) {
    vkr_fx_bloom_make(std::max(w / 4, 1), std::max(h / 4, 1));
    if (vkr_fx_pvw != w || vkr_fx_pvh != h || !vkr_fx_plv) {
        int n = 0, lw = w / 2, lh = h / 2;
        VkFmtId fmt = vk_has_r11g11b10() ? VKF_R11G11B10F : VKF_RGBA16F;
        while (n < 8 && lw >= 16 && lh >= 8) {
            vkr_fx_pw[n] = lw; vkr_fx_ph[n] = lh;
            vkr_ensure_tex(vkr_fx_ptex[n], lw, lh, fmt, VKR_COL_USAGE, 1, true, true);
            n++; lw /= 2; lh /= 2;
        }
        vkr_fx_plv = n; vkr_fx_pvw = w; vkr_fx_pvh = h;
        printf("vk: bloom suave, %d niveles desde %dx%d (%s)\n", n, n ? vkr_fx_pw[0] : 0, n ? vkr_fx_ph[0] : 0, fmt == VKF_R11G11B10F ? "11/11/10 bits" : "RGBA16F");
    }
    return vkr_fx_plv > 0;
}

// ---- Cel BT3 glow pass ----
static void vkr_g3_pass(DestGL* d, int w, int h) {
    for (int j = 0; j < 8; j++) for (int b = 0; b < 16; b++) if ((ol_bg[j] >> b) & 1) g3_lut[j * 16 + b] = 0;
    if (g3_lut[127] && toon_env("TTT_CEL_GLOW127", 1.0f) > 0.5f) g3_lut[127] = 0;
    float k = toon_env("TTT_CEL_GLOWK", 0.5f);
    g3_n[3]++;
    if (!vkr_fx_pyr_make(w, h) || vkr_fx_plv < 4 || k <= 0) return;

    VkUboBloom u{};
    for (int i = 0; i < 128; i++) u.glut[i >> 2][i & 3] = g3_lut[i] / 128.0f;
    u.lim_tg[0] = (w - 0.5f) / d->w; u.lim_tg[1] = (h - 0.5f) / d->h;
    uint32_t src = vkr_copy_fb(d);
    vk_tex_sampler_set(src, 1, 1, 0, 0, 0, 1.0f, 0.0f, 0);

    u.lim_tg[2] = (float)vkr_fx_pw[0]; u.lim_tg[3] = (float)vkr_fx_ph[0];
    u.m[0] = 6.0f; u.m[1] = 0.0f; u.m[2] = (float)w / vkr_fx_pw[0]; u.m[3] = 0.0f;
    vkr_fs_draw(vkr_fx_ptex[0], 0, vkr_fx_ph[0], VKP_FX_BLOOM, &u, sizeof(u), &src, 1,
                0, 0, vkr_fx_pw[0], vkr_fx_ph[0], 0, 0, vkr_fx_pw[0], vkr_fx_ph[0]);

    int top = std::min(4, vkr_fx_plv - 1);
    for (int l = 1; l <= top; l++) {
        u.lim_tg[2] = (float)vkr_fx_pw[l]; u.lim_tg[3] = (float)vkr_fx_ph[l];
        u.m[0] = 4.0f; u.m[1] = u.m[2] = u.m[3] = 0.0f;
        uint32_t s = vkr_fx_ptex[l - 1];
        vkr_fs_draw(vkr_fx_ptex[l], 0, vkr_fx_ph[l], VKP_FX_BLOOM, &u, sizeof(u), &s, 1,
                    0, 0, vkr_fx_pw[l], vkr_fx_ph[l], 0, 0, vkr_fx_pw[l], vkr_fx_ph[l]);
    }
    for (int l = top - 1; l >= 2; l--) {
        u.lim_tg[2] = (float)vkr_fx_pw[l]; u.lim_tg[3] = (float)vkr_fx_ph[l];
        u.m[0] = 5.0f; u.m[1] = 1.0f; u.m[2] = u.m[3] = 0.0f;
        uint32_t s = vkr_fx_ptex[l + 1];
        vkr_fs_draw(vkr_fx_ptex[l], 0, vkr_fx_ph[l], VKP_FX_BLOOM, &u, sizeof(u), &s, 1,
                    0, 0, vkr_fx_pw[l], vkr_fx_ph[l], 0, 0, vkr_fx_pw[l], vkr_fx_ph[l],
                    0xF, true, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD,
                    VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD);
    }
    u.lim_tg[2] = (float)w; u.lim_tg[3] = (float)h;
    u.m[0] = 5.0f; u.m[1] = k / (float)(top - 1); u.m[2] = u.m[3] = 0.0f;
    uint32_t s2 = vkr_fx_ptex[2];
    vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_FX_BLOOM, &u, sizeof(u), &s2, 1,
                0, 0, w, h, 0, 0, w, h,
                VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT,
                true, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD,
                VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD);
    if (d->mfbo) d->dirty = true;
}

// ---- Enhanced splash / sparking particle pass (WSE) ----
static void vkr_wse_frame(DestGL* d, int w, int h, float sfar) {
    double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    float dt = wse_last > 0 ? (float)std::min(now - wse_last, 0.05) : 0.0f; wse_last = now;
    float lv = aw_q[40];
    std::vector<WseEv> ev; { std::lock_guard<std::mutex> g(wse_mx); ev.swap(wse_ev); }
    bool won = wse_on();
    if (!won) { size_t k2 = 0; for (size_t i = 0; i < wse_p.size(); i++) if (wse_p[i].kind == 2) wse_p[k2++] = wse_p[i]; wse_p.resize(k2); }
    else for (const WseEv& e : ev) wse_spawn(e, lv);
    size_t k = 0;
    for (size_t i = 0; i < wse_p.size(); i++) {
        WseP q = wse_p[i];
        q.age += dt;
        if (q.kind == 0) { q.v[1] += 98.0f * dt; for (int j = 0; j < 3; j++) q.v[j] *= 1.0f - 0.25f * dt; }
        else { float dr = std::exp(-2.5f * dt); for (int j = 0; j < 3; j++) q.v[j] *= dr; q.size += q.grow * dt; }
        for (int j = 0; j < 3; j++) q.p[j] += q.v[j] * dt;
        if (q.age >= q.life || (q.kind == 0 && won && q.v[1] > 0.0f && q.p[1] > lv + 0.3f)) continue;
        wse_p[k++] = q;
    }
    wse_p.resize(k);
    if (wse_p.empty()) return;

    const float* q = aw_q;
    float R[3] = {q[0], q[4], q[8]}, U[3] = {q[1], q[5], q[9]}, F[3] = {q[2], q[6], q[10]};
    std::vector<float> vb; vb.reserve(wse_p.size() * 60);
    static const float CX[6] = {-1, 1, 1, -1, 1, -1}, CY[6] = {-1, -1, 1, -1, 1, 1};
    for (const WseP& p : wse_p) {
        float t = p.age / p.life, al = p.kind ? (1.0f - t) * std::min(1.0f, p.age * (p.kind == 2 ? 5.0f : 8.0f)) : 1.0f - std::max(0.0f, t - 0.8f) * 5.0f;
        float A[3], B[3], la = p.kind == 2 ? p.size * 1.9f : p.size, lb = p.kind == 2 ? p.size * 0.7f : p.size;
        memcpy(A, U, 12); memcpy(B, R, 12);
        if (p.kind == 0) {
            float vl = std::sqrt(p.v[0] * p.v[0] + p.v[1] * p.v[1] + p.v[2] * p.v[2]);
            if (vl > 1e-3f) {
                float dn[3] = {p.v[0] / vl, p.v[1] / vl, p.v[2] / vl}, cr[3] = {dn[1] * F[2] - dn[2] * F[1], dn[2] * F[0] - dn[0] * F[2], dn[0] * F[1] - dn[1] * F[0]}, cl = std::sqrt(cr[0] * cr[0] + cr[1] * cr[1] + cr[2] * cr[2]);
                if (cl > 1e-3f) { memcpy(A, dn, 12); for (int j = 0; j < 3; j++) B[j] = cr[j] / cl; la = p.size + vl / 60.0f; }
            }
        }
        for (int c = 0; c < 6; c++) {
            for (int j = 0; j < 3; j++) vb.push_back(p.p[j] + B[j] * CX[c] * lb + A[j] * CY[c] * la);
            vb.push_back(CX[c] * 0.5f + 0.5f); vb.push_back(CY[c] * 0.5f + 0.5f); vb.push_back((float)p.kind + p.seed); vb.push_back(al);
            vb.push_back(p.col[0]); vb.push_back(p.col[1]); vb.push_back(p.col[2]);
        }
    }
    VkUboWse u{};
    memcpy(u.wq, aw_q, sizeof(u.wq));
    u.vw[0] = (float)w; u.vw[1] = (float)h; u.vw[2] = (float)d->w; u.vw[3] = (float)d->h;
    u.zk[0] = at_zk[0]; u.zk[1] = at_zk[1]; u.zk[2] = at_zk[2]; u.zk[3] = at_zk[3];
    u.zk2[0] = at_zk[4]; u.zk2[1] = at_zk[5]; u.zk2[2] = sfar;
    uint32_t wcl = psp_map_wcol;
    float tc[3] = {(wcl & 255) / 255.0f, ((wcl >> 8) & 255) / 255.0f, ((wcl >> 16) & 255) / 255.0f};
    if (wat_scol[3] > 0.0f) for (int j = 0; j < 3; j++) tc[j] = wat_scol[j];
    u.wt[0] = tc[0]; u.wt[1] = tc[1]; u.wt[2] = tc[2];

    VkRec& rec = vk_rec_gpu();
    uint32_t depTex = d->dtex;
    vk_prepare_sampled(rec, &depTex, 1);
    VkBuffer ubuf = VK_NULL_HANDLE, vbuf = VK_NULL_HANDLE;
    uint32_t uoff = 0; VkDeviceSize voff = 0;
    if (!vk_upload_ubo(rec, &u, sizeof(u), &ubuf, &uoff)) return;
    if (!vk_upload_vbo(rec, vb.data(), vb.size() * 4, &vbuf, &voff)) return;
    vk_ensure_pass_tex(rec, vkr_col(d), 0, vkr_h(d));
    VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;

    VkPipeKey pk{};
    pk.prog = VKP_WSE; pk.vtxType = VKV_WSE; pk.topology = 0;
    pk.colorFmt = (uint8_t)rec.curColFmtId; pk.depthFmt = VKF_NONE; pk.samples = (uint8_t)rec.curSamples;
    pk.colorMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    pk.blendEn = 1;
    pk.srcCol = VK_BLEND_FACTOR_ONE; pk.dstCol = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; pk.colOp = VK_BLEND_OP_ADD;
    pk.srcAlp = VK_BLEND_FACTOR_ONE; pk.dstAlp = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; pk.alpOp = VK_BLEND_OP_ADD;
    VkPipeline pipe = vk_pipe_get(pk, rec.curRp);
    if (!pipe) return;
    vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    rec.curPipe = pipe; rec.curProg = VKP_WSE;
    vk_desc_bind(rec, VKP_WSE, &depTex, 1, sizeof(u), uoff, ubuf);
    vk_bind_dyn_state(cmd, 0.0f, 0.0f, (float)d->w, (float)d->h, 0, 0, w, h);
    vkf::vkCmdBindVertexBuffers(cmd, 0, 1, &vbuf, &voff);
    vkf::vkCmdDraw(cmd, (uint32_t)(vb.size() / 10), 1, 0, 0);
}

// ---- Atmosphere, enhanced water, rain, sun glare, haze, sparking flames ----
static void vkr_at_target(int i, int w, int h) {
    if (!vkr_at_tex[i] || vkr_at_w[i] != w || vkr_at_h[i] != h) {
        vkr_ensure_tex(vkr_at_tex[i], w, h, VKF_RGBA16F, VKR_COL_USAGE, 1, true, true);
        vkr_at_w[i] = w; vkr_at_h[i] = h;
    }
}

static void vkr_atm_pass(DestGL* d, int w, int h) {
    int lv = at_level(), gm = at_glare();
    atm_pick(d->dir & 0x0FFFFFFFu);
    bool gon = gm > 0 && psp_map_glare[6] && at_on_flag(psp_map_glare[0]);
    bool wenh = wat_enh && psp_map_wimm && wsf_frame > 0 && aw_ok && !psp_gpu_split2();
    bool wson = (ws_on() && aw_ok && wat_stale < 30) || wenh;
    bool rson = rn_live() && aw_ok && !psp_gpu_split2();
    bool sson = !wse_p.empty() && aw_ok && !psp_gpu_split2();
    bool cson = (chg_k > 0.0f || psp_spark_n > 0 || spk_any || spk_fn > 0) && !psp_gpu_split2();
    if (!at_ok || (lv == 0 && !gon && !wson && !rson && !sson && !cson) || !at_full || psp_sel3d_open()) return;
    bool conly = atb_on() && lv == 0 && !gon && !wson && !rson && !sson && !wenh && (chg_k <= 0.0f || cdk_done_f == toon_fno) && !d->mfbo;
    if (lv == 0) at_pan[1] = at_pan[3] = 0;

    bool on_scr = at_sun[2] > 0.5f && at_sun[0] >= 0 && at_sun[0] <= w && at_sun[1] >= 0 && at_sun[1] <= h;
    if (gon) { gl_acc += at_dt * 60.0; int n = 0; while (gl_acc >= 1.0 && n < 8) { glare_step(on_scr, gm); gl_acc -= 1.0; n++; } if (gl_acc > 1.0) gl_acc = 0; }

    int med = (psp_map_water && psp_map_tint[1][5] && at_on_flag(psp_map_tint[1][0]) && at_cam_y > WAT_LSIGN * psp_map_wlevel) ? 1 : 0;
    const int* tt = psp_map_tint[med];
    bool ton = lv > 0 && tt[5] && at_on_flag(tt[0]) && (tt[0] & 2);
    static float lut[256]; static int lut_key[6] = {-1, -1, -1, -1, -1, -1};
    if (ton && memcmp(lut_key, tt, sizeof(lut_key))) {
        memcpy(lut_key, tt, sizeof(lut_key));
        at_curve(tt + 2, lut);
        if (tt[0] & 4) lut[255] = 0.0f;
    }
    float a8 = ((tt[1] >> 24) & 255) / 255.0f, cr = (tt[1] & 255) / 255.0f, cg = ((tt[1] >> 8) & 255) / 255.0f, cb = ((tt[1] >> 16) & 255) / 255.0f;

    if (wenh) vkr_wk_put(d);
    if (d->mfbo) vkr_resolve(d);
    uint32_t src = vkr_copy_fb(d);
    vk_tex_sampler_set(src, 1, 1, 0, 0, 0, 1.0f, 0.0f, 0);

    bool near_scr = at_sun[2] > 0.5f && at_sun[0] > -0.15f * w && at_sun[0] < 1.15f * w && at_sun[1] > -0.15f * h && at_sun[1] < 1.15f * h;
    uint32_t at_k = (wson ? 1u : 0u) | (rson ? 2u : 0u) | (at_pan[1] > 0.0f ? 4u : 0u) |
                    (psp_map_haze[9] && (psp_map_haze[0] & 1) ? 8u : 0u) | (spk_any ? 16u : 0u) | (gm == 2 && near_scr ? 32u : 0u);
    flg_atk = (int)at_k;

    VkUboAtm u{};
    bool dmode = toon_env("TTT_FX_ATMDEPTH", 1.0f) > 0.5f;
    for (int j = 0; j < 8; j++) {
        uint16_t v = (uint16_t)(ol_ids[j] & ~ol_bg[j] & (dmode && j == 7 ? 0x7FFF : 0xFFFF));
        u.fid[j >> 2][j & 3] = (float)v;
    }
    float sfar = toon_env("TTT_FX_SUNFAR", 1500.0f), b0 = toon_env("TTT_FX_SOFTSTART", 2500.0f), b1 = toon_env("TTT_FX_SOFTEND", 9000.0f);
    u.vw[0] = (float)w; u.vw[1] = (float)h; u.vw[2] = (float)d->w; u.vw[3] = (float)d->h;
    u.sun[0] = at_sun[0]; u.sun[1] = at_sun[1]; u.sun[2] = near_scr ? 1.0f : 0.0f; u.sun[3] = std::max(1.0f, 0.012f * w);
    u.zk[0] = at_zk[0]; u.zk[1] = at_zk[1]; u.zk[2] = at_zk[2]; u.zk[3] = at_zk[3];
    u.zk2[0] = at_zk[4]; u.zk2[1] = at_zk[5]; u.zk2[2] = sfar;
    bool aer = lv == 2 && dmode;
    u.ap[0] = aer ? std::max(0.0f, toon_env("TTT_FX_AERK", 0.225f)) : 0.0f;
    u.ap[1] = toon_env("TTT_FX_AER0", 150.0f);
    u.ap[2] = std::max(1.0f, toon_env("TTT_FX_AERD", 1500.0f));
    u.ap[3] = dmode ? std::max(0.0f, toon_env("TTT_FX_ATMFOGK", 0.5f)) : (lv == 2 ? toon_env("TTT_FX_SOFTK", 0.35f) : 0.0f);
    u.bz[0] = b0; u.bz[1] = std::max(b1, b0 + 1.0f); u.bz[2] = std::max(0.0f, toon_env("TTT_FX_TINTK", 0.7f));
    u.tn[0] = cr * 128.0f * a8; u.tn[1] = cg * 128.0f * a8; u.tn[2] = cb * 128.0f * a8; u.tn[3] = !ton ? 0.0f : ((tt[0] & 2) ? 1.0f : 2.0f);
    u.tb[0] = cr; u.tb[1] = cg; u.tb[2] = cb; u.tb[3] = a8;
    memcpy(u.tl, lut, sizeof(u.tl));

    static float lut2[256]; static int fog_key[5] = {-1, -1, -1, -1, -1};
    float zsv = toon_env("TTT_FX_ATMZS", 0.0f), zcam = std::max(1.0f, toon_env("TTT_FX_ATMCAM", 26.8f));
    float zmn = 1.0f, zmx = 10877000.0f, zn = 0.3f, zf = 65536.0f;
    float az = zf * zn * (zmx - zmn) / (zf - zn), cz = (zmn * zf - zmx * zn) / (zf - zn);
    const int* fg = psp_map_fog;
    bool fmap = fg[4] && (fg[0] & 1) && (fg[3] & 255) > (fg[1] & 255);
    int fk[5] = {fmap ? fg[0] : 2, fmap ? fg[1] : 0, fmap ? fg[2] : (222 | 23 << 8), fmap ? fg[3] : (255 | 255 << 8), fmap ? 1 : 0};
    bool fon = dmode && lv > 0 && toon_env("TTT_FX_ATMFOG", 1.0f) > 0.5f;
    if (fon && memcmp(fog_key, fk, sizeof(fog_key))) {
        memcpy(fog_key, fk, sizeof(fog_key));
        at_curve(fk + 1, lut2);
        if (fk[0] & 2) lut2[255] = 0.0f;
    }
    if (fon) memcpy(u.tl2, lut2, sizeof(u.tl2));
    u.fq[0] = !dmode ? 0.0f : (fon ? 2.0f : 1.0f);
    u.fq[1] = zsv > 0.0f ? zsv : -zcam; u.fq[2] = az; u.fq[3] = cz;

    // Water surface, rings, rain, sparking, ripples
    float* q = aw_q;
    q[40] = WAT_LSIGN * psp_map_wlevel; q[41] = wson ? 1.0f : 0.0f; q[42] = (float)(toon_fno / 60.0);
    q[43] = std::max(0.0f, std::min(1.0f, toon_env("TTT_FX_WSURFK", 0.75f)));
    if (sky_cur.w > 0.01) { for (int j = 0; j < 3; j++) q[44 + j] = (float)(sky_cur.c[j] / sky_cur.w); }
    else { q[44] = 0.6f; q[45] = 0.7f; q[46] = 0.9f; }
    q[47] = psp_map_sun[3] > 0.5f ? 1.0f : 0.0f; q[48] = psp_map_sun[0]; q[49] = -psp_map_sun[1]; q[50] = psp_map_sun[2];
    q[51] = std::max(0.0f, toon_env("TTT_FX_WSPEC", 1.0f));
    int nr = 0;
    for (int k = 0; k < 9 && nr < 4; k++) {
        const WRing& r = wr_f[k];
        if (r.f != toon_fno && r.f + 1 != toon_fno) continue;
        if (r.n < 3 || !(r.y0 < q[40] && r.y1 > q[40])) continue;
        q[52 + 4 * nr] = (float)(r.sx / r.n); q[53 + 4 * nr] = (float)(r.sz / r.n);
        q[54 + 4 * nr] = (float)std::max(1.5, 0.5 * std::max(r.x1 - r.x0, r.z1 - r.z0)); q[55 + 4 * nr] = 1.0f; nr++;
    }
    for (int k = nr; k < 4; k++) q[55 + 4 * k] = 0.0f;
    memcpy(u.wq, q, sizeof(u.wq));

    {
        uint32_t wcl = psp_map_wcol;
        float tc[3] = {(wcl & 255) / 255.0f, ((wcl >> 8) & 255) / 255.0f, ((wcl >> 16) & 255) / 255.0f};
        if (wat_scol[3] > 0.0f) for (int k = 0; k < 3; k++) tc[k] = wat_scol[k];
        u.wm[0] = wenh ? 1.0f : 0.0f; u.wm[1] = tc[0]; u.wm[2] = tc[1]; u.wm[3] = tc[2];
        u.wc[0] = tc[0] * 0.45f; u.wc[1] = tc[1] * 0.45f; u.wc[2] = tc[2] * 0.45f; u.wc[3] = toon_env("TTT_FX_WDEEP", 150.0f);
        if (wenh) wat_enh_ok = toon_fno;
        wsf_frame = 0;
    }
    u.rq[0] = rson ? 1.0f : 0.0f; u.rq[1] = gsn.rn_flash;
    u.rq[2] = std::max(0.0f, std::min(1.0f, toon_env("TTT_FX_RAIN_DENS", 0.38f)));
    u.rq[3] = std::max(0.0f, toon_env("TTT_FX_RAIN_AURA", 1.0f));
    u.rw[0] = gsn.rn_wind[0]; u.rw[1] = gsn.rn_wind[1];
    u.rw[2] = std::max(0.0f, toon_env("TTT_FX_RAIN_K", 1.0f));
    u.rw[3] = std::max(0.0f, toon_env("TTT_FX_RAIN_SPLASH", 1.0f));
    u.rx[0] = wt_enh ? rn_wet : 0.0f; u.rx[1] = std::max(0.0f, toon_env("TTT_FX_WET_REFL", 1.0f));
    if (rson) rn_drawn = toon_fno + 1;

    u.ck[0] = chg_k * std::max(0.0f, toon_env("TTT_CHARGE2_DARK", 1.0f));
    u.ck[1] = (float)(toon_fno / 60.0 - std::floor(toon_fno / 60.0 / 600.0) * 600.0);
    u.ck[2] = spk_any ? std::max(0.0f, toon_env("TTT_CHARGE2_FLAME", 1.0f)) : 0.0f;
    u.ck[3] = std::max(10.0f, toon_env("TTT_CHARGE2_NEAR", 300.0f));
    for (int sl = 0; sl < 8; sl++) { for (int j = 0; j < 3; j++) u.skc[sl][j] = spk_c[sl][j]; u.skc[sl][3] = spk_f[sl]; }
    for (int i = 0; i < 128; i++) u.idw[i >> 2][i & 3] = (float)ol_who[i];
    memcpy(u.fpt, spk_gpu, sizeof(u.fpt));
    memcpy(u.skd, spk_d, sizeof(u.skd));
    u.cka = (cdk_done_f == toon_fno) ? 1.0f : 0.0f;
    if (gsn.wsr_f && toon_fno + 1 - gsn.wsr_f <= 2u) memcpy(u.wr, gsn.wsr_q, sizeof(u.wr));
    u.pb[0] = at_pan[0] * w / 512.0f; u.pb[1] = at_pan[1]; u.pb[2] = at_pan[2] * w / 512.0f; u.pb[3] = at_pan[3];

    // The OpenGL ATM_FS has two "md == 5" branches (water mask, then glow downsample) and the first one wins, so the sun
    // glow never reaches the screen there. Same look here: no glow chain, only the lens flare.
    float fa = 1.0f;
    if (toon_env("TTT_FX_SUNAIM", 1.0f) > 0.5f) {
        float a0 = toon_env("TTT_FX_SUNAIM0", 0.1f), a1 = std::max(a0 + 0.01f, toon_env("TTT_FX_SUNAIM1", 1.1f));
        float dn = std::hypot(at_sun[0] - 0.5f * w, at_sun[1] - 0.5f * h) / std::max(1.0f, 0.5f * h);
        float t = std::min(1.0f, std::max(0.0f, (dn - a0) / (a1 - a0)));
        fa = at_sun[2] > 0.5f ? 1.0f - t * t * (3.0f - 2.0f * t) : 0.0f;
    }
    float ex = (gm == 2 && near_scr) ? std::max(0.0f, toon_env("TTT_FX_FLAREK", 0.9f)) : 0.0f;
    u.gp[0] = 0.0f; u.gp[1] = (float)at_dt; u.gp[2] = gon ? psp_map_glare[5] / 128.0f : 1.0f; u.gp[3] = ex;

    // Bindings for VKP_ATM: [src, dep, aux, ray, st, hal, fgt, hzj]
    uint32_t texs[8] = {src, d->dtex, src, src, vkr_at_stex[vkr_at_cur], src, src, 0};

    // Sub-pass 0: 2x1 state update (sun visibility + nearest fighter Z + smoothed sky)
    int nx = vkr_at_cur ^ 1;
    u.am[0] = 0; u.am[1] = 0; u.am[2] = 0; u.am[3] = 0;
    vkr_fs_draw(vkr_at_stex[nx], 0, 1, VKP_ATM, &u, sizeof(u), texs, 8, 0, 0, 2, 1, 0, 0, 2, 1, 0xF, false, 1, 0, 0, 1, 0, 0, at_k);
    vkr_at_cur = nx;
    texs[4] = vkr_at_stex[vkr_at_cur];

    int hw = std::max(w / 2, 1), hh = std::max(h / 2, 1), qw = std::max(w / 4, 1), qh = std::max(h / 4, 1);
    vkr_at_target(0, hw, hh); vkr_at_target(1, qw, qh); vkr_at_target(2, qw, qh);

    auto atDraw = [&](int idx, int tw, int th, float mode, float a, float b, uint32_t auxTex) {
        u.am[0] = mode; u.am[1] = a; u.am[2] = b; u.am[3] = 0;
        texs[2] = auxTex;
        vkr_fs_draw(vkr_at_tex[idx], 0, th, VKP_ATM, &u, sizeof(u), texs, 8, 0, 0, tw, th, 0, 0, tw, th, 0xF, false, 1, 0, 0, 1, 0, 0, at_k);
    };

    if (lv == 2 || fon) atDraw(0, hw, hh, 1.0f, (float)w / hw, (float)h / hh, src);
    int fh = std::max(1, std::min(lv == 2 ? (int)toon_env("TTT_FX_ATMFOGH", 360.0f) : 224, hh));
    int fw = std::max(1, std::min(hw, (int)std::lround((double)fh * w / std::max(1, h))));
    if (fon) { vkr_at_target(7, fw, fh); atDraw(7, fw, fh, 1.0f, (float)hw / fw, (float)hh / fh, vkr_at_tex[0]); }

    if (ex > 0.001f) {
        atDraw(2, qw, qh, 2.0f, (float)w / qw, (float)h / qh, src);
        texs[3] = vkr_at_tex[2];
    } else {
        texs[3] = src;
        u.gp[2] = 1.0f; u.gp[3] = 0.0f;
    }
    texs[2] = src;
    texs[5] = vkr_at_tex[0];
    texs[6] = fon ? vkr_at_tex[7] : vkr_at_tex[0];

    // Heat haze
    {
        static int hzon = 1, hn = 0;
        if ((hn++ & 255) == 0) { const char* e = getenv("TTT_BT3_HAZE"); hzon = !(e && *e == '0'); }
        const int* hp = psp_map_haze;
        bool hon = hzon && hp[9] && (hp[0] & 1) && dmode && lv > 0 && !psp_gpu_split2();
        if (hon) {
            int cols = std::min(std::max(hp[5], 2), 20), rows = std::min(std::max(hp[6], 2), 50);
            if (memcmp(hz_key, hp + 2, sizeof(hz_key))) { memcpy(hz_key, hp + 2, sizeof(hz_key)); at_curve(hp + 2, hz_lut); memset(hz_cur, 0, sizeof(hz_cur)); hz_frame = 0; }
            hz_acc += at_dt * 30.0;
            for (int ns = 0; hz_acc >= 1.0 && ns < 4; ns++) { hz_step(cols, rows, hp[7], hp[8], hp[9] & 255, psp_map_haze_follow); hz_acc -= 1.0; }
            if (hz_acc > 1.0) hz_acc = 0;
            static uint16_t jb16[50 * 20 * 4];
            for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) {
                uint16_t* q16 = jb16 + 4 * (r * cols + c);
                q16[0] = vkr_f32_to_f16((float)hz_cur[r][c][0]);
                q16[1] = vkr_f32_to_f16((float)hz_cur[r][c][1]);
                q16[2] = q16[3] = 0;
            }
            vkr_ensure_tex(vkr_hz_tex, cols, rows, VKF_RGBA16F, VKR_TEX_USAGE, 1, false, false);
            vkr_hz_w = cols; vkr_hz_h = rows;
            vk_tex_upload(vk_rec_gpu(), vkr_hz_tex, 0, 0, 0, cols, rows, jb16, cols, false, true);
            float sc = psp_map_top < -1.0f ? 1.0f - 0.5f * at_cam_y / psp_map_top : 1.0f;
            uint32_t hc = (uint32_t)hp[1];
            u.hzq[0] = 1.0f; u.hzq[1] = sc * std::max(0.0f, toon_env("TTT_FX_HAZEK", 0.75f)); u.hzq[2] = (float)cols; u.hzq[3] = (float)rows;
            u.hzc[0] = (hc & 255) / 128.0f; u.hzc[1] = ((hc >> 8) & 255) / 128.0f; u.hzc[2] = ((hc >> 16) & 255) / 128.0f;
            memcpy(u.tl3, hz_lut, sizeof(u.tl3));
            texs[7] = vkr_hz_tex;
        }
    }

    u.am[0] = 3.0f; u.am[1] = 0.0f; u.am[2] = fa; u.am[3] = 0.0f;
    atab_cur = atab_mode();
    u.cutm = atab_cur ? (1 << (atab_cur - 1)) : 0;
    {
        float b[4] = {1e9f, 1e9f, -1e9f, -1e9f};
        for (int i = 0; i < 48; i++) { const float* f = spk_gpu[i]; if (f[2] <= 0.0f) continue; b[0] = std::min(b[0], f[0] - 0.65f * f[2]); b[2] = std::max(b[2], f[0] + 0.65f * f[2]); b[1] = std::min(b[1], f[1] - 2.05f * f[2]); b[3] = std::max(b[3], f[1] + 0.4f * f[2]); }
        memcpy(u.fbb, b, sizeof(u.fbb));
    }

    int scX = 0, scY = 0, scW = w, scH = h;
    bool md3 = true;
    if (conly) {
        float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
        if (spk_any) for (int i = 0; i < 48; i++) { const float* f = spk_gpu[i]; if (f[2] <= 0.0f) continue; bx0 = std::min(bx0, f[0] - 0.6f * f[2]); bx1 = std::max(bx1, f[0] + 0.6f * f[2]); by0 = std::min(by0, f[1] - 2.0f * f[2]); by1 = std::max(by1, f[1] + 0.35f * f[2]); }
        int ix0 = std::max(0, (int)std::floor(bx0) - 2), iy0 = std::max(0, (int)std::floor(by0) - 2);
        int ix1 = std::min(w, (int)std::ceil(bx1) + 2), iy1 = std::min(h, (int)std::ceil(by1) + 2);
        if (ix1 <= ix0 || iy1 <= iy0) md3 = false;
        else { scX = ix0; scY = iy0; scW = ix1 - ix0; scH = iy1 - iy0; }
        atb_n++; if (md3) atb_px += (double)(ix1 - ix0) * (iy1 - iy0);
    }

    if (md3) {
        vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_ATM, &u, sizeof(u), texs, 8,
                    0, 0, d->w, d->h, scX, scY, scW, scH,
                    VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT,
                    false, 1, 0, 0, 1, 0, 0, at_k);
    }
    if (wenh) {
        u.am[0] = 6.0f; // clear water mask alpha (126 -> 255)
        vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_ATM, &u, sizeof(u), texs, 8,
                    0, 0, d->w, d->h, 0, 0, w, h,
                    VK_COLOR_COMPONENT_A_BIT, false, 1, 0, 0, 1, 0, 0, at_k);
    }
    if (wenh || sson) vkr_wse_frame(d, w, h, sfar);
    vk_tex_sampler_set(src, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
    if (d->mfbo) d->dirty = true;
}

// ---- SZ charge darkness pass (before effects batch) ----
static bool vkr_cdk_pass(DestGL* d, int w, int h) {
    if (!d || !d->dtex) return false;
    if (d->mfbo) vkr_resolve(d);
    uint32_t src = vkr_copy_fb(d);
    VkUboCdk u{};
    u.vw[0] = (float)w; u.vw[1] = (float)h; u.vw[2] = (float)d->w; u.vw[3] = (float)d->h;
    u.zk[0] = at_zk[0]; u.zk[1] = at_zk[1]; u.zk[2] = at_zk[2]; u.zk[3] = at_zk[3];
    u.zk2[0] = at_zk[4]; u.zk2[1] = at_zk[5];
    bool dmode = toon_env("TTT_FX_ATMDEPTH", 1.0f) > 0.5f;
    for (int j = 0; j < 8; j++) u.fid[j >> 2][j & 3] = (float)(uint16_t)(ol_ids[j] & ~ol_bg[j] & (dmode && j == 7 ? 0x7FFF : 0xFFFF));
    u.ck[0] = chg_k * std::max(0.0f, toon_env("TTT_CHARGE2_DARK", 1.0f));
    u.ck[1] = afx_black ? 1.0f : 0.0f;
    u.ck[3] = std::max(10.0f, toon_env("TTT_CHARGE2_NEAR", 300.0f));
    uint32_t texs[3] = {src, d->dtex, vkr_at_stex[vkr_at_cur]};
    vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_CDK, &u, sizeof(u), texs, 3,
                0, 0, d->w, d->h, 0, 0, w, h,
                VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT);
    if (d->mfbo) d->dirty = true;
    return true;
}

// ---- Animation event fighter effects (aura outline, afterimage trail, metallic body) ----
static void vkr_afx_pass(DestGL* d, int w, int h) {
    if (afx_done_f == toon_fno || afx_black || !afx_fig_any() || !d) return;
    afx_done_f = toon_fno;
    PERF_SUB("pase efectos de animacion");

    VkUboAfx u{};
    for (int id = 0; id < 127; id++)
        if (((ol_ids[id >> 4] & ~ol_bg[id >> 4]) >> (id & 15)) & 1) { int k = ol_who[id]; if (k >= 1 && k <= 4) u.lut[id >> 2][id & 3] = (float)k; }
    int sc = scale_int();
    double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    uint32_t src = vkr_copy_fb(d);

    bool trail = false; float ton[4] = {};
    for (int s = 0; s < 4; s++) if (afx_on[s][2]) { trail = true; ton[s] = 1; }
    int rw = std::max(1, w / 2), rh = std::max(1, h / 2);
    if (trail && (vkr_afx_rw != rw || vkr_afx_rh != rh || !vkr_afx_rtex[0])) {
        for (int i = 0; i < AFX_RN; i++) {
            vkr_ensure_tex(vkr_afx_rtex[i], rw, rh, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
            afx_ring[i].t = -10;
        }
        vkr_afx_rw = rw; vkr_afx_rh = rh;
    }

    uint32_t gtex[4] = {0, 0, 0, 0};
    if (trail) {
        static const double AGE[4] = {0.05, 0.10, 0.15, 0.20};
        static const float ALPHA[4] = {0.5f, 0.36f, 0.24f, 0.13f};
        for (int g = 0; g < 4; g++) {
            int best = -1; double bd = 0.03;
            for (int i = 0; i < AFX_RN; i++) { double dd = std::fabs(now - afx_ring[i].t - AGE[g]); if (dd < bd) { bd = dd; best = i; } }
            if (best < 0) continue;
            const AfxRing& r = afx_ring[best];
            for (int s = 0; s < 4; s++) {
                if (!ton[s] || !r.on[s]) continue;
                float a[2], b[2];
                if (!afx_proj(r.cam, r.pos[s], (float)sc, a) || !afx_proj(psp_cam_m, r.pos[s], (float)sc, b)) continue;
                float* q = u.gsh[s * 4 + g];
                q[0] = b[0] - a[0]; q[1] = b[1] - a[1]; q[2] = ALPHA[g]; q[3] = 1.0f;
                gtex[g] = vkr_afx_rtex[best];
            }
        }
    }

    bool ol = false;
    for (int s = 0; s < 4; s++) {
        uint32_t v = afx_on[s][1], m = afx_on[s][3], t = afx_on[s][2];
        if (v) { ol = true; uint32_t c = (v & 0xFFFFFF) ? v : 0x01FFE070u; u.ocol[s][0] = ((c >> 16) & 255) / 255.0f; u.ocol[s][1] = ((c >> 8) & 255) / 255.0f; u.ocol[s][2] = (c & 255) / 255.0f; u.ocol[s][3] = 1.0f; }
        if (m) {
            uint32_t c = (m & 0xFFFFFF) ? m : 0x01C8DCFFu;
            u.mcol[s][0] = ((c >> 16) & 255) / 255.0f; u.mcol[s][1] = ((c >> 8) & 255) / 255.0f; u.mcol[s][2] = (c & 255) / 255.0f; u.mcol[s][3] = 1.0f;
            if (!v) { ol = true; for (int j = 0; j < 3; j++) u.ocol[s][j] = u.mcol[s][j]; u.ocol[s][3] = 0.55f; }
        }
        if (t) { u.tcol[s][0] = ((t >> 16) & 255) / 255.0f; u.tcol[s][1] = ((t >> 8) & 255) / 255.0f; u.tcol[s][2] = (t & 255) / 255.0f; u.tcol[s][3] = (t & 0xFFFFFF) ? 2.0f : 1.0f; }
    }

    bool metal = u.mcol[0][3] + u.mcol[1][3] + u.mcol[2][3] + u.mcol[3][3] > 0.0f;
    bool dep = metal && d->dtex != 0 && psp_cam_m[17] > 0;
    if (dep) {
        u.zk[0] = at_zk[0]; u.zk[1] = at_zk[1]; u.zk[2] = at_zk[2]; u.zk[3] = at_zk[3];
        u.zk2[0] = at_zk[4]; u.zk2[1] = at_zk[5];
        u.prj[0] = 240.0f * sc; u.prj[1] = 136.0f * sc; u.prj[2] = psp_cam_m[17] * 240.0f * sc; u.prj[3] = psp_cam_m[18] * 136.0f * sc;
        float vk = 0.0f, vp3[3] = {0, 0, 0}, vc3[3] = {0, 0, 0};
        if (vfx_prev.w > 0.0005) {
            vk = (float)std::min(vfx_prev.w * toon_env("TTT_AFX_VFXK", 8.0f), 1.0);
            for (int j = 0; j < 3; j++) { vp3[j] = (float)(vfx_prev.p[j] / vfx_prev.w); vc3[j] = (float)std::min(vfx_prev.c[j] / vfx_prev.w, 1.0); }
        }
        u.vfl[0] = vp3[0]; u.vfl[1] = -vp3[1]; u.vfl[2] = -vp3[2]; u.vfl[3] = vk * 0.45f;
        u.vfc[0] = vc3[0]; u.vfc[1] = vc3[1]; u.vfc[2] = vc3[2]; u.vfc[3] = 1.0f;
        if (toon_env("TTT_CEL_GLOW", 1) <= 0.5f) memset(g3_lut, 0, sizeof(g3_lut));
        uint8_t gk = (uint8_t)std::max(0.0f, std::min(255.0f, toon_env("TTT_AFX_GLOW", 60.0f)));
        for (int id = 0; id < 127; id++) {
            float lv = u.lut[id >> 2][id & 3];
            if (lv > 0 && u.mcol[(int)lv - 1][3] > 0) { g3_lut[id] = std::max(g3_lut[id], gk); g3_any = true; afx_glow_f = toon_fno; }
        }
    }
    u.prm[0] = ol ? 3.0f * sc * std::max(0.5f, toon_env("TTT_AFX_OLW", 1.0f)) : 0.0f;
    u.prm[1] = dep ? 1.0f : 0.0f; u.prm[2] = (float)d->w; u.prm[3] = (float)d->h;

    uint32_t texs[6] = {src, gtex[0], gtex[1], gtex[2], gtex[3], dep ? d->dtex : 0};
    vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_AFX, &u, sizeof(u), texs, 6,
                0, 0, d->w, d->h, 0, 0, w, h,
                VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT);

    if (trail) {
        static double last = 0;
        if (now - last >= 0.025) {
            last = now;
            AfxRing& r = afx_ring[vkr_afx_ri];
            r.t = now; memcpy(r.cam, psp_cam_m, sizeof(r.cam)); memcpy(r.pos, psp_afx_pos, sizeof(r.pos));
            for (int s = 0; s < 4; s++) r.on[s] = ton[s] > 0;
            VkUboAfxCap cu{};
            memcpy(cu.lut, u.lut, sizeof(cu.lut));
            memcpy(cu.on, ton, sizeof(cu.on));
            vkr_fs_draw(vkr_afx_rtex[vkr_afx_ri], 0, rh, VKP_AFX_CAP, &cu, sizeof(cu), &src, 1,
                        0, 0, rw, rh, 0, 0, rw, rh);
            vkr_afx_ri = (vkr_afx_ri + 1) % AFX_RN;
        }
    }
    if (d->mfbo) d->dirty = true;
}

// ---- Screen effects / bloom / water wobble pass ----
static void vkr_wat_pass(DestGL* d, int x0, int y0, int w, int h, float wave) {
    vkr_afx_pass(d, w, h);
    if (g3_any && (toon_env("TTT_CEL_GLOW", 1) > 0.5f || afx_glow_f == toon_fno)) vkr_g3_pass(d, w, h);
    vkr_atm_pass(d, w, h);

    static int sv = -1;
    if (sv < 0) { const char* e = getenv("TTT_FX_SKIP"); sv = e && *e ? atoi(e) : 1; }
    bool need = wave > 0 || gfxw_now || fx.ab > 0 || fx.lines > 0 || fx.imode || fx.rush > 0 ||
                fx.dash * FX_SPEEDK > 0 || (FX_BLOOM > 0 && FX_BLOOMK > 0) || std::fabs(fx.shx) + std::fabs(fx.shy) > 0.0f;
    if (sv > 0 && !need) { wat_skip_n++; wat_passes++; wat_done = true; return; }

    int sc = scale_int();
    bool fast = FX_BLOOM > 0 && wave <= 0 && !gfxw_now && fx.ab <= 0 && fx.lines <= 0 && !fx.imode &&
                fx.rush <= 0 && !(fx.dash * FX_SPEEDK > 0) && fx.shx == 0.0f && fx.shy == 0.0f;

    uint32_t t = 0;
    if (fast) { if (d->mfbo) vkr_resolve(d); t = d->tex; }
    else t = vkr_copy_fb(d);
    vk_tex_sampler_set(t, 1, 1, 0, 0, 0, 1.0f, 0.0f, 0);

    bool soft = FX_BLOOM > 1.5f && vkr_fx_pyr_make(w, h);
    bool bloom = soft || (FX_BLOOM > 0 && FX_BLOOMK > 0 && vkr_fx_bloom_make(std::max(w / 4, 1), std::max(h / 4, 1)));
    uint32_t glowTex = 0;
    if (soft) {
        VkUboBloom u{};
        u.lim_tg[0] = (w - 0.5f) / d->w; u.lim_tg[1] = (h - 0.5f) / d->h;
        u.lim_tg[2] = (float)vkr_fx_pw[0]; u.lim_tg[3] = (float)vkr_fx_ph[0];
        u.m[0] = 3.0f; u.m[1] = FX_B2TH; u.m[2] = (float)w / vkr_fx_pw[0]; u.m[3] = std::max(FX_B2KNEE, 0.001f);
        vkr_fs_draw(vkr_fx_ptex[0], 0, vkr_fx_ph[0], VKP_FX_BLOOM, &u, sizeof(u), &t, 1,
                    0, 0, vkr_fx_pw[0], vkr_fx_ph[0], 0, 0, vkr_fx_pw[0], vkr_fx_ph[0]);
        for (int k = 1; k < vkr_fx_plv; k++) {
            u.lim_tg[2] = (float)vkr_fx_pw[k]; u.lim_tg[3] = (float)vkr_fx_ph[k];
            u.m[0] = 4.0f; u.m[1] = u.m[2] = u.m[3] = 0.0f;
            uint32_t s = vkr_fx_ptex[k - 1];
            vkr_fs_draw(vkr_fx_ptex[k], 0, vkr_fx_ph[k], VKP_FX_BLOOM, &u, sizeof(u), &s, 1,
                        0, 0, vkr_fx_pw[k], vkr_fx_ph[k], 0, 0, vkr_fx_pw[k], vkr_fx_ph[k]);
        }
        for (int k = vkr_fx_plv - 2; k >= 0; k--) {
            u.lim_tg[2] = (float)vkr_fx_pw[k]; u.lim_tg[3] = (float)vkr_fx_ph[k];
            u.m[0] = 5.0f; u.m[1] = 1.0f; u.m[2] = u.m[3] = 0.0f;
            uint32_t s = vkr_fx_ptex[k + 1];
            vkr_fs_draw(vkr_fx_ptex[k], 0, vkr_fx_ph[k], VKP_FX_BLOOM, &u, sizeof(u), &s, 1,
                        0, 0, vkr_fx_pw[k], vkr_fx_ph[k], 0, 0, vkr_fx_pw[k], vkr_fx_ph[k],
                        0xF, true, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD,
                        VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD);
        }
        glowTex = vkr_fx_ptex[0];
    } else if (bloom) {
        VkUboBloom u{};
        u.lim_tg[0] = (w - 0.5f) / d->w; u.lim_tg[1] = (h - 0.5f) / d->h;
        u.m[0] = 0.0f; u.m[1] = FX_BLOOMTH; u.m[2] = 4.0f; u.m[3] = 0.0f;
        vkr_fs_draw(vkr_fx_btex[0], 0, vkr_fx_bh, VKP_FX_BLOOM, &u, sizeof(u), &t, 1,
                    0, 0, vkr_fx_bw, vkr_fx_bh, 0, 0, vkr_fx_bw, vkr_fx_bh);
        for (int pass = 0; pass < 2; pass++) {
            u.m[0] = 1.0f + pass; u.m[1] = u.m[2] = u.m[3] = 0.0f;
            uint32_t s = vkr_fx_btex[pass];
            vkr_fs_draw(vkr_fx_btex[1 - pass], 0, vkr_fx_bh, VKP_FX_BLOOM, &u, sizeof(u), &s, 1,
                        0, 0, vkr_fx_bw, vkr_fx_bh, 0, 0, vkr_fx_bw, vkr_fx_bh);
        }
        glowTex = vkr_fx_btex[0];
    }

    if (fast) {
        if (bloom) {
            VkUboFxc u{};
            u.wr[0] = (float)w; u.wr[1] = (float)h; u.wr[2] = (float)x0; u.wr[3] = (float)y0;
            u.bk = soft ? (-fx.bloom / (float)vkr_fx_plv) : fx.bloom;
            uint8_t dstF = soft ? VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR : VK_BLEND_FACTOR_ONE;
            vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_FXC, &u, sizeof(u), &glowTex, 1,
                        0, 0, d->w, d->h, x0, y0, w, h,
                        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT,
                        true, VK_BLEND_FACTOR_ONE, dstF, VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ONE, dstF, VK_BLEND_OP_ADD);
            fxc_n++;
        }
        vk_tex_sampler_set(t, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
        wat_passes++; wat_done = true;
        if (d->mfbo) d->dirty = true;
        return;
    }

    VkUboWat u{};
    u.bk = soft ? (-fx.bloom / (float)vkr_fx_plv) : (bloom ? fx.bloom : 0.0f);
    u.wr[0] = (float)w; u.wr[1] = (float)h; u.wr[2] = (float)wat_pu; u.wr[3] = (float)sc;
    u.wa[0] = wave; u.wa[1] = 0.0f; u.wa[2] = (float)x0; u.wa[3] = (float)y0;
    if (gfxw_now) {
        float uv[120]; gfxw_grid(uv);
        uint32_t c = psp_map_wcol;
        u.gwt[0] = (c & 255) / 255.0f; u.gwt[1] = ((c >> 8) & 255) / 255.0f; u.gwt[2] = ((c >> 16) & 255) / 255.0f; u.gwt[3] = 1.0f;
        memcpy(u.guv, uv, sizeof(u.guv));
    }
    u.fb[0] = (float)fx.imode; u.fb[1] = fx.ab; u.fb[3] = std::min(fx.ab * 0.06f, 0.35f);
    u.imp[0] = fx.lines; u.imp[1] = fx.seed; u.imp[2] = fx.shx; u.imp[3] = fx.shy;
    u.afc[0] = ((afx_imp >> 16) & 255) / 255.0f; u.afc[1] = ((afx_imp >> 8) & 255) / 255.0f; u.afc[2] = (afx_imp & 255) / 255.0f; u.afc[3] = 1.0f;
    if (fx.rush > 0) {
        u.rad[0] = fx.rcx * sc; u.rad[1] = fx.rcy * sc; u.rad[2] = fx.rush; u.rad[3] = FX_RUSHK;
        u.dirb[0] = 0.0f; u.dirb[2] = fx.lcx; u.dirb[3] = fx.lcy;
    } else {
        u.rad[0] = fx.dcx * sc; u.rad[1] = fx.dcy * sc; u.rad[2] = fx.dash * FX_SPEEDK; u.rad[3] = FX_SPEEDZ;
        u.dirb[0] = 1.0f; u.dirb[2] = fx.lcx; u.dirb[3] = fx.lcy;
    }
    uint32_t texs[2] = {t, glowTex};
    vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_WAT, &u, sizeof(u), texs, 2,
                0, 0, d->w, d->h, x0, y0, w, h,
                VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT);
    vk_tex_sampler_set(t, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
    wat_passes++; wat_done = true;
    if (d->mfbo) d->dirty = true;
}

// ---- Absolute outline pass ----
static void vkr_ol_pass(DestGL* d, DestGL* b) {
    vkr_resolve(d);
    uint32_t mcopy = vkr_copy_fb(b);
    int dw = 0, dh = 0; psp_window_target(&dw, &dh);
    float wpx = dw > 0 ? 480.0f * scale_int() / dw : 1.0f;
    float r = std::max(1.0f, std::floor(outline_width() * 0.5f * wpx + 0.5f));
    float th = toon_env("TTT_OUTLINE_DEPTH", 0.35f);
    int vw = std::min(d->w, b->w), vh = std::min(d->h, b->h);

    VkUboOl u{};
    uint16_t bg7 = (uint16_t)(1u << 15);
    for (int j = 0; j < 8; j++) {
        uint16_t m = ol_ids[j] & ~ol_bg[j] & (j == 7 ? ~bg7 : 0xFFFF);
        u.olm[j >> 2][j & 3] = (float)m;
    }
    for (int i = 0; i < 128; i++) {
        u.olz[i >> 1][(i & 1) * 2] = ol_zr[i][0];
        u.olz[i >> 1][(i & 1) * 2 + 1] = ol_zr[i][1];
    }
    u.olp[0] = ol_A; u.olp[1] = ol_B; u.olp[2] = th;
    u.olr[0] = r; u.olr[1] = (float)vw; u.olr[2] = (float)vh;
    uint32_t texs[3] = {d->tex, d->dtex, mcopy};
    vkr_fs_draw(b->tex, 0, b->h, VKP_OL, &u, sizeof(u), texs, 3, 0, 0, vw, vh, 0, 0, vw, vh);
}

// ---- Bars behind fighters (marker 0xEF) ----
static void vkr_bk_grab(DestGL* d, int k) {
    if (vkr_bk_w != d->w || vkr_bk_h != d->h || !vkr_bk_tex[0]) {
        for (int i = 0; i < 4; i++) vkr_ensure_tex(vkr_bk_tex[i], d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
        vkr_bk_w = d->w; vkr_bk_h = d->h;
    }
    vkr_resolve(d);
    vk_copy_tex_rect(vk_rec_gpu(), d->tex, vkr_bk_tex[k], 0, 0, 0, 0, d->w, d->h);
}
static bool vkr_kk_begin(DestGL* d) {
    if (vkr_kk_w != d->w || vkr_kk_h != d->h || !vkr_kk_tex) {
        vkr_ensure_tex(vkr_kk_tex, d->w, d->h, VKF_RGBA16F, VKR_COL_USAGE, 1, false, true);
        vkr_ensure_tex(vkr_kk_dep, d->w, d->h, VKF_DEPTH, VKR_DEP_USAGE, 1, false, true);
        vkr_kk_w = d->w; vkr_kk_h = d->h;
    }
    vkr_resolve(d);
    if (d->dtex) vk_blit_tex(vk_rec_gpu(), d->dtex, vkr_kk_dep, 0, 0, d->w, d->h, 0, 0, d->w, d->h, false, true);
    uint32_t s = vkr_bk_tex[0];
    vkr_fs_draw(vkr_kk_tex, 0, d->h, VKP_KK, nullptr, 0, &s, 1, 0, 0, d->w, d->h, 0, 0, d->w, d->h);
    return true;
}
static void vkr_bars_back(bool begin) {
    DestGL* d = glr_current;
    kk_rec = false;
    if (!patch_fx_keep_bars.val || !d || d->width < 480 * scale_int()) { vkr_bk_ok = false; vkr_kk_ok = false; return; }
    if (begin) {
        vkr_bk_grab(d, 0); vkr_bk_ok = false; vkr_kk_ok = false;
        if (patch_bars_layer.val && vkr_kk_begin(d)) { kk_rec = true; kk_d = d; }
        return;
    }
    vkr_bk_grab(d, 1); vkr_bk_ok = true; vkr_bk_d = d;
    vkr_kk_ok = (kk_d == d && vkr_kk_w == d->w && vkr_kk_h == d->h && patch_bars_layer.val);
}
static void vkr_bk_restore(DestGL* d, int mode) {
    if (mode == 0) {
        uint32_t texs[4] = {vkr_bk_tex[0], vkr_bk_tex[1], vkr_bk_tex[2], vkr_bk_tex[3]};
        vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_BARS0, nullptr, 0, texs, 4,
                    0, 0, d->w, vkr_h(d), 0, 0, d->w, vkr_h(d),
                    VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT);
    } else {
        VkUboBars1 u{mode, 0, 0, 0};
        uint32_t texs[5] = {vkr_bk_tex[0], vkr_bk_tex[1], vkr_bk_tex[2], vkr_bk_tex[3], vkr_kk_tex};
        vkr_fs_draw(vkr_col(d), 0, vkr_h(d), VKP_BARS1, &u, sizeof(u), texs, 5,
                    0, 0, d->w, vkr_h(d), 0, 0, d->w, vkr_h(d),
                    VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT);
    }
    if (d->mfbo) d->dirty = true;
}
static void vkr_fx_run(DestGL* d, int mainw, float wave) {
    bool bk = vkr_bk_ok && vkr_bk_d == d && d && vkr_bk_w == d->w && vkr_bk_h == d->h;
    bool kl = bk && vkr_kk_ok;
    if (bk) vkr_bk_grab(d, 2);
    if (kl) vkr_bk_restore(d, 1);
    vkr_wat_pass(d, 0, 0, mainw, 272 * scale_int(), wave);
    if (bk) { vkr_bk_grab(d, 3); vkr_bk_restore(d, kl ? 2 : 0); }
    vkr_bk_ok = false; vkr_kk_ok = false;
}
static void vkr_fx_late() {
    struct BkEnd { ~BkEnd() { vkr_bk_ok = false; vkr_kk_ok = false; kk_rec = false; } } bk_end_;
    DestGL* d = glr_current; int mainw = 480 * scale_int();
    if (!patch_fx_late.val || !d || d->width < mainw || wat_stale >= 30 || wat_done || !wat_3d || wat_split) return;
    bool won = wat_on();
    gfxw_now = won && wat_mode == 2 && psp_map_gfxw && wat_cam[0];
    float wave = won && wat_mode != 2 && wat_cam[0] ? WAT_WAVE : 0.0f;
    bool fx_any = gfxw_now || wave > 0 || fx.rush > 0 || fx.dash > 0 || fx.imode || fx.ab > 0 || fx.lines > 0 ||
                  (FX_BLOOM > 0 && FX_BLOOMK > 0) || g3_any || atm_on() || afx_fig_any();
    if (!fx_any) return;
    vkr_fx_run(d, mainw, wave);
}

// ---- Smooth motion scene copy & warp ----
static void vkr_sm_scene_copy(DestGL* d) {
    if (!d) return;
    vkr_resolve(d);
    int w = d->w, h = 272 * scale_int();
    if (vkr_sm_scn_w != w || vkr_sm_scn_h != h || !vkr_sm_scn_tex) {
        vkr_ensure_tex(vkr_sm_scn_tex, w, h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
        vkr_sm_scn_w = w; vkr_sm_scn_h = h;
    }
    vk_copy_tex_rect(vk_rec_gpu(), d->tex, vkr_sm_scn_tex, 0, 0, 0, 0, w, h);
    sm_scn_dst = (int)(d - glr_dest); sm_scn_f = toon_fno;
}

static uint32_t vkr_sm_present(DestGL* d, uint32_t fin, int ke) {
    int mode = sm_mode();
    int di = (int)(d - glr_dest);
    uint64_t vn = 0, kn = 0;
    for (const SmV& v : sm_mv) if (v.dst == di) { vn++; if (v.kn > 0.5f) kn++; }
    if (!mode) return 0;
    if (vn < 300) { sm_st_few++; return 0; }
    auto t0 = std::chrono::steady_clock::now();
    sm_st_f++;
    double kf = (double)kn / (double)vn, mvm = kn ? sm_mvsum / (double)kn : 0.0;
    sm_st_kn += kf; sm_st_mv += mvm / ke;
    if (kf < SM_CUT_KN || mvm > SM_CUT_MV * 480.0 * ke) { sm_st_cut++; return 0; }

    int ms = d->mfbo ? glr_msaa() : 0;
    int mh = d->mfbo ? d->mh : d->h;
    if (vkr_sm_mw != d->w || vkr_sm_mh != mh || vkr_sm_mms != ms || !vkr_sm_mtex) {
        vkr_ensure_tex(vkr_sm_mtex, d->w, mh, VKF_RGBA16F, VKR_COL_USAGE, ms ? ms : 1, false, true);
        vkr_sm_mw = d->w; vkr_sm_mh = mh; vkr_sm_mms = ms;
    }
    sm_up.clear();
    for (const SmV& v : sm_mv) if (v.dst == di && !v.zw) sm_up.push_back(v);
    size_t nz = sm_up.size();
    for (const SmV& v : sm_mv) if (v.dst == di && v.zw) sm_up.push_back(v);

    VkRec& rec = vk_rec_gpu();
    VkUboSmMot mu{}; mu.vs[0] = (float)d->w; mu.vs[1] = (float)d->h;
    VkBuffer ubuf = VK_NULL_HANDLE, vbuf = VK_NULL_HANDLE;
    uint32_t uoff = 0; VkDeviceSize voff = 0;
    if (!vk_upload_ubo(rec, &mu, sizeof(mu), &ubuf, &uoff)) return 0;
    if (!sm_up.empty() && !vk_upload_vbo(rec, sm_up.data(), sm_up.size() * sizeof(SmV), &vbuf, &voff)) return 0;

    float z4[4] = {0, 0, 0, 0};
    vk_begin_pass_tex(rec, vkr_sm_mtex, vkr_dep(d), true, z4, false, 1.0f, 0, mh);
    VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;

    auto drawSm = [&](bool ztest, uint32_t first, uint32_t count) {
        if (!count) return;
        VkPipeKey pk{};
        pk.prog = VKP_SM_MOT; pk.vtxType = VKV_SM; pk.topology = 0;
        pk.colorFmt = (uint8_t)rec.curColFmtId; pk.depthFmt = (uint8_t)rec.curDepFmtId; pk.samples = (uint8_t)rec.curSamples;
        pk.colorMask = 0xF;
        pk.depthTest = ztest ? 1 : 0; pk.depthWrite = 0; pk.depthCmp = VK_COMPARE_OP_EQUAL;
        VkPipeline pipe = vk_pipe_get(pk, rec.curRp);
        if (!pipe) return;
        vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        rec.curPipe = pipe; rec.curProg = VKP_SM_MOT;
        vk_desc_bind(rec, VKP_SM_MOT, nullptr, 0, sizeof(mu), uoff, ubuf);
        vk_bind_dyn_state(cmd, 0.0f, 0.0f, (float)d->w, (float)d->h, 0, 0, d->w, mh);
        vkf::vkCmdBindVertexBuffers(cmd, 0, 1, &vbuf, &voff);
        vkf::vkCmdDraw(cmd, count, 1, first, 0);
    };
    drawSm(false, 0, (uint32_t)nz);
    drawSm(true, (uint32_t)nz, (uint32_t)(sm_up.size() - nz));

    if (vkr_sm_ow != d->w || vkr_sm_oh != d->h || !vkr_sm_otex[0]) {
        for (int i = 0; i < 2; i++) vkr_ensure_tex(vkr_sm_otex[i], d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
        vkr_sm_ow = d->w; vkr_sm_oh = d->h;
    }
    vkr_sm_ok ^= 1;
    int w = 480 * ke, h = 272 * ke;
    bool hud = (sm_scn_f == toon_fno && sm_scn_dst == di && vkr_sm_scn_tex != 0);
    if (hud) sm_st_hud++;
    VkUboSmWarp wu{};
    wu.lim_kk[0] = (float)(w - 1); wu.lim_kk[1] = (float)(h - 1); wu.lim_kk[2] = (mode == 2) ? -0.5f : 0.5f;
    wu.hud = hud ? 1 : 0;
    uint32_t wtex[4] = {vkr_sm_mtex, fin, d->tex, hud ? vkr_sm_scn_tex : d->tex};
    vkr_fs_draw(vkr_sm_otex[vkr_sm_ok], 0, d->h, ms ? VKP_SM_WARP_MS : VKP_SM_WARP, &wu, sizeof(wu), wtex, 4,
                0, 0, w, h, 0, 0, w, h);
    sm_st_mid++;
    sm_st_us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    return vkr_sm_otex[vkr_sm_ok];
}

// ---- FXAA pass ----
static uint32_t vkr_fxaa_pass(DestGL* d, int w, int h) {
    if (vkr_fxaa_w != d->w || vkr_fxaa_h != d->h || !vkr_fxaa_tex[0]) {
        for (int k = 0; k < 2; k++) vkr_ensure_tex(vkr_fxaa_tex[k], d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, false, true);
        vkr_fxaa_w = d->w; vkr_fxaa_h = d->h;
        printf("vk: fxaa listo %dx%d\n", w, h);
    }
    vkr_fxaa_k ^= 1;
    vk_tex_sampler_set(d->tex, 1, 1, 0, 0, 0, 1.0f, 0.0f, 0);
    VkUboFxaa u{}; u.r[0] = (float)w; u.r[1] = (float)h; u.r[2] = 1.0f / d->w; u.r[3] = 1.0f / d->h;
    uint32_t s = d->tex;
    vkr_fs_draw(vkr_fxaa_tex[vkr_fxaa_k], 0, d->h, VKP_FXAA, &u, sizeof(u), &s, 1, 0, 0, w, h, 0, 0, w, h);
    vk_tex_sampler_set(d->tex, 0, 0, 0, 0, 0, 1.0f, 0.0f, 0);
    return vkr_fxaa_tex[vkr_fxaa_k];
}

// ---- Planet Burst (BT3 EftBurst) in native Vulkan ----
static bool vkr_pb_build() {
    int g = pb_gen.load();
    if (g != vkr_pb_gen) {
        std::lock_guard<std::mutex> lk(pb_mx);
        VkRec& rec = vk_rec_gpu();
        for (int i = 0; i < 9; i++) {
            const PbTex& t = i < 7 ? pb_cpu.tex[i] : pb_cpu.mtex[i - 7];
            uint32_t one = 0xFFFFFFFFu;
            int tw = t.w ? t.w : 1, th = t.h ? t.h : 1;
            if (!vkr_pb_tex[i]) vkr_pb_tex[i] = vk_tex_alloc_id();
            vk_tex_create(vkr_pb_tex[i], tw, th, 1, VKF_RGBA8, VKR_TEX_USAGE, 1, false);
            uint8_t wr = (i >= 6) ? 1 : 0;
            vk_tex_sampler_set(vkr_pb_tex[i], 1, 1, 0, wr, wr, 1.0f, 0.0f, 0);
            vk_tex_upload(rec, vkr_pb_tex[i], 0, 0, 0, tw, th, t.w ? (const void*)t.px.data() : (const void*)&one, tw, false, true);
        }
        pb_grp = pb_cpu.grp;
        for (int i = 0; i < 6; i++) { pb_ch[i] = pb_cpu.ch[i]; pb_def[i] = pb_cpu.def[i]; }
        vkr_pb_gen = g;
    }
    return !pb_grp.empty();
}

static uint32_t vkr_pb_present(DestGL* d, int ke) {
    uint32_t W = psp_l32(0x08A7BEE0u);
    if (!pb_gp(W) || psp_l32(0x08B40848u) || !pb_gen.load()) {
        if (pb_seen) { printf("planeta: explosion terminada tras %d cuadros dibujados\n", pb_seen); fflush(stdout); pb_seen = 0; }
        return 0;
    }
    if (!vkr_pb_build()) return 0;
    int w = 480 * ke, h = 272 * ke;
    if (vkr_pb_w != d->w || vkr_pb_h != d->h || !vkr_pb_ctex) {
        vkr_ensure_tex(vkr_pb_ctex, d->w, d->h, VKF_RGBA8, VKR_COL_USAGE, 1, true, true);
        vkr_ensure_tex(vkr_pb_dep, d->w, d->h, VKF_DEPTH, VKR_DEP_USAGE, 1, false, true);
        vkr_pb_w = d->w; vkr_pb_h = d->h;
    }
    int frame = (int)psp_l32(W + 4);
    float fdist = pb_gf(W + 8);
    if (!(fdist > 0.0f)) fdist = std::min(50.0f, 8.0f + 0.4f * frame);
    float tc = frame * 2.0f;
    float P[3] = {pb_eval(0, tc), pb_eval(1, tc), pb_eval(2, tc)}, rx = pb_eval(3, tc), ry = pb_eval(4, tc), rz = pb_eval(5, tc);
    float cx = cosf(rx), sx = sinf(rx), cy = cosf(ry), sy = sinf(ry), cz = cosf(rz), sz = sinf(rz);
    float A[3][3] = {{cy, sy * sx, sy * cx}, {0, cx, -sx}, {-sy, cy * sx, cy * cx}};
    float Z[3][3] = {{cz, -sz, 0}, {sz, cz, 0}, {0, 0, 1}}, R[3][3];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R[i][j] = A[i][0] * Z[0][j] + A[i][1] * Z[1][j] + A[i][2] * Z[2][j];
    float tv = PB_TANV, th = tv * (float)w / (float)h, n = 0.3f, f = 3000.0f;
    float pr[3] = {1.0f / th, 1.0f / tv, 1.0f}, M[16];
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 2; r++) M[4 * c + r] = pr[r] * R[c][r];
        M[4 * c + 2] = (f + n) / (f - n) * R[c][2];
        M[4 * c + 3] = R[c][2];
    }
    for (int r = 0; r < 4; r++) {
        float s = 0; for (int c = 0; c < 3; c++) s += M[4 * c + r] * P[c];
        M[12 + r] = -s;
    }
    M[14] += -2.0f * f * n / (f - n);

    struct Dr { int first, count, tex, blend; uint8_t zt; bool zw, test; };
    std::vector<Dr> dr;
    auto add = [&](int first, int tex, int blend, uint8_t zt, bool zw, bool test) {
        int cnt = (int)pb_vb.size() - first;
        if (cnt <= 0) return;
        if (!dr.empty()) { Dr& b = dr.back(); if (b.first + b.count == first && b.tex == tex && b.blend == blend && b.zt == zt && b.zw == zw && b.test == test) { b.count += cnt; return; } }
        dr.push_back({first, cnt, tex, blend, zt, zw, test});
    };
    pb_vb.clear();
    float fade = std::min(1.0f, frame / 60.0f);
    for (auto& g : pb_grp) {
        int first = (int)pb_vb.size();
        bool env = (g.flags & 0x800) != 0;
        for (size_t i = 0; i < g.v.size(); i++) {
            PbVtx v = g.v[i];
            if (env && frame >= 11 && g.dist[i] < fdist) {
                float lit = std::min(255.0f, 255.0f - g.dist[i] / fdist * 255.0f);
                v.r = std::min(255.0f, std::max(0.0f, v.r * 128.0f + lit)) / 128.0f;
                v.g = std::min(255.0f, std::max(0.0f, v.g * 128.0f - 0.2f * lit)) / 128.0f;
                v.b = std::min(255.0f, std::max(0.0f, v.b * 128.0f - 0.8f * lit)) / 128.0f;
            }
            pb_vb.push_back(v);
        }
        add(first, 7 + g.tex, 0, VK_COMPARE_OP_LESS_OR_EQUAL, true, true);
    }
    for (auto& g : pb_grp) {
        if (!(g.flags & 0x800) || frame < 11) continue;
        int first = (int)pb_vb.size();
        for (size_t i = 0; i < g.v.size(); i++) {
            float lit = std::min(255.0f, 255.0f - g.dist[i] / fdist * 255.0f);
            float a = std::min(255.0f, std::max(0.0f, fade * 0.6f * lit));
            PbVtx v = g.v[i];
            v.u *= 8.0f; v.v *= 8.0f; v.r = v.g = v.b = 127.0f / 128.0f; v.a = a / 128.0f;
            pb_vb.push_back(v);
        }
        add(first, 6, 0, VK_COMPARE_OP_LESS_OR_EQUAL, true, true);
    }
    uint32_t tb = psp_l32(0x08B40838u), tt = pb_gp(tb) ? psp_l32(tb + 0x10) : 0;
    for (int i = 0; i < 350 && pb_gp(tt); i++) {
        uint32_t p = W + 0x240 + 0x70u * i;
        int life = (int)psp_l32(p + 0x40), lm = (int)psp_l32(p + 0x44);
        if (life <= 0 || !psp_l32(p + 0x64)) continue;
        uint32_t tx = psp_l32(p + 0x48), dw = psp_l32(p + 0x58), fl = psp_l32(p + 0x50), col = psp_l32(p + 0x5C);
        int ti = tx >= tt && (tx - tt) % 0x60 == 0 ? (int)((tx - tt) / 0x60) : -1;
        if (ti < 0 || ti > 6 || lm <= 0) continue;
        float pos[3] = {pb_gf(p), pb_gf(p + 4), pb_gf(p + 8)}, s = pb_gf(p + 0x4C);
        int alpha = (int)psp_l32(p + 0x60);
        float c[4], q[12];
        int first = (int)pb_vb.size();
        static const float uv[8] = {0, 0, 1, 0, 0, 1, 1, 1};
        if (dw == 0x08887A40u) {
            bool fc = (fl & 0x40) != 0;
            c[0] = (fc ? (col & 0xFF) : 0x50) / 128.0f; c[1] = (fc ? ((col >> 8) & 0xFF) : 0x50) / 128.0f; c[2] = (fc ? ((col >> 16) & 0xFF) : 0x50) / 128.0f;
            c[3] = (fc ? alpha : life * 80 / lm) / 128.0f;
            for (int j = 0; j < 4; j++) {
                float ox = (j & 1) ? s : -s, oy = (j & 2) ? s : -s;
                for (int k = 0; k < 3; k++) q[3 * j + k] = pos[k] + R[k][0] * ox + R[k][1] * oy;
            }
            pb_quad(q, uv, c);
            add(first, ti, (fl & 0x08) ? 0 : (fl & 0x100) ? 2 : 1, VK_COMPARE_OP_ALWAYS, false, false);
        } else if (dw == 0x08887A38u || dw == 0x08887A30u) {
            bool rot = dw == 0x08887A38u;
            float ax = 1, ay = 1, m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            if (rot) {
                bool fc = (fl & 0x40) != 0;
                c[0] = (fc ? (col & 0xFF) : 0x50) / 128.0f; c[1] = (fc ? ((col >> 8) & 0xFF) : 0x50) / 128.0f; c[2] = (fc ? ((col >> 16) & 0xFF) : 0x80) / 128.0f;
                c[3] = (alpha * life / lm) / 128.0f;
                if (fl & 0x10) ax = s;
                if (fl & 0x20) ay = s;
                if (fl & 0x80) {
                    float a1 = pb_gf(p + 0x24) + pb_gf(p + 0x20), a2 = pb_gf(p + 0x28);
                    float c1 = cosf(a1), s1 = sinf(a1), c2 = cosf(a2), s2 = sinf(a2);
                    float yy[3][3] = {{c1, 0, s1}, {0, 1, 0}, {-s1, 0, c1}}, zz[3][3] = {{c2, -s2, 0}, {s2, c2, 0}, {0, 0, 1}};
                    for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) m[a][b] = zz[a][0] * yy[0][b] + zz[a][1] * yy[1][b] + zz[a][2] * yy[2][b];
                }
            } else {
                c[0] = c[1] = c[2] = 1.0f;
                c[3] = (lm < life * 2 ? (lm - life) * 16 / lm : life * 16 / lm) / 128.0f;
                ax = ay = s;
            }
            for (int j = 0; j < 4; j++) {
                float lx = (j & 1) ? ax : -ax, ly = (j & 2) ? ay : -ay;
                for (int k = 0; k < 3; k++) q[3 * j + k] = pos[k] + m[k][0] * lx + m[k][1] * ly;
            }
            pb_quad(q, uv, c);
            add(first, ti, rot && (fl & 0x08) ? 0 : 1, VK_COMPARE_OP_LESS, false, false);
        }
    }

    VkRec& rec = vk_rec_gpu();
    vk_prepare_sampled(rec, vkr_pb_tex, 9);
    VkBuffer vbuf = VK_NULL_HANDLE; VkDeviceSize voff = 0;
    if (!pb_vb.empty() && !vk_upload_vbo(rec, pb_vb.data(), pb_vb.size() * sizeof(PbVtx), &vbuf, &voff)) return 0;

    float blk[4] = {0, 0, 0, 1};
    vk_begin_pass_tex(rec, vkr_pb_ctex, vkr_pb_dep, true, blk, true, 1.0f, 0, d->h);
    VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;

    if (!pb_vb.empty()) {
        for (const Dr& r : dr) {
            VkUboPb u{}; memcpy(u.m, M, sizeof(u.m)); u.at = r.test ? 1 : 0; u.nt = 0;
            VkBuffer ubuf = VK_NULL_HANDLE; uint32_t uoff = 0;
            if (!vk_upload_ubo(rec, &u, sizeof(u), &ubuf, &uoff)) continue;
            cmd = rec.slots[rec.slotIdx].cmd;
            VkPipeKey pk{};
            pk.prog = VKP_PB; pk.vtxType = VKV_PB; pk.topology = 0;
            pk.colorFmt = (uint8_t)rec.curColFmtId; pk.depthFmt = (uint8_t)rec.curDepFmtId; pk.samples = 1;
            pk.colorMask = 0xF; pk.blendEn = 1;
            pk.srcCol = pk.srcAlp = VK_BLEND_FACTOR_SRC_ALPHA;
            pk.dstCol = pk.dstAlp = r.blend ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            pk.colOp = pk.alpOp = (r.blend == 2) ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
            pk.depthTest = 1; pk.depthWrite = r.zw ? 1 : 0; pk.depthCmp = r.zt;
            VkPipeline pipe = vk_pipe_get(pk, rec.curRp);
            if (!pipe) continue;
            vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
            rec.curPipe = pipe; rec.curProg = VKP_PB;
            uint32_t stex = vkr_pb_tex[r.tex];
            vk_desc_bind(rec, VKP_PB, &stex, 1, sizeof(u), uoff, ubuf);
            vk_bind_dyn_state(cmd, 0.0f, 0.0f, (float)w, (float)h, 0, 0, w, h);
            vkf::vkCmdBindVertexBuffers(cmd, 0, 1, &vbuf, &voff);
            vkf::vkCmdDraw(cmd, (uint32_t)r.count, 1, (uint32_t)r.first, 0);
        }
    }
    uint32_t fs = 0x08B40CE0u + 2 * 0x60;
    float fa = psp_l32(fs + 0x58) ? pb_gf(fs + 12) / 128.0f : 0.0f;
    if (fa > 0.002f) {
        float c[4] = {pb_gf(fs) / 255.0f, pb_gf(fs + 4) / 255.0f, pb_gf(fs + 8) / 255.0f, std::min(1.0f, fa)};
        float q[12] = {-1, -1, 0, 1, -1, 0, -1, 1, 0, 1, 1, 0}, uv[8] = {0, 0, 1, 0, 0, 1, 1, 1};
        static const float I[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        pb_vb.clear(); pb_quad(q, uv, c);
        VkUboPb u{}; memcpy(u.m, I, sizeof(u.m)); u.at = 0; u.nt = 1;
        VkBuffer ubuf = VK_NULL_HANDLE, fb = VK_NULL_HANDLE; uint32_t uoff = 0; VkDeviceSize foff = 0;
        if (vk_upload_ubo(rec, &u, sizeof(u), &ubuf, &uoff) && vk_upload_vbo(rec, pb_vb.data(), pb_vb.size() * sizeof(PbVtx), &fb, &foff)) {
            cmd = rec.slots[rec.slotIdx].cmd;
            VkPipeKey pk{};
            pk.prog = VKP_PB; pk.vtxType = VKV_PB; pk.topology = 0;
            pk.colorFmt = (uint8_t)rec.curColFmtId; pk.depthFmt = (uint8_t)rec.curDepFmtId; pk.samples = 1;
            pk.colorMask = 0xF; pk.blendEn = 1;
            pk.srcCol = pk.srcAlp = VK_BLEND_FACTOR_SRC_ALPHA;
            pk.dstCol = pk.dstAlp = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            pk.colOp = pk.alpOp = VK_BLEND_OP_ADD;
            VkPipeline pipe = vk_pipe_get(pk, rec.curRp);
            if (pipe) {
                vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
                rec.curPipe = pipe; rec.curProg = VKP_PB;
                uint32_t stex = vk_dummy_white();
                vk_desc_bind(rec, VKP_PB, &stex, 1, sizeof(u), uoff, ubuf);
                vk_bind_dyn_state(cmd, 0.0f, 0.0f, (float)w, (float)h, 0, 0, w, h);
                vkf::vkCmdBindVertexBuffers(cmd, 0, 1, &fb, &foff);
                vkf::vkCmdDraw(cmd, 6, 1, 0, 0);
            }
        }
    }
    pb_seen++;
    return vkr_pb_ctex;
}

// ---- Main Vulkan queue flush (native counterpart to glr_flush_queue) ----
static void vkr_flush_queue() {
    GvTime gvt_(4);
    glr_dest_sync(fq.dest_n);
    PERF_SUB("vaciado VK");
    if (!vkr_init()) { glr_var = 0; gv_vtx.clear(); gv_idx.clear(); gv_x.clear(); gv_agv.clear(); gr_fq_clear(); return; }
    static bool first_one = true;
    if (first_one) { first_one = false; printf("vk: primer vaciado por GPU Vulkan, %d primitivas\n", (int)queue.size()); fflush(stdout); }

    int wst = -1;
    uint32_t st_prev = 0xFFFFFFFFu;
    int ref_clear = -1;
    bool dump = psp_window_dump_requested();
    if (dump) glr_dumped = 0;

    toon_params();
    toon_tune();

    // Populate per-flush UBO globals
    vks.uFull.chg_k[0] = chg_k * std::max(0.0f, toon_env("TTT_CHARGE2_DARK", 1.0f));
    vks.uFull.chg_k[1] = vks.uFull.chg_k[2] = vks.uFull.chg_k[3] = 0.0f;
    glr_chg_x = vks.uFull.chg_k[0];
    vks.uFull.wet_k[0] = wt_enh ? 1.0f : 0.0f;
    vks.uFull.wet_k[1] = (float)fmod(toon_fno / 60.0, 600.0);
    vks.uFull.wet_k[2] = rn_wet; vks.uFull.wet_k[3] = 0.0f;
    vks.uFull.toon_mode = toon_mode() > 0 ? toon_mode() : 1;
    vks.uFull.toon_edge = TOON_EDGE;
    vks.uFull.toon_k[0] = TOON_SHADE; vks.uFull.toon_k[1] = TOON_TINT; vks.uFull.toon_k[2] = TOON_AURA; vks.uFull.toon_k[3] = TOON_SKIN;
    vks.uFull.toon_k2[0] = TOON_FACE; vks.uFull.toon_k2[1] = TOON_SOFT; vks.uFull.toon_k2[2] = TOON_HI; vks.uFull.toon_k2[3] = TOON_HL;
    vks.uFull.toon_k3[0] = TOON_WARM; vks.uFull.toon_k3[1] = map_t[0]; vks.uFull.toon_k3[2] = map_t[1]; vks.uFull.toon_k3[3] = map_t[2];
    vks.uFull.toon_k4[0] = map_s[0]; vks.uFull.toon_k4[1] = map_s[1]; vks.uFull.toon_k4[2] = map_s[2]; vks.uFull.toon_k4[3] = map_hl;
    vks.uFull.toon_tphl = TOON_TPHL;
    vks.uFull.toon_tpx = (int32_t)TOON_TPX;
    vks.uFull.toon_bolt[0] = bolt_rgb[0] * bolt_k * TOON_BOLTAMB;
    vks.uFull.toon_bolt[1] = bolt_rgb[1] * bolt_k * TOON_BOLTAMB;
    vks.uFull.toon_bolt[2] = bolt_rgb[2] * bolt_k * TOON_BOLTAMB;
    vks.uFull.toon_bolt[3] = bolt_k * TOON_BOLTMAP;
    glr_bolt_w = vks.uFull.toon_bolt[3];

    { GvTime g_(2); toon_scene(); }
    { GvTime g_(3); PERF_SUB("cel normales"); toon_normals(); toon_normals_gv(); }

    // Ki light on the map
    uint32_t mvh = 0; bool mon = false;
    {
        float lp[16] = {}, lc[16] = {}, top = 0;
        for (int j = 0; j < 4; j++) if (map_l[j].e > top) { top = map_l[j].e; mvh = map_l[j].vh; }
        mon = top > 0 && FX_BLOOM > 0 && FX_VFXMAP > 0;
        int jn = 0;
        if (mon) for (int jm = 0; jm < 4; jm++) {
            const MapL& m = map_l[jm];
            if (m.e <= 0 || m.vh != mvh) continue;
            int j = jn++;
            lp[j * 4] = m.p[0]; lp[j * 4 + 1] = m.p[1]; lp[j * 4 + 2] = m.p[2]; lp[j * 4 + 3] = std::min(FX_VFXR * std::fabs(m.p[2]), FX_VFXRMAX) + 1e-3f;
            lc[j * 4] = m.c[0]; lc[j * 4 + 1] = m.c[1]; lc[j * 4 + 2] = m.c[2]; lc[j * 4 + 3] = m.e * FX_VFXMAP * FX_VFXK;
        }
        if (jn > flg_ki) flg_ki = jn;
        float ka[4] = {};
        for (int j = 0; j < 4; j++) if (lc[j * 4 + 3] > 0) ka[j] = lc[j * 4 + 3] * std::max(std::max(lc[j * 4], lc[j * 4 + 1]), lc[j * 4 + 2]) * FX_VFXGAIN;
        const float kcut = 0.5f / 255.0f;
        float kq[24] = {1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0};
        for (int j = 0; j < 4; j++) if (ka[j] > 0) {
            const float* P = lp + j * 4; float rr = P[3] * P[3];
            kq[j] = rr + P[0] * P[0] + P[1] * P[1] + P[2] * P[2];
            kq[4 + j] = -2.0f * P[0]; kq[8 + j] = -2.0f * P[1]; kq[12 + j] = -2.0f * P[2];
            kq[16 + j] = rr; kq[20 + j] = ka[j] * rr;
        }
        memcpy(vks.uFull.fx_lp, lp, sizeof(lp)); memcpy(vks.uFull.fx_lc, lc, sizeof(lc));
        memcpy(vks.uFull.ki_a, ka, sizeof(ka)); vks.uFull.ki_cut = kcut; memcpy(vks.uFull.ki_q, kq, sizeof(kq));
        vks.uFull.toon_px[0] = TOON_PIXEL > 0 ? 1.0f : 0.0f; vks.uFull.toon_px[1] = TOON_FILL;
        vks.uFull.toon_px[2] = mon ? 1.0f : 0.0f; vks.uFull.toon_px[3] = FX_VFXGAIN;

        memcpy(vks.uLite.fx_lp, lp, sizeof(lp)); memcpy(vks.uLite.fx_lc, lc, sizeof(lc));
        memcpy(vks.uLite.ki_a, ka, sizeof(ka)); vks.uLite.ki_cut = kcut; memcpy(vks.uLite.ki_q, kq, sizeof(kq));
        memcpy(vks.uLite.toon_px, vks.uFull.toon_px, sizeof(vks.uLite.toon_px));
        glr_lite_ki = true;
    }

    bool won = wat_on(), battle = wat_stale < 30;
    float wlv = WAT_LSIGN * psp_map_wlevel;
    int mainw = 480 * scale_int();
    {
        uint32_t c = psp_map_wsplash;
        float f[3];
        if (c) {
            float v[3] = {(float)(c & 255), (float)((c >> 8) & 255), (float)((c >> 16) & 255)};
            float mx = std::max(std::max(v[0], v[1]), std::max(v[2], 1.0f));
            for (int j = 0; j < 3; j++) f[j] = std::min(std::max(1.0f + (v[j] / mx - 1.0f) * WAT_SAT, 0.3f), 1.0f) * WAT_GAIN;
        } else {
            c = psp_map_wcol;
            float bl = std::min(std::max(WAT_BLUE, 0.0f), 2.0f);
            float k[3] = {1.0f + (0.72f - 1.0f) * bl, 1.0f + (0.88f - 1.0f) * bl, 1.0f + (1.12f - 1.0f) * bl};
            for (int j = 0; j < 3; j++) f[j] = ((c >> (8 * j)) & 255) / 128.0f * k[j];
        }
        vks.uFull.water_c[0] = f[0]; vks.uFull.water_c[1] = f[1]; vks.uFull.water_c[2] = f[2]; vks.uFull.water_c[3] = WAT_SUB;
        vks.uFull.water_w[0] = WAT_DARK; vks.uFull.water_w[1] = WAT_SHINE; vks.uFull.water_w[2] = std::max(WAT_SOFT, 0.01f); vks.uFull.water_w[3] = 0.0f;
    }

    auto wat_k = [&](const Job& t, float* kq) -> bool {
        if (t.sv != 0 || psp_wat_cam[4] <= 0) return false;
        const float* r = t.vi; const float* g = psp_wat_cam;
        for (int i = 0; i < 3; i++) kq[i] = r[3 * i] * g[0] + r[3 * i + 1] * g[1] + r[3 * i + 2] * g[2];
        kq[3] = g[3] - (r[9] * kq[0] + r[10] * kq[1] + r[11] * kq[2]);
        return true;
    };
    const bool gw = won && gv_water_on();
    float gxz[2][4]; bool wxz_ok = false;
    if (won && psp_wat_cam[4] > 0) {
        const float* m = gsn.cam_m;
        float a00 = m[0], a01 = m[1], a02 = m[2], a10 = m[4], a11 = m[5], a12 = m[6], a20 = m[8], a21 = m[9], a22 = m[10];
        float det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
        if (std::fabs(det) > 1e-12f) {
            float c0[3] = {(a11 * a22 - a12 * a21) / det, -(a10 * a22 - a12 * a20) / det, (a10 * a21 - a11 * a20) / det};
            float c2[3] = {(a01 * a12 - a02 * a11) / det, -(a00 * a12 - a02 * a10) / det, (a00 * a11 - a01 * a10) / det};
            for (int j = 0; j < 3; j++) { gxz[0][j] = c0[j]; gxz[1][j] = c2[j]; }
            gxz[0][3] = -(m[12] * c0[0] + m[13] * c0[1] + m[14] * c0[2]); gxz[1][3] = -(m[12] * c2[0] + m[13] * c2[1] + m[14] * c2[2]);
            wxz_ok = true;
        }
    }
    auto wat_kg = [&](const Job& t, const float* g, float* kq) {
        const float* r = t.vi;
        for (int i = 0; i < 3; i++) kq[i] = r[3 * i] * g[0] + r[3 * i + 1] * g[1] + r[3 * i + 2] * g[2];
        kq[3] = g[3] - (r[9] * kq[0] + r[10] * kq[1] + r[11] * kq[2]);
    };
    if (won) {
        bool seen = false;
        for (int pass = 0; pass < 2 && !seen; pass++)
            for (const Job& t : queue) {
                float kq[4];
                if (seen || (t.cls && !(gw && t.cls == 2)) || !t.d3 || (pass == 0 && !t.toon) || states[t.st_tex].f.width < mainw || !wat_k(t, kq)) continue;
                seen = true;
                float cy = kq[0] * t.eye[0] + kq[1] * t.eye[1] + kq[2] * t.eye[2] + kq[3];
                float dv = WAT_SIGN * (cy - wlv);
                bool u = wat_cam_ok[0] ? (wat_cam[0] ? dv > -0.5f : dv > 0.5f) : dv > 0;
                wat_cam[0] = u; wat_cam_ok[0] = true; wat_camy[0] = cy;
            }
    }

    // Upload TPAL cel ramps & BT3 metal atlas updates
    VkRec& rec = vk_rec_gpu();
    if (fq.tpal_dirty) {
        fq.tpal_dirty = false;
        size_t nr = std::min<size_t>(fq.tpal_rows.size(), 255);
        for (size_t r = 0; r < nr; r++)
            vk_tex_upload(rec, vkr_ramp, 0, 0, (int)r + 1, 16, 1, fq.tpal_rows[r].data(), 16, false, r + 1 == nr);
    }
    {
        std::vector<std::pair<int, std::vector<uint8_t>>> up;
        up.swap(fq.metal_up);
        if (!up.empty()) {
            std::vector<uint8_t> mk(128 * 128 * 4);
            for (size_t idx = 0; idx < up.size(); idx++) {
                auto& u = up[idx];
                int x = (u.first & 3) * 256, y = (u.first >> 2) * 128;
                vk_tex_upload(rec, vkr_metal, 0, x, y, 128, 128, u.second.data(), 128, false, false);
                for (int i = 0; i < 128 * 128; i++) { uint8_t v = u.second[128 * 128 * 4 + i]; mk[4 * i] = mk[4 * i + 1] = mk[4 * i + 2] = v; mk[4 * i + 3] = 255; }
                vk_tex_upload(rec, vkr_metal, 0, x + 128, y, 128, 128, mk.data(), 128, false, idx + 1 == up.size());
            }
        }
        memcpy(vks.uFull.metal_nf, fq.metal_nf, sizeof(vks.uFull.metal_nf));
    }

    bool surf_mask = false, mesh_on = false;
    auto main_now = [&]() { return glr_current && glr_current->width >= mainw; };
    size_t last3d = 0;
    for (size_t i = 0; i < queue.size(); i++) if (queue[i].d3 && (!queue[i].cls || queue[i].cls == 2)) last3d = i + 1;
    size_t cdk_at = (size_t)-1;
    if (battle && (chg_k > 0.0f || afx_black || afx_fig_any()) && cdk_done_f != toon_fno) {
        bool hz = false; size_t f3 = (size_t)-1;
        for (size_t i = 0; i < queue.size(); i++) {
            const Job& q = queue[i]; const TexState& qe = states[q.st_tex];
            if (!q.d3 || (q.cls && q.cls != 2) || qe.f.width < 480 * scale_int()) continue;
            if (f3 == (size_t)-1) f3 = i;
            if (qe.zwrite && !qe.blend) hz = true;
        }
        if (hz) cdk_scn_f = toon_fno; else if (f3 != (size_t)-1 && cdk_scn_f == toon_fno) cdk_at = f3;
    }

    // Prepare & upload deferred gv_vtx / gv_idx into Vulkan ring VBO
    auto wfig = [](const Job& q) { return q.toon || (patch_water_fig.val && q.fig); };
    const bool mixw = wt_enh && patch_wet_mixed.val && (toon_raw() == 3 || toon_raw() == 4);
    auto wmx = [mixw](const Job& q) { return mixw && !q.toon && q.fig; };
    vkr_gv_vbo = VK_NULL_HANDLE; vkr_gv_ibo = VK_NULL_HANDLE;
    if (!gv_vtx.empty()) {
        bool gw_fs = wat_fseen, gw_ss = wat_surfseen;
        if (gw) gw_fl.assign(queue.size(), 0);
        static std::vector<float> gwd;
        auto gw_mk = [&](const Job& t, const TexState& e) -> int {
            if (wfig(t) || !gw_fs || !e.blend || e.zwrite || e.cleared) return 0;
            bool add = ((e.bmode >> 4) & 15) == 10 && ((e.bmode >> 8) & 15) == 0 && ((e.fixed_b & 255) + ((e.fixed_b >> 8) & 255) + ((e.fixed_b >> 16) & 255)) > 384;
            if (add || t.aura) return 0;
            return wat_mesh_tex && e.t.dir == wat_mesh_tex ? 2 : 1;
        };
        auto gw_tail = [&](const Job& t, const TexState& e, float* wd, int nv, bool q, float wc, int mk) -> uint8_t {
            uint8_t fl = mk ? 8 : 0;
            if (mk == 2) { fl |= 4; if (!wc) for (int k = 0; k < nv; k++) wd[k] = -1e4f; }
            if (!wfig(t)) {
                bool all = q && nv > 0;
                for (int k = 0; k < nv && all; k++) all = std::fabs(wd[k]) < WAT_TOL;
                if (all) { fl |= 1; if (WAT_SURF > 0 && e.blend && e.zwrite && !e.cleared) fl |= 2; gw_ss = true; if (!wc) for (int k = 0; k < nv; k++) wd[k] = -1e4f; }
                if (!gw_ss && !wc) for (int k = 0; k < nv; k++) wd[k] = -1e4f;
            }
            if (wat_mode == 2 && t.sv < 8 && wat_cam[t.sv]) for (int k = 0; k < nv; k++) wd[k] = -1e4f;
            return fl;
        };
        for (size_t qi = 0; qi < queue.size(); qi++) {
            const Job& t = queue[qi];
            if (gw && !t.cls && t.d3 && states[t.st_tex].f.width >= mainw) {
                const TexState& e = states[t.st_tex];
                if (wfig(t)) gw_fs = true;
                else {
                    float kq[4], wd[3] = {-1e4f, -1e4f, -1e4f}; bool q = wat_k(t, kq);
                    if (q) for (int k = 0; k < 3; k++) wd[k] = WAT_SIGN * (kq[0] * t.v[k].vp[0] + kq[1] * t.v[k].vp[1] + kq[2] * t.v[k].vp[2] + kq[3] - wlv);
                    float wc = wat_mode != 2 && t.sv < 8 && wat_cam[t.sv] ? 1.0f : 0.0f;
                    gw_tail(t, e, wd, 3, q, wc, gw_mk(t, e));
                }
            }
            if (t.cls != 2) continue;
            if (gw && t.d3 && t.x1 > 0 && states[t.st_tex].f.width >= mainw) {
                const TexState& e = states[t.st_tex];
                float wc = wat_mode != 2 && t.sv < 8 && wat_cam[t.sv] ? 1.0f : 0.0f;
                float kq[4]; bool q = wat_k(t, kq);
                gwd.resize((size_t)t.x1);
                float* wd = gwd.data();
                for (int k = 0; k < t.x1; k++) { const VtxGL& g = gv_vtx[t.x0 + k]; wd[k] = q ? WAT_SIGN * (kq[0] * g.px + kq[1] * g.py + kq[2] * g.pz + kq[3] - wlv) : -1e4f; }
                float wet = 0.0f;
                if (wfig(t)) {
                    int who = t.who < 9 ? t.who : 0;
                    wet = wat_wet[who]; gw_fs = true;
                    if (wt_enh) wet = std::max(wet, rn_wet);
                    WRing* r = nullptr; float kx[4], kz[4];
                    if (q && who && wxz_ok) {
                        r = &wr_f[who];
                        if (r->f != toon_fno) { *r = {}; r->f = toon_fno; r->y0 = 1e30f; r->y1 = -1e30f; r->x0 = r->z0 = 1e30; r->x1 = r->z1 = -1e30; }
                        wat_kg(t, gxz[0], kx); wat_kg(t, gxz[1], kz);
                    }
                    for (int k = 0; k < t.x1; k++) {
                        const VtxGL& g = gv_vtx[t.x0 + k];
                        float wy = wd[k] * WAT_SIGN + wlv;
                        if (r) {
                            r->y0 = std::min(r->y0, wy); r->y1 = std::max(r->y1, wy);
                            if (std::fabs(wd[k]) < 2.5f) {
                                double x = kx[0] * g.px + kx[1] * g.py + kx[2] * g.pz + kx[3], z = kz[0] * g.px + kz[1] * g.py + kz[2] * g.pz + kz[3];
                                r->sx += x; r->sz += z; r->n += 1; r->x0 = std::min(r->x0, x); r->x1 = std::max(r->x1, x); r->z0 = std::min(r->z0, z); r->z1 = std::max(r->z1, z);
                            }
                        }
                        wat_st.fighter++; if (wd[k] > 0) wat_st.fsub++; if (who) { wat_sub[who][1] += 1; if (wd[k] > 0) wat_sub[who][0] += 1; }
                        if (q) { wat_st.fy0 = std::min(wat_st.fy0, wy); wat_st.fy1 = std::max(wat_st.fy1, wy); }
                    }
                }
                uint8_t fl = gw_tail(t, e, wd, t.x1, q, wc, gw_mk(t, e));
                gw_fl[qi] = fl | 16;
                if (fl & 1) { uint32_t nt = (uint32_t)t.y1 / 3; wat_st.surf += nt; if (e.blend) wat_st.surf_bl += nt; if (e.zwrite) wat_st.surf_zw += nt; if (e.ztest) wat_st.surf_zt += nt; if (gw_fs) wat_st.after += nt; else wat_st.before += nt; }
                for (int k = 0; k < t.x1; k++) { VtxGL& g = gv_vtx[t.x0 + k]; g.wd = wd[k]; g.wc = wc; if (t.toon || wmx(t)) g.wet = wet; }
                if (t.toon) { for (int k = 0; k < t.x1; k++) gv_vtx[t.x0 + k].pf = 0.0f; continue; }
            } else if (t.toon || wmx(t)) {
                float wet = wt_enh && rn_wet > 0.0f && t.d3 ? rn_wet : 0.0f;
                for (int k = 0; k < t.x1; k++) { VtxGL& g = gv_vtx[t.x0 + k]; g.wet = wet; if (t.toon) g.pf = 0.0f; }
                if (t.toon) continue;
            }
            const TexState& e = states[t.st_tex];
            float scene3d = (t.d3 && e.f.width >= 480 * scale_int()) ? 1.0f : 0.0f;
            bool ad = e.blend && ((e.bmode >> 4) & 15) == 10;
            float pf = scene3d > 0 && !ad ? (mon && t.vh == mvh ? 1.0f : 0.25f) : 0.0f;
            for (int k = 0; k < t.x1; k++) { VtxGL& g = gv_vtx[t.x0 + k]; g.tf = scene3d; g.pf = pf; }
        }
        size_t needBytes = gv_vtx.size() * sizeof(VtxGL) + gv_idx.size() * 4 + 512;
        if (rec.recording && rec.slots[rec.slotIdx].vbo.pos + needBytes > rec.slots[rec.slotIdx].vbo.cap) {
            vk_rec_submit(rec);
            vk_rec_begin(rec);
        }
        vk_upload_vbo(rec, gv_vtx.data(), gv_vtx.size() * sizeof(VtxGL), &vkr_gv_vbo, &vkr_gv_vbo_off);
        vk_upload_vbo(rec, gv_idx.data(), gv_idx.size() * 4, &vkr_gv_ibo, &vkr_gv_ibo_off);
    }

    bool scr_fade = gsn.scr_fade;
    mzb_read(); if (vks.mzbOn) vkr_mzb_set(0);

    for (size_t i = 0; i < queue.size(); i++) {
        const Job& t = queue[i];
        const TexState& e0 = states[t.st_tex];
        bool rt = e0.texture && ((e0.t.dir >= 0x04000000u && e0.t.dir < 0x04200000u) || is_twin(e0.t.dir) || is_vram_high(e0.t.dir));
        for (int k = 0; k < glr_dest_made && !rt && e0.texture; k++) if ((glr_dest[k].dir & 0x0FFFFFFFu) == (e0.t.dir & 0x0FFFFFFFu)) rt = true;
        gfxw_now = won && wat_mode == 2 && psp_map_gfxw && wat_cam[0];
        float wave = won && wat_mode != 2 && wat_cam[0] ? WAT_WAVE : 0.0f;
        bool fx_any = gfxw_now || wave > 0 || fx.rush > 0 || fx.dash > 0 || fx.imode || fx.ab > 0 || fx.lines > 0 ||
                      (FX_BLOOM > 0 && FX_BLOOMK > 0) || g3_any || atm_on() || afx_fig_any();
        bool fx_here = fx_any && battle && !wat_done && !wat_split && !t.d3 && wat_3d &&
                       (e0.texture || (scr_fade && i >= last3d)) && !rt && e0.f.width >= mainw && main_now() &&
                       !(patch_fx_after_back.val && t.back);
        if (fx_here && i < last3d) fx_here = false;

        DestGL* cdk_d = (i == cdk_at && !wat_done && !wat_split && !psp_gpu_split2()) ? glr_find(e0.f.dir, e0.f.width, e0.f.fmt) : nullptr;
        if (cdk_d && cdk_d->width >= mainw) {
            vkr_draw_batch();
            PERF_SUB("pase oscuridad");
            if (afx_fig_any()) vkr_afx_pass(cdk_d, mainw, 272 * scale_int());
            if ((chg_k <= 0.0f && !afx_black) || vkr_cdk_pass(cdk_d, mainw, 272 * scale_int())) cdk_done_f = toon_fno;
            st_prev = 0xFFFFFFFFu;
        }
        if (fx_here) {
            vkr_draw_batch();
            { PERF_SUB("pase efectos/atm"); vkr_fx_run(glr_current, mainw, wave); }
            st_prev = 0xFFFFFFFFu;
        }
        if (gl_sm_on && sm_scn_f != toon_fno && battle && !t.d3 && !(patch_fx_after_back.val && t.back) &&
            wat_3d && i >= last3d && !rt && !wat_split && (e0.texture || scr_fade) && (wat_done || !fx_any) && e0.f.width >= mainw) {
            DestGL* sd = glr_find(e0.f.dir, e0.f.width, e0.f.fmt);
            if (sd->width >= mainw) { vkr_draw_batch(); vkr_sm_scene_copy(sd); st_prev = 0xFFFFFFFFu; }
        }
        if (t.st_tex != st_prev && e0.texture && e0.gltex_clut && e0.t.fmt == 6 &&
            ((e0.clutf >> 2) & 0x1F) == 5 && ((e0.clutf >> 8) & 0xFF) == 0xFF &&
            e0.f.width >= mainw && ol_fit && ol_mode() > 0 && outline_width() > 0.0f) {
            DestGL* dd = glr_find(e0.f.dir, e0.f.width, e0.f.fmt), *b = nullptr;
            for (int k = 0; k < glr_dest_made && !b; k++) if (glr_dest[k].tex == e0.gltex) b = &glr_dest[k];
            if (b && b != dd && (ol_dirty || ol_last_b != b)) {
                ol_last_b = b; ol_dirty = false; vkr_draw_batch(); vkr_ol_pass(dd, b); st_prev = 0xFFFFFFFFu;
            }
        }

        { int gm = (t.gmap && t.d3) ? 1 : 0; if ((gm != 0) != vks.mzbOn) { vkr_draw_batch(); st_prev = 0xFFFFFFFFu; vkr_mzb_set(gm); } }
        if (t.st_tex != st_prev && vkr_mt_try(st_prev, t.st_tex, t, mainw, battle)) st_prev = t.st_tex;
        if (t.st_tex != st_prev) {
            vkr_draw_batch();
            vkr_state(states[t.st_tex]);
            vkr_olb_apply(states[t.st_tex], mainw, battle);
            if (glr_current == ol_last_b) ol_dirty = true;
            if (dump) glr_dump(states[t.st_tex]);
            st_prev = t.st_tex;
            ref_clear = -1;
            surf_mask = false; mesh_on = false;
        }

        const TexState& e = states[t.st_tex];
        float scene3d = (t.d3 && e.f.width >= 480 * scale_int()) ? 1.0f : 0.0f;
        bool kmap = mon && scene3d > 0 && !t.toon && !t.cls && t.vh == mvh && !(e.blend && ((e.bmode >> 4) & 15) == 10);
        bool kdk = scene3d > 0 && !t.toon && !t.cls && !(e.blend && ((e.bmode >> 4) & 15) == 10);
        auto olbj = [&](const Job& q) {
            if (olb_on() && q.d3 && q.cls != 1 && !e.cleared && e.f.width >= mainw &&
                (q.fig || (e.stest && ((ol_ids[((e.stst >> 8) & 0x7F) >> 4] >> (((e.stst >> 8) & 0x7F) & 15)) & 1)))) {
                float bw = (float)e.f.width, bh = (float)(512 * scale_int());
                if (q.cls == 2 && q.ag >= 0) {
                    const GvAg& a = gv_agv[q.ag];
                    if (q.x1 > 0) { if (a.big) { olb_add(-1e8f, -1e8f); olb_add(1e8f, 1e8f); } if (a.b[0] <= a.b[2]) { olb_add(a.b[0], a.b[1]); olb_add(a.b[2], a.b[3]); } }
                } else if (q.cls == 2) {
                    for (int k = 0; k < q.x1; k++) { const VtxGL& g = gv_vtx[q.x0 + k]; if (g.w > 1e-4f) olb_add((g.x / g.w + 1.0f) * 0.5f * bw, (g.y / g.w + 1.0f) * 0.5f * bh); else { olb_add(-1e8f, -1e8f); olb_add(1e8f, 1e8f); } }
                } else for (int k = 0; k < 3; k++) olb_add(q.v[k].x, q.v[k].y);
            }
        };
        olbj(t);

        float wd[3] = {-1e4f, -1e4f, -1e4f}, wc = 0.0f, wet = 0.0f;
        bool surf = false, issurf = false, mesh = false;
        if ((t.toon || wmx(t)) && wt_enh && rn_wet > 0.0f && !t.cls && t.d3) wet = rn_wet;
        if (battle && (!t.cls || t.cls == 2) && t.d3 && e.f.width >= mainw) {
            wat_3d = true;
            if (t.sv) wat_split = true;
            if (t.toon && t.who < 9 && t.cls != 2) { int sc = scale_int(); for (int k = 0; k < 3; k++) { fx_fx[t.who] += t.v[k].x / sc; fx_fy[t.who] += t.v[k].y / sc; fx_fn[t.who] += 1; } }
        }
        if (won && !t.cls && t.d3 && e.f.width >= mainw) {
            wc = wat_mode != 2 && t.sv < 8 && wat_cam[t.sv] ? 1.0f : 0.0f;
            float kq[4]; bool q = wat_k(t, kq);
            float wy[3] = {0, 0, 0};
            if (q) for (int k = 0; k < 3; k++) { wy[k] = kq[0] * t.v[k].vp[0] + kq[1] * t.v[k].vp[1] + kq[2] * t.v[k].vp[2] + kq[3]; wd[k] = WAT_SIGN * (wy[k] - wlv); }
            if (!wfig(t) && wat_fseen && e.blend && !e.zwrite && !e.cleared) {
                bool add = ((e.bmode >> 4) & 15) == 10 && ((e.bmode >> 8) & 15) == 0 && ((e.fixed_b & 255) + ((e.fixed_b >> 8) & 255) + ((e.fixed_b >> 16) & 255)) > 384;
                if (!add && !t.aura) {
                    int k = 0; while (k < wat_mk && wat_mt[k] != e.t.dir) k++;
                    if (k == wat_mk && wat_mk < 8) { wat_mt[k] = e.t.dir; wat_mn[k] = 0; wat_mk++; }
                    if (k < wat_mk) wat_mn[k]++;
                    bool m = wat_mesh_tex && e.t.dir == wat_mesh_tex;
                    mesh = m && WAT_MESH > 0 && wat_bg >= 0;
                    if (m && !wc) wd[0] = wd[1] = wd[2] = -1e4f;
                }
            }
            if (wfig(t)) {
                int who = t.who < 9 ? t.who : 0;
                wet = wat_wet[who]; wat_fseen = true;
                if (wt_enh) wet = std::max(wet, rn_wet);
                if (q && who && wxz_ok) {
                    WRing& r = wr_f[who];
                    if (r.f != toon_fno) { r = {}; r.f = toon_fno; r.y0 = 1e30f; r.y1 = -1e30f; r.x0 = r.z0 = 1e30; r.x1 = r.z1 = -1e30; }
                    float kx[4], kz[4]; wat_kg(t, gxz[0], kx); wat_kg(t, gxz[1], kz);
                    for (int k = 0; k < 3; k++) {
                        r.y0 = std::min(r.y0, wy[k]); r.y1 = std::max(r.y1, wy[k]);
                        if (std::fabs(wd[k]) < 2.5f) {
                            const float* v = t.v[k].vp; double x = kx[0] * v[0] + kx[1] * v[1] + kx[2] * v[2] + kx[3], z = kz[0] * v[0] + kz[1] * v[1] + kz[2] * v[2] + kz[3];
                            r.sx += x; r.sz += z; r.n += 1; r.x0 = std::min(r.x0, x); r.x1 = std::max(r.x1, x); r.z0 = std::min(r.z0, z); r.z1 = std::max(r.z1, z);
                        }
                    }
                }
                for (int k = 0; k < 3; k++) {
                    wat_st.fighter++; if (wd[k] > 0) wat_st.fsub++; if (who) { wat_sub[who][1] += 1; if (wd[k] > 0) wat_sub[who][0] += 1; }
                    if (q) { wat_st.fy0 = std::min(wat_st.fy0, wy[k]); wat_st.fy1 = std::max(wat_st.fy1, wy[k]); }
                }
            } else if (q && std::fabs(wd[0]) < WAT_TOL && std::fabs(wd[1]) < WAT_TOL && std::fabs(wd[2]) < WAT_TOL) {
                wat_st.surf++; if (e.blend) wat_st.surf_bl++; if (e.zwrite) wat_st.surf_zw++; if (e.ztest) wat_st.surf_zt++;
                if (wat_fseen) wat_st.after++; else wat_st.before++;
                surf = WAT_SURF > 0 && e.blend && e.zwrite && !e.cleared;
                wat_surfseen = true; issurf = true;
                if (!wc) wd[0] = wd[1] = wd[2] = -1e4f;
            }
            if (!wfig(t) && !wat_surfseen && !wc) wd[0] = wd[1] = wd[2] = -1e4f;
            if (wat_mode == 2 && t.sv < 8 && wat_cam[t.sv]) wd[0] = wd[1] = wd[2] = -1e4f;
        }
        if (gw && t.cls == 2 && i < gw_fl.size() && (gw_fl[i] & 16)) {
            uint8_t fl = gw_fl[i];
            if (wfig(t)) wat_fseen = true;
            if (fl & 1) { wat_surfseen = true; issurf = true; surf = (fl & 2) != 0; }
            mesh = (fl & 4) && WAT_MESH > 0 && wat_bg >= 0;
            if (fl & 8) {
                int k = 0; while (k < wat_mk && wat_mt[k] != e.t.dir) k++;
                if (k == wat_mk && wat_mk < 8) { wat_mt[k] = e.t.dir; wat_mn[k] = 0; wat_mk++; }
                if (k < wat_mk) wat_mn[k] += std::max(1, t.y1 / 3);
            }
        }
        if (mesh != mesh_on) {
            vkr_draw_batch();
            if (mesh) {
                vks.pk.stencilTest = 1; vks.pk.stCmp = VK_COMPARE_OP_EQUAL;
                vks.pk.stFail = vks.pk.stZFail = vks.pk.stPass = VK_STENCIL_OP_KEEP;
                vks.stRef = (uint32_t)wat_bg; vks.stCmpMask = 0xFF; vks.stWriteMask = 0;
            } else vkr_state(e);
            mesh_on = mesh;
        }
        if (surf != surf_mask) { vkr_draw_batch(); vks.pk.depthWrite = surf ? 0 : (e.zwrite ? 1 : 0); surf_mask = surf; }
        if (vks.mzbOn && vks.pk.depthCmp != vks.mzbDf) { vkr_draw_batch(); vkr_mzb_set(1); }
        if (WAT_HIDE > 0 && wat_cam[0] && issurf) continue;
        if (e.cleared) {
            int r = (int)((t.col_flat >> 24) & 0xFF);
            if (r != ref_clear) { vkr_draw_batch(); vks.pk.stCmp = VK_COMPARE_OP_ALWAYS; vks.stRef = (uint32_t)r; vks.stCmpMask = 0xFF; ref_clear = r; }
            if (e.f.width >= mainw) wat_bg = r;
        }

        // Indexed 3D deferred batch (cls == 2)
        if (t.cls == 2) {
            auto gst = [&](const Job& q) {
                if (q.d3 && e.stest) {
                    int id = (e.stst >> 8) & 0x7F;
                    if (q.fig) {
                        ol_ids[id >> 4] |= (uint16_t)(1u << (id & 15));
                        if (q.who >= 1 && q.who <= 8) ol_who[id] = q.who;
                        if (q.glow) { g3_lut[id] = std::max(g3_lut[id], q.glow); g3_any = true; }
                        if (q.ag >= 0) { if (q.x1 > 0) { ol_zr[id][0] = std::min(ol_zr[id][0], gv_agv[q.ag].z0); ol_zr[id][1] = std::max(ol_zr[id][1], gv_agv[q.ag].z1); } }
                        else for (int v = q.x0; v < q.x0 + q.x1; v++) { float z = std::fabs(gv_vtx[v].pz); ol_zr[id][0] = std::min(ol_zr[id][0], z); ol_zr[id][1] = std::max(ol_zr[id][1], z); }
                    } else ol_bg[id >> 4] |= (uint16_t)(1u << (id & 15));
                }
                if (q.fig) { uint64_t nt = (uint64_t)q.y1 / 3; g3_n[0] += nt; if (q.glow) g3_n[1] += nt; if (q.glow && e.stest) g3_n[2] += nt; }
                bool fxs = battle && q.toon && q.who < 9 && q.d3 && e.f.width >= mainw, bb = q.fig && q.d3 && q.who >= 1 && q.who <= 8;
                if (!fxs && !bb) return;
                float sc = (float)scale_int(), sw = (float)e.f.width, sh = (float)(512 * scale_int());
                if (q.ag >= 0) {
                    const GvAg& a = gv_agv[q.ag];
                    if (q.x1 <= 0 || a.s[0] <= 0) return;
                    if (fxs) { fx_fx[q.who] += a.s[1] / sc; fx_fy[q.who] += a.s[2] / sc; fx_fn[q.who] += a.s[0]; }
                    if (bb) { double* b = fg_bb[q.who - 1]; fg_bbok[q.who - 1] = true; for (int j = 0; j < 5; j++) b[j] += a.s[j]; }
                    return;
                }
                static std::vector<float> sxy; static std::vector<uint8_t> sok;
                sxy.resize((size_t)q.x1 * 2); sok.resize((size_t)q.x1);
                for (int v = 0; v < q.x1; v++) {
                    const VtxGL& g = gv_vtx[q.x0 + v];
                    sok[v] = g.w > 1e-4f;
                    if (sok[v]) { sxy[2 * v] = (g.x / g.w + 1.0f) * 0.5f * sw; sxy[2 * v + 1] = (g.y / g.w + 1.0f) * 0.5f * sh; }
                }
                for (int k = 0; k < q.y1; k++) {
                    int vi = (int)gv_idx[q.y0 + k] - q.x0;
                    float x, y;
                    if (vi >= 0 && vi < q.x1) { if (!sok[vi]) continue; x = sxy[2 * vi]; y = sxy[2 * vi + 1]; }
                    else { const VtxGL& g = gv_vtx[gv_idx[q.y0 + k]]; if (!(g.w > 1e-4f)) continue; x = (g.x / g.w + 1.0f) * 0.5f * sw; y = (g.y / g.w + 1.0f) * 0.5f * sh; }
                    if (fxs) { fx_fx[q.who] += x / sc; fx_fy[q.who] += y / sc; fx_fn[q.who] += 1; }
                    if (bb) { double* b = fg_bb[q.who - 1]; fg_bbok[q.who - 1] = true; b[0] += 1; b[1] += x; b[2] += y; b[3] += (double)x * x; b[4] += (double)y * y; }
                }
            };
            gst(t);
            vkr_draw_batch();
            size_t ib = (size_t)t.y0, ni = (size_t)t.y1;
            while (i + 1 < queue.size() && i + 1 != cdk_at) {
                const Job& q = queue[i + 1];
                if (q.cls != 2 || q.st_tex != t.st_tex || q.sv != t.sv || (size_t)q.y0 != ib + ni) break;
                if (olb_merge()) olbj(q);
                gst(q);
                ni += (size_t)q.y1; i++;
            }
            vkr_pend_copy(gv_vtx.data(), gv_idx.data() + ib, ni);
            bool lite = vks.liteOk && glr_lite_on() && glr_vtx_plain(gv_vtx.data() + t.x0, (size_t)(queue[i].x0 + queue[i].x1 - t.x0));
            bool litec = !lite && vks.litecOk && glr_litec_on() && glr_vtx_plain(gv_vtx.data() + t.x0, (size_t)(queue[i].x0 + queue[i].x1 - t.x0), false);
            glr_draw_n++; if (lite) glr_lite_n++; else if (litec) glr_litec_n++;
            bool wmask = wat_enh && psp_map_wimm && t.wsf && !t.sv && t.d3 && e.f.width >= mainw;
            if (wmask) { gw_mask.push_back({ib, ni, (int)t.st_tex}); wsf_frame += (int)(ni / 3); }
            if (!(wmask && toon_fno - wat_enh_ok <= 2u)) {
                vkr_issue_ge_draw(true, nullptr, 0, ib, ni, lite, litec);
            }
            gv_draws++;
            continue;
        }

        // Loose triangles & 2D sprites
        float sw = (float)e.f.width, sh = (float)(512 * scale_int());
        float tw = e.texture && e.gltex_w ? (float)e.gltex_w : 1.0f;
        float th = e.texture && e.gltex_h ? (float)e.gltex_h : 1.0f;
        if (!t.d3 && t.cls != 2 && !e.cleared && e.blend && (e.bmode & 0xFFF) == 0x032 && !e.zwrite &&
            !(e.stest && e.szpass == 2) && glr_a0_on() && !(e.texture && (e.tf & 7) == 3 && ((e.tf >> 8) & 1))) {
            bool a0 = (t.cls == 1 || !e.gouraud) ? (t.col_flat >> 24) == 0
                    : ((t.v[0].color >> 24) == 0 && (t.v[1].color >> 24) == 0 && (t.v[2].color >> 24) == 0);
            if (a0) {
                if (t.cls == 1) glr_a0_px += std::fabs((double)(t.v[1].x - t.v[0].x) * (t.v[1].y - t.v[0].y));
                else glr_a0_px += std::fabs((double)(t.v[1].x - t.v[0].x) * (t.v[2].y - t.v[0].y) - (double)(t.v[2].x - t.v[0].x) * (t.v[1].y - t.v[0].y)) * 0.5;
                continue;
            }
        }
        // Fast full-scissor clear collapsing (only when colorMask is all-or-none so vkCmdClearAttachments is 100% exact!)
        if (t.cls == 1 && e.cleared && glr_clr_on() && (vks.pk.colorMask == 0 || vks.pk.colorMask == 0xF)) {
            int sx0 = e.sx0 < 0 ? 0 : e.sx0, sy0 = e.sy0 < 0 ? 0 : e.sy0;
            float x0 = std::min(t.v[0].x, t.v[1].x), x1 = std::max(t.v[0].x, t.v[1].x), y0 = std::min(t.v[0].y, t.v[1].y), y1 = std::max(t.v[0].y, t.v[1].y);
            float ex = (float)(e.sx1 + 1), ey = (float)(e.sy1 + 1);
            bool cover = x0 <= (float)sx0 && y0 <= (float)sy0 && x1 >= ex && y1 >= ey;
            size_t clast = i;
            if (!cover) {
                bool colv = x0 <= (float)sx0 && y0 <= (float)sy0 && y1 >= ey, rowh = x0 <= (float)sx0 && y0 <= (float)sy0 && x1 >= ex;
                float cx = x1, cy = y1;
                for (size_t k = i + 1; k < queue.size() && k != cdk_at && (colv || rowh); k++) {
                    const Job& q = queue[k];
                    if (q.cls != 1 || q.st_tex != t.st_tex || q.col_flat != t.col_flat || q.v[2].z != t.v[2].z) break;
                    float qx0 = std::min(q.v[0].x, q.v[1].x), qx1 = std::max(q.v[0].x, q.v[1].x), qy0 = std::min(q.v[0].y, q.v[1].y), qy1 = std::max(q.v[0].y, q.v[1].y);
                    if (colv && qy0 <= (float)sy0 && qy1 >= ey && qx0 <= cx && qx1 > cx) cx = qx1; else colv = false;
                    if (rowh && qx0 <= (float)sx0 && qx1 >= ex && qy0 <= cy && qy1 > cy) cy = qy1; else rowh = false;
                    if ((colv && cx >= ex) || (rowh && cy >= ey)) { cover = true; clast = k; break; }
                }
            }
            if (cover) {
                i = clast;
                vkr_draw_batch();
                uint32_t c = t.col_flat;
                float cc[4] = {(c & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, ((c >> 16) & 255) / 255.0f, (c >> 24) / 255.0f};
                float dz = std::min(1.0f, std::max(0.0f, t.v[2].z / 65535.0f));
                bool clrCol = (vks.pk.colorMask == 0xF);
                bool clrDep = ((e.modo >> 10) & 1) != 0;
                bool clrSt = ((e.modo >> 9) & 1) != 0;
                vkr_clear_rect(glr_current, vks.scX, vks.scY, vks.scW, vks.scH, clrCol, cc, clrDep, dz, clrSt, (uint32_t)((c >> 24) & 0xFF));
                occ_touch();
                glr_clr_n++;
                continue;
            }
        }
        if (t.cls == 1) {
            float x0 = t.v[0].x, y0 = t.v[0].y, x1 = t.v[1].x, y1 = t.v[1].y;
            float u0 = t.v[0].u, v0 = t.v[0].v, u1 = t.v[1].u, v1 = t.v[1].v;
            float z = t.v[2].z;
            uint32_t c = t.col_flat;
            glr_push(glr_vtx, x0, y0, z, 1.0f, u0, v0, c, sw, sh, tw, th);
            glr_push(glr_vtx, x1, y0, z, 1.0f, u1, v0, c, sw, sh, tw, th);
            glr_push(glr_vtx, x1, y1, z, 1.0f, u1, v1, c, sw, sh, tw, th);
            glr_push(glr_vtx, x0, y0, z, 1.0f, u0, v0, c, sw, sh, tw, th);
            glr_push(glr_vtx, x1, y1, z, 1.0f, u1, v1, c, sw, sh, tw, th);
            glr_push(glr_vtx, x0, y1, z, 1.0f, u0, v1, c, sw, sh, tw, th);
        } else {
            if (t.fig) { g3_n[0]++; if (t.glow) g3_n[1]++; if (t.glow && e.stest) g3_n[2]++; }
            if (t.fig && t.d3 && t.who >= 1 && t.who <= 8) { double* b = fg_bb[t.who - 1]; fg_bbok[t.who - 1] = true; for (int k = 0; k < 3; k++) { double x = t.v[k].x, y = t.v[k].y; b[0] += 1; b[1] += x; b[2] += y; b[3] += x * x; b[4] += y * y; } }
            if (t.d3 && e.stest && !t.cls) {
                int id = (e.stst >> 8) & 0x7F;
                if (t.fig) {
                    ol_ids[id >> 4] |= (uint16_t)(1u << (id & 15));
                    if (t.who >= 1 && t.who <= 8) ol_who[id] = t.who;
                    if (t.glow) { g3_lut[id] = std::max(g3_lut[id], t.glow); g3_any = true; }
                    for (int k = 0; k < 3; k++) { float z = std::fabs(t.v[k].vp[2]); ol_zr[id][0] = std::min(ol_zr[id][0], z); ol_zr[id][1] = std::max(ol_zr[id][1], z); }
                } else ol_bg[id >> 4] |= (uint16_t)(1u << (id & 15));
            }
            for (int k = 0; k < 3; k++) {
                const VP& p = t.v[k];
                uint32_t c = e.gouraud ? p.color : t.col_flat;
                if (t.toon) glr_push(glr_vtx, p.x, p.y, p.z, p.iw, p.u, p.v, c, sw, sh, tw, th, toon_v[i * 6 + k * 2], toon_v[i * 6 + k * 2 + 1], t.tint, toon_v[i * 6 + k * 2] < -2.0f ? toon_e[i * 3 + k] | t.kai : toon_e[i * 3 + k], t.tp, wd[k], wc, wet, toon_n[i * 3 + k], toon_l[i], p.vp, 0.0f);
                else glr_push(glr_vtx, p.x, p.y, p.z, p.iw, p.u, p.v, c, sw, sh, tw, th, -9.0f, scene3d, 0, t.kai, 0, wd[k], wc, wmx(t) ? wet : 0.0f, 0u, 0u, kmap || (wmx(t) && wet > 0.0f) ? p.vp : nullptr, (kmap ? 1.0f : kdk ? 0.25f : 0.0f));
            }
            if (gl_sm_on && t.d3 && !t.sv && !e.blend && e.f.width >= mainw && !issurf) sm_add(t, sw, sh);
            if (wat_enh && psp_map_wimm && t.wsf && !t.sv && t.d3 && e.f.width >= mainw && glr_vtx.size() >= 3) {
                glr_wvtx.insert(glr_wvtx.end(), glr_vtx.end() - 3, glr_vtx.end()); wst = (int)t.st_tex; wsf_frame++;
                if (toon_fno - wat_enh_ok <= 2u) glr_vtx.resize(glr_vtx.size() - 3);
            }
        }
    }
    if (vks.mzbOn) { vkr_draw_batch(); vkr_mzb_set(0); }
    vkr_draw_batch();

    // Enhanced water mask redraw (alpha only, id 0x7E)
    bool wk_now = (!glr_wvtx.empty() && wst >= 0) || !gw_mask.empty();
    if (!glr_wvtx.empty() && wst >= 0) {
        vkr_state(states[wst]);
        vks.pk.colorMask = VK_COLOR_COMPONENT_A_BIT;
        vks.pk.blendEn = 0; vks.pk.depthWrite = 0; vks.pk.stencilTest = 0;
        vks.uFull.st_on = 1; vks.uFull.st_ref = 126.0f / 255.0f;
        vks.uLite.st_on = 1; vks.uLite.st_ref = 126.0f / 255.0f;
        vks.liteOk = false; vks.litecOk = false;
        glr_vtx.swap(glr_wvtx); vkr_draw_batch(); glr_wvtx.clear();
        ol_bg[0x7E >> 4] |= (uint16_t)(1u << (0x7E & 15));
    }
    if (!gw_mask.empty()) {
        int cst = -1;
        for (const GwMask& m : gw_mask) {
            if (m.st != cst) {
                vkr_state(states[m.st]); cst = m.st;
                vks.pk.colorMask = VK_COLOR_COMPONENT_A_BIT;
                vks.pk.blendEn = 0; vks.pk.depthWrite = 0; vks.pk.stencilTest = 0;
                vks.uFull.st_on = 1; vks.uFull.st_ref = 126.0f / 255.0f;
                vks.liteOk = false; vks.litecOk = false;
            }
            vkr_issue_ge_draw(true, nullptr, 0, m.ib, m.ni, false, false);
        }
        ol_bg[0x7E >> 4] |= (uint16_t)(1u << (0x7E & 15));
        gw_mask.clear();
    }
    if (wk_now && patch_water_mask_keep.val && glr_current && glr_current->width >= mainw) vkr_wk_save(glr_current);
    glr_wvtx.clear();
    gv_vtx.clear(); gv_idx.clear(); gv_x.clear(); gv_agv.clear();
}

// ---- Readbacks, blank, twin, report, present ----
static void vkr_cap_read() {
    DestGL* d = cap_main;
    cap_main = nullptr;
    auto publish = [](std::vector<uint32_t>& o, int w, int h) { std::lock_guard<std::mutex> g(cap_mx); cap_out.swap(o); cap_w = w; cap_h = h; cap_done_tag = cap_tag; cap_ready = true; };
    std::vector<uint32_t> none;
    if (!d) { publish(none, 0, 0); return; }
    float ke = (float)scale_int();
    int x0 = std::max(0, (int)(cap_sx0 * ke + 0.5f)), y0 = std::max(0, (int)(cap_sy0 * ke + 0.5f));
    int w = std::min(d->w - x0, (int)((cap_sx1 - cap_sx0) * ke + 0.5f)), h = std::min(d->h - y0, (int)((cap_sy1 - cap_sy0) * ke + 0.5f));
    if (w <= 0 || h <= 0) { publish(none, 0, 0); return; }
    if (d->mfbo) { d->dirty = true; vkr_resolve(d); }
    std::vector<uint32_t> c((size_t)w * h);
    std::vector<float> z((size_t)w * h, 1.0f);
    vk_copy_img_to_buf(vk_rec_gpu(), d->tex, x0, y0, w, h, c.data());
    if (d->dtex) vk_copy_depth_to_buf(vk_rec_gpu(), d->dtex, x0, y0, w, h, z.data());
    glr_current = d;
    if (gsn.cap_map) {
        for (auto& v : c) v |= 0xFF000000u;
        publish(c, w, h);
        return;
    }
    float zc = z[0];
    std::vector<uint8_t> in(c.size());
    for (size_t i = 0; i < c.size(); i++) in[i] = std::fabs(z[i] - zc) > 1e-7f || (c[i] & 0xFFFFFFu) != 0x010001u;
    float ow = 0.0f;
    if (const char* e = getenv("TTT_GEN_OUTLINE")) ow = (float)atof(e);
    float rad = ow * w / 272.0f;
    if (rad > 0.0f) {
        std::vector<float> dd(c.size());
        for (size_t i = 0; i < c.size(); i++) dd[i] = in[i] ? 0.0f : 1e9f;
        const float D1 = 1.0f, D2 = 1.4142f;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float& v = dd[(size_t)y * w + x];
                if (x > 0) v = std::min(v, dd[(size_t)y * w + x - 1] + D1);
                if (y > 0) { v = std::min(v, dd[(size_t)(y - 1) * w + x] + D1); if (x > 0) v = std::min(v, dd[(size_t)(y - 1) * w + x - 1] + D2); if (x + 1 < w) v = std::min(v, dd[(size_t)(y - 1) * w + x + 1] + D2); }
            }
        for (int y = h - 1; y >= 0; y--)
            for (int x = w - 1; x >= 0; x--) {
                float& v = dd[(size_t)y * w + x];
                if (x + 1 < w) v = std::min(v, dd[(size_t)y * w + x + 1] + D1);
                if (y + 1 < h) { v = std::min(v, dd[(size_t)(y + 1) * w + x] + D1); if (x + 1 < w) v = std::min(v, dd[(size_t)(y + 1) * w + x + 1] + D2); if (x > 0) v = std::min(v, dd[(size_t)(y + 1) * w + x - 1] + D2); }
            }
        for (size_t i = 0; i < c.size(); i++) if (!in[i] && dd[i] <= rad) { in[i] = 1; c[i] = 0xFF000000u; }
    }
    for (size_t i = 0; i < c.size(); i++) { if (in[i]) c[i] |= 0xFF000000u; else c[i] = 0; }
    publish(c, w, h);
}

static void vkr_read(uint32_t dir, int width, int fmt) {
    DestGL* d = nullptr;
    for (int i = 0; i < glr_dest_made; i++) if (glr_dest[i].dir == dir) d = &glr_dest[i];
    if (!d) return;
    static std::vector<uint32_t> px;
    px.resize((size_t)d->w * d->h);
    vkr_resolve(d);
    vk_copy_img_to_buf(vk_rec_gpu(), d->tex, 0, 0, d->w, d->h, px.data());
    FB f; f.dir = dir; f.width = width; f.fmt = fmt;
    for (int y = 0; y < d->h; y++)
        for (int x = 0; x < d->w && x < width; x++) write_pix(f, x, y, px[(size_t)y * d->w + x]);
}

static bool vkr_peek(uint32_t dir, int rows, std::vector<uint32_t>& px, int* w, int* h) {
    DestGL* d = nullptr;
    for (int i = 0; i < glr_dest_made; i++) if (glr_dest[i].dir == dir) d = &glr_dest[i];
    if (!d) return false;
    *w = d->w; *h = d->h;
    vkr_resolve(d);
    if (rows <= 0) {
        px.resize((size_t)d->w * d->h);
        vk_copy_img_to_buf(vk_rec_gpu(), d->tex, 0, 0, d->w, d->h, px.data());
    } else {
        static std::vector<uint32_t> full;
        full.resize((size_t)d->w * d->h);
        vk_copy_img_to_buf(vk_rec_gpu(), d->tex, 0, 0, d->w, d->h, full.data());
        px.resize((size_t)d->w * rows);
        for (int r = 0; r < rows; r++) {
            int y = (2 * r + 1) * d->h / (2 * rows);
            memcpy(px.data() + (size_t)r * d->w, full.data() + (size_t)y * d->w, (size_t)d->w * 4);
        }
    }
    return true;
}

static void vkr_blank(uint32_t dir) {
    DestGL* d = nullptr;
    for (int i = 0; i < glr_dest_made; i++) if (glr_dest[i].dir == dir) d = &glr_dest[i];
    if (!d) return;
    vkr_resolve(d);
    float blk[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    vkr_clear_rect(d, 0, 0, d->w, d->h, true, blk, false, 1.0f, false, 0);
}

static unsigned vkr_twin_tex(uint32_t dir, int* w, int* h) {
    for (int i = 0; i < glr_dest_made; i++) {
        if (glr_dest[i].dir == dir) {
            vkr_resolve(&glr_dest[i]);
            uint32_t t = glr_dest[i].tex;
            vk_prepare_sampled(vk_rec_gpu(), &t, 1);
            *w = glr_dest[i].w; *h = glr_dest[i].h;
            return t;
        }
    }
    return 0;
}

static bool vkr_present(uint32_t dir) {
    DestGL* d = nullptr;
    for (int i = 0; i < glr_dest_made; i++) if (glr_dest[i].dir == dir) d = &glr_dest[i];
    if (!d) return false;

    // Wait for window's last submit that sampled our presented textures (token is a monotonic Vulkan serial)
    if (void* u = psp_window_present_begin()) {
        vk_wait_serial((uint64_t)(uintptr_t)u);
    }

    vkr_resolve(d);
    int ke = scale_int();
    uint32_t pt = d->tex;
    uint32_t pb = vkr_pb_present(d, ke);
    if (pb) pt = pb;
    else if (glr_fxaa() > 0) { uint32_t f = vkr_fxaa_pass(d, 480 * ke, 272 * ke); if (f) pt = f; }
    uint32_t mid = (gl_sm_on && !pb) ? vkr_sm_present(d, pt, ke) : 0;

    // Transition presented textures to SHADER_READ_ONLY_OPTIMAL before handing to window thread
    VkRec& rec = vk_rec_gpu();
    uint32_t outTex[2] = {pt, mid};
    vk_prepare_sampled(rec, outTex, mid ? 2 : 1);

    // Submit GPU work of this frame (single queue: window's subsequent submit is automatically ordered after it!)
    uint64_t ser = vk_rec_submit(rec, VK_NULL_HANDLE, 0, VK_NULL_HANDLE, false);

    { FlgFx f{toon_fno, 480.0 * ke * 272.0 * ke, wat_stale < 30, FX_BLOOM > 0 ? (FX_BLOOM > 1.5f ? 2 : 1) : 0, fx.imode, psp_spark_n, spk_fn, afx_fig_any(), g3_any, gfxw_now,
              fx.rush, fx.dash, fx.lines, fx.ab, std::fabs(fx.shx) + std::fabs(fx.shy), chg_k}; flg_frame(f); }

    psp_window_texture(pt, d->w, d->h, 480 * ke, 272 * ke, (void*)(uintptr_t)ser);
    psp_window_texture_mid(mid, mid ? sm_mode() : 0);
    psp_window_present_end();
    return true;
}

#endif // TTT_HAS_GL
