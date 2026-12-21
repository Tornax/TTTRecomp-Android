#!/usr/bin/env python3
"""Compiles all native Vulkan GLSL 450 shaders of TTTRecomp to SPIR-V (Vulkan 1.1)
and emits runtime/gpu/vk_spv.inc as uint32_t arrays (zero runtime shader compiler needed)."""
import os, struct, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
OUT = os.path.join(ROOT, 'runtime', 'gpu', 'vk_spv.inc')

SHADERS = []

def add(name, stage, src):
    SHADERS.append((name, stage, src.lstrip('\n')))

# ---- Shared fullscreen triangle VS (offscreen FBOs: NDC [-1,1] covers [0,W]x[0,H] top-down) ----
add("VKSPV_FS_TRI_VS", "vert", """
#version 450
void main() {
    vec2 p = vec2(float(gl_VertexIndex & 1) * 4.0 - 1.0, float(gl_VertexIndex >> 1) * 4.0 - 1.0);
    gl_Position = vec4(p, 0.0, 1.0);
}
""")

# ---- Main GE vertex shader (maps GL clip-space z in [-w, w] -> Vulkan [0, w], Y already top-down) ----
add("VKSPV_GLR_VS", "vert", """
#version 450
layout(location=0) in vec4 pos;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 col;
layout(location=3) in vec2 toon;
layout(location=4) in vec4 tint;
layout(location=5) in vec4 ext;
layout(location=6) in vec4 tp;
layout(location=7) in vec4 wat;
layout(location=8) in vec4 nrm;
layout(location=9) in vec4 lgt;
layout(location=10) in vec4 vps;

layout(location=0) out vec2 vuv;
layout(location=1) out vec4 vcol;
layout(location=2) out vec2 vtoon;
layout(location=3) out vec4 vtint;
layout(location=4) out vec4 vext;
layout(location=5) out vec4 vtp;
layout(location=6) out vec4 vwat;
layout(location=7) out vec4 vn;
layout(location=8) out vec4 vl;
layout(location=9) out vec4 vpo;

void main() {
    gl_Position = vec4(pos.x, pos.y, (pos.z + pos.w) * 0.5, pos.w);
    vuv = uv; vcol = col; vtoon = toon; vtint = tint; vext = ext;
    vtp = tp; vwat = wat; vn = nrm; vl = lgt; vpo = vps;
}
""")

# ---- Lean GE vertex shaders (fewer attribute fetches & varyings) ----
add("VKSPV_GLR_VS_FAST", "vert", """
#version 450
layout(location=0) in vec4 pos;
layout(location=1) in vec2 uv;
layout(location=2) in mediump vec4 col;
layout(location=0) out vec2 vuv;
layout(location=1) out mediump vec4 vcol;
void main() {
    gl_Position = vec4(pos.x, pos.y, (pos.z + pos.w) * 0.5, pos.w);
    vuv = uv; vcol = col;
}
""")

add("VKSPV_GLR_VS_FAST_MT", "vert", """
#version 450
layout(location=0) in vec4 pos;
layout(location=1) in vec2 uv;
layout(location=2) in mediump vec4 col;
layout(location=3) in vec4 wat;
layout(location=0) out vec2 vuv;
layout(location=1) out mediump vec4 vcol;
layout(location=2) out mediump float vslot;
void main() {
    gl_Position = vec4(pos.x, pos.y, (pos.z + pos.w) * 0.5, pos.w);
    vuv = uv; vcol = col; vslot = wat.w;
}
""")

add("VKSPV_GLR_VS_KI", "vert", """
#version 450
layout(location=0) in vec4 pos;
layout(location=1) in vec2 uv;
layout(location=2) in mediump vec4 col;
layout(location=3) in vec4 vps;
layout(location=0) out vec2 vuv;
layout(location=1) out mediump vec4 vcol;
layout(location=2) out vec4 vpo;
void main() {
    gl_Position = vec4(pos.x, pos.y, (pos.z + pos.w) * 0.5, pos.w);
    vuv = uv; vcol = col; vpo = vps;
}
""")

add("VKSPV_OL_FUSE1_VS", "vert", """
#version 450
layout(location=0) in vec4 pos;
layout(location=1) in vec2 uv;
layout(location=0) out vec2 vuv;
void main() {
    gl_Position = vec4(pos.x, pos.y, (pos.z + pos.w) * 0.5, pos.w);
    vuv = uv;
}
""")

# ---- Main GE Full Fragment Shader ----
add("VKSPV_GLR_FS", "frag", """
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in vec4 vcol;
layout(location=2) in vec2 vtoon;
layout(location=3) in vec4 vtint;
layout(location=4) in vec4 vext;
layout(location=5) in vec4 vtp;
layout(location=6) in vec4 vwat;
layout(location=7) in vec4 vn;
layout(location=8) in vec4 vl;
layout(location=9) in vec4 vpo;

layout(set=0, binding=0, std140) uniform Ubo {
    vec4 toon_px;
    vec4 fx_lp[4];
    vec4 fx_lc[4];
    vec4 ki_a;
    vec4 ki_q[6];
    vec4 water_c;
    vec4 water_w;
    vec4 wet_k;
    vec4 chg_k;
    vec4 toon_k;
    vec4 toon_k2;
    vec4 toon_k3;
    vec4 toon_k4;
    vec4 toon_bolt;
    vec4 metal_nf[16];
    vec4 bl_fa;
    vec4 bl_fb;
    vec4 f0; // ki_cut, toon_edge, toon_tphl, st_ref
    vec4 f1; // soft_r, soft_pkx, soft_pky, pad
    ivec4 i0; // toon_mode, toon_tpx, usar_tex, tf_modo
    ivec4 i1; // tf_alfa, tf_dbl, at_on, at_fn
    ivec4 i2; // at_ref, at_msk, st_on, alfa_doble
    ivec4 i3; // rt_fmt, clut_desp, clut_masc, mezcla_prog
    ivec4 i4; // ver_lod, pm_on, pm_rgb, bl_on
    ivec4 i5; // bl_a, bl_b, bl_eq, soft_bl
    ivec4 i6; // soft_g, occ_on, p0, p1
} u;

layout(set=0, binding=1) uniform sampler2D tex0;
layout(set=0, binding=2) uniform sampler2D texm[7];
layout(set=0, binding=3) uniform sampler2D pal0;
layout(set=0, binding=4) uniform sampler2D ramp0;
layout(set=0, binding=5) uniform sampler2D metal0;
layout(set=0, binding=6) uniform sampler2D dst0;
layout(set=0, binding=7) uniform sampler2D occ0;

layout(location=0, index=0) out vec4 salida;
layout(location=0, index=1) out vec4 salida_mezcla;

float wnz(vec2 q) {
    vec2 i = floor(q), f = fract(q);
    f = f * f * (3.0 - 2.0 * f);
    vec4 h = fract(sin(vec4(dot(i, vec2(127.1, 311.7)), dot(i + vec2(1.0, 0.0), vec2(127.1, 311.7)),
                            dot(i + vec2(0.0, 1.0), vec2(127.1, 311.7)), dot(i + vec2(1.0, 1.0), vec2(127.1, 311.7)))) * 43758.5453);
    return mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y);
}

vec4 tex_m(vec2 q) {
    int s = int(vwat.w + 0.5);
    if (s <= 0) return texture(tex0, q);
    vec2 gx = dFdx(q), gy = dFdy(q);
    if (s == 1) return textureGrad(texm[0], q, gx, gy);
    if (s == 2) return textureGrad(texm[1], q, gx, gy);
    if (s == 3) return textureGrad(texm[2], q, gx, gy);
    if (s == 4) return textureGrad(texm[3], q, gx, gy);
    if (s == 5) return textureGrad(texm[4], q, gx, gy);
    if (s == 6) return textureGrad(texm[5], q, gx, gy);
    return textureGrad(texm[6], q, gx, gy);
}

vec3 bl_fac(int f, bool fuente, vec3 s, vec3 d, float sa, float da, vec3 fx) {
    if (f == 0) return fuente ? d : s;
    if (f == 1) return fuente ? 1.0 - d : 1.0 - s;
    if (f == 2) return vec3(sa);
    if (f == 3) return vec3(1.0 - sa);
    if (f == 4) return vec3(da);
    if (f == 5) return vec3(1.0 - da);
    if (f == 6) return vec3(2.0 * sa);
    if (f == 7) return vec3(max(1.0 - 2.0 * sa, 0.0));
    if (f == 8) return vec3(2.0 * da);
    if (f == 9) return vec3(max(1.0 - 2.0 * da, 0.0));
    return fx;
}

uint empaquetar(vec4 c) {
    int rt_fmt = u.i3.x;
    uint r = uint(c.r * 255.0 + 0.5), g = uint(c.g * 255.0 + 0.5), b = uint(c.b * 255.0 + 0.5), a = uint(c.a * 255.0 + 0.5);
    if (rt_fmt == 3) return r | (g << 8) | (b << 16) | (a << 24);
    if (rt_fmt == 0) return (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
    if (rt_fmt == 1) return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | ((a >= 128u) ? 32768u : 0u);
    return (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | ((a >> 4) << 12);
}

const vec2 SOFT[12] = vec2[12](
    vec2(-0.326,-0.406), vec2(-0.840,-0.074), vec2(-0.696,0.457), vec2(-0.203,0.621),
    vec2(0.962,-0.195), vec2(0.473,-0.480), vec2(0.519,0.767), vec2(0.185,-0.893),
    vec2(0.507,0.064), vec2(0.896,0.412), vec2(-0.322,-0.933), vec2(-0.792,-0.598));

vec4 clut_at(ivec2 p, ivec2 tam) {
    uint w = empaquetar(texelFetch(tex0, clamp(p, ivec2(0), tam - 1), 0));
    return texelFetch(pal0, ivec2(int(((w >> uint(u.i3.y)) & uint(u.i3.z)) & 255u), 0), 0);
}

vec4 clut_bl(vec2 q, ivec2 tam) {
    vec2 f = q - 0.5; ivec2 i = ivec2(floor(f)); vec2 t = f - floor(f);
    return mix(mix(clut_at(i, tam), clut_at(i + ivec2(1, 0), tam), t.x),
               mix(clut_at(i + ivec2(0, 1), tam), clut_at(i + ivec2(1, 1), tam), t.x), t.y);
}

bool occ_empty(vec2 q, ivec2 tam) {
    float soft_r = u.f1.x;
    ivec2 lo = clamp(ivec2(floor(q - soft_r - 2.0)), ivec2(0), tam - 1) >> 3;
    vec2 os = vec2(textureSize(occ0, 0)), uu = (vec2(lo) + 1.0) / os;
    vec4 g = textureGather(occ0, uu, 0) + textureGather(occ0, uu + vec2(2.0, 0.0) / os, 0)
           + textureGather(occ0, uu + vec2(0.0, 2.0) / os, 0) + textureGather(occ0, uu + vec2(2.0) / os, 0);
    return g.x + g.y + g.z + g.w == 0.0;
}

float bit_at(ivec2 p, ivec2 tam) {
    uint w = empaquetar(texelFetch(tex0, clamp(p, ivec2(0), tam - 1), 0));
    return ((w >> uint(u.i3.y)) & uint(u.i3.z) & 255u) != 0u ? 1.0 : 0.0;
}

float bit_bl(vec2 q, ivec2 tam) {
    vec2 f = q - 0.5, fl = floor(f), t = f - fl;
    int soft_g = u.i6.x;
    if (soft_g >= 0) {
        vec2 uv = (fl + 1.0) / vec2(tam);
        vec4 g;
        int ch = soft_g >> 4;
        if (ch == 0) g = textureGather(tex0, uv, 0);
        else if (ch == 1) g = textureGather(tex0, uv, 1);
        else if (ch == 2) g = textureGather(tex0, uv, 2);
        else g = textureGather(tex0, uv, 3);
        vec4 b = vec4((uvec4(g * 255.0 + 0.5) >> uint(soft_g & 15)) & 1u);
        return mix(mix(b.w, b.z, t.x), mix(b.x, b.y, t.x), t.y);
    }
    ivec2 i = ivec2(fl);
    return mix(mix(bit_at(i, tam), bit_at(i + ivec2(1, 0), tam), t.x),
               mix(bit_at(i + ivec2(0, 1), tam), bit_at(i + ivec2(1, 1), tam), t.x), t.y);
}

void main() {
    float ki_cut = u.f0.x, toon_edge = u.f0.y, toon_tphl = u.f0.z, st_ref = u.f0.w;
    float soft_r = u.f1.x, soft_pkx = u.f1.y, soft_pky = u.f1.z;
    int toon_mode = u.i0.x, toon_tpx = u.i0.y, usar_tex = u.i0.z, tf_modo = u.i0.w;
    int tf_alfa = u.i1.x, tf_dbl = u.i1.y, at_on = u.i1.z, at_fn = u.i1.w;
    int at_ref = u.i2.x, at_msk = u.i2.y, st_on = u.i2.z, alfa_doble = u.i2.w;
    int clut_masc = u.i3.z, mezcla_prog = u.i3.w;
    int ver_lod = u.i4.x, pm_on = u.i4.y, pm_rgb = u.i4.z, bl_on = u.i4.w;
    int bl_a = u.i5.x, bl_b = u.i5.y, bl_eq = u.i5.z, soft_bl = u.i5.w;
    int occ_on = u.i6.y;

    if (ver_lod == 1) {
        if (usar_tex == 0) { salida = vec4(0.1, 0.1, 0.1, 1.0); salida_mezcla = vec4(1.0); return; }
        vec2 ts = vec2(textureSize(tex0, 0));
        vec2 ax = dFdx(vuv * ts), ay = dFdy(vuv * ts);
        float lod = log2(max(max(length(ax), length(ay)), 1e-6));
        vec3 k;
        if (lod < 0.0) k = vec3(0.0, 0.0, 1.0);
        else if (lod < 1.0) k = vec3(0.0, 1.0, 1.0);
        else if (lod < 2.0) k = vec3(0.0, 1.0, 0.0);
        else if (lod < 3.0) k = vec3(1.0, 1.0, 0.0);
        else if (lod < 4.0) k = vec3(1.0, 0.5, 0.0);
        else if (lod < 6.0) k = vec3(1.0, 0.0, 0.0);
        else k = vec3(1.0, 1.0, 1.0);
        salida = vec4(k, 1.0); salida_mezcla = vec4(1.0); return;
    }

    vec4 col = vcol;
    if (usar_tex != 0) {
        vec4 tc;
        if (usar_tex == 2) {
            ivec2 tam = textureSize(tex0, 0);
            vec2 q = vuv * vec2(tam);
            if (soft_r < 0.0)
                tc = mix(texelFetch(pal0, ivec2(0, 0), 0), texelFetch(pal0, ivec2(clut_masc & 255, 0), 0), texture(tex0, vuv * vec2(soft_pkx, soft_pky)).r);
            else if (soft_r > 0.0 && clut_masc > 0 && (clut_masc & (clut_masc - 1)) == 0) {
                float s = 0.0; bool vac = false;
                if (occ_on == 1) vac = occ_empty(q, tam);
                if (vac) s = 0.0;
                else if (soft_bl == 1) { s = bit_bl(q, tam); for (int i = 0; i < 12; i++) s += bit_bl(q + SOFT[i] * soft_r, tam); }
                else { s = bit_at(ivec2(q), tam); for (int i = 0; i < 12; i++) s += bit_at(ivec2(q + SOFT[i] * soft_r), tam); }
                tc = mix(texelFetch(pal0, ivec2(0, 0), 0), texelFetch(pal0, ivec2(clut_masc & 255, 0), 0), s / 13.0);
            } else if (soft_r > 0.0 && soft_bl == 1) {
                tc = clut_bl(q, tam); for (int i = 0; i < 12; i++) tc += clut_bl(q + SOFT[i] * soft_r, tam); tc /= 13.0;
            } else {
                tc = clut_at(ivec2(q), tam);
                if (soft_r > 0.0) { for (int i = 0; i < 12; i++) tc += clut_at(ivec2(q + SOFT[i] * soft_r), tam); tc /= 13.0; }
            }
        } else if (soft_r > 0.0) {
            vec2 ts = vec2(textureSize(tex0, 0));
            tc = texture(tex0, vuv);
            for (int i = 0; i < 12; i++) tc += texture(tex0, vuv + SOFT[i] * soft_r / ts);
            tc /= 13.0;
        } else {
            tc = tex_m(vuv);
        }
        if (tf_modo == 0) { col.rgb = vcol.rgb * tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
        else if (tf_modo == 3) { col.rgb = tc.rgb; col.a = (tf_alfa == 1) ? tc.a : vcol.a; }
        else if (tf_modo == 4) { col.rgb = vcol.rgb + tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
        else { col.rgb = mix(vcol.rgb, tc.rgb, tc.a); col.a = vcol.a; }
        if (tf_dbl == 1) col.rgb *= 2.0;
    }

    if (vtoon.x < -2.0 && vtoon.y > 0.5) col.rgb += col.rgb * (vec3(0.85, 0.93, 1.0) * u.toon_bolt.w + vext.rgb * 1.5);
    if (vtoon.x < -2.0 && vext.a > 0.0) {
        float kl = dot(col.rgb, vec3(0.3, 0.59, 0.11));
        col.rgb = mix(col.rgb, vec3(min(1.0, kl * 1.5 + col.r * 0.25), kl * 0.35, kl * 0.28), vext.a * 0.8);
    }

    if (vpo.w > 0.5 && u.toon_px.z > 0.5) {
        vec3 qx = dFdx(vpo.xyz), qy = dFdy(vpo.xyz);
        float pp = dot(vpo.xyz, vpo.xyz);
        vec4 den = max(u.ki_q[0] + u.ki_q[1] * vpo.x + u.ki_q[2] * vpo.y + u.ki_q[3] * vpo.z + pp, u.ki_q[4]);
        float kb = dot(u.ki_q[5], 1.0 / den);
        if (kb >= ki_cut) {
            vec3 fn = cross(qx, qy); float fl = dot(fn, fn);
            fn = fl > 1e-20 ? fn * inversesqrt(fl) : vec3(0.0);
            if (dot(fn, vpo.xyz) > 0.0) fn = -fn;
            vec3 kl = vec3(0.0);
            vec4 r2q = den - u.ki_q[4];
            if (all(greaterThanEqual(r2q, 1e-4 * (u.ki_q[0] + pp)))) {
                vec4 fd = -0.5 * (u.ki_q[1] * fn.x + u.ki_q[2] * fn.y + u.ki_q[3] * fn.z) - dot(fn, vpo.xyz);
                vec4 w = vec4(u.fx_lc[0].w, u.fx_lc[1].w, u.fx_lc[2].w, u.fx_lc[3].w)
                       * (0.35 + 0.65 * clamp(fd * inversesqrt(max(r2q, 1e-12)), 0.0, 1.0)) * u.ki_q[4] / den;
                kl = u.fx_lc[0].rgb * w.x + u.fx_lc[1].rgb * w.y + u.fx_lc[2].rgb * w.z + u.fx_lc[3].rgb * w.w;
            } else {
                for (int i = 0; i < 4; i++) {
                    if (u.ki_a[i] <= 0.0) continue;
                    vec3 d = u.fx_lp[i].xyz - vpo.xyz; float r2 = dot(d, d), rr = u.fx_lp[i].w * u.fx_lp[i].w;
                    float wr = 0.35 + 0.65 * max(dot(fn, d * inversesqrt(max(r2, 1e-12))), 0.0);
                    kl += u.fx_lc[i].rgb * (u.fx_lc[i].w * wr * rr / (rr + r2));
                }
            }
            vec3 kc = col.rgb + min(kl * u.toon_px.w, vec3(1.0)) * (0.35 + 0.65 * col.rgb);
            vec3 ov = max(kc - 0.75, 0.0);
            col.rgb = max(min(kc, vec3(0.75)) + ov / (1.0 + ov * 4.0), col.rgb);
        }
    }

    if (toon_mode > 0 && vtoon.x > -2.0) {
        vec3 b = col.rgb;
        float mx = max(max(b.r, b.g), b.b), sat = mx > 0.001 ? (mx - min(min(b.r, b.g), b.b)) / mx : 0.0;
        float skin = (b.r > 0.45 && b.r >= b.g && b.g >= b.b && b.r - b.b > 0.08 && b.r - b.b < 0.55 && sat < 0.6) ? u.toon_k.w : 0.0;
        bool face = vtoon.y > 2.0; float fc = face ? vtoon.y - 4.0 : vtoon.y;
        float nl = vtoon.x, nb = vtoon.x;
        if (u.toon_px.x > 0.5 && dot(vn.xyz, vn.xyz) > 0.01) {
            vec3 N = normalize(vn.xyz), V = normalize(-vpo.xyz), L = normalize(vl.xyz + u.toon_px.y * V);
            nl = dot(N, L); fc = dot(N, V); nb = dot(N, normalize(vl.xyz));
        }
        float fw = max(fwidth(nl), u.toon_k2.y) + skin * 0.12;
        float lit = smoothstep(toon_edge - fw, toon_edge + fw, nl), hi = smoothstep(u.toon_k2.z - fw, u.toon_k2.z + fw, nl);
        if (face) lit = 1.0 - (1.0 - lit) * u.toon_k2.x;
        vec3 sh = b * mix(vec3(1.0), b, u.toon_k.x) * 0.85 * vec3(0.95, 0.93, 1.0);
        sh = mix(sh, b, skin * 0.35);
        vec3 tc = vtint.rgb; float tmx = max(max(tc.r, tc.g), tc.b);
        vec3 tn = tmx > 0.02 ? tc / tmx : vec3(1.0);
        float a8 = floor(vtint.a * 255.0 + 0.5), phase = mod(a8, 2.0), ai = a8 / 255.0;
        float ph = clamp(u.toon_k.y * phase + u.toon_k.z * ai, 0.0, 1.0);
        vec3 tw = mix(tn, tn * vec3(1.0, 0.68, 0.32), u.toon_k3.x);
        sh = mix(sh, sh * mix(vec3(1.0), tw, 0.6) + tw * ph * 0.06, ph);
        vec3 li = mix(b, b * tw * 1.12, ph * 0.55 * (1.0 - 0.8 * sat));
        vec3 hl = mix(b * 0.3 * (1.0 - 0.4 * sat), tn * 0.3, ph) * u.toon_k2.w;
        float tpr = floor(vtp.x * 255.0 + 0.5), tpf = floor(vtp.y * 255.0 + 0.5);
        float rimk = 1.0, glowk = 1.0;
        if (toon_mode == 2) {
            float uu = clamp(0.5 + 0.5 * nb, 0.0, 1.0);
            float tpm = floor(vtp.z * 255.0 + 0.5);
            if (tpr > 0.5) { vec3 rp = texture(ramp0, vec2(uu, (tpr + 0.5) / 256.0)).rgb; col.rgb = tpm > 2.5 ? b - rp : tpm > 1.5 ? b * rp * 2.0 : b + rp; }
            else col.rgb = mix(b, b * (0.55 + 0.4 * b) * (1.0 - 0.15 * step(uu, 0.125)), step(uu, 0.3125));
            col.rgb += vext.rgb * (0.35 + 0.65 * b);
            float ms = floor(tpf / 4.0);
            if (ms > 0.5 && dot(vn.xyz, vn.xyz) > 0.01) {
                int mi = int(ms) - 1; vec3 N = normalize(vn.xyz);
                vec2 o = vec2(float(mi % 4) * 256.0, float(mi / 4) * 128.0);
                vec4 nq = u.metal_nf[mi / 2]; vec2 nf = (mi % 2) == 0 ? nq.xy : nq.zw;
                vec2 su = clamp(vec2(0.5 + 0.5 * N.x, 0.5 - 0.5 * N.y) * 128.0, 0.5, 127.5);
                vec2 mu = clamp(fract(vuv) * 128.0, 0.5, 127.5);
                float dk = 1.0 - clamp((length(vpo.xyz) - nf.x) / max(nf.y - nf.x, 1.0), 0.0, 1.0);
                col.rgb += texture(metal0, (o + su) / 1024.0).rgb * texture(metal0, (o + vec2(128.0, 0.0) + mu) / 1024.0).r * dk;
            }
            rimk = 0.0; glowk = 0.0;
        } else if (tpr > 0.5) {
            vec3 rp = texture(ramp0, vec2(clamp(0.5 + 0.5 * nl, 0.0, 1.0), (tpr + 0.5) / 256.0)).rgb;
            vec3 tb = floor(vtp.z * 255.0 + 0.5) > 1.5 ? b * rp * 2.0 : b + rp;
            if ((toon_tpx & 1) == 0) tb = mix(tb, tb * tw * 1.12, ph * 0.55 * (1.0 - 0.8 * sat));
            bool nolight = mod(floor(tpf / 2.0), 2.0) > 0.5;
            vec3 ml = (toon_tpx & 4) != 0 ? vec3(1.0) : mix(u.toon_k4.rgb, u.toon_k3.yzw, lit);
            vec3 ex = (toon_tpx & 2) != 0 ? vec3(0.0) : vext.rgb * mix(vec3(1.0), b * 2.0, vext.a);
            col.rgb = nolight ? tb : tb * ml + hl * hi * u.toon_k4.w * u.toon_k3.yzw * toon_tphl + ex;
            rimk = (mod(tpf, 2.0) > 0.5 || (toon_tpx & 8) != 0) ? 0.0 : 1.0;
            if ((toon_tpx & 8) != 0) glowk = 0.0;
        } else {
            col.rgb = mix(sh * u.toon_k4.rgb, li * u.toon_k3.yzw, lit) + hl * hi * u.toon_k4.w * u.toon_k3.yzw + vext.rgb * mix(vec3(1.0), b * 2.0, vext.a);
        }
        col.rgb += b * u.toon_bolt.rgb * mix(0.45, 1.0, lit);
        float rim = smoothstep(0.72, 0.9, 1.0 - clamp(fc, 0.0, 1.0)) * rimk;
        col.rgb += rim * (0.12 * lit + 0.18 * ph) * mix(vec3(1.0, 0.97, 0.92), tn, clamp(ph * 1.5, 0.0, 1.0));
        col.rgb += tn * ai * u.toon_k.z * 0.12 * glowk;
        if (vwat.z > 0.0 && u.wet_k.x > 0.5) {
            float w = vwat.z; vec3 dk = col.rgb * mix(vec3(1.0), col.rgb * 1.6, 0.35);
            col.rgb = mix(col.rgb, dk * 0.82, 0.55 * w);
            col.rgb += vec3(0.72, 0.8, 0.9) * pow(1.0 - clamp(fc, 0.0, 1.0), 4.0) * 0.32 * w;
            if (dot(vn.xyz, vn.xyz) > 0.01) {
                vec3 N = normalize(vn.xyz), V = normalize(-vpo.xyz), H = normalize(normalize(vl.xyz) + V);
                float sp = smoothstep(0.86, 0.93, pow(max(dot(N, H), 0.0), 40.0));
                col.rgb += vec3(0.95, 0.97, 1.0) * sp * 0.45 * w * (0.4 + 0.6 * lit);
            }
            float rv = smoothstep(0.74, 0.92, wnz(vec2(vpo.x * 2.2, vpo.y * 0.45 + u.wet_k.y * 2.5))) * smoothstep(0.3, 0.8, wnz(vpo.xy * 0.7 + 9.0));
            col.rgb += vec3(0.85, 0.9, 1.0) * rv * 0.3 * w * u.wet_k.z;
        } else if (vwat.z > 0.0) {
            col.rgb *= 1.0 - u.water_w.x * vwat.z;
            col.rgb += vec3(0.85, 0.92, 1.0) * max(hi, rim) * u.water_w.y * vwat.z;
        }
    } else if (vtoon.x < -2.0 && vwat.z > 0.0 && u.wet_k.x > 0.5) {
        float w = vwat.z; float wl = dot(col.rgb, vec3(0.3, 0.59, 0.11)); vec3 dk = max(mix(vec3(wl), col.rgb, 1.3), 0.0) * 0.6;
        vec3 fn = cross(dFdx(vpo.xyz), dFdy(vpo.xyz)); float fl = dot(fn, fn);
        fn = fl > 1e-20 ? fn * inversesqrt(fl) : vec3(0.0, 0.0, 1.0); if (dot(fn, vpo.xyz) > 0.0) fn = -fn;
        float fc = dot(fn, normalize(-vpo.xyz + vec3(0.0, 0.0, 1e-6)));
        col.rgb = mix(col.rgb, dk, 0.8 * w);
        col.rgb += vec3(0.72, 0.8, 0.9) * pow(1.0 - clamp(fc, 0.0, 1.0), 4.0) * 0.24 * w;
        float rv = smoothstep(0.74, 0.92, wnz(vec2(vpo.x * 2.2, vpo.y * 0.45 + u.wet_k.y * 2.5))) * smoothstep(0.3, 0.8, wnz(vpo.xy * 0.7 + 9.0));
        col.rgb += vec3(0.85, 0.9, 1.0) * rv * 0.3 * w * u.wet_k.z;
    }

    if (vwat.x > -9000.0) {
        float sub = smoothstep(-u.water_w.z, u.water_w.z, vwat.x);
        col.rgb = mix(col.rgb, col.rgb * u.water_c.rgb, max(vwat.y, sub * u.water_c.w));
    }
    if (u.chg_k.x > 0.0) {
        if (vpo.w > 0.2) col.rgb *= 1.0 + 0.08 * u.chg_k.x;
        else if (toon_mode != 0 && vtoon.x > -2.0) col.rgb *= 1.0 + 0.12 * u.chg_k.x;
    }

    col.rgb = clamp(col.rgb, 0.0, 1.0);
    if (at_on == 1) {
        int a = int(col.a * 255.0 + 0.5) & at_msk; int rf = at_ref & at_msk; bool p;
        if (at_fn == 0) p = false; else if (at_fn == 1) p = true; else if (at_fn == 2) p = (a == rf);
        else if (at_fn == 3) p = (a != rf); else if (at_fn == 4) p = (a < rf); else if (at_fn == 5) p = (a <= rf);
        else if (at_fn == 6) p = (a > rf); else p = (a >= rf);
        if (!p) discard;
    }
    if (mezcla_prog == 1) {
        vec3 d = texelFetch(dst0, ivec2(gl_FragCoord.xy), 0).rgb;
        col.rgb = abs(col.rgb - d);
    }
    if (bl_on == 1) {
        vec4 d = texelFetch(dst0, ivec2(gl_FragCoord.xy), 0);
        vec3 A = bl_fac(bl_a, true, col.rgb, d.rgb, col.a, d.a, u.bl_fa.rgb);
        vec3 B = bl_fac(bl_b, false, col.rgb, d.rgb, col.a, d.a, u.bl_fb.rgb);
        vec3 r;
        if (bl_eq == 1) r = col.rgb * A - d.rgb * B;
        else if (bl_eq == 2) r = d.rgb * B - col.rgb * A;
        else if (bl_eq == 3) r = min(col.rgb, d.rgb);
        else if (bl_eq == 4) r = max(col.rgb, d.rgb);
        else if (bl_eq == 5) r = abs(col.rgb - d.rgb);
        else r = col.rgb * A + d.rgb * B;
        col.rgb = clamp(r, 0.0, 1.0);
    }
    if (pm_on == 1) {
        uint m = uint(pm_rgb);
        uvec3 mm = uvec3(m & 255u, (m >> 8) & 255u, (m >> 16) & 255u);
        uvec3 s = uvec3(col.rgb * 255.0 + 0.5);
        uvec3 d = uvec3(texelFetch(dst0, ivec2(gl_FragCoord.xy), 0).rgb * 255.0 + 0.5);
        col.rgb = vec3((s & ~mm) | (d & mm)) / 255.0;
    }
    float oa = col.a;
    if (alfa_doble == 1) oa = min(col.a * 2.0, 1.0);
    salida_mezcla = vec4(oa);
    if (st_on == 1) oa = st_ref;
    salida = vec4(col.rgb, oa);
}
""")

