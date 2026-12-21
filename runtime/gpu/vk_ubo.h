#pragma once
// Exact std140 UBO layouts shared between Vulkan C++ code (gpu_vk.h / window_vk.inc) and GLSL 450 shaders.
// Every struct is 16-byte aligned and composed strictly of vec4/ivec4/mat4 (zero std140 padding surprises!).

#include <cstdint>

struct alignas(16) VkUboGlrFull {
    float toon_px[4];
    float fx_lp[4][4];
    float fx_lc[4][4];
    float ki_a[4];
    float ki_q[6][4];
    float water_c[4];
    float water_w[4];
    float wet_k[4];
    float chg_k[4];
    float toon_k[4];
    float toon_k2[4];
    float toon_k3[4];
    float toon_k4[4];
    float toon_bolt[4];
    float metal_nf[16][4];
    float bl_fa[4];
    float bl_fb[4];
    // Packed scalars (4 per vec4/ivec4)
    float ki_cut, toon_edge, toon_tphl, st_ref;
    float soft_r, soft_pkx, soft_pky, _padf0;
    int32_t toon_mode, toon_tpx, usar_tex, tf_modo;
    int32_t tf_alfa, tf_dbl, at_on, at_fn;
    int32_t at_ref, at_msk, st_on, alfa_doble;
    int32_t rt_fmt, clut_desp, clut_masc, mezcla_prog;
    int32_t ver_lod, pm_on, pm_rgb, bl_on;
    int32_t bl_a, bl_b, bl_eq, soft_bl;
    int32_t soft_g, occ_on, _padi0, _padi1;
};

struct alignas(16) VkUboGlrLite {
    float toon_px[4];
    float fx_lp[4][4];
    float fx_lc[4][4];
    float ki_a[4];
    float ki_q[6][4];
    float ki_cut, st_ref, lt_soft, lt_pkx;
    float lt_pky, _pf0, _pf1, _pf2;
    int32_t usar_tex, tf_modo, tf_alfa, tf_dbl;
    int32_t at_on, at_fn, at_ref, at_msk;
    int32_t st_on, alfa_doble, lt_clut, lt_fmt;
    int32_t lt_desp, lt_masc, lt_bl, _pi0;
};

struct alignas(16) VkUboGlrLitec {
    int32_t tf_modo, tf_alfa, tf_dbl, at_on;
    int32_t at_fn, at_ref, at_msk, st_on;
    int32_t alfa_doble, rt_fmt, clut_desp, clut_masc;
    int32_t mezcla_prog, _p0, _p1, _p2;
    float st_ref, _pf0, _pf1, _pf2;
};

struct alignas(16) VkUboGlrFast {
    int32_t usar_tex, tf_modo, tf_alfa, tf_dbl;
    int32_t at_fn, at_ref, at_msk, st_on;
    int32_t alfa_doble, at_on, _p0, _p1;
    float st_ref, _pf0, _pf1, _pf2;
};

struct alignas(16) VkUboGlrKi {
    float toon_px[4];
    float fx_lp[4][4];
    float fx_lc[4][4];
    float ki_a[4];
    float ki_q[6][4];
    float ki_cut, st_ref, _pf0, _pf1;
    int32_t usar_tex, tf_modo, tf_alfa, tf_dbl;
    int32_t at_fn, at_ref, at_msk, st_on;
    int32_t alfa_doble, _p0, _p1, _p2;
};

struct alignas(16) VkUboGlrCel {
    float toon_px[4];
    float water_c[4];
    float water_w[4];
    float wet_k[4];
    float chg_k[4];
    float toon_k[4];
    float toon_k2[4];
    float toon_k3[4];
    float toon_k4[4];
    float toon_bolt[4];
    float metal_nf[16][4];
    float toon_edge, toon_tphl, st_ref, _pf0;
    int32_t toon_mode, toon_tpx, usar_tex, tf_modo;
    int32_t tf_alfa, tf_dbl, at_on, at_fn;
    int32_t at_ref, at_msk, st_on, alfa_doble;
};

