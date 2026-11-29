// Android port, temporary diagnosis (TTT_TP_LOG=0 turns it off): teleports in battle.
// User report: after a strong hit that launches the rival, triangle teleports the fighter in a wrong direction.
// Each frame of the main loop (0x0881A1A0) reads the logical position (entity +0x950) of every fighter; a jump much
// larger than the previous step is logged with both fighters, the rival's velocity and where the jumper landed relative
// to the rival's flight ("cos" = +1 ahead of it along its flight, -1 behind it). A few follow-up lines show where it goes.
// TTT_TP_LOG=2 also logs every guest store that moves a fighter (combatant +0x40/44/48, entity +0x950..958) or turns it
// (+0x54 yaw, +0xD4 wanted yaw) while it is in a chase/ambush action (45, 96..99), with the store's pc and function
static uint32_t tp_fb[8], tp_en[8];
static int tp_n = 0, tp_slines = 0;
static bool tp_amb = false;   // some fighter is in an ambush action (96..99) this tick
static void tp_store(int size, uint32_t pc, uint32_t a, uint32_t v) {
    if (size != 4 || tp_slines >= 2500) return;
    if (tp_amb && ((pc >= 0x0894545Cu && pc < 0x08945718u) || (pc >= 0x0893EB50u && pc < 0x0893EF70u))) {   // ambush placement and its angle getter
        FReg nv; nv.u = v; tp_slines++;
        printf("tp: calculo vb %u pc 0x%08X [0x%08X] = %.3f\n", psp_l32(0x08A78E14u), pc, a, (double)nv.f);
        return;
    }
    for (int i = 0; i < tp_n; i++) {
        uint32_t f = tp_fb[i], e = tp_en[i], o; const char* w;
        if (a - f < 0x1A90u) { o = a - f; if (o != 0x40 && o != 0x44 && o != 0x48 && o != 0x54 && o != 0xD4) return; w = "C"; }
        else if (e && a - e >= 0x950u && a - e <= 0x958u) { o = a - e; w = "E"; }
        else continue;
        int act = (int)psp_l32(f + 0x984);
        if (act != 45 && act != 52 && act != 169 && (act < 96 || act > 99)) return;
        FReg ov, nv; ov.u = psp_l32(a); nv.u = v;
        float d = std::fabs(nv.f - ov.f);
        if (!(d > ((o == 0x54 || o == 0xD4) ? 0.02f : 0.5f))) return;
        tp_slines++;
        printf("tp: escritura vb %u luchador %d %s+0x%X %.2f -> %.2f accion %d pc 0x%08X fn 0x%08X | llamadas:", psp_l32(0x08A78E14u), i, w, o,
               (double)ov.f, (double)nv.f, act, pc, sr_owner(pc));
        for (uint32_t k = 1; k <= 10 && k <= tp_cn; k++) printf(" %08X<%08X", tp_cdir[(tp_cn - k) & 63], tp_cra[(tp_cn - k) & 63] - 8);
        printf("\n");
        return;
    }
}
static int tp_every() { static int e = -1; if (e < 0) { const char* v = getenv("TTT_TP_EVERY"); e = v && atoi(v) > 0 ? atoi(v) : 3; } return e; }
static void tp_tick(Ctx& c) {
    static int on = -1, events = 0;
    if (on < 0) { const char* e = getenv("TTT_TP_LOG"); on = e ? atoi(e) : 1; }
    static float prev[8][3], step[8];
    static int act_prev[8], follow[8], have[8];
    static uint32_t last_vb = 0;
    uint32_t vb = psp_l32(0x08A78E14u);
    if (!on || events >= 2000) return;
    uint32_t t = psp_l32(0x08A7DBC8u);
    int cnt = t ? (int)psp_l32(t) : 0;
    uint32_t ph = psp_l32(0x08A7D880u); ph = ph ? psp_l32(ph) : 0;   // battle phase (as bt3_cam.inc): 3..7 fighting; battle_active() only works at 60
    if (ph < 3 || ph > 7 || cnt <= 0 || cnt > 8) { for (int i = 0; i < 8; i++) have[i] = 0; tp_st = false; tp_n = 0; return; }
    uint32_t base = psp_l32(t + 4);
    if (on >= 2) {
        for (int i = 0; i < cnt; i++) { tp_fb[i] = base + 0x1A90u * (uint32_t)i; tp_en[i] = entity_of(tp_fb[i]); }
        tp_n = cnt; tp_st = true; psp_st_on = true;
        tp_amb = false;
        for (int i = 0; i < cnt; i++) { int a = (int)psp_l32(tp_fb[i] + 0x984); if (a >= 96 && a <= 99) tp_amb = true; }
        tp_calls = true; psp_fn_census = true; tp_call_th = psp_thread_current();
    }
    float pos[8][3]; int act[8]; bool ok[8] = {false}; bool printed = false; int tgt[8];
    for (int i = 0; i < cnt; i++) {
        uint32_t f = base + 0x1A90u * (uint32_t)i, e = entity_of(f);
        uint32_t s = psp_l32(f + 0x2C);
        if (s >= 8 || !e) continue;
        pos[i][0] = lf(e + 0x950); pos[i][1] = lf(e + 0x954); pos[i][2] = lf(e + 0x958);
        act[i] = (int)psp_l32(f + 0x984); ok[i] = true;
        tgt[i] = (int)hud_guest(c, 0x0894075Cu, f);   // index of its lock-on target (as bt3_cam.inc)
    }
    int frames = (int)(vb - last_vb); last_vb = vb;
    float pv[8][3]; memcpy(pv, prev, sizeof pv);   // positions of the previous frame for every fighter (prev is updated in the loop)
    for (int i = 0; i < cnt; i++) {
        if (!ok[i]) { have[i] = 0; continue; }
        int r = tgt[i] >= 0 && tgt[i] < cnt && tgt[i] != i && ok[tgt[i]] ? tgt[i] : -1;   // the rival = its lock-on target
        float d[3] = {pos[i][0] - pv[i][0], pos[i][1] - pv[i][1], pos[i][2] - pv[i][2]};
        float jump = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (have[i] && r >= 0) {
            float rv[3] = {pos[r][0] - pv[r][0], pos[r][1] - pv[r][1], pos[r][2] - pv[r][2]};
            float rs = std::sqrt(rv[0] * rv[0] + rv[1] * rv[1] + rv[2] * rv[2]);
            float o[3] = {pos[i][0] - pos[r][0], pos[i][1] - pos[r][1], pos[i][2] - pos[r][2]};
            float od = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
            float cs = rs > 1e-4f && od > 1e-4f ? (o[0] * rv[0] + o[1] * rv[1] + o[2] * rv[2]) / (rs * od) : 0.0f;
            // skip dash starts (~20 in one frame), skills/supers/ultimates (0x10C..0x14A: their cut-scenes place the fighters) and the
            // snaps of up to ~20 when an animation ends; the teleport chase after a launching hit seen in Termux is action 45, ~95
            bool skip = act[i] == 26 || act[i] == 27 || act[i] == 55 || (act[i] >= 0x10C && act[i] <= 0x14A);
            if (!skip && jump > 22.0f && jump > 4.0f * step[i] + 6.0f) {
                events++;
                printf("tp: luchador %d salto %.1f en %d vblank (paso previo %.1f) accion %d -> %d, de (%.1f %.1f %.1f) a (%.1f %.1f %.1f) | "
                       "rival %d accion %d en (%.1f %.1f %.1f) velocidad (%.2f %.2f %.2f) | queda a %.1f del rival, cos con su vuelo %.2f | 60fps %d\n",
                       i, jump, frames, step[i], act_prev[i], act[i], pv[i][0], pv[i][1], pv[i][2], pos[i][0], pos[i][1], pos[i][2],
                       r, act[r], pos[r][0], pos[r][1], pos[r][2], rv[0], rv[1], rv[2], od, cs, battle60() ? 1 : 0);
                uint32_t rf = base + 0x1A90u * r, src = psp_l32(rf + 0xAA8), sf = src < 8 ? base + 0x1A90u * src : rf;
                float vx = lf(sf + 0x80), vy = lf(sf + 0x84), vz = lf(sf + 0x88);
                printf("tp:   giro: luchador %d %.2f (quiere %.2f), rival %d %.2f (quiere %.2f) | vel. del juego (+0x80 de %u) %.2f %.2f %.2f |v| %.2f\n", i,
                       (double)lf(base + 0x1A90u * i + 0x54), (double)lf(base + 0x1A90u * i + 0xD4), r, (double)lf(rf + 0x54), (double)lf(rf + 0xD4),
                       src, (double)vx, (double)vy, (double)vz, (double)std::sqrt(vx * vx + vy * vy + vz * vz));
                follow[i] = (act[i] >= 96 && act[i] <= 99) || act[i] == 45 ? 90 : 12; printed = true;
            } else if (follow[i] > 0 && --follow[i] % tp_every() == 0) {
                events++;
                printf("tp:   luchador %d accion %d en (%.1f %.1f %.1f) | rival accion %d en (%.1f %.1f %.1f) velocidad (%.2f %.2f %.2f) | a %.1f, cos %.2f\n",
                       i, act[i], pos[i][0], pos[i][1], pos[i][2], act[r], pos[r][0], pos[r][1], pos[r][2], rv[0], rv[1], rv[2], od, cs);
                printed = true;
            }
            if (printed && events >= 2000) printf("tp: limite de lineas alcanzado (TTT_TP_LOG)\n");
        }
        step[i] = have[i] ? jump : 0.0f;
        for (int k = 0; k < 3; k++) prev[i][k] = pos[i][k];
        act_prev[i] = act[i]; have[i] = 1;
    }
    if (printed) fflush(stdout);
}