# ---- Light GE Fragment Shader ----
add("VKSPV_GLR_LITE_FS", "frag", """
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in vec4 vcol;
layout(location=6) in vec4 vwat;
layout(location=9) in vec4 vpo;

layout(set=0, binding=0, std140) uniform Ubo {
    vec4 toon_px;
    vec4 fx_lp[4];
    vec4 fx_lc[4];
    vec4 ki_a;
    vec4 ki_q[6];
    vec4 f0; // ki_cut, st_ref, lt_soft, lt_pkx
    vec4 f1; // lt_pky, pad...
    ivec4 i0; // usar_tex, tf_modo, tf_alfa, tf_dbl
    ivec4 i1; // at_on, at_fn, at_ref, at_msk
    ivec4 i2; // st_on, alfa_doble, lt_clut, lt_fmt
    ivec4 i3; // lt_desp, lt_masc, lt_bl, pad
} u;

layout(set=0, binding=1) uniform sampler2D tex0;
layout(set=0, binding=2) uniform sampler2D texm[7];
layout(set=0, binding=3) uniform sampler2D pal0;

layout(location=0, index=0) out vec4 salida;
layout(location=0, index=1) out vec4 salida_mezcla;

const vec2 LSOFT[12] = vec2[12](
    vec2(-0.326,-0.406), vec2(-0.840,-0.074), vec2(-0.696,0.457), vec2(-0.203,0.621),
    vec2(0.962,-0.195), vec2(0.473,-0.480), vec2(0.519,0.767), vec2(0.185,-0.893),
    vec2(0.507,0.064), vec2(0.896,0.412), vec2(-0.322,-0.933), vec2(-0.792,-0.598));

vec4 tex_m(vec2 q) {
    int s = int(vwat.w + 0.5);
    if (s <= 0) return texture(tex0, q);
    vec2 gx = dFdx(q), gy = dFdy(q);
    if (s == 1) return textureGrad(texm[0], q, gx, gy);
    if (s == 2) return textureGrad(texm[1], q, gx, gy);
    if (s == 3) return textureGrad(texm[2], q, gx, gy);
    if (s == 4) return textureGrad(texm[3], q, gx, gy);
    if (s == 5) return textureGrad(texm[4], q, gx, gy);
    if (s == 6) return textureGrad(texm[5], q, gx, gy);
    return textureGrad(texm[6], q, gx, gy);
}

uint lt_pack(vec4 c) {
    int lt_fmt = u.i2.w;
    uint r = uint(c.r * 255.0 + 0.5), g = uint(c.g * 255.0 + 0.5), b = uint(c.b * 255.0 + 0.5), a = uint(c.a * 255.0 + 0.5);
    if (lt_fmt == 3) return r | (g << 8) | (b << 16) | (a << 24);
    if (lt_fmt == 0) return (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
    if (lt_fmt == 1) return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | ((a >= 128u) ? 32768u : 0u);
    return (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | ((a >> 4) << 12);
}

float lt_bit(ivec2 p, ivec2 tam) {
    uint w = lt_pack(texelFetch(tex0, clamp(p, ivec2(0), tam - 1), 0));
    return ((w >> uint(u.i3.x)) & uint(u.i3.y)) != 0u ? 1.0 : 0.0;
}

float lt_bitbl(vec2 q, ivec2 tam) {
    vec2 f = q - 0.5; ivec2 i = ivec2(floor(f)); vec2 t = f - floor(f);
    return mix(mix(lt_bit(i, tam), lt_bit(i + ivec2(1, 0), tam), t.x),
               mix(lt_bit(i + ivec2(0, 1), tam), lt_bit(i + ivec2(1, 1), tam), t.x), t.y);
}

void main() {
    float ki_cut = u.f0.x, st_ref = u.f0.y, lt_soft = u.f0.z, lt_pkx = u.f0.w, lt_pky = u.f1.x;
    int usar_tex = u.i0.x, tf_modo = u.i0.y, tf_alfa = u.i0.z, tf_dbl = u.i0.w;
    int at_on = u.i1.x, at_fn = u.i1.y, at_ref = u.i1.z, at_msk = u.i1.w;
    int st_on = u.i2.x, alfa_doble = u.i2.y, lt_clut = u.i2.z;
    int lt_desp = u.i3.x, lt_masc = u.i3.y, lt_bl = u.i3.z;

    vec4 col = vcol;
    if (usar_tex != 0) {
        vec4 tc;
        if (lt_clut == 1 && lt_soft < 0.0)
            tc = mix(texelFetch(pal0, ivec2(0, 0), 0), texelFetch(pal0, ivec2(lt_masc & 255, 0), 0), texture(tex0, vuv * vec2(lt_pkx, lt_pky)).r);
        else if (lt_clut == 1 && lt_soft > 0.0) {
            ivec2 tam = textureSize(tex0, 0); vec2 q = vuv * vec2(tam); float s;
            if (lt_bl == 1) { s = lt_bitbl(q, tam); for (int i = 0; i < 12; i++) s += lt_bitbl(q + LSOFT[i] * lt_soft, tam); }
            else { s = lt_bit(ivec2(q), tam); for (int i = 0; i < 12; i++) s += lt_bit(ivec2(q + LSOFT[i] * lt_soft), tam); }
            tc = mix(texelFetch(pal0, ivec2(0, 0), 0), texelFetch(pal0, ivec2(lt_masc & 255, 0), 0), s / 13.0);
        } else if (lt_clut == 1) {
            ivec2 tam = textureSize(tex0, 0);
            uint w = lt_pack(texelFetch(tex0, clamp(ivec2(vuv * vec2(tam)), ivec2(0), tam - 1), 0));
            tc = texelFetch(pal0, ivec2(int(((w >> uint(lt_desp)) & uint(lt_masc)) & 255u), 0), 0);
        } else tc = tex_m(vuv);
        if (tf_modo == 0) { col.rgb = vcol.rgb * tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
        else if (tf_modo == 3) { col.rgb = tc.rgb; col.a = (tf_alfa == 1) ? tc.a : vcol.a; }
        else if (tf_modo == 4) { col.rgb = vcol.rgb + tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
        else { col.rgb = mix(vcol.rgb, tc.rgb, tc.a); col.a = vcol.a; }
        if (tf_dbl == 1) col.rgb *= 2.0;
    }

    if (vpo.w > 0.5 && u.toon_px.z > 0.5) {
        vec3 qx = dFdx(vpo.xyz), qy = dFdy(vpo.xyz);
        float pp = dot(vpo.xyz, vpo.xyz);
        vec4 den = max(u.ki_q[0] + u.ki_q[1] * vpo.x + u.ki_q[2] * vpo.y + u.ki_q[3] * vpo.z + pp, u.ki_q[4]);
        float kb = dot(u.ki_q[5], 1.0 / den);
        if (kb >= ki_cut) {
            vec3 fn = cross(qx, qy); float fl = dot(fn, fn);
            fn = fl > 1e-20 ? fn * inversesqrt(fl) : vec3(0.0);
            if (dot(fn, vpo.xyz) > 0.0) fn = -fn;
            vec3 kl = vec3(0.0);
            vec4 r2q = den - u.ki_q[4];
            if (all(greaterThanEqual(r2q, 1e-4 * (u.ki_q[0] + pp)))) {
                vec4 fd = -0.5 * (u.ki_q[1] * fn.x + u.ki_q[2] * fn.y + u.ki_q[3] * fn.z) - dot(fn, vpo.xyz);
                vec4 w = vec4(u.fx_lc[0].w, u.fx_lc[1].w, u.fx_lc[2].w, u.fx_lc[3].w)
                       * (0.35 + 0.65 * clamp(fd * inversesqrt(max(r2q, 1e-12)), 0.0, 1.0)) * u.ki_q[4] / den;
                kl = u.fx_lc[0].rgb * w.x + u.fx_lc[1].rgb * w.y + u.fx_lc[2].rgb * w.z + u.fx_lc[3].rgb * w.w;
            } else {
                for (int i = 0; i < 4; i++) {
                    if (u.ki_a[i] <= 0.0) continue;
                    vec3 d = u.fx_lp[i].xyz - vpo.xyz; float r2 = dot(d, d), rr = u.fx_lp[i].w * u.fx_lp[i].w;
                    float wr = 0.35 + 0.65 * max(dot(fn, d * inversesqrt(max(r2, 1e-12))), 0.0);
                    kl += u.fx_lc[i].rgb * (u.fx_lc[i].w * wr * rr / (rr + r2));
                }
            }
            vec3 kc = col.rgb + min(kl * u.toon_px.w, vec3(1.0)) * (0.35 + 0.65 * col.rgb);
            vec3 ov = max(kc - 0.75, 0.0);
            col.rgb = max(min(kc, vec3(0.75)) + ov / (1.0 + ov * 4.0), col.rgb);
        }
    }

    col.rgb = clamp(col.rgb, 0.0, 1.0);
    if (at_on == 1) {
        int a = int(col.a * 255.0 + 0.5) & at_msk; int rf = at_ref & at_msk; bool p;
        if (at_fn == 0) p = false; else if (at_fn == 1) p = true; else if (at_fn == 2) p = (a == rf);
        else if (at_fn == 3) p = (a != rf); else if (at_fn == 4) p = (a < rf); else if (at_fn == 5) p = (a <= rf);
        else if (at_fn == 6) p = (a > rf); else p = (a >= rf);
        if (!p) discard;
    }
    float oa = col.a;
    if (alfa_doble == 1) oa = min(col.a * 2.0, 1.0);
    salida_mezcla = vec4(oa);
    if (st_on == 1) oa = st_ref;
    salida = vec4(col.rgb, oa);
}
""")

# ---- Light CLUT Fragment Shader ----
add("VKSPV_GLR_LITEC_FS", "frag", """
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in vec4 vcol;

layout(set=0, binding=0, std140) uniform Ubo {
    ivec4 i0; // tf_modo, tf_alfa, tf_dbl, at_on
    ivec4 i1; // at_fn, at_ref, at_msk, st_on
    ivec4 i2; // alfa_doble, rt_fmt, clut_desp, clut_masc
    ivec4 i3; // mezcla_prog, p0, p1, p2
    vec4 f0;  // st_ref
} u;

layout(set=0, binding=1) uniform sampler2D tex0;
layout(set=0, binding=2) uniform sampler2D pal0;
layout(set=0, binding=3) uniform sampler2D dst0;

layout(location=0, index=0) out vec4 salida;
layout(location=0, index=1) out vec4 salida_mezcla;

uint empaquetar(vec4 c) {
    int rt_fmt = u.i2.y;
    uint r = uint(c.r * 255.0 + 0.5), g = uint(c.g * 255.0 + 0.5), b = uint(c.b * 255.0 + 0.5), a = uint(c.a * 255.0 + 0.5);
    if (rt_fmt == 3) return r | (g << 8) | (b << 16) | (a << 24);
    if (rt_fmt == 0) return (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
    if (rt_fmt == 1) return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | ((a >= 128u) ? 32768u : 0u);
    return (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | ((a >> 4) << 12);
}

void main() {
    int tf_modo = u.i0.x, tf_alfa = u.i0.y, tf_dbl = u.i0.z, at_on = u.i0.w;
    int at_fn = u.i1.x, at_ref = u.i1.y, at_msk = u.i1.z, st_on = u.i1.w;
    int alfa_doble = u.i2.x, clut_desp = u.i2.z, clut_masc = u.i2.w;
    int mezcla_prog = u.i3.x;
    float st_ref = u.f0.x;

    vec4 col = vcol;
    ivec2 tam = textureSize(tex0, 0); vec2 q = vuv * vec2(tam);
    uint w = empaquetar(texelFetch(tex0, clamp(ivec2(q), ivec2(0), tam - 1), 0));
    vec4 tc = texelFetch(pal0, ivec2(int(((w >> uint(clut_desp)) & uint(clut_masc)) & 255u), 0), 0);
    if (tf_modo == 0) { col.rgb = vcol.rgb * tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
    else if (tf_modo == 3) { col.rgb = tc.rgb; col.a = (tf_alfa == 1) ? tc.a : vcol.a; }
    else if (tf_modo == 4) { col.rgb = vcol.rgb + tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
    else { col.rgb = mix(vcol.rgb, tc.rgb, tc.a); col.a = vcol.a; }
    if (tf_dbl == 1) col.rgb *= 2.0;
    col.rgb = clamp(col.rgb, 0.0, 1.0);
    if (at_on == 1) {
        int a = int(col.a * 255.0 + 0.5) & at_msk; int rf = at_ref & at_msk; bool p;
        if (at_fn == 0) p = false; else if (at_fn == 1) p = true; else if (at_fn == 2) p = (a == rf);
        else if (at_fn == 3) p = (a != rf); else if (at_fn == 4) p = (a < rf); else if (at_fn == 5) p = (a <= rf);
        else if (at_fn == 6) p = (a > rf); else p = (a >= rf);
        if (!p) discard;
    }
    if (mezcla_prog == 1) {
        vec3 d = texelFetch(dst0, ivec2(gl_FragCoord.xy), 0).rgb;
        col.rgb = abs(col.rgb - d);
    }
    float oa = col.a;
    if (alfa_doble == 1) oa = min(col.a * 2.0, 1.0);
    salida_mezcla = vec4(oa);
    if (st_on == 1) oa = st_ref;
    salida = vec4(col.rgb, oa);
}
""")

# ---- Specialized FP16 GE Fragment Shaders (single-source, 1-3 samplers, Early-Z/LRZ friendly) ----
_VK_FAST_UBO = """
layout(set=0, binding=0, std140) uniform Ubo {
    ivec4 i0; // usar_tex, tf_modo, tf_alfa, tf_dbl
    ivec4 i1; // at_fn, at_ref, at_msk, st_on
    ivec4 i2; // alfa_doble, at_on, p0, p1
    vec4 f0;  // st_ref
} u;
"""

_VK_TF_BODY = """
    mediump vec4 col = vcol;
    int usar_tex = u.i0.x, tf_modo = u.i0.y, tf_alfa = u.i0.z, tf_dbl = u.i0.w;
    if (usar_tex != 0) {
        mediump vec4 tc = texture(tex0, vuv);
        if (tf_modo == 0) { col.rgb = vcol.rgb * tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
        else if (tf_modo == 3) { col.rgb = tc.rgb; col.a = (tf_alfa == 1) ? tc.a : vcol.a; }
        else if (tf_modo == 4) { col.rgb = vcol.rgb + tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
        else { col.rgb = mix(vcol.rgb, tc.rgb, tc.a); col.a = vcol.a; }
        if (tf_dbl == 1) col.rgb *= 2.0;
    }
"""

_VK_AT_CHECK = """
    int at_fn = u.i1.x, at_ref = u.i1.y, at_msk = u.i1.z;
    int a = int(col.a * 255.0 + 0.5) & at_msk; int rf = at_ref & at_msk; bool p;
    if (at_fn == 0) p = false; else if (at_fn == 1) p = true; else if (at_fn == 2) p = (a == rf);
    else if (at_fn == 3) p = (a != rf); else if (at_fn == 4) p = (a < rf); else if (at_fn == 5) p = (a <= rf);
    else if (at_fn == 6) p = (a > rf); else p = (a >= rf);
"""

add("VKSPV_GLR_FS_FAST0", "frag", f"""
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in mediump vec4 vcol;
{_VK_FAST_UBO}
layout(set=0, binding=1) uniform mediump sampler2D tex0;
layout(location=0) out mediump vec4 salida;
void main() {{
{_VK_TF_BODY}
    col.rgb = clamp(col.rgb, 0.0, 1.0);
    mediump float oa = (u.i2.x == 1) ? min(col.a * 2.0, 1.0) : col.a;
    salida = vec4(col.rgb, (u.i1.w == 1) ? u.f0.x : oa);
}}
""")

