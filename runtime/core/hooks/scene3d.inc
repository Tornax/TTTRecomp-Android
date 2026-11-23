// item 81: BT3 style select with the select 3D view on: the model of each side standing in one stage scene (viewer owner 5)
struct ScModel { int r = 0, obj = -1, sys = -1, col = 0, dmg = 0, req = 0, menu = -1, phase = 0, tries = 0; uint32_t buf = 0; uint64_t tp_t = 0; bool probed = false, fall = false, tp = false, hold = false, gone = false; float base = 1.0f; };
struct ScSide { int want = -1, wcol = 0, wdmg = 0; bool pend = false, ret = false; uint32_t done = 0; ScModel cur, nxt; S3dPose ps; };
static ScSide sc_s[2];
static bool sc_on = false, sc_new = false;
static int sc_seen = -999, sc_map = -1;
static uint32_t sc_rec[2][2] = {{0, 0}, {0, 0}}, sc_seq = 0;   // one record per model: the object keeps its record (obj+0x10)
static bool sc_drawn = false;
static float sc_cam[3] = {0, 0, 0}, sc_xs = 0.21f, sc_t0 = 0.152f, sc_top = 0.04f, sc_bot = 0.04f, sc_turn = 0.35f, sc_dn = 0.20f;   // TTT_SEL3D_SCENE=xs,t0,top,bot,turn,dn
static uint64_t sc_t = 0;
static std::vector<uint32_t> sc_late;
static bool sc_blocks() { return sm.on && s3d_enabled() && !gen_run; }
static bool sc_live() { return sc_on && cv_owner() == 5 && !cv.map_wait; }
static bool sc_ready() { return sc_live() && sc_drawn; }
static void sc_mark() { sc_seen = s3d_frame; }
static int sc_slot(uint32_t ent) {   // fighter marker of a scene model: its side, the hidden new one 2 + side (object ids pass 7)
    if (!sc_on) return -1;
    for (int k = 0; k < 2; k++) {
        if (sc_s[k].cur.obj >= 0 && cv_objp(sc_s[k].cur.obj) == ent) return k;
        if (sc_s[k].nxt.obj >= 0 && cv_objp(sc_s[k].nxt.obj) == ent) return 2 + k;
    }
    return -1;
}
static int sc_lip_sys(uint32_t ent) {
    if (!sc_on) return -1;
    for (int k = 0; k < 2; k++) if (sm.vis[k] == sm_voice_k && sc_s[k].cur.obj >= 0 && cv_objp(sc_s[k].cur.obj) == ent) return sc_s[k].cur.sys;
    return -1;
}
static bool sc_lv1(uint32_t ent) {
    for (auto& s : sc_s) for (const ScModel* m : {&s.cur, &s.nxt}) if (m->dmg == 1 && m->obj >= 0 && cv_objp(m->obj) == ent) return true;
    return false;
}
static void sc_free(const Ctx& c, ScModel& m, bool reading = false) {
    if (m.obj >= 0) mpm_call(c, 0x089AE1FCu, (uint32_t)m.obj);
    if (m.buf && reading) sc_late.push_back(m.buf);
    else if (m.buf) mpm_call(c, 0x089BFDB0u, m.buf);
    m = ScModel();
}
static void sc_close(const Ctx& c, const char* why) {
    for (auto& s : sc_s) { sc_free(c, s.cur); sc_free(c, s.nxt, s.pend); s.want = -1; s.pend = false; s.ps.blend = 0; }
    if (cv_owner() == 5) cv_term(c);
    { Ctx c2 = c; s3d_mark_list(c2, 0x00F40000u, 0); }
    sc_on = false; sc_drawn = false;
    printf("scene3d: cerrada (%s)\n", why); fflush(stdout);
}
static void sc_load(const Ctx& c, int k) {
    ScSide& s = sc_s[k];
    sc_free(c, s.nxt);
    ScModel& x = s.nxt;
    x.r = s.cur.obj >= 0 ? s.cur.r ^ 1 : 0;
    x.menu = s.want; x.sys = s3d_sys_of_menu(s.want); x.req = s.wdmg;
    if (x.sys < 0) return;
    int nc = psp_col_count(x.sys);
    x.col = std::max(0, std::min(s.wcol, (nc > 0 ? nc : 1) - 1));
    uint32_t idx = mpm_call(c, 0x089C6CA0u, (uint32_t)x.sys, (uint32_t)x.col) & 0xFFFFu, d = 0;
    x.dmg = s.wdmg == 2 ? (psp_disc_dmg(idx, &d) ? 2 : 0) : s.wdmg == 1 && psp_disc_lv1(idx) ? 1 : 0;
    if (x.dmg == 2) idx = d;
    bool same = s.cur.sys == x.sys && s.cur.obj >= 0;   // a colour or costume change of the same character: no entrance
    x.fall = !s.ret && !same && s3d_fall && s3d_fmode != 2 && s3d_entry() != 1;
    x.tp = !s.ret && !same && s3d_entry() == 1;
    if (x.tp && s.cur.obj >= 0 && s.cur.phase == 2 && !s.cur.hold && !s.cur.gone) { tp_req(c, s.cur.obj, 0, false); s.cur.gone = true; }   // the shown one vanishes while the new one loads
    s.ret = false;
    psp_disc_hold(idx, true);
    uint32_t sz = mpm_call(c, 0x08831CACu, idx);
    x.buf = mpm_call(c, 0x08852854u, idx, 0, 0);
    static int logs = 0;
    if (logs++ < 40 || !x.buf) { printf("scene3d: lado %d: menu %d, personaje %d, color %d, traje %d, entrada %u%s%s\n", k, x.menu, x.sys, x.col + 1, x.dmg, idx, x.fall ? ", con caida" : "", x.buf ? "" : ", no se pudo leer"); fflush(stdout); }
    if (!x.buf) return;
    uint32_t rc = sc_rec[k][x.r];
    for (uint32_t o = 0; o < 0x40; o += 4) psp_s32(rc + o, 0);
    psp_s32(rc, x.buf); psp_s32(rc + 4, sz); psp_s32(rc + 8, idx);
    s.pend = true;
}
static void sc_create(const Ctx& c, int k) {
    ScModel& m = sc_s[k].nxt;
    sc_s[k].pend = false;
    cv_flags();
    int id = (int)mpm_call(c, 0x089AE0A4u, 2, sc_rec[k][m.r], 1, 0xFFFFFFFFu);
    uint32_t o = cv_objp(id);
    if (!o) { printf("scene3d: lado %d: no se pudo crear el objeto (id %d)\n", k, id); fflush(stdout); sc_free(c, m); return; }
    m.obj = id;
    uint32_t an = psp_l32(o + 0x738 + 4 * 7);
    if ((!an || !psp_l16(an + 2)) && s3d_idle) psp_s32(o + 0x738 + 4 * 7, s3d_idle);
    if (psp_l32(o + 0x738 + 4 * 7)) mpm_call(c, 0x089B14C8u, o, 7, 2);
    m.base = cv_rf(o + 0xCA0) * 0.5f;
    cv_wf(o + 0xCA0, m.base);
}
// side k stands at x, turned toward the centre (object transform +0x950 position, +0x960 angles, rebuilt by 0x089B2740)
static void sc_place(const Ctx& c, uint32_t o, int k, float x) {
    cv_wf(o + 0x950, x); cv_wf(o + 0x954, 0.0f); cv_wf(o + 0x958, 0.0f);
    cv_wf(o + 0x960, 0.0f); cv_wf(o + 0x964, k == 0 ? -sc_turn : sc_turn); cv_wf(o + 0x968, 0.0f);
    mpm_call(c, 0x089B2740u, o);
}
// once per frame from the pad read, after the select's tick
static void sc_tick(const Ctx& c) {
    if (!sc_late.empty() && mpm_call(c, 0x08852768u) == 1) { for (uint32_t b : sc_late) mpm_call(c, 0x089BFDB0u, b); sc_late.clear(); }
    bool want = sc_blocks() && s3d_frame - sc_seen <= 3;
    bool pend = sc_s[0].pend || sc_s[1].pend;
    if (sc_on && !want) { if (!cv_busy()) sc_close(c, sm.on ? "opcion apagada" : "seleccion terminada"); return; }
    if (!want) return;
    if (!sc_on) {
        if (cv_owner() != 0) return;
        if (!s3d_files) { s3d_files = true; s3d_fall = s3d_file("fall_land.anm"); s3d_idle = s3d_file("stand_loop.anm"); s3d_cfg(); }
        static bool cfg = false;
        if (!cfg) { cfg = true; if (const char* e = getenv("TTT_SEL3D_SCENE")) sscanf(e, "%f,%f,%f,%f,%f,%f", &sc_xs, &sc_t0, &sc_top, &sc_bot, &sc_turn, &sc_dn); }
        if (!sc_rec[0][0]) for (auto& r : sc_rec) for (auto& q : r) q = psp_reserve(0x40);
        int st = (int)psp_l32(sm.w + 0xB8 + 0x214), base = psp_stage_base();
        auto map_of = [&](int i) { return i >= 0 && i < 10 ? 0x495 + 2 * i : i >= 10 && base >= 0 ? base + 2 * (i - 10) : -1; };
        int m = map_of(st);
        uint32_t sz = m > 0 ? mpm_call(c, 0x08831CACu, (uint32_t)m) : 0;
        if (!sz || sz > 0x400000u) { st = 0; m = map_of(0); }
        cv_init(c, m, 5);
        sc_on = true; sc_map = st; sc_t = 0; sc_new = true;
        for (auto& s : sc_s) { s.want = -1; s.pend = false; s.ret = sm_t0 < 0; s.ps.blend = 0; }
        printf("scene3d: abierta, mapa %d (entrada %d)%s, separacion %.3f, encuadre %.3f, giro %.2f\n", st, m, sm_t0 < 0 ? ", vuelta del mapa" : "", sc_xs, sc_t0, sc_turn); fflush(stdout);
        s3d_hold_all(c);
        return;
    }
    if (cv.map_wait) return;
    if (pend && mpm_call(c, 0x08852768u) == 1) { for (int k = 0; k < 2; k++) if (sc_s[k].pend) { sc_create(c, k); break; } pend = sc_s[0].pend || sc_s[1].pend; }   // one model per frame
    for (int sd = 0; sd < 2; sd++) {
        ScSide& s = sc_s[sd];
        const SmSide& d = sm.s[sm.vis[sd]];
        bool rnd = sm_random(d.pos);
        const RosterCell& cl = sm_cell(d.pos);
        int f = d.form < cl.n ? d.form : 0, mn = rnd ? -1 : cl.ids[f], col = sm_kept(d, mn) ? d.col : 0, dm = sm_kept(d, mn) ? d.dmg : 0;
        if (mn == s.want && col == s.wcol && dm == s.wdmg) continue;
        s.want = mn; s.wcol = col; s.wdmg = dm;
        if (mn < 0) { sc_free(c, s.cur); s.ps.blend = 0; }
    }
    if (pend) return;
    for (int sd = 0; sd < 2; sd++) {
        ScSide& s = sc_s[sd];
        if (s.want < 0) continue;
        const ScModel& h = s.nxt.menu >= 0 ? s.nxt : s.cur;
        if (h.menu == s.want && h.col == s.wcol && h.req == s.wdmg) continue;   // the level asked, not the one found: a costume without it does not reload
        sc_load(c, sd); return;
    }
}
// the new model is drawn hidden until its idle pose is measured (the game fills the matrices of what it draws); then it takes the side
static void sc_step(const Ctx& c, int k) {
    ScSide& s = sc_s[k];
    ScModel& n = s.nxt;
    if (s.want < 0 && n.obj >= 0) sc_free(c, n);   // Random: no model
    uint32_t o = n.obj >= 0 ? cv_objp(n.obj) : 0;
    if (o && !n.probed) {
        uint32_t tb = s3d_mtx(o);
        float h = cv_height(o), hd[3], ws[3];
        bool ok = tb && tb < 0x10000000u && s3d_bone_pos(o, tb, 0x2F, hd) && s3d_bone_pos(o, tb, 0x03, ws) && s3d_valid(hd, ws, h);
        if (ok && s3d_known.find(n.sys) == s3d_known.end()) s3d_feet_of(o, tb, h, s3d_known[n.sys]);
        if (!ok && ++n.tries < 10) return;
        n.probed = true;
        sc_free(c, s.cur);
        s.cur = n; n = ScModel(); s.ps.blend = 0; sc_new = true;
        ScModel& m = s.cur;
        if (m.fall) { psp_s32(o + 0x738 + 4 * 6, s3d_fall); mpm_call(c, 0x089B14C8u, o, 6, 1); m.phase = 1; s.ps.f0 = s3d_frame; s.ps.off = 0.0f; cv_wf(o + 0xCA0, m.base * s3d_fspeed); }
        else {
            m.phase = 2;
            if (m.tp) { tp_req(c, m.obj, 1, false); m.hold = true; m.tp_t = psp_time_us(); }   // hidden until its appear reaches the body
        }
        int tr = m.tries; m.tries = 0;
        static int logs = 0;
        if (logs++ < 40) { printf("scene3d: lado %d: personaje %d visible%s, %d cuadros medidos%s\n", k, m.sys, m.fall ? ", cae" : "", tr + 1, ok ? "" : " (pose no valida)"); fflush(stdout); }
    }
    ScModel& m = s.cur;
    uint32_t oc = m.obj >= 0 ? cv_objp(m.obj) : 0;
    if (oc && m.hold && (tp_ready(oc) || psp_time_us() - m.tp_t > 400000)) m.hold = false;
    if (oc && m.phase == 1 && psp_l32(oc + 0xC94) == 0) {   // landed: idle, blended from the last pose
        m.phase = 2;
        if (s.ps.f0 >= 0 && s3d_frame - s.ps.f0 > 8) s3d_fall_len = s3d_frame - s.ps.f0;
        cv_wf(oc + 0xCA0, m.base);
        s3d_snap(oc, s.ps);
        s.ps.off = 0.0f;
        if (psp_l32(oc + 0x738 + 4 * 7)) mpm_call(c, 0x089B14C8u, oc, 7, 2);
        s.ps.blend = S3D_BLEND;
        m.tries = 0;
    }
}
// body draw (0x0880CAF4): the fall's feet and the blend to idle of each side
static void sc_body(uint32_t o) {
    if (!sc_on || cv_owner() != 5) return;
    for (auto& s : sc_s) {
        if (s.cur.obj < 0 || cv_objp(s.cur.obj) != o || s.done == sc_seq) continue;
        s.done = sc_seq;
        s3d_edit(o, s.ps, s.cur.phase, s.cur.sys, s3d_frame);
    }
}
// frame end: the stage and both sides with one fixed camera, behind the port's menu (drawn by the grid page)
static void sc_draw(Ctx& c) {
    if (!sc_live()) return;
    uint32_t mgr = psp_l32(0x08A7E260u);
    if (!mgr) return;
    sc_seq++;
    for (int k = 0; k < 2; k++) sc_step(c, k);
    uint32_t oc[2], on[2], hid[4];
    int nh = 0;
    float h = 19.0f;
    for (int k = 0; k < 2; k++) {
        oc[k] = sc_s[k].cur.obj >= 0 ? cv_objp(sc_s[k].cur.obj) : 0; on[k] = sc_s[k].nxt.obj >= 0 ? cv_objp(sc_s[k].nxt.obj) : 0;
        if (oc[k]) h = std::max(h, cv_height(oc[k]));
    }
    for (int k = 0; k < 2; k++) {   // hidden: the new one being measured, and one waiting for its appear
        if (on[k]) hid[nh++] = on[k];
        if (oc[k] && sc_s[k].cur.hold) hid[nh++] = oc[k];
    }
    float top = -h * (1.0f + sc_top), bot = h * sc_bot, want[3] = {(top + bot) * 0.5f + sc_dn * (bot - top), (bot - top) * 0.5f / std::max(0.05f, sc_t0), 0};
    uint64_t now = psp_time_us();
    float dt = sc_t ? std::min(0.1f, (now - sc_t) / 1e6f) : 1.0f, e = sc_t ? 1.0f - expf(-dt * 9.0f) : 1.0f;
    sc_t = now;
    for (int i = 0; i < 2; i++) sc_cam[i] += (want[i] - sc_cam[i]) * e;
    float dist = sc_cam[1], ctr[3] = {0.0f, sc_cam[0], 0.0f}, eye[3] = {0.0f, std::min(-1.0f, ctr[1] - dist * 0.05f), dist};
    for (int k = 0; k < 2; k++) for (uint32_t o : {oc[k], on[k]}) if (o) sc_place(c, o, k, (k == 0 ? 1.0f : -1.0f) * sc_xs * dist);
    if (sc_new) { sc_new = false; s3d_mark_list(c, 0x00ED0000u, 0); }
    s3d_mark_list(c, 0x00F40001u, 0);   // gpu.cpp: the panel is copied out and the screen restored; the menu pastes it (0xF3)
    s3d_mark_list(c, 0x00E70000u | 0u | (240u << 8), 0x00E80000u | 0u | ((uint32_t)(SM_BAR / 2) << 8));
    for (uint32_t k = 0; k < 0x290; k += 4) psp_s32(cv.cam + k, psp_l32(mgr + 0x720u + k));
    cv_wf(cv.cam + 0x260, eye[0]); cv_wf(cv.cam + 0x264, eye[1]); cv_wf(cv.cam + 0x268, eye[2]); cv_wf(cv.cam + 0x26C, 1.0f);
    cv_flags();
    psp_s32(CV_W + 0x5BD0, 0x1F); psp_s32(CV_W + 0x5BD4, 0);
    cv_aim(c, eye, ctr);
    psp_s32(mgr + 0x1160u, cv.cam);
    cl_call(c, 0x089AF124u, 0, 0, 0, 0, 0, 0);
    cl_call(c, 0x089AF33Cu, 0, 0, 0, 0, 0, 0);
    cl_call(c, 0x089AF48Cu, 0, 0, 0, 0, 0, 0);
    bool stage = psp_l32(0x08A7E678u) != 0;
    if (stage) cl_call(c, 0x089BAA70u, 0, 0, 0, 0, 0, 0);
    cl_call(c, 0x0887B9ACu, 0, 0, 0, 0, 0, 0);
    if (stage) { cl_call(c, 0x088068FCu, cv.cam, 0, 0, 0, 0, 0); cl_call(c, 0x0880740Cu, cv.cam, 0, 0, 0, 0, 0); }
    cl_call(c, 0x089BDE94u, 0, 0, 0, 0, 0, 0);
    uint32_t L = mpm_call(c, 0x089AD8A8u, 0), cnt = L ? psp_l32(L + 0xC0) : 0, keep[48];
    bool lok = L && L < 0x10000000u && cnt <= 48;
    for (uint32_t i = 0; lok && i < cnt; i++) keep[i] = psp_l32(L + 4 * i);
    uint32_t nv = 0;
    for (int k = 0; lok && k < 2; k++) if (oc[k] && !sc_s[k].cur.hold) psp_s32(L + 4 * nv++, oc[k]);
    if (lok) psp_s32(L + 0xC0, nv);
    if (nv || !lok) cl_call(c, 0x0880BD3Cu, 0, 0, 0, 0, 0, 0);
    for (int k = 0; lok && k < nh; k++) {   // hidden: drawn clipped to one pixel, only so the game fills its bone matrices
        psp_s32(L, hid[k]); psp_s32(L + 0xC0, 1);
        s3d_mark_list(c, 0x00EA0001u, 0);
        cl_call(c, 0x0880BD3Cu, 0, 0, 0, 0, 0, 0);
        s3d_mark_list(c, 0x00EA0000u, 0);
    }
    if (lok) { for (uint32_t i = 0; i < cnt; i++) psp_s32(L + 4 * i, keep[i]); psp_s32(L + 0xC0, cnt); }
    cl_call(c, 0x089BDFB4u, 0, 0, 0, 0, 0, 0);
    cl_call(c, 0x0880BCF0u, 0, 0, 0, 0, 0, 0);
    cl_call(c, 0x0887BAA4u, 1, 0, 0, 0, 0, 0);
    cl_call(c, 0x089BDFE4u, 0, 0, 0, 0, 0, 0);
    cl_call(c, 0x089BE034u, 0, 0, 0, 0, 0, 0);
    tp_draw(c);
    s3d_mark_list(c, 0x00E90000u, 0);
    sc_drawn = true;
    static int logs = 0;
    if (logs++ < 1) { printf("scene3d: primer dibujo, escenario %s, altura %.1f, distancia %.1f, lados en x %.1f\n", stage ? "si" : "no", h, dist, sc_xs * dist); fflush(stdout); }
}