struct alignas(16) VkUboOlFuse2 {
    int32_t u_n, _p0, _p1, _p2;
    float u_off[4][4];
    float u_box[4][4];
};

struct alignas(16) VkUboRs {
    int32_t n, _p0, _p1, _p2;
};

struct alignas(16) VkUboOcc {
    int32_t rt_fmt, clut_desp, clut_masc, sg;
};

struct alignas(16) VkUboPf {
    int32_t fmt, desp, masc, bl;
    float rad, f, _p0, _p1;
};

struct alignas(16) VkUboMzo {
    float pz[4];
    float lim[4];
    float isz[4]; // xy = isz
};

struct alignas(16) VkUboFxc {
    float wr[4];
    float bk, _p0, _p1, _p2;
};

struct alignas(16) VkUboWat {
    float wr[4], wa[4], fb[4], rad[4], dirb[4], imp[4], afc[4], gwt[4];
    float guv[30][4];
    float bk, _p0, _p1, _p2;
};

struct alignas(16) VkUboBloom {
    float m[4];
    float lim_tg[4]; // xy = lim, zw = tg
    float glut[32][4];
};

struct alignas(16) VkUboAtm {
    float fbb[4];
    float am[4], vw[4], sun[4], zk[4], zk2[4], ap[4], gp[4], bz[4], tn[4], tb[4];
    float fid[2][4];
    float tl[64][4];
    float pb[4];
    float wq[17][4];
    float fq[4];
    float tl2[64][4];
    float hzq[4], hzc[4];
    float tl3[64][4];
    float wm[4], wc[4], rq[4], rw[4], rx[4];
    float wr[24][4];
    float ck[4];
    float skc[8][4];
    float skd[8][4];
    float idw[32][4];
    float fpt[48][4];
    float cka, _p0, _p1, _p2;
    int32_t cutm, _i0, _i1, _i2;
};

struct alignas(16) VkUboWse {
    float wq[17][4];
    float vw[4], zk[4], zk2[4], wt[4];
};

struct alignas(16) VkUboCdk {
    float vw[4], zk[4], zk2[4];
    float fid[2][4];
    float ck[4];
};

struct alignas(16) VkUboAfx {
    float lut[32][4];
    float ocol[4][4];
    float mcol[4][4];
    float tcol[4][4];
    float gsh[16][4];
    float prm[4], zk[4], zk2[4], prj[4], vfl[4], vfc[4];
};

struct alignas(16) VkUboAfxCap {
    float lut[32][4];
    float on[4];
};

struct alignas(16) VkUboOl {
    float olp[4], olr[4];
    float olm[2][4];
    float olz[64][4];
};

struct alignas(16) VkUboBars1 {
    int32_t m, _p0, _p1, _p2;
};

struct alignas(16) VkUboFxaa {
    float r[4];
};

struct alignas(16) VkUboSmMot {
    float vs[4]; // xy = vs
};

struct alignas(16) VkUboSmWarp {
    float lim_kk[4]; // xy = lim, z = kk
    int32_t hud, _p0, _p1, _p2;
};

struct alignas(16) VkUboPb {
    float m[16];
    int32_t at, nt, _p0, _p1;
};

struct alignas(16) VkUboPres {
    float esc_uv[2], tam_tex[2];
    float razon[2], tramo[2];
    float nitidez, velo, _p0, _p1;
    int32_t modo, bgr, _i0, _i1;
};

struct alignas(16) VkUboPresFast {
    float tc_off[2], tc_scale[2];
    float inv_tex[2], tc_max[2];
    float sharp_d[2], nitidez, _p0;
};

struct alignas(16) VkUboTouch {
    float c[2], r, aspect;
    float col[4];
    int32_t sym, _p0, _p1, _p2;
};

struct alignas(16) VkUboUi {
    float r[4];
    float k[4];
};