add("VKSPV_GLR_FS_FAST_NOOP", "frag", f"""
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in mediump vec4 vcol;
{_VK_FAST_UBO}
layout(set=0, binding=1) uniform mediump sampler2D tex0;
layout(location=0) out mediump vec4 salida;
void main() {{
{_VK_TF_BODY}
    col.rgb = clamp(col.rgb, 0.0, 1.0);
{_VK_AT_CHECK}
    mediump float oa = (u.i2.x == 1) ? min(col.a * 2.0, 1.0) : col.a;
    if (!p) {{ col.rgb = vec3(0.0); oa = 0.0; }}
    salida = vec4(col.rgb, (u.i1.w == 1) ? u.f0.x : oa);
}}
""")

add("VKSPV_GLR_FS_FAST_AT", "frag", f"""
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in mediump vec4 vcol;
{_VK_FAST_UBO}
layout(set=0, binding=1) uniform mediump sampler2D tex0;
layout(location=0) out mediump vec4 salida;
void main() {{
{_VK_TF_BODY}
    col.rgb = clamp(col.rgb, 0.0, 1.0);
{_VK_AT_CHECK}
    if (!p) discard;
    mediump float oa = (u.i2.x == 1) ? min(col.a * 2.0, 1.0) : col.a;
    salida = vec4(col.rgb, (u.i1.w == 1) ? u.f0.x : oa);
}}
""")

add("VKSPV_GLR_FS_FAST_MT", "frag", f"""
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in mediump vec4 vcol;
layout(location=2) in mediump float vslot;
{_VK_FAST_UBO}
layout(set=0, binding=1) uniform mediump sampler2D tex0;
layout(set=0, binding=2) uniform mediump sampler2D texm[7];
layout(location=0) out mediump vec4 salida;

mediump vec4 tex_m(vec2 q) {{
    int s = int(vslot + 0.5);
    if (s <= 0) return texture(tex0, q);
    vec2 gx = dFdx(q), gy = dFdy(q);
    if (s == 1) return textureGrad(texm[0], q, gx, gy);
    if (s == 2) return textureGrad(texm[1], q, gx, gy);
    if (s == 3) return textureGrad(texm[2], q, gx, gy);
    if (s == 4) return textureGrad(texm[3], q, gx, gy);
    if (s == 5) return textureGrad(texm[4], q, gx, gy);
    if (s == 6) return textureGrad(texm[5], q, gx, gy);
    return textureGrad(texm[6], q, gx, gy);
}}

void main() {{
    mediump vec4 col = vcol;
    int usar_tex = u.i0.x, tf_modo = u.i0.y, tf_alfa = u.i0.z, tf_dbl = u.i0.w;
    if (usar_tex != 0) {{
        mediump vec4 tc = tex_m(vuv);
        if (tf_modo == 0) {{ col.rgb = vcol.rgb * tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }}
        else if (tf_modo == 3) {{ col.rgb = tc.rgb; col.a = (tf_alfa == 1) ? tc.a : vcol.a; }}
        else if (tf_modo == 4) {{ col.rgb = vcol.rgb + tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }}
        else {{ col.rgb = mix(vcol.rgb, tc.rgb, tc.a); col.a = vcol.a; }}
        if (tf_dbl == 1) col.rgb *= 2.0;
    }}
    col.rgb = clamp(col.rgb, 0.0, 1.0);
    if (u.i2.y == 1) {{
{_VK_AT_CHECK}
        if (!p) discard;
    }}
    mediump float oa = (u.i2.x == 1) ? min(col.a * 2.0, 1.0) : col.a;
    salida = vec4(col.rgb, (u.i1.w == 1) ? u.f0.x : oa);
}}
""")

_VK_KI_UBO = """
layout(set=0, binding=0, std140) uniform Ubo {
    vec4 toon_px;
    vec4 fx_lp[4];
    vec4 fx_lc[4];
    vec4 ki_a;
    vec4 ki_q[6];
    vec4 f0;  // ki_cut, st_ref
    ivec4 i0; // usar_tex, tf_modo, tf_alfa, tf_dbl
    ivec4 i1; // at_fn, at_ref, at_msk, st_on
    ivec4 i2; // alfa_doble, p0, p1, p2
} u;
"""

_VK_KI_BODY = """
    if (vpo.w > 0.5 && u.toon_px.z > 0.5) {
        vec3 qx = dFdx(vpo.xyz), qy = dFdy(vpo.xyz);
        float pp = dot(vpo.xyz, vpo.xyz);
        vec4 den = max(u.ki_q[0] + u.ki_q[1] * vpo.x + u.ki_q[2] * vpo.y + u.ki_q[3] * vpo.z + pp, u.ki_q[4]);
        float kb = dot(u.ki_q[5], 1.0 / den);
        if (kb >= u.f0.x) {
            vec3 fn = cross(qx, qy); float fl = dot(fn, fn);
            fn = fl > 1e-20 ? fn * inversesqrt(fl) : vec3(0.0);
            if (dot(fn, vpo.xyz) > 0.0) fn = -fn;
            mediump vec3 kl = vec3(0.0);
            vec4 r2q = den - u.ki_q[4];
            if (all(greaterThanEqual(r2q, 1e-4 * (u.ki_q[0] + pp)))) {
                vec4 fd = -0.5 * (u.ki_q[1] * fn.x + u.ki_q[2] * fn.y + u.ki_q[3] * fn.z) - dot(fn, vpo.xyz);
                mediump vec4 w = vec4(u.fx_lc[0].w, u.fx_lc[1].w, u.fx_lc[2].w, u.fx_lc[3].w)
                               * (0.35 + 0.65 * clamp(fd * inversesqrt(max(r2q, 1e-12)), 0.0, 1.0)) * u.ki_q[4] / den;
                kl = u.fx_lc[0].rgb * w.x + u.fx_lc[1].rgb * w.y + u.fx_lc[2].rgb * w.z + u.fx_lc[3].rgb * w.w;
            } else {
                for (int i = 0; i < 4; i++) {
                    if (u.ki_a[i] <= 0.0) continue;
                    vec3 d = u.fx_lp[i].xyz - vpo.xyz; float r2 = dot(d, d), rr = u.fx_lp[i].w * u.fx_lp[i].w;
                    float wr = 0.35 + 0.65 * max(dot(fn, d * inversesqrt(max(r2, 1e-12))), 0.0);
                    kl += u.fx_lc[i].rgb * (u.fx_lc[i].w * wr * rr / (rr + r2));
                }
            }
            mediump float kgn = u.toon_px.w;
            mediump vec3 kc = col.rgb + min(kl * kgn, vec3(1.0)) * (0.35 + 0.65 * col.rgb);
            mediump vec3 ov = max(kc - 0.75, 0.0);
            col.rgb = max(min(kc, vec3(0.75)) + ov / (1.0 + ov * 4.0), col.rgb);
        }
    }
"""

add("VKSPV_GLR_FS_KI0", "frag", f"""
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in mediump vec4 vcol;
layout(location=2) in vec4 vpo;
{_VK_KI_UBO}
layout(set=0, binding=1) uniform mediump sampler2D tex0;
layout(location=0) out mediump vec4 salida;
void main() {{
{_VK_TF_BODY}
{_VK_KI_BODY}
    col.rgb = clamp(col.rgb, 0.0, 1.0);
    mediump float oa = (u.i2.x == 1) ? min(col.a * 2.0, 1.0) : col.a;
    salida = vec4(col.rgb, (u.i1.w == 1) ? u.f0.y : oa);
}}
""")

add("VKSPV_GLR_FS_KI_AT", "frag", f"""
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in mediump vec4 vcol;
layout(location=2) in vec4 vpo;
{_VK_KI_UBO}
layout(set=0, binding=1) uniform mediump sampler2D tex0;
layout(location=0) out mediump vec4 salida;
void main() {{
{_VK_TF_BODY}
{_VK_KI_BODY}
    col.rgb = clamp(col.rgb, 0.0, 1.0);
{_VK_AT_CHECK}
    if (!p) discard;
    mediump float oa = (u.i2.x == 1) ? min(col.a * 2.0, 1.0) : col.a;
    salida = vec4(col.rgb, (u.i1.w == 1) ? u.f0.y : oa);
}}
""")

_VK_CEL_HEAD = """
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in vec4 vcol;
layout(location=2) in vec2 vtoon;
layout(location=3) in vec4 vtint;
layout(location=4) in vec4 vext;
layout(location=5) in vec4 vtp;
layout(location=6) in vec4 vwat;
layout(location=7) in vec4 vn;
layout(location=8) in vec4 vl;
layout(location=9) in vec4 vpo;

layout(set=0, binding=0, std140) uniform Ubo {
    vec4 toon_px;
    mediump vec4 water_c;
    mediump vec4 water_w;
    vec4 wet_k;
    mediump vec4 chg_k;
    mediump vec4 toon_k;
    mediump vec4 toon_k2;
    mediump vec4 toon_k3;
    mediump vec4 toon_k4;
    mediump vec4 toon_bolt;
    vec4 metal_nf[16];
    vec4 f0;  // toon_edge, toon_tphl, st_ref, pad
    ivec4 i0; // toon_mode, toon_tpx, usar_tex, tf_modo
    ivec4 i1; // tf_alfa, tf_dbl, at_on, at_fn
    ivec4 i2; // at_ref, at_msk, st_on, alfa_doble
} u;

layout(set=0, binding=1) uniform mediump sampler2D tex0;
layout(set=0, binding=2) uniform mediump sampler2D ramp0;
layout(set=0, binding=3) uniform mediump sampler2D metal0;

float wnz(vec2 q) {
    vec2 i = floor(q), f = fract(q);
    f = f * f * (3.0 - 2.0 * f);
    vec4 h = fract(sin(vec4(dot(i, vec2(127.1, 311.7)), dot(i + vec2(1.0, 0.0), vec2(127.1, 311.7)),
                            dot(i + vec2(0.0, 1.0), vec2(127.1, 311.7)), dot(i + vec2(1.0, 1.0), vec2(127.1, 311.7)))) * 43758.5453);
    return mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y);
}
"""

_VK_CEL_BODY = """
    float toon_edge = u.f0.x; mediump float toon_tphl = u.f0.y, st_ref = u.f0.z;
    int toon_mode = u.i0.x, toon_tpx = u.i0.y, usar_tex = u.i0.z, tf_modo = u.i0.w;
    int tf_alfa = u.i1.x, tf_dbl = u.i1.y, st_on = u.i2.z, alfa_doble = u.i2.w;

    mediump vec4 col = vcol; mediump vec4 ve = vext;
    if (usar_tex != 0) {
        mediump vec4 tc = texture(tex0, vuv);
        if (tf_modo == 0) { col.rgb = col.rgb * tc.rgb; col.a = (tf_alfa == 1) ? col.a * tc.a : col.a; }
        else if (tf_modo == 3) { col.rgb = tc.rgb; col.a = (tf_alfa == 1) ? tc.a : col.a; }
        else if (tf_modo == 4) { col.rgb = col.rgb + tc.rgb; col.a = (tf_alfa == 1) ? col.a * tc.a : col.a; }
        else { col.rgb = mix(col.rgb, tc.rgb, tc.a); }
        if (tf_dbl == 1) col.rgb *= 2.0;
    }
    if (vtoon.x < -2.0 && vtoon.y > 0.5) col.rgb += col.rgb * (vec3(0.85, 0.93, 1.0) * u.toon_bolt.w + ve.rgb * 1.5);
    if (vtoon.x < -2.0 && ve.a > 0.0) {
        mediump float kl = dot(col.rgb, vec3(0.3, 0.59, 0.11));
        col.rgb = mix(col.rgb, vec3(min(1.0, kl * 1.5 + col.r * 0.25), kl * 0.35, kl * 0.28), ve.a * 0.8);
    }
    if (toon_mode > 0 && vtoon.x > -2.0) {
        mediump vec3 b = col.rgb;
        mediump float mx = max(max(b.r, b.g), b.b), sat = mx > 0.001 ? (mx - min(min(b.r, b.g), b.b)) / mx : 0.0;
        mediump float skin = (b.r > 0.45 && b.r >= b.g && b.g >= b.b && b.r - b.b > 0.08 && b.r - b.b < 0.55 && sat < 0.6) ? u.toon_k.w : 0.0;
        bool face = vtoon.y > 2.0; float fc = face ? vtoon.y - 4.0 : vtoon.y;
        float nl = vtoon.x, nb = vtoon.x;
        if (u.toon_px.x > 0.5 && dot(vn.xyz, vn.xyz) > 0.01) {
            vec3 N = normalize(vn.xyz), V = normalize(-vpo.xyz), L = normalize(vl.xyz + u.toon_px.y * V);
            nl = dot(N, L); fc = dot(N, V); nb = dot(N, normalize(vl.xyz));
        }
        mediump float fw = max(fwidth(nl), float(u.toon_k2.y)) + skin * 0.12;
        mediump float lit = smoothstep(toon_edge - fw, toon_edge + fw, nl), hi = smoothstep(float(u.toon_k2.z) - fw, float(u.toon_k2.z) + fw, nl);
        if (face) lit = 1.0 - (1.0 - lit) * u.toon_k2.x;
        mediump vec3 sh = b * mix(vec3(1.0), b, u.toon_k.x) * 0.85 * vec3(0.95, 0.93, 1.0);
        sh = mix(sh, b, skin * 0.35);
        mediump vec3 tc = vtint.rgb; mediump float tmx = max(max(tc.r, tc.g), tc.b);
        mediump vec3 tn = tmx > 0.02 ? tc / tmx : vec3(1.0);
        mediump float a8 = floor(vtint.a * 255.0 + 0.5), phase = mod(a8, 2.0), ai = a8 / 255.0;
        mediump float ph = clamp(u.toon_k.y * phase + u.toon_k.z * ai, 0.0, 1.0);
        mediump vec3 tw = mix(tn, tn * vec3(1.0, 0.68, 0.32), u.toon_k3.x);
        sh = mix(sh, sh * mix(vec3(1.0), tw, 0.6) + tw * ph * 0.06, ph);
        mediump vec3 li = mix(b, b * tw * 1.12, ph * 0.55 * (1.0 - 0.8 * sat));
        mediump vec3 hl = mix(b * 0.3 * (1.0 - 0.4 * sat), tn * 0.3, ph) * u.toon_k2.w;
        float tpr = floor(vtp.x * 255.0 + 0.5), tpf = floor(vtp.y * 255.0 + 0.5);
        mediump float rimk = 1.0, glowk = 1.0;
        if (toon_mode == 2) {
            float uu = clamp(0.5 + 0.5 * nb, 0.0, 1.0);
            float tpm = floor(vtp.z * 255.0 + 0.5);
            if (tpr > 0.5) { mediump vec3 rp = texture(ramp0, vec2(uu, (tpr + 0.5) / 256.0)).rgb; col.rgb = tpm > 2.5 ? b - rp : tpm > 1.5 ? b * rp * 2.0 : b + rp; }
            else col.rgb = mix(b, b * (0.55 + 0.4 * b) * (1.0 - 0.15 * step(uu, 0.125)), step(uu, 0.3125));
            col.rgb += ve.rgb * (0.35 + 0.65 * b);
            float ms = floor(tpf / 4.0);
            if (ms > 0.5 && dot(vn.xyz, vn.xyz) > 0.01) {
                int mi = int(ms) - 1; vec3 N = normalize(vn.xyz);
                vec2 o = vec2(float(mi % 4) * 256.0, float(mi / 4) * 128.0);
                vec4 nq = u.metal_nf[mi / 2]; vec2 nf = (mi % 2) == 0 ? nq.xy : nq.zw;
                vec2 su = clamp(vec2(0.5 + 0.5 * N.x, 0.5 - 0.5 * N.y) * 128.0, 0.5, 127.5);
                vec2 mu = clamp(fract(vuv) * 128.0, 0.5, 127.5);
                mediump float dk = 1.0 - clamp((length(vpo.xyz) - nf.x) / max(nf.y - nf.x, 1.0), 0.0, 1.0);
                col.rgb += texture(metal0, (o + su) / 1024.0).rgb * texture(metal0, (o + vec2(128.0, 0.0) + mu) / 1024.0).r * dk;
            }
            rimk = 0.0; glowk = 0.0;
        } else if (tpr > 0.5) {
            mediump vec3 rp = texture(ramp0, vec2(clamp(0.5 + 0.5 * nl, 0.0, 1.0), (tpr + 0.5) / 256.0)).rgb;
            mediump vec3 tb = floor(vtp.z * 255.0 + 0.5) > 1.5 ? b * rp * 2.0 : b + rp;
            if ((toon_tpx & 1) == 0) tb = mix(tb, tb * tw * 1.12, ph * 0.55 * (1.0 - 0.8 * sat));
            bool nolight = mod(floor(tpf / 2.0), 2.0) > 0.5;
            mediump vec3 ml = (toon_tpx & 4) != 0 ? vec3(1.0) : mix(u.toon_k4.rgb, u.toon_k3.yzw, lit);
            mediump vec3 ex = (toon_tpx & 2) != 0 ? vec3(0.0) : ve.rgb * mix(vec3(1.0), b * 2.0, ve.a);
            col.rgb = nolight ? tb : tb * ml + hl * hi * u.toon_k4.w * u.toon_k3.yzw * toon_tphl + ex;
            rimk = (mod(tpf, 2.0) > 0.5 || (toon_tpx & 8) != 0) ? 0.0 : 1.0;
            if ((toon_tpx & 8) != 0) glowk = 0.0;
        } else {
            col.rgb = mix(sh * u.toon_k4.rgb, li * u.toon_k3.yzw, lit) + hl * hi * u.toon_k4.w * u.toon_k3.yzw + ve.rgb * mix(vec3(1.0), b * 2.0, ve.a);
        }
        col.rgb += b * u.toon_bolt.rgb * mix(0.45, 1.0, lit);
        mediump float rim = smoothstep(0.72, 0.9, 1.0 - clamp(float(fc), 0.0, 1.0)) * rimk;
        col.rgb += rim * (0.12 * lit + 0.18 * ph) * mix(vec3(1.0, 0.97, 0.92), tn, clamp(ph * 1.5, 0.0, 1.0));
        col.rgb += tn * ai * u.toon_k.z * 0.12 * glowk;
        if (vwat.z > 0.0 && u.wet_k.x > 0.5) {
            mediump float w = vwat.z; mediump vec3 dk = col.rgb * mix(vec3(1.0), col.rgb * 1.6, 0.35);
            col.rgb = mix(col.rgb, dk * 0.82, 0.55 * w);
            col.rgb += vec3(0.72, 0.8, 0.9) * pow(1.0 - clamp(float(fc), 0.0, 1.0), 4.0) * 0.32 * w;
            if (dot(vn.xyz, vn.xyz) > 0.01) {
                vec3 N = normalize(vn.xyz), V = normalize(-vpo.xyz), H = normalize(normalize(vl.xyz) + V);
                mediump float sp = smoothstep(0.86, 0.93, pow(max(dot(N, H), 0.0), 40.0));
                col.rgb += vec3(0.95, 0.97, 1.0) * sp * 0.45 * w * (0.4 + 0.6 * lit);
            }
            mediump float rv = smoothstep(0.74, 0.92, wnz(vec2(vpo.x * 2.2, vpo.y * 0.45 + u.wet_k.y * 2.5))) * smoothstep(0.3, 0.8, wnz(vpo.xy * 0.7 + 9.0));
            col.rgb += vec3(0.85, 0.9, 1.0) * rv * 0.3 * w * u.wet_k.z;
        } else if (vwat.z > 0.0) {
            mediump float wz = vwat.z;
            col.rgb *= 1.0 - u.water_w.x * wz;
            col.rgb += vec3(0.85, 0.92, 1.0) * max(hi, rim) * u.water_w.y * wz;
        }
    } else if (vtoon.x < -2.0 && vwat.z > 0.0 && u.wet_k.x > 0.5) {
        mediump float w = vwat.z; mediump float wl = dot(col.rgb, vec3(0.3, 0.59, 0.11)); mediump vec3 dk = max(mix(vec3(wl), col.rgb, 1.3), 0.0) * 0.6;
        vec3 fn = cross(dFdx(vpo.xyz), dFdy(vpo.xyz)); float fl = dot(fn, fn);
        fn = fl > 1e-20 ? fn * inversesqrt(fl) : vec3(0.0, 0.0, 1.0); if (dot(fn, vpo.xyz) > 0.0) fn = -fn;
        float fc = dot(fn, normalize(-vpo.xyz + vec3(0.0, 0.0, 1e-6)));
        col.rgb = mix(col.rgb, dk, 0.8 * w);
        col.rgb += vec3(0.72, 0.8, 0.9) * pow(1.0 - clamp(fc, 0.0, 1.0), 4.0) * 0.24 * w;
        mediump float rv = smoothstep(0.74, 0.92, wnz(vec2(vpo.x * 2.2, vpo.y * 0.45 + u.wet_k.y * 2.5))) * smoothstep(0.3, 0.8, wnz(vpo.xy * 0.7 + 9.0));
        col.rgb += vec3(0.85, 0.9, 1.0) * rv * 0.3 * w * u.wet_k.z;
    }
    if (vwat.x > -9000.0) {
        mediump float sub = smoothstep(-float(u.water_w.z), float(u.water_w.z), vwat.x);
        mediump float wy = vwat.y;
        col.rgb = mix(col.rgb, col.rgb * u.water_c.rgb, max(wy, sub * u.water_c.w));
    }
    if (u.chg_k.x > 0.0) {
        if (vpo.w > 0.2) col.rgb *= 1.0 + 0.08 * u.chg_k.x;
        else if (toon_mode != 0 && vtoon.x > -2.0) col.rgb *= 1.0 + 0.12 * u.chg_k.x;
    }
    col.rgb = clamp(col.rgb, 0.0, 1.0);
"""

add("VKSPV_GLR_FS_CEL0", "frag", f"""
{_VK_CEL_HEAD}
layout(location=0) out mediump vec4 salida;
void main() {{
{_VK_CEL_BODY}
    mediump float oa = (alfa_doble == 1) ? min(col.a * 2.0, 1.0) : col.a;
    salida = vec4(col.rgb, (st_on == 1) ? st_ref : oa);
}}
""")

add("VKSPV_GLR_FS_CEL_AT", "frag", f"""
{_VK_CEL_HEAD}
layout(location=0, index=0) out mediump vec4 salida;
layout(location=0, index=1) out mediump vec4 salida_mezcla;
void main() {{
{_VK_CEL_BODY}
    if (u.i1.z == 1) {{
        int at_fn = u.i1.w, at_ref = u.i2.x, at_msk = u.i2.y;
        int a = int(col.a * 255.0 + 0.5) & at_msk; int rf = at_ref & at_msk; bool p;
        if (at_fn == 0) p = false; else if (at_fn == 1) p = true; else if (at_fn == 2) p = (a == rf);
        else if (at_fn == 3) p = (a != rf); else if (at_fn == 4) p = (a < rf); else if (at_fn == 5) p = (a <= rf);
        else if (at_fn == 6) p = (a > rf); else p = (a >= rf);
        if (!p) discard;
    }}
    mediump float oa = (alfa_doble == 1) ? min(col.a * 2.0, 1.0) : col.a;
    salida_mezcla = vec4(oa);
    salida = vec4(col.rgb, (st_on == 1) ? st_ref : oa);
}}
""")

add("VKSPV_GLR_FS_LITEC_FAST", "frag", """
#version 450
layout(location=0) in vec2 vuv;
layout(location=1) in mediump vec4 vcol;

layout(set=0, binding=0, std140) uniform Ubo {
    ivec4 i0; // tf_modo, tf_alfa, tf_dbl, at_on
    ivec4 i1; // at_fn, at_ref, at_msk, st_on
    ivec4 i2; // alfa_doble, rt_fmt, clut_desp, clut_masc
    ivec4 i3; // mezcla_prog, p0, p1, p2
    vec4 f0;  // st_ref
} u;

layout(set=0, binding=1) uniform sampler2D tex0;
layout(set=0, binding=2) uniform mediump sampler2D pal0;
layout(set=0, binding=3) uniform mediump sampler2D dst0;

layout(location=0) out mediump vec4 salida;

uint empaquetar(vec4 c) {
    int rt_fmt = u.i2.y;
    uint r = uint(c.r * 255.0 + 0.5), g = uint(c.g * 255.0 + 0.5), b = uint(c.b * 255.0 + 0.5), a = uint(c.a * 255.0 + 0.5);
    if (rt_fmt == 3) return r | (g << 8) | (b << 16) | (a << 24);
    if (rt_fmt == 0) return (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
    if (rt_fmt == 1) return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | ((a >= 128u) ? 32768u : 0u);
    return (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | ((a >> 4) << 12);
}

void main() {
    int tf_modo = u.i0.x, tf_alfa = u.i0.y, tf_dbl = u.i0.z, at_on = u.i0.w;
    int at_fn = u.i1.x, at_ref = u.i1.y, at_msk = u.i1.z, st_on = u.i1.w;
    int alfa_doble = u.i2.x, clut_desp = u.i2.z, clut_masc = u.i2.w;
    int mezcla_prog = u.i3.x;
    mediump float st_ref = u.f0.x;

    mediump vec4 col = vcol;
    ivec2 tam = textureSize(tex0, 0); vec2 q = vuv * vec2(tam);
    uint w = empaquetar(texelFetch(tex0, clamp(ivec2(q), ivec2(0), tam - 1), 0));
    mediump vec4 tc = texelFetch(pal0, ivec2(int(((w >> uint(clut_desp)) & uint(clut_masc)) & 255u), 0), 0);
    if (tf_modo == 0) { col.rgb = vcol.rgb * tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
    else if (tf_modo == 3) { col.rgb = tc.rgb; col.a = (tf_alfa == 1) ? tc.a : vcol.a; }
    else if (tf_modo == 4) { col.rgb = vcol.rgb + tc.rgb; col.a = (tf_alfa == 1) ? vcol.a * tc.a : vcol.a; }
    else { col.rgb = mix(vcol.rgb, tc.rgb, tc.a); col.a = vcol.a; }
    if (tf_dbl == 1) col.rgb *= 2.0;
    col.rgb = clamp(col.rgb, 0.0, 1.0);
    if (at_on == 1) {
        int a = int(col.a * 255.0 + 0.5) & at_msk; int rf = at_ref & at_msk; bool p;
        if (at_fn == 0) p = false; else if (at_fn == 1) p = true; else if (at_fn == 2) p = (a == rf);
        else if (at_fn == 3) p = (a != rf); else if (at_fn == 4) p = (a < rf); else if (at_fn == 5) p = (a <= rf);
        else if (at_fn == 6) p = (a > rf); else p = (a >= rf);
        if (!p) discard;
    }
    if (mezcla_prog == 1) {
        mediump vec3 d = texelFetch(dst0, ivec2(gl_FragCoord.xy), 0).rgb;
        col.rgb = abs(col.rgb - d);
    }
    mediump float oa = (alfa_doble == 1) ? min(col.a * 2.0, 1.0) : col.a;
    salida = vec4(col.rgb, (st_on == 1) ? st_ref : oa);
}
""")

# ---- Fused single-pass game outline (Pass 1a+1b without ABSDIFF copy; Pass 2 multiplicative 3-layer combine) ----
add("VKSPV_OL_FUSE1_FS", "frag", """
#version 450
layout(location=0) in vec2 vuv;
layout(set=0, binding=1) uniform sampler2D tex0;
layout(set=0, binding=2) uniform mediump sampler2D pal0;
layout(location=0) out mediump vec4 salida;
void main() {
    ivec2 tam = textureSize(tex0, 0);
    ivec2 p0 = clamp(ivec2(gl_FragCoord.xy), ivec2(0), tam - 1);
    int a0 = int(texelFetch(tex0, p0, 0).a * 255.0 + 0.5) & 127;
    if (vuv.x < -100.0) { salida = texelFetch(pal0, ivec2(a0, 0), 0); return; }
    ivec2 p1 = clamp(ivec2(vuv * vec2(tam)), ivec2(0), tam - 1);
    int a1 = int(texelFetch(tex0, p1, 0).a * 255.0 + 0.5) & 127;
    if (a0 == a1) { salida = vec4(0.0); return; }
    mediump vec4 c0 = texelFetch(pal0, ivec2(a0, 0), 0);
    mediump vec4 c1 = texelFetch(pal0, ivec2(a1, 0), 0);
    salida = vec4(abs(c1.rgb - c0.rgb), c1.a);
}
""")

add("VKSPV_OL_FUSE2_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo {
    ivec4 ip;
    vec4 u_off[4];
    vec4 u_box[4];
} u;
layout(set=0, binding=1) uniform sampler2D tex0;
layout(set=0, binding=2) uniform mediump sampler2D pal0;
layout(location=0) out mediump vec4 salida;

int pack565_sh5(vec4 c) {
    uint g = uint(c.g * 255.0 + 0.5) >> 2u;
    uint b = uint(c.b * 255.0 + 0.5) >> 3u;
    return int((g | (b << 6u)) & 255u);
}

void main() {
    vec2 fc = gl_FragCoord.xy;
    ivec2 tam = textureSize(tex0, 0);
    int un = u.ip.x;
    mediump vec3 M = vec3(1.0);
    for (int k = 0; k < 4; k++) {
        if (k >= un) break;
        vec4 bx = u.u_box[k];
        if (fc.x >= bx.x && fc.x < bx.z && fc.y >= bx.y && fc.y < bx.w) {
            ivec2 q = clamp(ivec2(fc + u.u_off[k].xy), ivec2(0), tam - 1);
            int idx = pack565_sh5(texelFetch(tex0, q, 0));
            M *= texelFetch(pal0, ivec2(idx, 0), 0).rgb;
        }
    }
    if (all(greaterThanEqual(M, vec3(0.998)))) discard;
    salida = vec4(M, 1.0);
}
""")

# ---- MSAA resolve (average RGB, keep sample 0 alpha for outline IDs) ----
add("VKSPV_RS_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { ivec4 p; } u;
layout(set=0, binding=1) uniform sampler2DMS src;
layout(location=0) out vec4 o;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 a = texelFetch(src, p, 0);
    vec3 c = a.rgb;
    int n = u.p.x;
    for (int i = 1; i < n; i++) c += texelFetch(src, p, i).rgb;
    o = vec4(c / float(n), a.a);
}
""")

# ---- MSAA depth resolve (sample 0 depth -> single-sample depth attachment) ----
add("VKSPV_RS_DEP_FS", "frag", """
#version 450
layout(set=0, binding=1) uniform sampler2DMS src;
void main() {
    gl_FragDepth = texelFetch(src, ivec2(gl_FragCoord.xy), 0).r;
}
""")

# ---- Soft shadow 8x8 occupancy map ----
add("VKSPV_OCC_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { ivec4 p; } u; // rt_fmt, clut_desp, clut_masc, sg
layout(set=0, binding=1) uniform sampler2D src;
layout(location=0) out vec4 o;

uint empaquetar(vec4 c) {
    int rt_fmt = u.p.x;
    uint r = uint(c.r * 255.0 + 0.5), g = uint(c.g * 255.0 + 0.5), b = uint(c.b * 255.0 + 0.5), a = uint(c.a * 255.0 + 0.5);
    if (rt_fmt == 3) return r | (g << 8) | (b << 16) | (a << 24);
    if (rt_fmt == 0) return (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
    if (rt_fmt == 1) return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | ((a >= 128u) ? 32768u : 0u);
    return (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | ((a >> 4) << 12);
}

void main() {
    ivec2 b = ivec2(gl_FragCoord.xy) * 8, tam = textureSize(src, 0);
    float k = 0.0;
    int sg = u.p.w;
    if (sg >= 0) {
        int ch = sg >> 4; uint sh = uint(sg & 15); vec2 ts = vec2(tam);
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
            vec2 uv = (vec2(b) + vec2(float(2 * i + 1), float(2 * j + 1))) / ts;
            vec4 g;
            if (ch == 0) g = textureGather(src, uv, 0);
            else if (ch == 1) g = textureGather(src, uv, 1);
            else if (ch == 2) g = textureGather(src, uv, 2);
            else g = textureGather(src, uv, 3);
            if (any(notEqual((uvec4(g * 255.0 + 0.5) >> sh) & 1u, uvec4(0u)))) k = 1.0;
        }
        o = vec4(k); return;
    }
    for (int y = 0; y < 8 && k == 0.0; y++) {
        if (b.y + y >= tam.y) break;
        for (int x = 0; x < 8; x++) {
            if (b.x + x >= tam.x) break;
            uint w = empaquetar(texelFetch(src, b + ivec2(x, y), 0));
            if (((w >> uint(u.p.y)) & uint(u.p.z) & 255u) != 0u) { k = 1.0; break; }
        }
    }
    o = vec4(k);
}
""")

# ---- Silhouette pre-blur (soft shadows) ----
add("VKSPV_PF_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { ivec4 ip; vec4 fp; } u;
layout(set=0, binding=1) uniform sampler2D src;
layout(location=0) out vec4 o;

const vec2 S[12] = vec2[12](
    vec2(-0.326,-0.406), vec2(-0.840,-0.074), vec2(-0.696,0.457), vec2(-0.203,0.621),
    vec2(0.962,-0.195), vec2(0.473,-0.480), vec2(0.519,0.767), vec2(0.185,-0.893),
    vec2(0.507,0.064), vec2(0.896,0.412), vec2(-0.322,-0.933), vec2(-0.792,-0.598));

uint pk(vec4 c) {
    int fmt = u.ip.x;
    uint r = uint(c.r * 255.0 + 0.5), g = uint(c.g * 255.0 + 0.5), b = uint(c.b * 255.0 + 0.5), a = uint(c.a * 255.0 + 0.5);
    if (fmt == 3) return r | (g << 8) | (b << 16) | (a << 24);
    if (fmt == 0) return (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
    if (fmt == 1) return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | ((a >= 128u) ? 32768u : 0u);
    return (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | ((a >> 4) << 12);
}

float bt(ivec2 p, ivec2 tam) {
    uint w = pk(texelFetch(src, clamp(p, ivec2(0), tam - 1), 0));
    return ((w >> uint(u.ip.y)) & uint(u.ip.z)) != 0u ? 1.0 : 0.0;
}

float btl(vec2 q, ivec2 tam) {
    vec2 h = q - 0.5; ivec2 i = ivec2(floor(h)); vec2 t = h - floor(h);
    return mix(mix(bt(i, tam), bt(i + ivec2(1, 0), tam), t.x),
               mix(bt(i + ivec2(0, 1), tam), bt(i + ivec2(1, 1), tam), t.x), t.y);
}

void main() {
    ivec2 tam = textureSize(src, 0);
    vec2 q = gl_FragCoord.xy * u.fp.y;
    float rad = u.fp.x;
    float s;
    if (u.ip.w == 1) { s = btl(q, tam); for (int i = 0; i < 12; i++) s += btl(q + S[i] * rad, tam); }
    else { s = bt(ivec2(q), tam); for (int i = 0; i < 12; i++) s += bt(ivec2(q + S[i] * rad), tam); }
    o = vec4(s / 13.0);
}
""")

# ---- Exact texelFetch copy (ms_paste, alpha_keep, wk_put) ----
add("VKSPV_COPY_FS", "frag", """
#version 450
layout(set=0, binding=1) uniform sampler2D src;
layout(location=0) out vec4 o;
void main() { o = texelFetch(src, ivec2(gl_FragCoord.xy), 0); }
""")

# ---- 3D menu face zoom ----
add("VKSPV_MZO_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { vec4 pz; vec4 lim; vec4 isz; } u;
layout(set=0, binding=1) uniform sampler2D src;
layout(location=0) out vec4 o;
void main() {
    vec2 s = clamp(u.pz.xy + (gl_FragCoord.xy - u.pz.xy) * u.pz.z, u.lim.xy, u.lim.zw);
    o = texture(src, s * u.isz.xy);
}
""")

# ---- Fast bloom composite (FXC_FS) ----
add("VKSPV_FXC_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { vec4 wr; vec4 p; } u;
layout(set=0, binding=1) uniform mediump sampler2D glow;
layout(location=0) out mediump vec4 o;
void main() {
    mediump vec3 g = texture(glow, (gl_FragCoord.xy - u.wr.zw) / u.wr.xy).rgb;
    mediump float bk = u.p.x;
    o = vec4(bk > 0.0 ? g * bk : min(g * -bk, vec3(1.0)), 1.0);
}
""")

# ---- Screen effects / water wave / radial blur / impact / bloom composite (WAT_FS) ----
add("VKSPV_WAT_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo {
    vec4 wr, wa, fb, rad, dirb, imp, afc, gwt;
    vec4 guv[30];
    vec4 p; // x = bk
} u;
layout(set=0, binding=1) uniform sampler2D src;
layout(set=0, binding=2) uniform sampler2D glow;
layout(location=0) out vec4 o;

vec2 gv(int i) { vec4 v = u.guv[i >> 1]; return (i & 1) == 0 ? v.xy : v.zw; }
float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float n(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h(i), h(i + vec2(1.0, 0.0)), f.x), mix(h(i + vec2(0.0, 1.0)), h(i + vec2(1.0, 1.0)), f.x), f.y); }
float fbm(vec2 p) { float s = 0.0, a = 0.5; for (int i = 0; i < 3; i++) { s += a * n(p); p = p * 2.03 + vec2(17.0, 9.0); a *= 0.5; } return s; }
vec3 at(vec2 s) { s = clamp(s, u.wa.zw + 0.5, u.wa.zw + u.wr.xy - 0.5); return texture(src, s / vec2(textureSize(src, 0))).rgb; }

void main() {
    vec2 f = gl_FragCoord.xy, s = f + u.imp.zw * u.wr.w; float sc = u.wr.w;
    if (u.wa.x > 0.0) {
        vec2 p = (f - u.wa.zw) / sc / 70.0; float t = u.wr.z;
        vec2 w = vec2(fbm(p + vec2(0.0, t * 0.21)), fbm(p + vec2(5.2, 1.3) - vec2(t * 0.17, 0.0)));
        vec2 off = vec2(fbm(p + 1.7 * w + vec2(t * 0.11, 2.0)), fbm(p + 1.7 * w + vec2(8.3, -t * 0.13))) / 0.875 * 2.0 - 1.0;
        s += off * u.wa.x * sc;
    }
    if (u.gwt.a > 0.5) {
        vec2 q = clamp((s - u.wa.zw) / u.wr.xy, 0.0, 0.99999); int c = 0, r = 0;
        for (int i = 1; i < 9; i++) if (q.x >= floor(float(i) * 512.0 / 9.0) / 512.0) c = i;
        for (int i = 1; i < 5; i++) if (q.y >= floor(float(i) * 448.0 / 5.0) / 448.0) r = i;
        float x0 = floor(float(c) * 512.0 / 9.0) / 512.0, x1 = floor(float(c + 1) * 512.0 / 9.0) / 512.0;
        float y0 = floor(float(r) * 448.0 / 5.0) / 448.0, y1 = floor(float(r + 1) * 448.0 / 5.0) / 448.0;
        float a = (q.x - x0) / (x1 - x0), b = (q.y - y0) / (y1 - y0);
        vec2 t0 = gv(r * 10 + c), t1 = gv(r * 10 + c + 1), b0 = gv(r * 10 + 10 + c), b1 = gv(r * 10 + 11 + c);
        vec2 uv = a + b <= 1.0 ? t0 + a * (t1 - t0) + b * (b0 - t0) : b1 + (1.0 - a) * (b0 - b1) + (1.0 - b) * (t1 - b1);
        s = u.wa.zw + uv * u.wr.xy;
    }
    vec3 c;
    if (u.fb.y > 0.0) { vec2 d = normalize(s - (u.wa.zw + u.wr.xy * 0.5) + 0.001) * u.fb.y * sc; c = vec3(at(s + d).r, at(s).g, at(s - d).b); }
    else c = at(s);
    if (u.gwt.a > 0.5) c = min(c * u.gwt.rgb * (255.0 / 128.0), vec3(1.0));
    if (u.rad.z > 0.0) {
        vec2 d = s - u.rad.xy; vec3 acc = c;
        for (int i = 1; i < 12; i++) acc += at(s - d * (float(i) / 11.0) * 0.09 * u.rad.w);
        acc /= 12.0;
        float r = clamp(length(d) / (0.6 * length(u.wr.xy)), 0.0, 1.0);
        float a = u.dirb.x > 0.5 ? smoothstep(0.06, 0.9, r) : (r < 0.5 ? mix(0.25, 0.5, r * 2.0) : mix(0.5, 1.0, r * 2.0 - 1.0));
        c = mix(c, acc, u.rad.z * a);
    }
    float bk = u.p.x;
    if (bk > 0.0) c += texture(glow, (f - u.wa.zw) / u.wr.xy).rgb * bk;
    else if (bk < 0.0) { vec3 g = min(texture(glow, (f - u.wa.zw) / u.wr.xy).rgb * -bk, vec3(1.0)); c = 1.0 - (1.0 - c) * (1.0 - g); }
    if (u.fb.y > 0.0) { vec2 q = (f - u.wa.zw) / u.wr.xy - 0.5; c *= 1.0 - u.fb.w * smoothstep(0.25, 0.75, length(q)); }
    if (u.imp.x > 0.0) {
        vec2 q = (f - u.wa.zw) / sc - u.dirb.zw;
        float an = (atan(q.y, q.x) + 3.14159265) / 6.2831853 * 180.0, cell = floor(an);
        float hv = h(vec2(cell, u.imp.y)), r = length(q) / 272.0, st = 0.18 + 0.25 * h(vec2(cell, u.imp.y + 7.0));
        float wd = mix(0.05, 0.18, hv) * smoothstep(st, st + 0.6, r), sf = 0.06 + wd * 0.5, dd = abs(fract(an) - 0.5);
        float ln = (1.0 - smoothstep(wd * 0.25, wd * 0.25 + sf, dd)) * step(0.72, hv);
        c = mix(c, vec3(1.0), ln * smoothstep(st, st + 0.2, r) * (1.0 - smoothstep(0.9, 1.4, r)) * u.imp.x * 0.45);
    }
    float l = dot(c, vec3(0.3, 0.59, 0.11));
    if (u.fb.x > 0.5 && u.fb.x < 1.5) c = vec3(1.0 - smoothstep(0.38, 0.46, l));
    else if (u.fb.x > 1.5 && u.fb.x < 2.5) c = mix(vec3(0.05, 0.0, 0.0), vec3(1.0, 0.97, 0.93), smoothstep(0.42, 0.5, l));
    else if (u.fb.x > 2.5) c = mix(vec3(0.0), u.afc.rgb, smoothstep(0.40, 0.48, l));
    o = vec4(c, 1.0);
}
""")

# ---- Bloom pyramid & blur (FX_BFS) ----
add("VKSPV_FX_BLOOM_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo {
    vec4 m;
    vec4 lim_tg; // xy = lim, zw = tg
    vec4 glut[32];
} u;
layout(set=0, binding=1) uniform mediump sampler2D src;
layout(location=0) out mediump vec4 o;

void main() {
    vec2 ts = vec2(textureSize(src, 0));
    vec2 lim = u.lim_tg.xy, tg = u.lim_tg.zw;
    if (u.m.x > 5.5) {
        ivec2 b = ivec2(gl_FragCoord.xy * u.m.z), lm = ivec2(lim * ts);
        mediump vec3 c = vec3(0.0);
        for (int i = 0; i < 4; i++) {
            mediump vec4 s = texelFetch(src, min(b + ivec2(i & 1, i >> 1), lm), 0);
            int id = int(s.a * 255.0 + 0.5) & 127;
            mediump float gw = u.glut[id >> 2][id & 3];
            c += s.rgb * gw;
        }
        o = vec4(c * 0.25, 1.0); return;
    }
    if (u.m.x > 2.5) {
        vec2 uv = gl_FragCoord.xy / tg, hp = 0.5 / ts;
        mediump vec3 c;
        if (u.m.x < 3.5) {
            uv = min(gl_FragCoord.xy * u.m.z / ts, lim);
            c = vec3(0.0);
            for (int i = 0; i < 4; i++) c += min(texture(src, min(uv + (vec2(float(i & 1), float(i >> 1)) * 2.0 - 1.0) / ts, lim)).rgb, vec3(1.0));
            c *= 0.25;
            mediump float l = mix(dot(c, vec3(0.2126, 0.7152, 0.0722)), max(max(c.r, c.g), c.b), 0.5);
            mediump float my = u.m.y, mw = u.m.w;
            mediump float s = clamp(l - my + mw, 0.0, 2.0 * mw); s = s * s / (4.0 * mw + 1e-4);
            o = vec4(c * (max(s, l - my) / max(l, 1e-4)), 1.0); return;
        }
        if (u.m.x < 4.5) {
            c = texture(src, uv).rgb * 4.0 + texture(src, uv - hp).rgb + texture(src, uv + hp).rgb
              + texture(src, uv + vec2(hp.x, -hp.y)).rgb + texture(src, uv - vec2(hp.x, -hp.y)).rgb;
            o = vec4(c * 0.125, 1.0); return;
        }
        c = texture(src, uv + vec2(-2.0 * hp.x, 0.0)).rgb + texture(src, uv + vec2(2.0 * hp.x, 0.0)).rgb
          + texture(src, uv + vec2(0.0, 2.0 * hp.y)).rgb + texture(src, uv + vec2(0.0, -2.0 * hp.y)).rgb;
        c += (texture(src, uv + hp).rgb + texture(src, uv - hp).rgb
            + texture(src, uv + vec2(hp.x, -hp.y)).rgb + texture(src, uv - vec2(hp.x, -hp.y)).rgb) * 2.0;
        mediump float my = u.m.y;
        o = vec4(c * (my / 12.0), 1.0); return;
    }
    if (u.m.x < 0.5) {
        vec2 uv = (gl_FragCoord.xy * u.m.z) / ts;
        mediump vec3 c = vec3(0.0);
        for (int i = 0; i < 4; i++) {
            vec2 q = uv + (vec2(float(i & 1), float(i >> 1)) - 0.5) * u.m.z / ts;
            c += texture(src, min(q, lim)).rgb;
        }
        c *= 0.25;
        mediump float l = max(max(c.r, c.g), c.b), my = u.m.y;
        o = vec4(c * smoothstep(my, my + 0.2, l), 1.0); return;
    }
    vec2 d = (u.m.x < 1.5 ? vec2(1.0, 0.0) : vec2(0.0, 1.0)) / ts;
    vec2 uv = gl_FragCoord.xy / ts;
    const mediump float w[5] = float[5](0.227, 0.195, 0.122, 0.054, 0.016);
    mediump vec3 c = texture(src, uv).rgb * w[0];
    for (int i = 1; i < 5; i++) c += (texture(src, uv + d * float(i) * 1.5).rgb + texture(src, uv - d * float(i) * 1.5).rgb) * w[i];
    o = vec4(c, 1.0);
}
""")

# ---- Atmosphere pass with Vulkan Specialization Constants (ATM_FS) ----
add("VKSPV_ATM_FS", "frag", """
#version 450
layout(constant_id = 0) const bool AT_WAT = true;
layout(constant_id = 1) const bool AT_RAIN = true;
layout(constant_id = 2) const bool AT_PAN = true;
layout(constant_id = 3) const bool AT_HAZE = true;
layout(constant_id = 4) const bool AT_SPK = true;
layout(constant_id = 5) const bool AT_FLARE = true;
layout(constant_id = 6) const bool AT_MAIN = false;
layout(constant_id = 7) const bool AT_AUX = false;

layout(set=0, binding=0, std140) uniform Ubo {
    vec4 fbb;
    vec4 am, vw, sun, zk, zk2, ap, gp, bz, tn, tb;
    vec4 fid[2];
    vec4 tl[64];
    vec4 pb;
    vec4 wq[17];
    vec4 fq;
    vec4 tl2[64];
    vec4 hzq, hzc;
    vec4 tl3[64];
    vec4 wm, wc, rq, rw, rx;
    vec4 wr[24];
    vec4 ck;
    vec4 skc[8];
    vec4 skd[8];
    vec4 idw[32];
    vec4 fpt[48];
    vec4 cka_v; // x = cka
    ivec4 cutm_v; // x = cutm
} u;

layout(set=0, binding=1) uniform sampler2D src;
layout(set=0, binding=2) uniform sampler2D dep;
layout(set=0, binding=3) uniform sampler2D aux;
layout(set=0, binding=4) uniform sampler2D ray;
layout(set=0, binding=5) uniform sampler2D st;
layout(set=0, binding=6) uniform sampler2D hal;
layout(set=0, binding=7) uniform sampler2D fgt;
layout(set=0, binding=8) uniform sampler2D hzj;

layout(location=0) out vec4 o;

bool C(int b) { return (u.cutm_v.x & b) != 0; }
float dist(vec2 p) { float d = texelFetch(dep, ivec2(clamp(p, vec2(0.0), u.vw.xy - 1.0)), 0).r; float k = (d * 65535.0 - u.zk.x) / u.zk.y; float v = (u.zk.w - k * u.zk2.y) / (k * u.zk2.x - u.zk.z); return (v != v || d >= 1.0) ? 1e9 : abs(v); }
bool sky(vec2 q) { float d = texelFetch(dep, ivec2(clamp(q, vec2(0.0), u.vw.xy - 1.0)), 0).r; return d >= 1.0 || d <= 0.0; }
vec3 w2v(vec3 w, out float dz) { vec3 e = w.x * u.wq[0].xyz + w.y * u.wq[1].xyz + w.z * u.wq[2].xyz + u.wq[3].xyz; vec3 v = e.x * u.wq[4].xyz + e.y * u.wq[5].xyz + e.z * u.wq[6].xyz + vec3(u.wq[4].w, u.wq[5].w, u.wq[6].w); dz = -v.z; return v; }
vec2 w2s(vec3 w, out float dz) { vec3 v = w2v(w, dz); vec2 n = vec2((v.x * u.wq[7].x + v.z * u.wq[7].z + u.wq[8].x) / dz, (v.y * u.wq[7].y + v.z * u.wq[7].w + u.wq[8].y) / dz) * u.wq[8].zw; return (u.wq[9].zw + u.wq[9].xy * n) * u.wq[3].w; }
vec3 eray(vec2 p) { vec2 n = ((p / u.wq[3].w) - u.wq[9].zw) / u.wq[9].xy / u.wq[8].zw; vec3 v = vec3((n.x + u.wq[7].z - u.wq[8].x) / u.wq[7].x, (n.y + u.wq[7].w - u.wq[8].y) / u.wq[7].y, -1.0);
    vec3 e = vec3(dot(v, u.wq[4].xyz), dot(v, u.wq[5].xyz), dot(v, u.wq[6].xyz)); return normalize(vec3(dot(e, u.wq[0].xyz), dot(e, u.wq[1].xyz), dot(e, u.wq[2].xyz))); }
float hn(vec2 q) { return fract(sin(dot(q, vec2(127.1, 311.7))) * 43758.5453); }
float vn(vec2 q) { vec2 i = floor(q), f = fract(q); f = f * f * (3.0 - 2.0 * f); return mix(mix(hn(i), hn(i + vec2(1.0, 0.0)), f.x), mix(hn(i + vec2(0.0, 1.0)), hn(i + vec2(1.0, 1.0)), f.x), f.y); }
vec2 wgrad(vec2 x, float tm, float fd) {
    vec2 g = vec2(0.0), w = x + vec2(vn(x * 0.021 + tm * 0.05), vn(x * 0.021 - tm * 0.04 + 17.0)) * 18.0;
    for (int i = 0; i < 6; i++) {
        float a = float(i) * 2.39996 + 0.7 + (hn(vec2(float(i), 3.1)) - 0.5) * 0.9, L = 62.0 * pow(0.58, float(i)), k = 6.2832 / L;
        vec2 d = vec2(cos(a), sin(a));
        g += d * k * cos(dot(d, w) * k + tm * sqrt(9.8 * k) * 1.1 + hn(vec2(float(i), 7.7)) * 6.2832) * L * 0.010 * (i > 2 ? fd : 1.0);
    }
    vec2 uu = w * 0.35 + tm * 0.3; float n0 = vn(uu);
    return g + vec2(n0 - vn(uu + vec2(0.6, 0.0)), n0 - vn(uu + vec2(0.0, 0.6))) * 0.25 * fd;
}
bool wmask(vec2 q) { return int(texelFetch(src, ivec2(clamp(q, vec2(0.0), u.vw.xy - 1.0)), 0).a * 255.0 + 0.5) == 126; }
vec3 ssr(vec3 H, vec3 r, float s, float k, bool nw, out bool hit) {
    vec3 rc = u.wq[11].rgb; float sp = 0.0; hit = false;
    for (int i = 0; i < 22; i++) {
        float qd; vec2 q = w2s(H + r * s, qd);
        if (qd <= 0.0 || q.x < 0.0 || q.y < 0.0 || q.x >= u.vw.x || q.y >= u.vw.y) break;
        float sd = dist(q);
        if (qd > sd && qd - sd < max(8.0, (s - sp) * 2.0) && !(nw && wmask(q))) {
            float a = sp, b = s;
            for (int j = 0; j < 6; j++) { float m = 0.5 * (a + b), md; vec2 mq = w2s(H + r * m, md); if (md > dist(mq)) b = m; else a = m; }
            float bd; vec2 bq = w2s(H + r * b, bd);
            rc = texelFetch(src, ivec2(clamp(bq, vec2(0.0), u.vw.xy - 1.0)), 0).rgb; hit = true; break;
        }
        sp = s; s *= k;
    }
    return rc;
}
vec3 water(vec2 p, vec3 c, bool msk) {
    vec3 E = vec3(u.wq[0].w, u.wq[1].w, u.wq[2].w), d = eray(p); float wl = u.wq[10].x;
    if (msk && E.y > wl + 0.2 && d.y < -1e-4) {
        float t = (wl - E.y) / d.y, tm = u.wq[10].z; vec3 H = E + d * t; float fd = 1.0 / (1.0 + t / 900.0);
        vec2 g = wgrad(H.xz, tm, fd) * (0.5 + 0.5 * fd);
        vec3 n = normalize(vec3(-g.x, 1.0, -g.y)); float cs = clamp(dot(-d, n), 0.0, 1.0), win = smoothstep(0.6, 0.72, cs);
        vec2 q = p + vec2(g.x, -g.y) * 40.0 * u.wq[3].w;
        vec3 ab = texelFetch(src, ivec2(clamp(q, vec2(0.0), u.vw.xy - 1.0)), 0).rgb * mix(vec3(1.0), u.wm.yzw * 1.5, 0.35);
        vec3 tr = u.wc.rgb * (1.1 + 0.5 * vn(H.xz * 0.08 + tm * 0.2)); float e = exp(-pow((cs - 0.66) / 0.03, 2.0));
        vec3 r = mix(tr, ab * 1.15, win) + vec3(0.85, 0.95, 1.0) * (e * 0.35 + pow(max(vn(H.xz * 0.5 + tm * 0.6) - 0.55, 0.0) * 2.2, 2.0) * 0.3 * win);
        return mix(r, u.wc.rgb, 1.0 - exp(-t / 600.0));
    }
    if (E.y >= wl - 0.2 || d.y < 1e-4) return c;
    float t = (wl - E.y) / d.y, hd; vec3 H = E + d * t; w2v(H, hd);
    if (!msk && (!(hd < dist(p) * 1.002 + 1.0) || t > 30000.0)) return c;
    float tm = u.wq[10].z, fade = 1.0 / (1.0 + t / 900.0); vec2 g = wgrad(H.xz, tm, fade) * (0.5 + 0.5 * fade), foam = vec2(0.0); float th = 1e4;
    for (int k = 0; k < 4; k++) {
        vec4 R = u.wq[13 + k]; if (R.w <= 0.0) continue; vec2 dv = H.xz - R.xy; float dd = length(dv); vec2 rd = dv / max(dd, 1e-3);
        for (int i = 0; i < 3; i++) { float ph = fract(tm * 0.45 + float(i) / 3.0), rr = R.z + ph * 7.0, w = exp(-pow((dd - rr) / 0.45, 2.0)) * (1.0 - ph) * R.w; g += rd * w * 0.55; foam.x += w; }
    }
    for (int k = 0; k < 24; k++) {
        vec4 R = u.wr[k]; if (R.w <= 0.0) continue; vec2 dv = H.xz - R.xy; float dd = length(dv); if (dd > R.z * 1.2 + 4.0) continue; vec2 rd = dv / max(dd, 1e-3);
        for (int i = 0; i < 3; i++) { float rr = R.z * (1.0 - 0.28 * float(i)), w = exp(-pow((dd - rr) / max(0.3, R.z * 0.07), 2.0)) * R.w * (1.0 - 0.3 * float(i)); g += rd * w * 0.9 * cos(float(i) * 3.1416); foam.x += w * 0.5; }
        foam.x += R.w * 0.35 * exp(-dd * dd / max(0.5, R.z * R.z * 0.25)) * (0.6 + 0.4 * vn(H.xz * 1.7 + tm));
    }
    if (u.rq.x > 0.5) for (int k = 0; k < 3; k++) {
        vec2 gg = H.xz / 3.5 + float(k) * vec2(0.5, 0.37), ci = floor(gg); float h = hn(ci + float(k) * 19.0), ph = fract(tm * 1.4 + h);
        vec2 dv = (fract(gg) - 0.3 - 0.4 * vec2(h, fract(h * 13.1))) * 3.5; float dd = length(dv), w = exp(-pow((dd - ph * 1.3) / 0.16, 2.0)) * (1.0 - ph) * fade;
        g += dv / max(dd, 1e-3) * w * 0.5; foam.x += w * 0.25;
    }
    vec3 n = normalize(vec3(-g.x, -1.0, -g.y)), r = reflect(d, n);
    if (msk) {
        th = max(dist(p) - hd, 0.0); vec2 q = p + vec2(g.x, -g.y) * min(th, 60.0) * 0.6 * u.wq[3].w;
        vec3 rf = wmask(q) ? texelFetch(src, ivec2(clamp(q, vec2(0.0), u.vw.xy - 1.0)), 0).rgb : c;
        rf *= mix(vec3(1.0), u.wm.yzw * 1.6, 0.35);
        c = mix(rf, u.wc.rgb, (1.0 - exp(-th / max(u.wc.w, 1.0))) * 0.64);
    }
    bool hit; vec3 rc = ssr(H, r, 2.0 + 2.0 * hn(p), 1.3, true, hit);
    if (!hit) { float qd; vec2 q = w2s(H + r * 20000.0, qd); if (qd > 0.0 && q.x >= 0.0 && q.y >= 0.0 && q.x < u.vw.x && q.y < u.vw.y && sky(q)) rc = texelFetch(src, ivec2(q), 0).rgb; }
    float cs = clamp(dot(-d, n), 0.0, 1.0), F = clamp(0.02 + 0.98 * pow(1.0 - cs, 5.0) + 0.1, 0.0, 1.0) * u.wq[10].w * (1.0 - smoothstep(6000.0, 15000.0, t));
    c = mix(c, rc, F);
    if (u.wq[11].w > 0.5) { vec3 L = normalize(u.wq[12].xyz - H); float rl = max(dot(r, L), 0.0); c += vec3(1.0, 0.95, 0.85) * (pow(rl, 350.0) * 2.2 + pow(rl, 40.0) * 0.12) * u.wq[12].w; }
    c += vec3(0.9, 0.95, 1.0) * min(foam.x, 1.0) * 0.28;
    if (msk) { float fo = (1.0 - smoothstep(0.0, 5.0, th)) * (0.55 + 0.45 * vn(H.xz * 0.6 + tm * 0.8)); c = mix(c, vec3(0.92, 0.96, 1.0), fo * 0.6); }
    return c;
}
float lum(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
int byt(float a) { return int(a * 255.0 + 0.5); }
float curve(int b) { return u.tl[b >> 2][b & 3]; }
float curve2(int b) { return u.tl2[b >> 2][b & 3]; }
float curve3(int b) { return u.tl3[b >> 2][b & 3]; }
vec2 hzj_at(int i) { int n = int(u.hzq.z + 0.5); i = min(i, n * int(u.hzq.w + 0.5) - 1); return texelFetch(hzj, ivec2(i % n, i / n), 0).rg; }
float kz() { float fz = texelFetch(st, ivec2(0, 0), 0).y; return u.fq.y > 0.0 ? u.fq.y : fz > 0.5 ? -u.fq.y / fz : 0.0; }
int dby(vec2 p) { float k = kz(); if (k <= 0.0) return 0; if (sky(p)) return 255; float d = max(dist(p) * k, 0.3); return int(clamp(floor(255.0 - (u.fq.z / d + u.fq.w) / 256.0), 0.0, 255.0)); }
bool fighter(float a) { int id = int(a * 255.0 + 0.5) & 127; int w = int(u.fid[id >> 6][(id >> 4) & 3] + 0.5); return ((w >> (id & 15)) & 1) != 0; }
float rnh(vec3 q) { return fract(sin(dot(q, vec3(127.1, 311.7, 74.7))) * 43758.5453); }
float rsplash(vec2 xz, float gs, float tm, float pw) {
    float s = 0.0;
    for (int k = 0; k < 2; k++) {
        vec2 g = xz / gs + float(k) * vec2(0.5, 0.37), ci = floor(g); float h = rnh(vec3(ci, 5.0 + float(k))), ph = fract(tm * 1.7 + h);
        float dd = length(fract(g) - 0.3 - 0.4 * vec2(h, fract(h * 13.1))) * gs, r = gs * (0.03 + ph * 0.22), f = (1.0 - ph) * (1.0 - ph);
        s += (exp(-pow((dd - r) / max(0.06, pw), 2.0)) * 0.7 + exp(-dd * dd / max(0.02, pw * pw)) * (1.0 - smoothstep(0.0, 0.2, ph)) * 1.3) * f;
    }
    return s;
}
vec3 rain(vec2 p, vec3 c, bool fg, float ts, vec3 E, vec3 d, vec3 P, vec3 N, float apx) {
    float tm = u.wq[10].z; vec3 rc = mix(c, u.wq[11].rgb, 0.4) * 0.6 + vec3(0.035) * (1.0 + u.rq.y * 0.6); bool sk = sky(p);
    if (u.rx.x > 0.0 && !sk && !fg && byt(texelFetch(src, ivec2(p), 0).a) != 126 && ts < 4000.0) {
        float fl = smoothstep(0.6, 0.9, abs(N.y));
        float pd = smoothstep(0.25, 0.85, 0.65 * vn(P.xz * 0.006) + 0.35 * vn(P.xz * 0.017 + 3.0)) * fl, k = u.rx.x * (1.0 - smoothstep(1500.0, 4000.0, ts));
        c *= 1.0 - 0.28 * k * (0.4 + 0.6 * fl);
        vec3 Nf = dot(N, d) > 0.0 ? -N : N; float ny = abs(N.y), fr = smoothstep(0.35, 0.9, ny);
        if (ny < 0.97) {
            float ac = abs(Nf.x) > abs(Nf.z) ? P.z : P.x, nf = 1.0 - smoothstep(0.2, 0.6, ts * apx);
            float sh = vn(vec2(ac * 0.04, P.y * 0.025 - tm * 0.35)), rv = smoothstep(0.8, 0.95, vn(vec2(ac * 0.5, P.y * 0.06 - tm * 1.4))) * smoothstep(0.45, 0.8, vn(vec2(ac * 0.08, P.y * 0.02 - tm * 0.3) + 5.0));
            c = mix(c, c * 0.75 + mix(u.wq[11].rgb, vec3(0.8, 0.85, 0.9), 0.3) * 0.4, k * (1.0 - fl) * (0.1 + 0.16 * sh));
            c += mix(c, u.wq[11].rgb, 0.6) * rv * k * (1.0 - fl) * nf * (ny > 0.3 ? 0.35 : 0.22);
        }
        if (fr > 0.0) {
            vec2 g = vec2(vn(P.xz * 0.9 + tm * 1.3) - 0.5, vn(P.xz * 0.9 - tm * 1.1 + 7.0) - 0.5) * mix(0.08, 0.02, pd);
            vec3 n = normalize(mix(Nf, vec3(0.0, -1.0, 0.0), fl) + vec3(g.x, 0.0, g.y)), r = reflect(d, n);
            bool hit; vec3 rc2 = ssr(P + n * 0.5, r, 1.0 + 1.5 * hn(p), 1.33, false, hit);
            if (!hit) { float qd; vec2 q = w2s(P + r * 20000.0, qd); if (qd > 0.0 && q.x >= 0.0 && q.y >= 0.0 && q.x < u.vw.x && q.y < u.vw.y && sky(q)) rc2 = texelFetch(src, ivec2(q), 0).rgb; }
            float F = 0.03 + 0.97 * pow(1.0 - clamp(dot(-d, n), 0.0, 1.0), 5.0);
            c = mix(c, rc2, clamp(F * (0.6 + 0.4 * pd) + 0.1 + pd * 0.15, 0.0, 0.75) * k * fr * (0.6 + 0.4 * fl) * u.rx.y);
        }
    }
    float a = atan(d.z, d.x), hl = length(d.xz), wt = dot(u.rw.xy, vec2(-sin(a), cos(a))), acc = 0.0;
    for (int i = 0; i < 6; i++) {
        float D = 26.0 * pow(1.7, float(i)), tr = D / max(hl, 0.05); if (tr > ts) break;
        float n = floor(6.2832 * D / 2.2), yw = E.y + d.y * tr, v = yw - mod(tm, 300.0) * (540.0 + 40.0 * float(i)), uu = (a / 6.2832 + 0.5) * n - yw * wt / 2.2, cv = floor(v / 34.0);
        float cu = mod(floor(uu), n), h1 = rnh(vec3(cu, cv, float(i))), h2 = fract(h1 * 31.7), h3 = fract(h1 * 71.3);
        if (h3 > u.rq.z * (1.0 - 0.11 * float(i))) continue;
        float L = 6.0 + 6.0 * h2, dv = (v / 34.0 - cv - h1 * 0.5) * 34.0; if (dv < 0.0 || dv > L) continue;
        float px = D * apx, dx = abs(fract(uu) - 0.15 - 0.7 * h2) * 2.2, w = max(0.04, 0.9 * px);
        acc += (1.0 - smoothstep(0.0, w, dx)) * sin(3.1416 * dv / L) * clamp(0.07 / px, 0.1, 1.0) * (0.55 + 0.45 * fract(h1 * 7.3));
    }
    c += rc * min(acc, 1.0) * u.rw.z;
    if (!sk && ts < 1800.0) {
        float fl = smoothstep(0.72, 0.93, abs(N.y));
        if (fl > 0.0) c += rc * rsplash(P.xz, fg ? 1.6 : 3.2, tm, 0.6 * ts * apx) * fl * (1.0 - smoothstep(150.0, 800.0, ts)) * (1.0 - smoothstep(0.06, 0.2, ts * apx / (fg ? 1.6 : 3.2))) * (fg ? 1.1 : 0.9) * u.rw.w;
    }
    float fz = texelFetch(st, ivec2(0, 0), 0).y;
    if (u.rw.z > 0.0 && fz > 0.0 && fz < 1500.0) {
        float rp = clamp(0.9 / max(fz * apx, 1e-4), 1.5, 10.0); int m = 0;
        for (int k = 0; k < 8; k++) { float an = float(k) * 0.7854; if (fighter(texelFetch(src, ivec2(clamp(p + vec2(cos(an), sin(an)) * rp, vec2(0.0), u.vw.xy - 1.0)), 0).a)) m++; }
        float e = fg ? 1.0 - float(m) / 8.0 : float(m) / 8.0;
        if (e > 0.0) { float nz = vn((p - vec2(0.0, tm * rp * 9.0)) / (rp * 1.3)), fk = vn(p / (rp * 0.6) + tm * 3.0); c += rc * e * smoothstep(0.35, 0.85, nz) * (0.5 + 0.5 * fk) * (fg ? 0.7 : 0.9) * u.rq.w; }
    }
    return c;
}

mediump float mp1(float x) { return x; }
mediump vec3 mp3(vec3 x) { return x; }
void main() {
    vec2 p = gl_FragCoord.xy;
    if (!AT_MAIN) {
        int md = int(u.am.x + 0.5);
        if (md == 6) { if (!wmask(p)) discard; o = vec4(0.0, 0.0, 0.0, 1.0); return; }
        if (md == 5) {
            vec2 ts = vec2(textureSize(aux, 0)), c = p * u.am.yz; vec3 acc = vec3(0.0);
            for (int i = 0; i < 4; i++) { vec2 q = c + vec2(float(i & 1), float(i >> 1)) * 2.0 - 1.0; vec4 s = texture(aux, q / ts); acc += s.rgb * (sky(q) ? 1.0 : u.gp.z); }
            o = vec4(acc * 0.25, 1.0); return;
        }
        if (md == 0) {
            if (p.x > 1.0) {
                vec4 ps = texelFetch(st, ivec2(1, 0), 0); vec3 a = vec3(0.0); float n = 0.0;
                if (u.ck.x > 0.0 && ps.a > 0.5) { o = ps; return; }
                for (int i = 0; i < 24; i++) for (int j = 0; j < 14; j++) {
                    vec2 q = (vec2(float(i), float(j)) + 0.5) * u.vw.xy / vec2(24.0, 14.0);
                    if (sky(q)) { a += texelFetch(src, ivec2(q), 0).rgb; n += 1.0; }
                }
                o = n > 0.0 ? vec4(ps.a > 0.5 ? mix(ps.rgb, a / n, 1.0 - exp(-u.gp.y * 1.5)) : a / n, 1.0) : ps; return;
            }
            float vis = 0.0;
            if (u.sun.z > 0.5) for (int i = -2; i <= 2; i++) for (int j = -2; j <= 2; j++) {
                vec2 q = u.sun.xy + vec2(float(i), float(j)) * u.sun.w;
                if (q.x < 0.0 || q.y < 0.0 || q.x >= u.vw.x || q.y >= u.vw.y || sky(q) || dist(q) > 4000.0) vis += 1.0 / 25.0;
            }
            vec4 pv = texelFetch(st, ivec2(0, 0), 0);
            float m = 1e9;
            for (int i = 0; i < 24; i++) for (int j = 0; j < 14; j++) {
                vec2 q = (vec2(float(i), float(j)) + 0.5) * u.vw.xy / vec2(24.0, 14.0);
                if (fighter(texelFetch(src, ivec2(q), 0).a) && !sky(q)) m = min(m, dist(q));
            }
            float fz = m < 1e8 ? (pv.y > 0.0 ? mix(pv.y, m, 1.0 - exp(-u.gp.y * 0.7)) : m) : pv.y;
            o = vec4(mix(pv.x, vis, 1.0 - exp(-u.gp.y * 10.0)), fz, 0.0, 1.0); return;
        }
        if (md == 1) {
            vec2 ts = vec2(textureSize(aux, 0)), c = p * u.am.yz;
            o = vec4(0.25 * (texture(aux, (c + vec2(-1.0, -1.0)) / ts).rgb + texture(aux, (c + vec2(1.0, -1.0)) / ts).rgb
                           + texture(aux, (c + vec2(-1.0, 1.0)) / ts).rgb + texture(aux, (c + vec2(1.0, 1.0)) / ts).rgb), 1.0); return;
        }
        if (md == 4) {
            vec2 ts = vec2(textureSize(aux, 0)), uv = p / ts;
            o = vec4(0.5 * texture(aux, uv).rgb + 0.5 * texture(aux, uv + u.am.y * 0.5 / ts).rgb, 1.0); return;
        }
        if (md == 2) {
            vec2 q = p * u.am.yz, dl = (u.sun.xy - q) / 40.0 * 0.9; vec3 acc = vec3(0.0); float wt = 1.0;
            for (int i = 0; i < 40; i++) {
                if (q.x >= 0.0 && q.y >= 0.0 && q.x < u.vw.x && q.y < u.vw.y && dist(q) > u.zk2.z) {
                    vec3 c = texelFetch(src, ivec2(q), 0).rgb; acc += c * max(lum(c) - 0.35, 0.0) * 2.5 * wt;
                }
                wt *= 0.955; q += dl;
            }
            o = vec4(acc / 40.0, 1.0); return;
        }
    }
    if (AT_AUX) { o = vec4(0.0); return; }

    mediump vec4 s0 = texelFetch(src, ivec2(p), 0);
    mediump vec3 c = s0.rgb; bool fg = fighter(s0.a); vec2 uv = p / u.vw.xy;
    float cka = u.cka_v.x;
    vec4 st0 = texelFetch(st, ivec2(0, 0), 0);
    float dep0 = texelFetch(dep, ivec2(clamp(p, vec2(0.0), u.vw.xy - 1.0)), 0).r;
    bool sk0 = dep0 >= 1.0 || dep0 <= 0.0;
    float dk0 = (dep0 * 65535.0 - u.zk.x) / u.zk.y;
    float dv0 = (u.zk.w - dk0 * u.zk2.y) / (dk0 * u.zk2.x - u.zk.z);
    float dist0 = (dv0 != dv0 || dep0 >= 1.0) ? 1e9 : abs(dv0);
    float kz0 = u.fq.y > 0.0 ? u.fq.y : st0.y > 0.5 ? -u.fq.y / st0.y : 0.0;

    if (AT_WAT) {
        if (u.wq[10].y > 0.5 && !C(1)) { if (u.wm.x > 0.5) { if (byt(s0.a) == 126) c = water(p, c, true); } else if (!fg) c = water(p, c, false); }
        if (u.wq[10].y > 0.5 && u.wm.x > 0.5 && u.wq[1].w > u.wq[10].x + 0.2) {
            vec3 E = vec3(u.wq[0].w, u.wq[1].w, u.wq[2].w), d = eray(p); float k, tm = u.wq[10].z; w2v(E + d, k);
            float ts = k > 1e-4 ? min(dist0 / k, 3000.0) : 3000.0; bool sf = byt(s0.a) == 126; vec3 P = E + d * ts;
            if (!sf && !sk0) {
                float dp = max(P.y - u.wq[10].x, 0.0); vec2 x = P.xz * 0.11;
                float c1 = pow(1.0 - abs(2.0 * vn(x + vec2(tm * 0.21, tm * 0.13)) - 1.0), 7.0);
                float c2 = pow(1.0 - abs(2.0 * vn(x * 1.37 - vec2(tm * 0.17, -tm * 0.19) + 4.0) - 1.0), 7.0);
                c += vec3(0.75, 0.95, 1.0) * (c1 + c2) * 0.5 * exp(-dp / 70.0) * (1.0 - smoothstep(150.0, 900.0, ts)) * (fg ? 0.5 : 1.0);
            }
            float up = clamp(-d.y, 0.0, 1.0), sh = vn(vec2(atan(d.z, d.x) * 9.0 + tm * 0.05, tm * 0.15)) * vn(vec2(atan(d.z, d.x) * 23.0 - tm * 0.08, 3.0 + tm * 0.1));
            c += mix(u.wm.yzw, vec3(1.0), 0.5) * smoothstep(0.25, 0.75, sh) * smoothstep(0.05, 0.6, up) * 0.12 * (1.0 - exp(-ts / 120.0));
            c = mix(c, u.wc.rgb * 1.3, (1.0 - exp(-ts / 420.0)) * 0.85);
        }
    }
    if (AT_PAN) {
        if (u.pb.y > 0.0 && !fg && !C(32) && !(u.wm.x > 0.5 && byt(s0.a) == 126)) {
            float wv = sk0 ? 1.0 : smoothstep(600.0, 4500.0, dist0);
            if (wv > 0.001) {
                vec2 tsz = vec2(textureSize(src, 0)), lo = vec2(0.5), hi = u.vw.xy - 0.5; mediump vec3 acc = c; mediump float n = 1.0;
                for (int i = 1; i <= 6; i++) { vec2 q = clamp(p + vec2(u.pb.z * float(i) / 6.0, 0.0), lo, hi); mediump vec4 t = texture(src, q / tsz); if (!fighter(texelFetch(src, ivec2(q), 0).a)) { acc += t.rgb; n += 1.0; } }
                c = mix(c, acc / n, mp1((1.0 - (1.0 - u.pb.y) * (1.0 - u.pb.w)) * wv));
            }
        }
    }
    int dby0 = kz0 <= 0.0 ? 0 : sk0 ? 255 : int(clamp(floor(255.0 - (u.fq.z / max(dist0 * kz0, 0.3) + u.fq.w) / 256.0), 0.0, 255.0));
    int by = u.fq.x > 0.5 ? (fg ? -1 : dby0) : fg ? byt(s0.a) : sk0 ? 255 : 128;
    if (u.fq.x < 0.5 && u.ap.w > 0.0 && !fg && !C(4)) c = mix(c, mp3(texture(hal, uv).rgb), mp1(u.ap.w * smoothstep(u.bz.x, u.bz.y, dist0)));
    if (u.fq.x > 1.5 && by >= 0 && !C(4)) c = mix(c, mp3(texture(fgt, uv).rgb), mp1(curve2(by) * u.ap.w));
    mediump float cv = by < 0 ? 0.0 : mp1(curve(by) * u.bz.z * (1.0 - 0.9 * cka * u.ck.x));
    if (C(4)) {} else if (u.tn.w > 1.5) c = mix(c, mp3(u.tb.rgb), cv * mp1(u.tb.w)); else if (u.tn.w > 0.5) c += floor(cv * mp3(u.tn.rgb)) / 255.0;
    if (AT_HAZE) {
        if (u.hzq.x > 0.5 && by >= 0 && !C(2)) {
            float hw = floor(curve3(by) * 128.0 * u.hzq.y) / 128.0;
            if (hw > 0.0) {
                float nc = u.hzq.z, nr = u.hzq.w, fc = p.x / u.vw.x * (nc - 1.0), fr = (1.0 - p.y / u.vw.y) * (nr - 1.0);
                int k = int(clamp(floor(fc), 0.0, nc - 2.0)), r = int(clamp(floor(fr), 0.0, nr - 2.0)), n = int(nc + 0.5);
                float fx = fc - float(k), fy = fr - float(r); int i0 = r * n + k; vec2 T0 = hzj_at(i0), T1 = hzj_at(i0 + 1), B1 = hzj_at(i0 + 2);
                vec2 jo = fx + fy <= 1.0 ? T0 + (T1 - T0) * fx + (T1 - T0) * fy : B1 + (T1 - B1) * (1.0 - fx) + (T1 - B1) * (1.0 - fy);
                vec2 tsz = vec2(textureSize(src, 0)), q = clamp(p + vec2(jo.x / 16.0 / 512.0 * u.vw.x, -jo.y / 16.0 / 224.0 * u.vw.y), vec2(0.5), u.vw.xy - 0.5), e = vec2(0.0, 0.25 * u.vw.y / 448.0);
                if (!fighter(texelFetch(src, ivec2(q), 0).a)) {
                    mediump vec3 h = 0.5 * (texture(src, (q + e) / tsz).rgb + texture(src, (q - e) / tsz).rgb);
                    if (u.fq.x > 1.5) h = mix(h, mp3(texture(fgt, q / u.vw.xy).rgb), mp1(curve2(by) * u.ap.w));
                    if (u.tn.w > 1.5) h = mix(h, mp3(u.tb.rgb), cv * mp1(u.tb.w)); else if (u.tn.w > 0.5) h += floor(cv * mp3(u.tn.rgb)) / 255.0;
                    c = mix(c, min(h * mp3(u.hzc.rgb), vec3(1.0)), mp1(hw));
                }
            }
        }
    }
    if (u.ap.x > 0.0 && !sk0 && !C(4)) {
        if (kz0 > 0.0) {
            mediump float f = mp1((1.0 - exp(-max(dist0 * kz0 - u.ap.y, 0.0) / u.ap.z)) * u.ap.x * (1.0 - 0.9 * cka * u.ck.x));
            mediump vec4 hz = texelFetch(st, ivec2(1, 0), 0);
            c = mix(mix(c, vec3(lum(c)), f * 0.3), hz.a > 0.5 ? hz.rgb : mp3(u.wq[11].rgb), f);
        }
    }
    if (AT_RAIN) {
        if (u.rq.x > 0.5) {
            vec3 E = vec3(u.wq[0].w, u.wq[1].w, u.wq[2].w), d = eray(p); float k; w2v(E + d, k);
            float ts = k > 1e-4 ? dist0 / k : 1e9; vec3 P = E + d * min(ts, 30000.0);
            vec3 N = normalize(cross(dFdx(P), dFdy(P)) + vec3(0.0, 1e-6, 0.0));
            c = rain(p, c, fg, ts, E, d, P, N, length(eray(p + vec2(1.0, 0.0)) - d));
        }
    }
    if (u.ck.x > 0.0 && cka > 0.5) {}
    else if (u.ck.x > 0.0 && sk0) {
        mediump vec3 sa = texelFetch(st, ivec2(1, 0), 0).rgb, ex = max(c - sa, 0.0), dk = mix(c, vec3(lum(c)) * vec3(0.5, 0.55, 0.8), 0.5) * 0.165;
        c = mix(c, dk + ex, mp1(u.ck.x));
    } else if (u.ck.x > 0.0) {
        float dd = dist0, fd = fg && dd < u.ck.w * 3.0 ? 0.0 : smoothstep(u.ck.w, u.ck.w * 5.0, dd);
        c = mix(c, mix(c, vec3(lum(c)) * vec3(0.5, 0.55, 0.8), 0.5) * 0.16, mp1(fd * u.ck.x * 0.9));
    }
    if (AT_SPK) {
        if (u.ck.z > 0.0 && !fg && !C(8) && p.x >= u.fbb.x && p.x <= u.fbb.z && p.y >= u.fbb.y && p.y <= u.fbb.w) {
            float fa = 0.0, dP = dist0; vec3 fc = vec3(0.0);
            for (int i = 0; i < 48; i++) {
                vec4 f = u.fpt[i]; if (f.z <= 0.0) continue;
                vec2 Q = vec2(p.x - f.x, f.y - p.y) / f.z; if (abs(Q.x) > 0.6 || Q.y < -0.35 || Q.y > 2.0) continue;
                float id = floor(f.w), ph = fract(f.w), sd = mod(id, 1024.0); int sl = int(id / 1024.0); if (u.skc[sl].w <= 0.0) continue;
                if (u.skd[sl].z > 0.5 && dP < u.skd[sl].x - u.skd[sl].y) continue;
                float h = 1.1 + 0.8 * ph, ty = Q.y / h, ln = (hn(vec2(sd, 1.3)) - 0.5) * 0.35, x = Q.x - ln * ty * ty - 0.06 * sin(ty * 4.0 + u.ck.y * 5.0 + sd) * ty;
                float hw = 0.2 * smoothstep(0.0, 0.18, ph) * sqrt(clamp((ty + 0.3) / 0.5, 0.0, 1.0)) * pow(clamp(1.0 - ty * 0.85, 0.0, 1.0), 0.55);
                float env = smoothstep(-0.1, 0.06, hw - abs(x)) * (1.0 - smoothstep(0.55, 1.0, ty)) * (1.0 - smoothstep(0.55, 1.0, ph));
                if (env <= 0.0) continue;
                float n1 = vn(vec2(x * 4.0 + sd * 3.1, ty * 2.2 - u.ck.y * 2.4 + sd)), n2 = vn(vec2(x * 11.0 + sd * 1.7, ty * 5.0 - u.ck.y * 3.6 + sd * 0.5));
                float fl = (n1 * 0.65 + n2 * 0.45) * (0.6 + 0.6 * env), a = smoothstep(0.42, 0.8, fl) * env * u.skc[sl].w;
                fa += a; fc += mix(mix(u.skc[sl].rgb, vec3(1.0), 0.3), vec3(1.0), 0.75 * smoothstep(0.6, 1.0, fl)) * a;
            }
            if (fa > 0.0) { fc /= fa; float k = min(fa, 1.0) * u.ck.z; c = mix(c, mp3(fc), mp1(k * 0.85)) + mp3(fc) * mp1(k * 0.3); }
        }
    }
    mediump float sv = st0.x, gk = u.gp.x + u.am.y * sv;
    if (gk > 0.0 && !C(16)) c += mp3(texture(aux, uv).rgb) * gk;
    mediump float L = sv * mp1(u.gp.w * u.am.z);
    if (AT_FLARE) {
        if (L > 0.001 && !C(16)) {
            vec2 cen = u.vw.xy * 0.5, dv = (p - u.sun.xy) / u.vw.y, ax = cen - u.sun.xy; float r = length(dv), r2 = r * r;
            float out_ = max(max(-u.sun.x, u.sun.x - u.vw.x), max(-u.sun.y, u.sun.y - u.vw.y)) / u.vw.y; L *= mp1(1.0 - smoothstep(0.0, 0.15, out_));
            mediump vec3 sc = vec3(1.0, 0.9, 0.75);
            c += mp3(texture(ray, uv).rgb) * (0.8 * L);
            c += sc * L * mp1(1.4 * exp(-r2 / 0.0004) + 0.45 * exp(-r / 0.05) + 0.12 * exp(-r / 0.25));
            float an = atan(dv.y, dv.x);
            c += sc * L * mp1(0.9 * pow(abs(cos(an * 4.0)), 80.0) * exp(-r / 0.12) + 0.5 * pow(abs(cos(an * 4.0 + 0.39)), 120.0) * exp(-r / 0.07));
            vec2 sd = normalize(ax + vec2(1e-3)); float al = abs(dot(dv, vec2(-sd.y, sd.x))), ac = dot(dv, sd);
            c += vec3(1.0, 0.85, 0.6) * L * mp1(0.7 * exp(-al * al / 0.0000025) * exp(-abs(ac) / 0.55) + 0.12 * exp(-al * al / 0.00012) * exp(-abs(ac) / 0.35));
            for (int k = 0; k < 7; k++) {
                float t = k == 0 ? 0.3 : k == 1 ? 0.55 : k == 2 ? 0.8 : k == 3 ? 1.2 : k == 4 ? 1.45 : k == 5 ? 1.75 : 2.1;
                float rr = k == 0 ? 0.035 : k == 1 ? 0.09 : k == 2 ? 0.03 : k == 3 ? 0.15 : k == 4 ? 0.055 : k == 5 ? 0.11 : 0.22;
                mediump vec3 tc = k == 0 ? vec3(1.0, 0.8, 0.55) : k == 1 ? vec3(0.8, 0.7, 0.55) : k == 2 ? vec3(0.6, 0.8, 1.0) : k == 3 ? vec3(0.75, 0.7, 0.6) : k == 4 ? vec3(1.0, 0.75, 0.5) : k == 5 ? vec3(0.65, 0.7, 0.75) : vec3(0.7, 0.62, 0.55);
                float d = length(p - (u.sun.xy + ax * t)) / u.vw.y, disk = 1.0 - smoothstep(rr * 0.75, rr, d), ring = exp(-pow((d - rr * 0.96) / (rr * 0.05), 2.0));
                c += tc * L * mp1(0.07 * disk + 0.12 * ring);
            }
        }
    }
    o = vec4(min(c, vec3(1.0)), 1.0);
}
""")

# ---- Water splash / sparking cloud 3D particles (WSE_VS / WSE_FS) ----
add("VKSPV_WSE_VS", "vert", """
#version 450
layout(location=0) in vec3 pos;
layout(location=1) in vec4 a;
layout(location=2) in vec3 col;

layout(set=0, binding=0, std140) uniform Ubo {
    vec4 wq[17];
    vec4 vw, zk, zk2, wt;
} u;

layout(location=0) out vec4 va;
layout(location=1) out vec3 vc;
layout(location=2) out float vz;

void main() {
    vec3 e = pos.x * u.wq[0].xyz + pos.y * u.wq[1].xyz + pos.z * u.wq[2].xyz + u.wq[3].xyz;
    vec3 v = e.x * u.wq[4].xyz + e.y * u.wq[5].xyz + e.z * u.wq[6].xyz + vec3(u.wq[4].w, u.wq[5].w, u.wq[6].w);
    float dz = -v.z;
    vec2 n = vec2((v.x * u.wq[7].x + v.z * u.wq[7].z + u.wq[8].x) / dz, (v.y * u.wq[7].y + v.z * u.wq[7].w + u.wq[8].y) / dz) * u.wq[8].zw;
    vec2 q = (u.wq[9].zw + u.wq[9].xy * n) * u.wq[3].w;
    va = a; vc = col; vz = dz;
    gl_Position = dz > 0.3 ? vec4(q / u.vw.zw * 2.0 - 1.0, 0.0, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}
""")

add("VKSPV_WSE_FS", "frag", """
#version 450
layout(location=0) in vec4 va;
layout(location=1) in vec3 vc;
layout(location=2) in float vz;

layout(set=0, binding=0, std140) uniform Ubo {
    vec4 wq[17];
    vec4 vw, zk, zk2, wt;
} u;
layout(set=0, binding=1) uniform sampler2D dep;
layout(location=0) out vec4 o;

float dist(vec2 p) {
    float d = texelFetch(dep, ivec2(clamp(p, vec2(0.0), u.vw.xy - 1.0)), 0).r;
    float k = (d * 65535.0 - u.zk.x) / u.zk.y;
    float v = (u.zk.w - k * u.zk2.y) / (k * u.zk2.x - u.zk.z);
    return (v != v || d >= 1.0) ? 1e9 : abs(v);
}

void main() {
    vec2 uu = va.xy * 2.0 - 1.0; float r2 = dot(uu, uu); if (r2 > 1.0) discard;
    float soft = clamp((dist(gl_FragCoord.xy) - vz) / 2.5, 0.0, 1.0); if (soft <= 0.0) discard;
    vec3 sk = u.wq[11].rgb;
    if (va.z < 1.0) {
        float m = exp(-r2 * 3.5) * 0.75 * va.w * soft;
        o = vec4(mix(sk, vec3(0.95, 0.97, 1.0), 0.7) * m, m);
    } else {
        vec2 g = va.xy * 3.0 + fract(va.z) * 37.0; vec2 i = floor(g), f = fract(g); f = f * f * (3.0 - 2.0 * f);
        vec4 h = fract(sin(vec4(dot(i, vec2(127.1, 311.7)), dot(i + vec2(1.0, 0.0), vec2(127.1, 311.7)),
                                dot(i + vec2(0.0, 1.0), vec2(127.1, 311.7)), dot(i + vec2(1.0, 1.0), vec2(127.1, 311.7)))) * 43758.5453);
        float nz = mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y), m = exp(-r2 * 2.5) * (0.45 + 0.55 * nz);
        if (va.z < 2.0) { float al = m * va.w * soft * 0.42; o = vec4(mix(sk, vec3(0.9, 0.94, 0.98), 0.6) * al, al); }
        else {
            float ay = abs(uu.y), w = pow(max(1.0 - ay, 0.0), 1.6) * (0.75 + 0.35 * nz), sp = 1.0 - smoothstep(w * 0.55, w, abs(uu.x));
            float al = sp * (0.55 + 0.45 * nz) * smoothstep(1.0, 0.6, ay) * va.w * soft;
            o = vec4(mix(vc, vec3(1.0), 0.35) * al * 0.9, al * 0.25);
        }
    }
}
""")

# ---- Charge darkness (CDK_FS) ----
add("VKSPV_CDK_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { vec4 vw, zk, zk2, fid[2], ck; } u;
layout(set=0, binding=1) uniform sampler2D src;
layout(set=0, binding=2) uniform sampler2D dep;
layout(set=0, binding=3) uniform sampler2D st;
layout(location=0) out vec4 o;

float dist(vec2 p) { float d = texelFetch(dep, ivec2(clamp(p, vec2(0.0), u.vw.xy - 1.0)), 0).r; float k = (d * 65535.0 - u.zk.x) / u.zk.y; float v = (u.zk.w - k * u.zk2.y) / (k * u.zk2.x - u.zk.z); return (v != v || d >= 1.0) ? 1e9 : abs(v); }
bool sky(vec2 q) { float d = texelFetch(dep, ivec2(clamp(q, vec2(0.0), u.vw.xy - 1.0)), 0).r; return d >= 1.0 || d <= 0.0; }
float lum(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
bool fighter(float a) { int id = int(a * 255.0 + 0.5) & 127; int w = int(u.fid[id >> 6][(id >> 4) & 3] + 0.5); return ((w >> (id & 15)) & 1) != 0; }

void main() {
    if (u.ck.y > 0.5) { o = vec4(0.0, 0.0, 0.0, 1.0); return; }
    vec2 p = gl_FragCoord.xy; vec4 s0 = texelFetch(src, ivec2(p), 0); vec3 c = s0.rgb; bool fg = fighter(s0.a);
    if (sky(p)) {
        vec4 sr = texelFetch(st, ivec2(1, 0), 0);
        vec3 ex = sr.a > 0.5 ? max(c - sr.rgb, 0.0) : vec3(0.0), dk = mix(c, vec3(lum(c)) * vec3(0.5, 0.55, 0.8), 0.5) * 0.165;
        c = mix(c, dk + ex, u.ck.x);
    } else {
        float dd = dist(p), fd = fg && dd < u.ck.w * 3.0 ? 0.0 : smoothstep(u.ck.w, u.ck.w * 5.0, dd);
        c = mix(c, mix(c, vec3(lum(c)) * vec3(0.5, 0.55, 0.8), 0.5) * 0.16, fd * u.ck.x * 0.9);
    }
    o = vec4(c, 1.0);
}
""")

# ---- Animation event effects (AFX_FS / AFX_CAP_FS) ----
add("VKSPV_AFX_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo {
    vec4 lut[32];
    vec4 ocol[4];
    vec4 mcol[4];
    vec4 tcol[4];
    vec4 gsh[16];
    vec4 prm, zk, zk2, prj, vfl, vfc;
} u;
layout(set=0, binding=1) uniform sampler2D src;
layout(set=0, binding=2) uniform sampler2D g0;
layout(set=0, binding=3) uniform sampler2D g1;
layout(set=0, binding=4) uniform sampler2D g2;
layout(set=0, binding=5) uniform sampler2D g3;
layout(set=0, binding=6) uniform sampler2D dep;
layout(location=0) out vec4 o;

int who(float a) { int id = int(a * 255.0 + 0.5) & 127; return int(u.lut[id >> 2][id & 3] + 0.5); }
int whoat(vec2 q) { return who(texelFetch(src, ivec2(clamp(q, vec2(0.0), u.prm.zw - 1.0)), 0).a); }
float dist(vec2 q) { float d = texelFetch(dep, ivec2(clamp(q, vec2(0.0), u.prm.zw - 1.0)), 0).r; float k = (d * 65535.0 - u.zk.x) / u.zk.y; float v = (u.zk.w - k * u.zk2.y) / (k * u.zk2.x - u.zk.z); return (v != v || d >= 1.0) ? -1.0 : abs(v); }
vec3 vpos(vec2 q, float z) { return vec3((q.x - u.prj.x) / u.prj.z * z, (q.y - u.prj.y) / u.prj.w * z, z); }
vec3 side(vec2 p, vec2 d, float z0, int w) {
    vec2 a = p + d, b = p - d; float za = whoat(a) == w ? dist(a) : -1.0, zb = whoat(b) == w ? dist(b) : -1.0;
    bool ua = za > 0.0 && abs(za - z0) < z0 * 0.05, ub = zb > 0.0 && abs(zb - z0) < z0 * 0.05;
    if (ua && (!ub || abs(za - z0) <= abs(zb - z0))) return vpos(a, za) - vpos(p, z0);
    if (ub) return vpos(p, z0) - vpos(b, zb);
    return vec3(0.0);
}
float lm(vec2 q) { return dot(texelFetch(src, ivec2(clamp(q, vec2(0.0), u.prm.zw - 1.0)), 0).rgb, vec3(0.3, 0.59, 0.11)); }
vec3 metal(vec3 c, vec3 m, vec2 p, int w) {
    float l0 = dot(c, vec3(0.3, 0.59, 0.11)), sl = max(1.0, floor(u.prj.z / 434.0 + 0.5)) * 2.0;
    if (l0 < 0.035 && ((lm(p + vec2(sl, 0.0)) > 0.06 && lm(p - vec2(sl, 0.0)) > 0.06) || (lm(p + vec2(0.0, sl)) > 0.06 && lm(p - vec2(0.0, sl)) > 0.06))) return c;
    float z0 = u.prm.y > 0.5 ? dist(p) : -1.0;
    if (z0 <= 0.0) return min(m * (0.22 + 0.95 * pow(l0, 0.8)) + vec3(1.0) * smoothstep(0.5, 0.95, l0) * 0.6, vec3(1.0));
    float st = max(1.0, floor(u.prj.z / 434.0 + 0.5)) * 2.0;
    vec3 P = vpos(p, z0), V = normalize(-P), N = vec3(0.0);
    for (int i = 1; i <= 3; i++) {
        float r = st * float(i); vec3 dx = side(p, vec2(r, 0.0), z0, w), dy = side(p, vec2(0.0, r), z0, w);
        if (length(dx) > 0.0 && length(dy) > 0.0) { vec3 n = normalize(cross(dx, dy)); if (dot(n, V) < 0.0) n = -n; N += n; }
    }
    N = length(N) > 0.0 ? normalize(N) : V;
    vec3 L = normalize(vec3(-0.45, -0.75, -0.5)), H = normalize(L + V);
    float df = smoothstep(-0.35, 0.85, dot(N, L)), sp = pow(max(dot(N, H), 0.0), 10.0), fr = pow(1.0 - max(dot(N, V), 0.0), 2.5);
    vec3 sh = m * vec3(0.4, 0.46, 0.62), col = mix(sh, m * 0.92, df) + m * l0 * 0.06 + mix(m, vec3(1.0), 0.6) * (fr * 0.4 + sp * 0.28);
    if (u.vfl.w > 0.0) { vec3 lv = normalize(u.vfl.xyz - P); col += u.vfc.rgb * u.vfl.w * (0.35 + 0.65 * max(dot(N, lv), 0.0)); }
    return min(col, vec3(1.0));
}
vec3 ghost(sampler2D g, vec4 sh, int s, int w, vec3 c) {
    if (sh.w < 0.5 || w == s) return c;
    vec4 v = texelFetch(g, ivec2((gl_FragCoord.xy - sh.xy) * 0.5), 0);
    if (int(v.a * 8.0 + 0.5) != s) return c;
    vec3 t = u.tcol[s - 1].a > 1.5 ? mix(v.rgb, u.tcol[s - 1].rgb, 0.6) : mix(v.rgb, vec3(0.75, 0.85, 1.0), 0.18);
    return mix(c, t, sh.z);
}
void main() {
    vec2 p = gl_FragCoord.xy; vec4 s0 = texelFetch(src, ivec2(p), 0); vec3 c = s0.rgb; int w = who(s0.a);
    if (w > 0 && u.mcol[w - 1].a > 0.5) c = metal(c, u.mcol[w - 1].rgb, p, w);
    for (int s = 1; s <= 4; s++) if (u.tcol[s - 1].a > 0.5) {
        int k = (s - 1) * 4;
        c = ghost(g3, u.gsh[k + 3], s, w, c); c = ghost(g2, u.gsh[k + 2], s, w, c);
        c = ghost(g1, u.gsh[k + 1], s, w, c); c = ghost(g0, u.gsh[k], s, w, c);
    }
    if (u.prm.x > 0.0 && (w == 0 || u.ocol[w - 1].a < 0.05)) {
        int hs = 0;
        for (int i = 0; i < 8 && hs == 0; i++) { float a = float(i) * 0.7853982; int v = whoat(p + vec2(cos(a), sin(a)) * u.prm.x); if (v > 0 && u.ocol[v - 1].a > 0.05) hs = v; }
        if (hs == 0) for (int i = 0; i < 8 && hs == 0; i++) { float a = float(i) * 0.7853982 + 0.3926991; int v = whoat(p + vec2(cos(a), sin(a)) * u.prm.x * 0.55); if (v > 0 && u.ocol[v - 1].a > 0.05) hs = v; }
        if (hs > 0) {
            float wt = 0.0;
            for (int r = 1; r <= 3; r++) for (int i = 0; i < 12; i++) { float a = float(i) * 0.5235988 + float(r) * 0.4; if (whoat(p + vec2(cos(a), sin(a)) * u.prm.x * float(r) / 3.0) == hs) wt += 1.2 - float(r) * 0.3; }
            float hk = clamp(wt / 14.0, 0.0, 1.0); hk = hk * hk * (3.0 - 2.0 * hk); hk *= u.ocol[hs - 1].a;
            c = mix(c, u.ocol[hs - 1].rgb, hk * 0.85) + u.ocol[hs - 1].rgb * hk * 0.25;
        }
    }
    o = vec4(c, 1.0);
}
""")

add("VKSPV_AFX_CAP_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { vec4 lut[32]; vec4 on; } u;
layout(set=0, binding=1) uniform sampler2D src;
layout(location=0) out vec4 o;
void main() {
    vec4 s0 = texelFetch(src, ivec2(gl_FragCoord.xy * 2.0), 0);
    int id = int(s0.a * 255.0 + 0.5) & 127;
    int w = int(u.lut[id >> 2][id & 3] + 0.5);
    o = vec4(s0.rgb, w > 0 && u.on[w - 1] > 0.5 ? float(w) / 8.0 : 0.0);
}
""")

# ---- Absolute fighter outline pass (OL_FS) ----
add("VKSPV_OL_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { vec4 olp, olr, olm[2], olz[64]; } u;
layout(set=0, binding=1) uniform sampler2D col0;
layout(set=0, binding=2) uniform sampler2D dep0;
layout(set=0, binding=3) uniform sampler2D msk;
layout(location=0) out vec4 o;

bool gedge(ivec2 p) { vec4 c = texelFetch(msk, p, 0); uint g = uint(c.g * 255.0 + 0.5) >> 2, b = uint(c.b * 255.0 + 0.5) >> 3; return ((g | (b << 6)) & 255u) != 0u; }
float lin(float d) { return abs(u.olp.y / (d * 65535.0 - u.olp.x)); }
vec2 zr(int id) { vec4 v = u.olz[id >> 1]; return (id & 1) != 0 ? v.zw : v.xy; }
bool fighter(int id, float l) { int w = int(u.olm[id >> 6][(id >> 4) & 3]); if (((w >> (id & 15)) & 1) == 0) return false; vec2 z = zr(id); return l > z.x * 0.97 - 1.0 && l < z.y * 1.03 + 1.0; }
int idat(ivec2 p) { return int(texelFetch(col0, p, 0).a * 255.0 + 0.5) & 127; }

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), mx = ivec2(u.olr.yz) - 1;
    int id = idat(p); if (id == 0) discard;
    float lc = lin(texelFetch(dep0, p, 0).r); if (!fighter(id, lc)) discard;
    const vec2 D[8] = vec2[8](vec2(1,0), vec2(-1,0), vec2(0,1), vec2(0,-1), vec2(0.7071,0.7071), vec2(-0.7071,0.7071), vec2(0.7071,-0.7071), vec2(-0.7071,-0.7071));
    for (int i = 0; i < 8; i++) {
        ivec2 q = clamp(p + ivec2(round(D[i] * u.olr.x)), ivec2(0), mx), r = clamp(p - ivec2(round(D[i] * u.olr.x)), ivec2(0), mx);
        int iq = idat(q); float ln = lin(texelFetch(dep0, q, 0).r);
        if (iq != id) { if (!fighter(iq, ln) && ln - lc > u.olp.z * 4.0 && !gedge(p) && !gedge(q) && !gedge(clamp(p + (q - p) * 2, ivec2(0), mx))) { o = vec4(0.0, 1.0, 0.0, 1.0); return; } continue; }
        float lo = idat(r) == id ? lin(texelFetch(dep0, r, 0).r) : lc;
        if (2.0 * lc - lo - ln > u.olp.z) { o = vec4(0.0, 1.0, 0.0, 1.0); return; }
    }
    discard;
}
""")

# ---- Bars behind fighters (KK, BARS0, BARS1) ----
add("VKSPV_KK_FS", "frag", """
#version 450
layout(set=0, binding=1) uniform sampler2D a;
layout(location=0) out vec4 o;
void main() { vec4 A = texelFetch(a, ivec2(gl_FragCoord.xy), 0); o = vec4(vec3(lessThan(A.rgb, vec3(0.5))), A.a); }
""")

add("VKSPV_BARS0_FS", "frag", """
#version 450
layout(set=0, binding=1) uniform sampler2D a;
layout(set=0, binding=2) uniform sampler2D b;
layout(set=0, binding=3) uniform sampler2D p;
layout(set=0, binding=4) uniform sampler2D e;
layout(location=0) out vec4 o;
void main() {
    ivec2 q = ivec2(gl_FragCoord.xy);
    vec3 A = texelFetch(a, q, 0).rgb, P = texelFetch(p, q, 0).rgb, E = texelFetch(e, q, 0).rgb; vec4 B = texelFetch(b, q, 0);
    if (any(greaterThan(abs(A - B.rgb), vec3(0.5 / 255.0))) && all(lessThan(abs(P - B.rgb), vec3(0.5 / 255.0)))) o = vec4(mix(E, P, B.a), 1.0);
    else discard;
}
""")

add("VKSPV_BARS1_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { ivec4 p; } u;
layout(set=0, binding=1) uniform sampler2D a;
layout(set=0, binding=2) uniform sampler2D b;
layout(set=0, binding=3) uniform sampler2D p;
layout(set=0, binding=4) uniform sampler2D e;
layout(set=0, binding=5) uniform sampler2D k;
layout(location=0) out vec4 o;
void main() {
    ivec2 q = ivec2(gl_FragCoord.xy);
    vec3 A = texelFetch(a, q, 0).rgb, B = texelFetch(b, q, 0).rgb, P = texelFetch(p, q, 0).rgb, K = texelFetch(k, q, 0).rgb;
    vec3 w = (K - B) / (vec3(lessThan(A, vec3(0.5))) - A), c = B - A * w;
    if (!(any(greaterThan(abs(w - 1.0), vec3(0.01))) || any(greaterThan(abs(c), vec3(0.004)))) || any(greaterThan(abs(P - B), vec3(0.5 / 255.0)))) discard;
    o = u.p.x == 1 ? vec4(A, 1.0) : vec4(texelFetch(e, q, 0).rgb * clamp(w, 0.0, 1.0) + c, 1.0);
}
""")

# ---- FXAA ----
add("VKSPV_FXAA_FS", "frag", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { vec4 r; } u;
layout(set=0, binding=1) uniform sampler2D src;
layout(location=0) out vec4 o;
vec3 t(vec2 p) { return texture(src, clamp(p, vec2(0.5) * u.r.zw, (u.r.xy - 0.5) * u.r.zw)).rgb; }
void main() {
    vec2 px = u.r.zw, uv = gl_FragCoord.xy * px; const vec3 L = vec3(0.299, 0.587, 0.114);
    vec3 nw = t(uv + vec2(-1.0, -1.0) * px), ne = t(uv + vec2(1.0, -1.0) * px), sw = t(uv + vec2(-1.0, 1.0) * px), se = t(uv + vec2(1.0, 1.0) * px), m = t(uv);
    float lnw = dot(nw, L), lne = dot(ne, L), lsw = dot(sw, L), lse = dot(se, L), lm = dot(m, L);
    float lmin = min(lm, min(min(lnw, lne), min(lsw, lse))), lmax = max(lm, max(max(lnw, lne), max(lsw, lse)));
    vec2 dir = vec2(-((lnw + lne) - (lsw + lse)), (lnw + lsw) - (lne + lse));
    float red = max((lnw + lne + lsw + lse) * (0.25 / 8.0), 1.0 / 128.0), rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + red);
    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * px;
    vec3 a = 0.5 * (t(uv + dir * (1.0 / 3.0 - 0.5)) + t(uv + dir * (2.0 / 3.0 - 0.5)));
    vec3 b = a * 0.5 + 0.25 * (t(uv - dir * 0.5) + t(uv + dir * 0.5));
    float lb = dot(b, L);
    o = vec4((lb < lmin || lb > lmax) ? a : b, 1.0);
}
""")

# ---- Smooth motion (SM_MOT, SM_WARP, SM_WARP_MS) ----
add("VKSPV_SM_MOT_VS", "vert", """
#version 450
layout(location=0) in vec4 pos;
layout(location=1) in vec4 pv;
layout(location=0) out vec4 vp;
void main() { gl_Position = vec4(pos.x, pos.y, (pos.z + pos.w) * 0.5, pos.w); vp = pv; }
""")

add("VKSPV_SM_MOT_FS", "frag", """
#version 450
layout(location=0) in vec4 vp;
layout(set=0, binding=0, std140) uniform Ubo { vec4 vs; } u;
layout(location=0) out vec4 o;
void main() { vec2 q = (vp.xy / vp.z * 0.5 + 0.5) * u.vs.xy; o = vec4(gl_FragCoord.xy - q, vp.w, 1.0); }
""")

for name, mtype in [("VKSPV_SM_WARP_FS", "sampler2D"), ("VKSPV_SM_WARP_MS_FS", "sampler2DMS")]:
    add(name, "frag", f"""
#version 450
layout(set=0, binding=0, std140) uniform Ubo {{ vec4 lim_kk; ivec4 hud; }} u;
layout(set=0, binding=1) uniform {mtype} mot;
layout(set=0, binding=2) uniform sampler2D fin;
layout(set=0, binding=3) uniform sampler2D pre;
layout(set=0, binding=4) uniform sampler2D scn;
layout(location=0) out vec4 o;
vec3 mv(vec2 p) {{ return texelFetch(mot, ivec2(clamp(p, vec2(0.0), u.lim_kk.xy)), 0).xyz; }}
bool isHud(ivec2 p) {{ return u.hud.x != 0 && any(greaterThan(abs(texelFetch(pre, p, 0).rgb - texelFetch(scn, p, 0).rgb), vec3(0.6 / 255.0))); }}
void main() {{
    vec2 q = gl_FragCoord.xy; ivec2 iq = ivec2(q);
    if (isHud(iq)) {{ o = texelFetch(fin, iq, 0); return; }}
    vec3 m = mv(q); vec2 s = q + u.lim_kk.z * m.xy * m.z;
    m = mv(s); s = q + u.lim_kk.z * m.xy * m.z;
    ivec2 is = ivec2(clamp(s, vec2(0.0), u.lim_kk.xy));
    o = isHud(is) ? texelFetch(scn, is, 0) : texelFetch(fin, is, 0);
}}
""")

# ---- Planet explosion burst (PB_VS / PB_FS) ----
add("VKSPV_PB_VS", "vert", """
#version 450
layout(location=0) in vec3 p;
layout(location=1) in vec2 t;
layout(location=2) in vec4 c;
layout(set=0, binding=0, std140) uniform Ubo { mat4 m; ivec4 fl; } u;
layout(location=0) out vec2 vt;
layout(location=1) out vec4 vc;
void main() {
    vec4 q = u.m * vec4(p, 1.0);
    gl_Position = vec4(q.x, q.y, (q.z + q.w) * 0.5, q.w);
    vt = t; vc = c;
}
""")

add("VKSPV_PB_FS", "frag", """
#version 450
layout(location=0) in vec2 vt;
layout(location=1) in vec4 vc;
layout(set=0, binding=0, std140) uniform Ubo { mat4 m; ivec4 fl; } u;
layout(set=0, binding=1) uniform sampler2D s;
layout(location=0) out vec4 o;
void main() {
    vec4 x = (u.fl.y != 0 ? vec4(1.0) : texture(s, vt)) * vc;
    if (u.fl.x != 0 && x.a < 0.5 / 128.0) discard;
    o = clamp(x, 0.0, 1.0);
}
""")

# ---- Window presentation & touch controls (PRES_VS / PRES_FS / TOUCH_FS) ----
# Vulkan swapchain has (-1,-1) at top-left, (+1,+1) at bottom-right; PSP framebuffer row 0 is top!
add("VKSPV_PRES_VS", "vert", """
#version 450
layout(location=0) out vec2 uv;
void main() {
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
""")

add("VKSPV_PRES_FS", "frag", """
#version 450
layout(location=0) in vec2 uv;
layout(set=0, binding=0, std140) uniform Ubo {
    vec4 esc_tam; // xy = esc_uv, zw = tam_tex
    vec4 raz_tra; // xy = razon, zw = tramo
    vec4 nit_vel; // x = nitidez, y = velo
    ivec4 mod_bgr; // x = modo, y = bgr
} u;
layout(set=0, binding=1) uniform sampler2D lienzo;
layout(location=0) out vec4 salida;

vec3 tap(vec2 t) {
    vec2 esc_uv = u.esc_tam.xy, tam_tex = u.esc_tam.zw;
    return texture(lienzo, clamp(t, vec2(0.5), esc_uv * tam_tex - vec2(0.5)) / tam_tex).rgb;
}

void main() {
    vec2 esc_uv = u.esc_tam.xy, tam_tex = u.esc_tam.zw;
    vec2 razon = u.raz_tra.xy, tramo = u.raz_tra.zw;
    float nitidez = u.nit_vel.x, velo = u.nit_vel.y;
    int modo = u.mod_bgr.x, bgr = u.mod_bgr.y;

    vec2 u2 = vec2(tramo.x + uv.x * tramo.y, uv.y);
    vec2 tc = u2 * esc_uv * tam_tex;
    vec3 c;
    if (modo < 2) {
        c = texture(lienzo, u2 * esc_uv).rgb;
    } else if (razon.x > 1.25 || razon.y > 1.25) {
        int nx = int(min(ceil(razon.x), 4.0)), ny = int(min(ceil(razon.y), 4.0));
        vec2 paso = razon / vec2(float(nx), float(ny));
        vec2 base = tc - razon * 0.5 + paso * 0.5;
        c = vec3(0.0);
        for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) c += tap(base + vec2(float(x), float(y)) * paso);
        c /= float(nx * ny);
    } else {
        vec2 p = tc - 0.5; vec2 f = fract(p); vec2 b = floor(p) + 0.5;
        vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
        vec2 w12 = w1 + w2, t0 = b - 1.0, t12 = b + w2 / w12, t3 = b + 2.0;
        c = (tap(vec2(t0.x, t0.y)) * w0.x + tap(vec2(t12.x, t0.y)) * w12.x + tap(vec2(t3.x, t0.y)) * w3.x) * w0.y
          + (tap(vec2(t0.x, t12.y)) * w0.x + tap(vec2(t12.x, t12.y)) * w12.x + tap(vec2(t3.x, t12.y)) * w3.x) * w12.y
          + (tap(vec2(t0.x, t3.y)) * w0.x + tap(vec2(t12.x, t3.y)) * w12.x + tap(vec2(t3.x, t3.y)) * w3.x) * w3.y;
    }
    if (nitidez > 0.0) {
        vec2 d = max(razon, vec2(1.0));
        vec3 n = (tap(tc + vec2(d.x, 0.0)) + tap(tc - vec2(d.x, 0.0)) + tap(tc + vec2(0.0, d.y)) + tap(tc - vec2(0.0, d.y))) * 0.25;
        c = clamp(c + (c - n) * nitidez, 0.0, 1.0);
    }
    if (velo > 0.0) {
        vec2 d = vec2(esc_uv.x * tam_tex.x * 0.0025);
        vec3 b = vec3(0.0);
        for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) b += tap(tc + vec2(float(x), float(y)) * d);
        c = mix(c, b / 81.0 * 0.4, velo);
    }
    if (bgr == 1) c = c.bgr;
    salida = vec4(clamp(c, 0.0, 1.0), 1.0);
}
""")

# ---- Specialized FP16 presentation shaders (3-axis clamp, no 81-tap veil loop) ----
add("VKSPV_PRES_CR0_FS", "frag", """
#version 450
layout(location=0) in vec2 uv;
layout(set=0, binding=0, std140) uniform Ubo {
    vec4 off_scale; // xy = tc_off, zw = tc_scale
    vec4 inv_max;   // xy = inv_tex, zw = tc_max
    vec4 shp_nit;   // xy = sharp_d, z = nitidez
} u;
layout(set=0, binding=1) uniform mediump sampler2D lienzo;
layout(location=0) out mediump vec4 salida;
void main() {
    vec2 tc = u.off_scale.xy + uv * u.off_scale.zw;
    vec2 p = tc - 0.5; vec2 f = fract(p); vec2 b = floor(p) + 0.5;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 invt = u.inv_max.xy, tmx = u.inv_max.zw;
    vec2 u0 = clamp(b - 1.0, vec2(0.5), tmx) * invt;
    vec2 u12 = clamp(b + w2 / w12, vec2(0.5), tmx) * invt;
    vec2 u3 = clamp(b + 2.0, vec2(0.5), tmx) * invt;
    mediump vec2 mw0 = w0, mw12 = w12, mw3 = w3;
    mediump vec3 c = (texture(lienzo, vec2(u0.x, u0.y)).rgb * mw0.x + texture(lienzo, vec2(u12.x, u0.y)).rgb * mw12.x + texture(lienzo, vec2(u3.x, u0.y)).rgb * mw3.x) * mw0.y
                   + (texture(lienzo, vec2(u0.x, u12.y)).rgb * mw0.x + texture(lienzo, vec2(u12.x, u12.y)).rgb * mw12.x + texture(lienzo, vec2(u3.x, u12.y)).rgb * mw3.x) * mw12.y
                   + (texture(lienzo, vec2(u0.x, u3.y)).rgb * mw0.x + texture(lienzo, vec2(u12.x, u3.y)).rgb * mw12.x + texture(lienzo, vec2(u3.x, u3.y)).rgb * mw3.x) * mw3.y;
    salida = vec4(clamp(c, 0.0, 1.0), 1.0);
}
""")

add("VKSPV_PRES_CR1_FS", "frag", """
#version 450
layout(location=0) in vec2 uv;
layout(set=0, binding=0, std140) uniform Ubo {
    vec4 off_scale; // xy = tc_off, zw = tc_scale
    vec4 inv_max;   // xy = inv_tex, zw = tc_max
    vec4 shp_nit;   // xy = sharp_d, z = nitidez
} u;
layout(set=0, binding=1) uniform mediump sampler2D lienzo;
layout(location=0) out mediump vec4 salida;
void main() {
    vec2 tc = u.off_scale.xy + uv * u.off_scale.zw;
    vec2 p = tc - 0.5; vec2 f = fract(p); vec2 b = floor(p) + 0.5;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 invt = u.inv_max.xy, tmx = u.inv_max.zw;
    vec2 u0 = clamp(b - 1.0, vec2(0.5), tmx) * invt;
    vec2 u12 = clamp(b + w2 / w12, vec2(0.5), tmx) * invt;
    vec2 u3 = clamp(b + 2.0, vec2(0.5), tmx) * invt;
    mediump vec2 mw0 = w0, mw12 = w12, mw3 = w3;
    mediump vec3 c = (texture(lienzo, vec2(u0.x, u0.y)).rgb * mw0.x + texture(lienzo, vec2(u12.x, u0.y)).rgb * mw12.x + texture(lienzo, vec2(u3.x, u0.y)).rgb * mw3.x) * mw0.y
                   + (texture(lienzo, vec2(u0.x, u12.y)).rgb * mw0.x + texture(lienzo, vec2(u12.x, u12.y)).rgb * mw12.x + texture(lienzo, vec2(u3.x, u12.y)).rgb * mw3.x) * mw12.y
                   + (texture(lienzo, vec2(u0.x, u3.y)).rgb * mw0.x + texture(lienzo, vec2(u12.x, u3.y)).rgb * mw12.x + texture(lienzo, vec2(u3.x, u3.y)).rgb * mw3.x) * mw3.y;
    vec2 sd = u.shp_nit.xy;
    vec2 sm = clamp(tc - sd, vec2(0.5), tmx) * invt;
    vec2 sp = clamp(tc + sd, vec2(0.5), tmx) * invt;
    vec2 sc = clamp(tc, vec2(0.5), tmx) * invt;
    mediump vec3 n = (texture(lienzo, vec2(sp.x, sc.y)).rgb + texture(lienzo, vec2(sm.x, sc.y)).rgb
                    + texture(lienzo, vec2(sc.x, sp.y)).rgb + texture(lienzo, vec2(sc.x, sm.y)).rgb) * 0.25;
    mediump float nit = u.shp_nit.z;
    salida = vec4(clamp(c + (c - n) * nit, 0.0, 1.0), 1.0);
}
""")

add("VKSPV_PRES_BIL_FS", "frag", """
#version 450
layout(location=0) in vec2 uv;
layout(set=0, binding=0, std140) uniform Ubo {
    vec4 off_scale; // xy = tc_off, zw = tc_scale
    vec4 inv_max;   // xy = inv_tex, zw = tc_max
    vec4 shp_nit;   // xy = sharp_d, z = nitidez
} u;
layout(set=0, binding=1) uniform mediump sampler2D lienzo;
layout(location=0) out mediump vec4 salida;
void main() {
    vec2 tc = u.off_scale.xy + uv * u.off_scale.zw;
    vec2 invt = u.inv_max.xy, tmx = u.inv_max.zw;
    mediump vec3 c = texture(lienzo, tc * invt).rgb;
    mediump float nit = u.shp_nit.z;
    if (nit > 0.0) {
        vec2 sd = u.shp_nit.xy;
        vec2 sm = clamp(tc - sd, vec2(0.5), tmx) * invt;
        vec2 sp = clamp(tc + sd, vec2(0.5), tmx) * invt;
        vec2 sc = clamp(tc, vec2(0.5), tmx) * invt;
        mediump vec3 n = (texture(lienzo, vec2(sp.x, sc.y)).rgb + texture(lienzo, vec2(sm.x, sc.y)).rgb
                        + texture(lienzo, vec2(sc.x, sp.y)).rgb + texture(lienzo, vec2(sc.x, sm.y)).rgb) * 0.25;
        c = clamp(c + (c - n) * nit, 0.0, 1.0);
    }
    salida = vec4(c, 1.0);
}
""")

add("VKSPV_TOUCH_FS", "frag", """
#version 450
layout(location=0) in vec2 uv;
layout(set=0, binding=0, std140) uniform Ubo {
    vec4 cra; // xy = c, z = r, w = aspect
    vec4 col;
    ivec4 sym;
} u;
layout(location=0) out vec4 salida;
float band(float d, float w) { return 1.0 - smoothstep(w - 0.0025, w + 0.0025, abs(d)); }
void main() {
    vec2 c = u.cra.xy; float r = u.cra.z, aspect = u.cra.w; int sym = u.sym.x;
    vec2 d = vec2(uv.x * aspect - c.x, uv.y - c.y); float l = length(d);
    if (sym == 5) { d.x = max(abs(d.x) - r * 0.6, 0.0); l = length(d); }
    float edge = smoothstep(r + 0.002, r - 0.002, l);
    if (edge <= 0.0) discard;
    float a = 0.28 * edge + 0.72 * band(l - r * 0.93, r * 0.07);
    float t = r * 0.075, g = 0.0;
    if (sym == 1) { vec2 q = d / r; float k = max(max(q.y, dot(q, vec2(0.866, -0.5))), dot(q, vec2(-0.866, -0.5))) - 0.24; g = band(k * r, t); }
    else if (sym == 2) g = band(l - r * 0.4, t);
    else if (sym == 3) { vec2 q = abs(d); g = (max(q.x, q.y) < r * 0.42) ? max(band((q.x - q.y) * 0.7071, t), 0.0) : 0.0; }
    else if (sym == 4) { vec2 q = abs(d); g = band(max(q.x, q.y) - r * 0.34, t); }
    else if (sym == 6) { vec2 q = abs(d); g = q.x < r * 0.45 && (q.y < t * 1.3 || abs(q.y - r * 0.28) < t * 1.3) ? 1.0 : 0.0; }
    a = max(a, g);
    salida = vec4(u.col.rgb, u.col.a * a);
}
""")

# ---- F1 Menu / Overlay / FPS UI Quads (UI_VS / UI_FS) ----
add("VKSPV_UI_VS", "vert", """
#version 450
layout(set=0, binding=0, std140) uniform Ubo { vec4 r; vec4 k; } u;
layout(location=0) out vec2 uv;
void main() {
    int i = gl_VertexIndex;
    vec2 c = vec2(i == 1 || i == 2 || i == 4 ? 1.0 : 0.0, i == 2 || i == 4 || i == 5 ? 1.0 : 0.0);
    uv = c;
    gl_Position = vec4(mix(u.r.x, u.r.z, c.x), mix(u.r.y, u.r.w, c.y), 0.0, 1.0);
}
""")

add("VKSPV_UI_FS", "frag", """
#version 450
layout(location=0) in vec2 uv;
layout(set=0, binding=0, std140) uniform Ubo { vec4 r; vec4 k; } u;
layout(set=0, binding=1) uniform sampler2D t;
layout(location=0) out vec4 o;
void main() { o = texture(t, uv) * vec4(u.k.rgb * u.k.a, u.k.a); }
""")

# ---- GPU Resident Mesh Transform Compute Shader (exact port of GR_VS, writes VtxGL directly) ----
add("VKSPV_GR_CS", "comp", """
#version 450
layout(local_size_x = 64) in;

layout(push_constant) uniform PushGr {
    int tmv;
    int np;
    int cbase;
    int bbase;
    uint nv;
    uint gpBase;
    uint outBase;
    uint pad2;
    vec4 tu[6];
} pc;

layout(set=0, binding=0, std430) readonly buffer GmBuf { vec4 gm[]; };
layout(set=0, binding=1, std430) readonly buffer GpBuf { vec4 gp[]; };
layout(set=0, binding=2, std430) writeonly buffer OutBuf { float outV[]; };

vec3 m43(vec4 a, vec4 b, vec4 c, vec3 p, float w) {
    return vec3(p.x*a.x + p.y*a.w + p.z*b.z + w*c.y,
                p.x*a.y + p.y*b.x + p.z*b.w + w*c.z,
                p.x*a.z + p.y*b.y + p.z*c.x + w*c.w);
}
vec4 P(int i) { return gp[pc.gpBase + uint(i)]; }
vec4 C(int i) { return gp[pc.gpBase + uint(i)]; }
uint pk(vec4 c) { uvec4 u = uvec4(c); return u.x | (u.y << 8) | (u.z << 16) | (u.w << 24); }
float rh(float f) { return f >= 0.0 ? floor(f + 0.5) : -floor(-f + 0.5); }
uint pn(vec3 v) {
    ivec3 i = ivec3(rh(clamp(v.x, -1.0, 1.0) * 127.0),
                    rh(clamp(v.y, -1.0, 1.0) * 127.0),
                    rh(clamp(v.z, -1.0, 1.0) * 127.0));
    return uint(i.x & 255) | (uint(i.y & 255) << 8) | (uint(i.z & 255) << 16);
}
uint light(int cb, bool hc, vec4 vc, vec3 w, vec3 n) {
    vec4 c0 = C(cb); int mu = int(c0.x);
    vec3 mamb = (hc && (mu & 1) != 0) ? vc.rgb : C(cb + 1).rgb;
    vec3 mdif = (hc && (mu & 2) != 0) ? vc.rgb : C(cb + 2).rgb;
    float al = (hc && (mu & 1) != 0) ? vc.a : c0.y;
    if (c0.z < 0.5) return hc ? pk(vc) : pk(vec4(mamb, al));
    float nl2 = dot(n, n); bool nn = nl2 < 1e-12; if (!nn) n *= 1.0 / sqrt(nl2); if (c0.w > 0.5) n = -n;
    vec3 ma = mamb * (1.0 / 255.0), md = mdif * (1.0 / 255.0); vec4 c3 = C(cb + 3);
    vec3 acc = c3.xyz * ma + C(cb + 4).xyz;
    for (int l = 0; l < 4; l++) {
        int b = cb + 9 + 6 * l; vec4 L0 = C(b); if (L0.x < 0.5) continue;
        vec4 L1 = C(b + 1); vec3 ld = L1.xyz; float ll = 1.0; int ty = int(L0.y);
        if (ty != 0) { ld -= w; float l2 = dot(ld, ld); if (l2 < 1e-12) continue; ll = sqrt(l2); ld *= 1.0 / ll; }
        float d = nn ? 1.0 : clamp(dot(n, ld), 0.0, 1.0); float sc = 1.0;
        if (ty != 0 && c3.w > 0.5) {
            vec4 L2 = C(b + 2); float den = L2.x + L2.y * ll + L2.z * ll * ll; sc = den > 0.0 ? 1.0 / den : 0.0; sc = sc > 0.0 ? min(sc, 1.0) : 0.0;
            if (ty == 2) { float sp = L1.w > 0.0 ? dot(C(b + 3).xyz, ld) / L1.w : 0.0; sc *= sp >= L0.w ? (L0.z > 0.0 ? pow(max(sp, 0.0), L0.z) : 1.0) : 0.0; }
        }
        acc += sc * (C(b + 4).xyz * ma + d * C(b + 5).xyz * md);
    }
    return pk(vec4(floor(clamp(acc, 0.0, 1.0) * 255.0), al));
}

void main() {
    uint gid = gl_GlobalInvocationID.x;
    if (gid >= pc.nv) return;
    int id = int(gid);
    int lo = 0, hi = pc.np - 1;
    while (lo < hi) {
        int mid = (lo + hi + 1) >> 1;
        if (int(P(mid * 52 + 46).x) <= id) lo = mid; else hi = mid - 1;
    }
    vec4 k46 = P(lo * 52 + 46);
    int pb = lo * 52;
    int mv = (int(k46.y) + id - int(k46.x)) * 7;
    vec4 m0 = gm[mv], m1 = gm[mv + 1], mc = gm[mv + 4];
    vec3 p = m0.xyz, n = m1.xyz;
    vec3 tn = vec3(0.0); float ts = 0.0;
    vec2 tuv = vec2(m0.w, m1.w);
    bool hc = mc.x >= 0.0;
    bool hn = dot(n, n) > 0.0;
    vec4 k41 = P(pb + 41); int nw = int(k41.z), cb = pc.cbase + int(k41.w) * 36;
    vec4 k47 = P(pb + 47);
    if (k47.x > 0.5) {
        vec4 m5 = gm[mv + 5];
        tn = m5.xyz; ts = m5.w;
    }
    if (nw > 0) {
        vec4 w0 = gm[mv + 2], w1 = gm[mv + 3];
        float ws[8] = float[8](w0.x, w0.y, w0.z, w0.w, w1.x, w1.y, w1.z, w1.w);
        vec4 a = vec4(0.0), b = vec4(0.0), c = vec4(0.0);
        for (int i = 0; i < 8; i++) { if (i >= nw) break; float w = ws[i]; if (w == 0.0) continue; a += P(pb + 3 * i) * w; b += P(pb + 3 * i + 1) * w; c += P(pb + 3 * i + 2) * w; }
        p = m43(a, b, c, p, 1.0); n = m43(a, b, c, n, 0.0);
        if (k47.x > 0.5) tn = m43(a, b, c, tn, 0.0);
    } else if (nw < 0) {
        vec4 w0 = gm[mv + 2], w1 = gm[mv + 3], gi = gm[mv + 6];
        int gb = pc.bbase + int(k46.z);
        float ws[8] = float[8](w0.x, w0.y, w0.z, w0.w, w1.x, w1.y, w1.z, w1.w);
        vec4 a = vec4(0.0), b = vec4(0.0), c = vec4(0.0);
        for (int i = 0; i < 8; i++) { float w = ws[i]; if (w == 0.0) continue; int pr = int(gi[i >> 1]); int j = gb + 3 * ((i & 1) == 0 ? (pr & 511) : (pr >> 9)); a += P(j) * w; b += P(j + 1) * w; c += P(j + 2) * w; }
        p = m43(a, b, c, p, 1.0); n = m43(a, b, c, n, 0.0);
        if (k47.x > 0.5) tn = m43(a, b, c, tn, 0.0);
    }
    vec3 wp = m43(P(pb + 24), P(pb + 25), P(pb + 26), p, 1.0);
    vec3 wn = m43(P(pb + 24), P(pb + 25), P(pb + 26), n, 0.0);
    uint col = light(cb, hc, mc, wp, wn);
    vec3 vi = m43(P(pb + 27), P(pb + 28), P(pb + 29), wp, 1.0);
    vec4 o = P(pb + 30) * vi.x + P(pb + 31) * vi.y + P(pb + 32) * vi.z + P(pb + 33);
    vec4 k37 = P(pb + 37), k38 = P(pb + 38), k39 = P(pb + 39), k40 = P(pb + 40), k42 = P(pb + 42), k43 = P(pb + 43);
    o.x *= k37.x; o.y *= k37.y;
    if (k38.z > 0.5) { o.x = o.x * k37.z + k38.x * o.w; o.y = o.y * k37.w + k38.y * o.w; }
    if (k38.w > 0.5) { o.x = o.x * k39.x + k39.y * o.w; o.y = o.y * k39.x + k39.z * k39.w * o.w; }
    vec4 c4 = C(cb + 4), c5 = C(cb + 5), c6 = C(cb + 6), c7 = C(cb + 7), c8 = C(cb + 8);
    vec2 uv;
    if (int(c4.w) == 1) {
        int src = int(c7.w); vec3 q;
        if (src == 0) q = p; else if (src == 1) q = vec3(tuv, 0.0); else { q = n; if (src == 2) { float l = length(q); if (l > 1e-8) q /= l; } }
        vec3 g = m43(P(pb + 34), P(pb + 35), P(pb + 36), q, 1.0); float s = g.x, r = g.y;
        if (pc.tmv != 1 && (g.z > 1e-8 || g.z < -1e-8)) { s /= g.z; r /= g.z; }
        if (pc.tmv == 2) { s = tuv.x; r = tuv.y; }
        if (pc.tmv == 3) { s = s * c8.x + c8.z; r = r * c8.y + c8.w; }
        uv = vec2(s * k41.x, r * k41.y);
    } else uv = vec2((tuv.x * c8.x + c8.z) * k41.x, (tuv.y * c8.y + c8.w) * k41.y);
    vec4 o_pos; vec2 o_uv;
    if (o.w > 1e-4) {
        float iw = 1.0 / o.w;
        float sx = (c6.x + c7.x * o.x * iw - c5.x) * c5.z;
        float sy = (c6.y + c7.y * o.y * iw - c5.y) * c5.z;
        float sz = c6.z + c7.z * o.z * iw;
        if (c5.w > 0.0) { int zf = int(c6.w); if (zf == 6 || zf == 7) sz += c5.w; else if (zf == 4 || zf == 5) sz -= c5.w; }
        float w = (iw > 1e-20 || iw < -1e-20) ? 1.0 / iw : 1.0;
        o_pos = vec4((2.0 * sx / k40.x - 1.0) * w, (2.0 * sy / k40.y - 1.0) * w, (2.0 * (sz / 65535.0) - 1.0) * w, w);
        o_uv = vec2((uv.x * iw * w) / k40.z, (uv.y * iw * w) / k40.w);
    } else {
        o_pos = vec4((2.0 * k43.x / k40.x - 1.0) * o.w + 2.0 * k42.x / k40.x * o.x,
                     (2.0 * k43.y / k40.y - 1.0) * o.w + 2.0 * k42.y / k40.y * o.y,
                     (2.0 * k43.z / 65535.0 - 1.0) * o.w + 2.0 * k42.z / 65535.0 * o.z, o.w);
        o_uv = vec2(uv.x / k40.z, uv.y / k40.w);
    }
    uint o_col = col;
    float o_tl = -9.0, o_tf = k42.w;
    uint o_tint = 0u, o_ext = uint(P(pb + 46).w) << 24, o_tp = 0u;
    vec4 k44 = P(pb + 44);
    float o_wd = k44.y > 0.5 ? dot(P(pb + 45).xyz, vi) + P(pb + 45).w : -1e4;
    float o_wc = k44.z, o_wet = k44.x, o_wpad = 0.0;
    uint o_nrm = 0u, o_lgt = 0u;
    vec4 o_p = vec4(vi, k43.w);
    if (k47.x > 0.5) {
        vec4 k48 = P(pb + 48), k49 = P(pb + 49), k50 = P(pb + 50), k51 = P(pb + 51);
        o_lgt = uint(k47.w) | (uint(k48.w) << 16);
        o_tint = uint(k51.x) | (uint(k51.y) << 16);
        o_tp = uint(k51.z) | (uint(k51.w) << 16);
        o_tf = -9.0; o_p.w = 0.0;
        float pl = length(vi); bool ok = pl >= 1e-12; vec3 N = vec3(0.0); vec3 vv = ok ? -vi / pl : vec3(0.0);
        bool own = false;
        if (pc.tu[0].y > 0.5 && k47.z > 0.5 && hn) {
            vec3 q = m43(P(pb + 27), P(pb + 28), P(pb + 29), wn, 0.0); float ql = length(q);
            if (ql > 1e-9) { q /= ql; N = vec3(rh(clamp(q.x, -1.0, 1.0) * 127.0), rh(clamp(q.y, -1.0, 1.0) * 127.0), rh(clamp(q.z, -1.0, 1.0) * 127.0)) / 127.0; own = true; }
        }
        if (!own && ts >= 1.0) {
            vec3 q = m43(P(pb + 27), P(pb + 28), P(pb + 29), m43(P(pb + 24), P(pb + 25), P(pb + 26), tn, 0.0), 0.0); float ql = length(q);
            if (ql > 1e-12 && ok) {
                q /= ql; float d = dot(q, vv), sa = max(ts - 1.0, 1e-3); vec3 la = q - d * vv;
                N = pc.tu[3].w > 1.5 ? q : pc.tu[3].w > 0.5 ? (d < 0.0 ? -q : q) : la * clamp(d / sa, -1.0, 1.0) + vv * max(abs(d), 0.5 * sa);
            }
        }
        float nl = length(N);
        if (nl >= 1e-12 && ok) {
            N /= nl;
            vec3 l = k48.xyz + pc.tu[0].z * vv; float ll = length(l);
            o_tl = ll > 1e-6 ? dot(N, l) / ll : 0.0;
            o_tf = dot(N, vv) + (k47.y > 0.5 ? 4.0 : 0.0);
            o_nrm = pn(N);
            vec3 ex = vec3(0.0); float bs = 0.0, vs = 0.0;
            if (pc.tu[0].x < 0.5 && k49.w > 0.5) { float b = (pc.tu[0].w - dot(N, k49.xyz)) / (1.0 + pc.tu[0].w); if (b > 0.0) { vec3 q = k50.rgb * b * pc.tu[1].x; ex += q; bs += q.r + q.g + q.b; } }
            if (pc.tu[1].y > 0.0 && pc.tu[0].x < 0.5) { float d = dot(N, pc.tu[2].xyz); if (d > 0.0) { vec3 q = pc.tu[3].rgb * pc.tu[1].y * d; ex += q; vs += q.r + q.g + q.b; } }
            if (pc.tu[1].z > 0.0) { vec3 dd = pc.tu[4].xyz - vi; float d = length(dd); float wr = d > 1e-6 ? dot(N, dd) / d * 0.5 + 0.5 : 1.0; float at = pc.tu[1].z * wr / (1.0 + d * d / (pc.tu[1].w * pc.tu[1].w)) * (pc.tu[0].x > 0.5 ? pc.tu[2].w : 1.0); vec3 q = pc.tu[5].rgb * at; ex += q; vs += q.r + q.g + q.b; }
            uvec3 e = uvec3(clamp(ivec3(ex * 255.0 + 0.5), 0, 255)); uint pk2 = e.x | (e.y << 8) | (e.z << 16);
            if (bs > 0.0) pk2 |= uint(int(bs / (bs + vs) * 255.0 + 0.5)) << 24;
            o_ext = pk2;
        }
    }
    uint base = (pc.outBase + gid) * 22u;
    outV[base + 0u]  = o_pos.x;
    outV[base + 1u]  = o_pos.y;
    outV[base + 2u]  = o_pos.z;
    outV[base + 3u]  = o_pos.w;
    outV[base + 4u]  = o_uv.x;
    outV[base + 5u]  = o_uv.y;
    outV[base + 6u]  = uintBitsToFloat(o_col);
    outV[base + 7u]  = o_tl;
    outV[base + 8u]  = o_tf;
    outV[base + 9u]  = uintBitsToFloat(o_tint);
    outV[base + 10u] = uintBitsToFloat(o_ext);
    outV[base + 11u] = uintBitsToFloat(o_tp);
    outV[base + 12u] = o_wd;
    outV[base + 13u] = o_wc;
    outV[base + 14u] = o_wet;
    outV[base + 15u] = o_wpad;
    outV[base + 16u] = uintBitsToFloat(o_nrm);
    outV[base + 17u] = uintBitsToFloat(o_lgt);
    outV[base + 18u] = o_p.x;
    outV[base + 19u] = o_p.y;
    outV[base + 20u] = o_p.z;
    outV[base + 21u] = o_p.w;
}
""")

def compile_all():
    out_lines = [
        "// Auto-generated by tools/compile_vk_shaders.py (glslangValidator -V --target-env vulkan1.1). Do not edit by hand.",
        "#pragma once",
        "#include <cstdint>",
        ""
    ]
    total_bytes = 0
    with tempfile.TemporaryDirectory() as td:
        for name, stage, src in SHADERS:
            in_path = os.path.join(td, f"{name}.{stage}")
            spv_path = os.path.join(td, f"{name}.spv")
            with open(in_path, "w") as f:
                f.write(src)
            r = subprocess.run(
                ["glslangValidator", "-V", "--target-env", "vulkan1.1", "-S", stage, in_path, "-o", spv_path],
                capture_output=True, text=True
            )
            if r.returncode != 0:
                print(f"FAILED compiling {name} ({stage}):")
                print(r.stdout)
                print(r.stderr)
                sys.exit(1)
            data = open(spv_path, "rb").read()
            assert len(data) % 4 == 0
            words = struct.unpack(f"<{len(data)//4}I", data)
            total_bytes += len(data)
            out_lines.append(f"static const uint32_t {name}[{len(words)}] = {{")
            for i in range(0, len(words), 12):
                chunk = ", ".join(f"0x{w:08x}u" for w in words[i:i+12])
                out_lines.append(f"    {chunk},")
            out_lines.append("};")
            out_lines.append("")
    with open(OUT, "w") as f:
        f.write("\n".join(out_lines))
    print(f"Compiled {len(SHADERS)} Vulkan SPIR-V shaders -> {OUT} ({total_bytes / 1024.0:.1f} KB)")

if __name__ == "__main__":
    compile_all()
