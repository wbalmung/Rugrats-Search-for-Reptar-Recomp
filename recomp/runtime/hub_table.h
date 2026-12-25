/* hub_table.h - Hub World: Tommy on the kitchen table (part of Hub World Enhancements, 2026-12-24, a fan's idea).
   Part of hooks.c: included once, right after hub_actors.h (uses its posed actors and hooks.c's statics).

   Climbing: the game lets a character climb what the mover ran into when 80058da4 says so: flag 0x40 in the object's
   record (*0x800C4300 + id * 56 -> flags) and a height over his root of 384 / 512 / 640 / 768 / 896 / 1024 (obj+0x144,
   read again later to pick the climbing animation). The kitchen table (id 0xEE) has the flag; the chairs (0xD2) do not,
   and seat (966 over the floor) and tabletop (653 over a seat) miss the heights. rt_hook_80058da4 lets exactly these
   two steps through as 1024 and 640. A chair's back is not in the ranges, so it stays a wall. The table collides as
   its square bounding box, but the top is an octagon: from one chair he climbed onto thin air beside a corner, and
   another chair's seat is inside the box, where nothing is hit at all. So from a chair the movement probe (80064a34)
   gets the drawn edge in front of him from hooks_table_probe instead.

   DiDi (posed at the sink by hub_actors.h) then reacts: turns round, "Tommy!", walks over, he comes to the edge she
   stands at, she lifts him off, turns away from the table, puts him on the floor, goes back and washes up. As often as
   he climbs up. If he gets down by himself she turns back early. Her pose is built over pa_frame's: the washing pose
   fades to the plain standing clip and the walk (CINEPAKK.BIN stream 0, packets 807..821: a straight walk, one cycle =
   12 packets = 2032 units, the last 2 blended into the first), then a bend from the hips and waist and two-bone
   arms that reach for Tommy's armpits, so her hands are on him wherever he stands. Skeleton: child position =
   parent + parent rotation * offset, rotation = parent * own, where the game stores each
   quaternion conjugated (checked against its joint records at obj+0x158): conjugated here on the way in and out. While she holds him his
   update (8005a068) runs its animation only and his position is set here, after DiDi's.
   RUGRATS_DIDITABLE=0/1, RUGRATS_KTLOG=1, tests: RUGRATS_KTPUT=vblank,x,y,z,yaw, RUGRATS_KTSPOT=0/1, RUGRATS_KTWALK=x,z;x,z.. (again after each time she puts him down) */
#define KT_CHAIR 0xd2u
#define KT_TABLE 0xeeu
#define KT_TX 18058.0            /* table centre, y of Tommy's root standing on it / on the floor */
#define KT_TZ 13627.0
#define KT_TOPY (-734.0)
#define KT_FLOORY 779.0
#define KT_CYC 12.0              /* walk clip: packets and units per cycle */
#define KT_STRIDE 2032.0
#define KT_SINKF 18.0            /* where she faces at the sink (the clip's own root) */
void f_80058da4(void); void f_8005a068(void); void f_80056834(void); void f_8005b2d8(void);
enum { KT_WASH, KT_NOTICE, KT_COME, KT_CALL, KT_GRAB, KT_LIFT, KT_TURN, KT_DOWN, KT_WATCH, KT_BACK, KT_SINK };
static PosedActor kt_walk = { "didi walk", "DIDIWALK", 0x10, 99834, 6600, 0, 807, 821, .skip = 6440 };
static struct {
    int ph, spot, said, hold;    /* hold: 1 = no input; 2 = moved from here (comes over, in her hands) */
    double t, x, z, f, v;        /* time in phase, her position, facing (degrees, 0 = +z, 90 = +x), speed */
    double sink, walk, wph, reach;   /* weights of the washing pose, the walk, the reach; walk clip phase */
    double on, off;              /* seconds he has been on / off the table */
    double p0[3], p[3], yaw;     /* Tommy: where she took him / goes to put him, now, facing */
} kt;
static double pa_home[3];       /* the sink: x, z, known */
static int kt_step_on;           /* he is walking over to her: walk animation */
static int kt_lg(void) { static int l = -1; if (l < 0) l = getenv("RUGRATS_KTLOG") != NULL; return l; }
static int kt_on(void) {
    static int e = -2;
    if (e == -2) { const char *v = getenv("RUGRATS_DIDITABLE"); e = v ? atoi(v) != 0 : -1; }
    return e >= 0 ? e : hubrooms_on();
}
int rt_hook_80058da4(void) {     /* may he climb what the mover met? */
    static int inside;
    const uint32_t o = cpu.r[4];
    if (inside || o != RCAM_PLAYER || mem_r32(0x800C5678u) != 1 || !kt_on()) return 0;
    const uint32_t hit = mem_r32(o + 0xf4), id = hit ? mem_r16(hit + 150) : 0;
    const int32_t dy = (int32_t)mem_r32(o + 0x144);
    int32_t as = 0;
    if (id == KT_CHAIR && dy > -1000 && dy < -930) as = -1024;
    if (id == KT_TABLE && dy > -700 && dy < -600) as = -640;
    if (!as) return 0;
    const uint32_t rec = mem_r32(0x800C4300u) + id * 56u, fl = mem_r32(rec);
    mem_w32(o + 0x144, (uint32_t)as);
    mem_w32(rec, fl | 0x40u);
    inside = 1;
    f_80058da4();
    inside = 0;
    mem_w32(rec, fl);
    if (!cpu.r[2]) mem_w32(o + 0x144, (uint32_t)dy);
    else if (kt_lg()) rt_logf("kt: climbs %s (dy %d) at %d %d %d\n", id == KT_CHAIR ? "chair" : "table", dy,
                              (int)mem_r32(o + 0x18), (int)mem_r32(o + 0x1c), (int)mem_r32(o + 0x20));
    return 1;
}
static uint32_t kt_table;        /* the table's object */
void f_80064a34(void);
int hooks_table_probe(void) {    /* rt_hook_80064a34 (obj, mode), first thing: 1 = answered here (r2) */
    static int inside;
    const uint32_t o = cpu.r[4];
    if (inside || o != RCAM_PLAYER || !kt_table || mem_r32(0x800C5678u) != 1 || !kt_on()) return 0;
    const uint32_t on = mem_r32(o + 0x1cc);
    if (!on || mem_r16(on + 150) != KT_CHAIR || mem_r8(o + 0x18d) > 2) return 0;
    const double a = (int16_t)mem_r16(o + 0x24) * 3.14159265358979 / 2048, hx = sin(a), hz = cos(a);
    const double px = (int32_t)mem_r32(o + 0x18) - KT_TX, pz = (int32_t)mem_r32(o + 0x20) - KT_TZ;
    for (int k = 0; k < 8; k++) {                /* the eight edges, corners on the axes 2050 from the centre */
        const double m = (k + 0.5) * 3.14159265358979 / 4, nx = cos(m), nz = sin(m), ap = 2050 * cos(3.14159265358979 / 8);
        const double d = px * nx + pz * nz - ap, c = -(hx * nx + hz * nz);
        if (d < -60 || c < 0.4) continue;        /* behind that edge / not walking at it */
        const double t = d > 0 ? d / c : 0, x = px + hx * t, z = pz + hz * t;
        if (t > 420 || fabs(z * nx - x * nz) > 2050 * sin(3.14159265358979 / 8) + 40) continue;
        mem_w32(o + 0xf4, kt_table);
        mem_w32(o + 0x104, (uint32_t)(int32_t)lround(KT_TX + x)); mem_w32(o + 0x108, (uint32_t)-541); mem_w32(o + 0x10c, (uint32_t)(int32_t)lround(KT_TZ + z));
        mem_w32(o + 0x114, (uint32_t)(int32_t)lround(nx * 4096)); mem_w32(o + 0x118, 0); mem_w32(o + 0x11c, (uint32_t)(int32_t)lround(nz * 4096));
        mem_w32(o + 0x130, 200);
        mem_w32(o + 0x144, (uint32_t)-653);
        cpu.r[2] = 1;
        return 1;
    }
    inside = 1;
    f_80064a34();
    inside = 0;
    if (cpu.r[2] && mem_r32(o + 0xf4) == kt_table) cpu.r[2] = 0;     /* the box, not the edge */
    return 1;
}
int rt_hook_8005a068(void) {     /* player update: only the animation while DiDi holds him */
    if (kt.hold != 2 || cpu.r[4] != RCAM_PLAYER || mem_r32(0x800C5678u) != 1) return 0;
    const uint32_t o = cpu.r[4], ra = cpu.r[31];
    uint32_t save[32];
    memcpy(save, cpu.r, sizeof save);
    mem_w8(o + 0x18c, kt_step_on ? 2 : 0);
    mem_w32(o + 0x184, 0);
    gcall(0x8005a15cu, f_80056834, o, 0, 0, 0);
    gcall(0x8005a168u, f_8005b2d8, o, 0x1000, 0, 0);
    memcpy(cpu.r, save, sizeof save);
    cpu.r[31] = ra;
    cpu.r[2] = 0;
    return 1;
}
static int kt_wi;                /* the test route's next waypoint */
static int kt_test_heading(void) {   /* RUGRATS_KTWALK=x,z;x,z;... : headings for a held Up, one waypoint after the other */
    static int wn = -1, w[16][2];
    if (wn < 0) {
        wn = 0;
        const char *e = getenv("RUGRATS_KTWALK");
        while (e && *e && wn < 16 && sscanf(e, "%d,%d", &w[wn][0], &w[wn][1]) == 2) { wn++; e = strchr(e, ';'); if (!e) break; e++; }
    }
    if (!wn) return -1;
    const double dx = w[kt_wi][0] - (int32_t)mem_r32(RCAM_PLAYER + 0x18), dz = w[kt_wi][1] - (int32_t)mem_r32(RCAM_PLAYER + 0x20);
    if (dx * dx + dz * dz < 150.0 * 150.0 && kt_wi < wn - 1) { rt_logf("kt: waypoint %d\n", kt_wi); kt_wi++; }
    return (int)lround(atan2(dx, dz) * 2048 / 3.14159265358979) & 0xfff;
}
int hooks_table_heading(void) {      /* rt_load_8005c798: tests, the way he walks (0..4095); -1 = the player decides */
    if (mem_r32(0x800C5678u) != 1) return -1;
    return kt_test_heading();
}
int hooks_table_pad(void) {          /* rt_hook_8001acc0: 1 = he gets no input */
    return kt.hold && mem_r32(0x800C5678u) == 1 && !hooks_cutscene_running();
}
void hooks_table_state(StateIO *s) {
    st_prefix(s, "hubtable");
    if (st_loading(s) && !st_has(s, "kt")) memset(&kt, 0, sizeof kt);   /* older state: she is at the sink */
    ST(s, kt);
    st_prefix(s, "hooks");
}

/* ---- pose helpers (quaternions x,y,z,w, 1 = 1.0) */
static uint32_t kt_find(void) {  /* the table among room 19 / 20's props (nodes +4 next, +8 object) */
    const uint32_t tbl = mem_r32(0x800C4A8Cu);
    for (uint32_t r = 19; tbl && r <= 20; r++) {
        int g = 0;
        for (uint32_t nd = mem_r32(tbl + r * 0x70 + 0x48); nd && g < 512; nd = mem_r32(nd + 4), g++) {
            const uint32_t o = mem_r32(nd + 8);
            if (o && mem_r16(o + 150) == KT_TABLE) return o;
        }
    }
    return 0;
}
static double kt_wrap(double d) { d = fmod(d, 360); return d > 180 ? d - 360 : d < -180 ? d + 360 : d; }
static double kt_ease(double w) { w = w < 0 ? 0 : w > 1 ? 1 : w; return w * w * (3 - 2 * w); }
static void kt_rot(const double q[4], const double v[3], double r[3]) {
    const double c[3] = { q[1] * v[2] - q[2] * v[1] + q[3] * v[0], q[2] * v[0] - q[0] * v[2] + q[3] * v[1], q[0] * v[1] - q[1] * v[0] + q[3] * v[2] };
    r[0] = v[0] + 2 * (q[1] * c[2] - q[2] * c[1]);
    r[1] = v[1] + 2 * (q[2] * c[0] - q[0] * c[2]);
    r[2] = v[2] + 2 * (q[0] * c[1] - q[1] * c[0]);
}
static void kt_norm(double q[4]) {
    const double n = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int k = 0; k < 4 && n > 0; k++) q[k] /= n;
}
static void kt_mix(double a[4], const double b[4], double w) {   /* a -> b by w */
    const double s = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0 ? -1 : 1;
    for (int k = 0; k < 4; k++) a[k] += (s * b[k] - a[k]) * w;
    kt_norm(a);
}
static void kt_pre(double q[4], double ax, double ay, double az) {   /* turned in its parent's frame */
    double e[4], r[4]; q_euler(ax, ay, az, e); q_mul(e, q, r); memcpy(q, r, sizeof r);
}
static void kt_aim(double q[4], const double off[3], const double dir[3]) {   /* least turn that points q * off along dir */
    double a[3], e[4], r[4];
    kt_rot(q, off, a);
    const double la = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lb = sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (la < 1 || lb < 1e-6) return;
    e[0] = a[1] * dir[2] - a[2] * dir[1]; e[1] = a[2] * dir[0] - a[0] * dir[2]; e[2] = a[0] * dir[1] - a[1] * dir[0];
    e[3] = la * lb + a[0] * dir[0] + a[1] * dir[1] + a[2] * dir[2];
    if (e[3] < 1e-3 * la * lb) return;
    kt_norm(e);
    q_mul(e, q, r); memcpy(q, r, sizeof r);
}
static void kt_clip(const PosedActor *a, int b, double u, double q[4]) {   /* bone index b at pose u */
    int i = (int)u; if (i > a->nf - 2) i = a->nf - 2; if (i < 0) i = 0;
    double c[4];
    for (int k = 0; k < 4; k++) { const int s = k < 3 ? -1 : 1; q[k] = s * a->q[i][b][k]; c[k] = s * a->q[i + 1][b][k]; }
    kt_norm(q); kt_norm(c);
    kt_mix(q, c, u - i > 1 ? 1 : u - i);
}

/* her pose this frame, over what pa_frame wrote */
static void kt_pose(void) {
    const uint32_t obj = pa_didi.obj, skel = obj ? mem_r32(obj + 0x154) : 0;
    if (!skel) return;
    static const uint8_t arm[2][3] = { { 10, 11, 12 }, { 13, 14, 15 } };
    const double rad = 3.14159265358979 / 180, sf = sin(kt.f * rad), cf = cos(kt.f * rad);
    double L[32][4], O[32][3];
    int has[32] = { 0 };
    for (int i = 0; i < pa_didi.nb; i++) {
        const int b = pa_didi.bi[i] & 31;
        const uint32_t sl = mem_r8(skel + 0x14 + (uint32_t)b), p = skel + sl * 40u;
        if (sl == 0xff) continue;
        has[b] = 1;
        for (int k = 0; k < 4; k++) L[b][k] = (int32_t)mem_r32(p + 0x38 + 4 * k) / (k < 3 ? -4096.0 : 4096.0);
        for (int k = 0; k < 3; k++) O[b][k] = 0;
        kt_norm(L[b]);
    }
    for (int b = 0; b < 32; b++) if (has[b]) {   /* offsets are s32 after the quaternion */
        const uint32_t p = skel + mem_r8(skel + 0x14 + (uint32_t)b) * 40u;
        for (int k = 0; k < 3; k++) O[b][k] = (int32_t)mem_r32(p + 0x48 + 4 * k);
    }
    const int wl = kt_walk.ok > 0;
    const double u0 = fmod(pa_didi.ticks / 300.0 * 30, 2.0 * (pa_didi.nf - 1)), u = u0 > pa_didi.nf - 1 ? 2.0 * (pa_didi.nf - 1) - u0 : u0;
    double bob = 0;
    for (int i = 0; i < pa_didi.nb; i++) {
        const int b = pa_didi.bi[i] & 31;
        if (!has[b]) continue;
        double s[4], w[4];
        kt_clip(&pa_didi, i, u, s);
        if (b == 0) q_euler(0, 0, 0, s);         /* the standing clip's root only faces somewhere else */
        if (wl && kt.walk > 0.001) {
            for (int j = 0; j < kt_walk.nb; j++) if (kt_walk.bi[j] == b) {
                kt_clip(&kt_walk, j, kt.wph, w);
                if (kt.wph < 2) { double e[4]; kt_clip(&kt_walk, j, kt.wph + KT_CYC, e); kt_mix(w, e, 1 - kt.wph / 2); }
                kt_mix(s, w, kt.walk);
            }
        } else if (kt.walk > 0.001) {            /* no walk clip on this disc: swing by hand */
            const double a = sin(kt.wph / KT_CYC * 2 * 3.14159265358979) * kt.walk;
            if (b == 1 || b == 13) kt_pre(s, 24 * a, 0, 0);
            if (b == 5 || b == 10) kt_pre(s, -24 * a, 0, 0);
        }
        if (b == 0) kt_pre(s, 0, kt.f, 0);
        kt_mix(L[b], s, 1 - kt_ease(kt.sink));
    }
    if (wl) {
        const int i = (int)kt.wph;
        const double y = kt_walk.dy[i] + (kt_walk.dy[i + 1] - kt_walk.dy[i]) * (kt.wph - i);
        bob = y * kt.walk;
    }
    double hip[3] = { kt.x, pa_didi.pos[1] + bob, kt.z };
    /* where her hands go: his armpits, wrists a little short of them */
    double W[2][3], best = 0;
    const double reach = kt_ease(kt.reach);
    for (int h = 0; h < 2; h++) {
        const double side = h ? 165 : -165;
        W[h][0] = kt.p[0] + cf * side - sf * 90;
        W[h][1] = kt.p[1] - 400;
        W[h][2] = kt.p[2] - sf * side - cf * 90;
    }
    double q9[4], q0[4]; memcpy(q9, L[9], sizeof q9); memcpy(q0, L[0], sizeof q0);
    double P[3][3], WQ[4], B0[4];
    for (int it = 0; it <= 40; it++) {           /* least bend that brings his armpits within arm's length */
        const double w = reach > 0 ? it * 2.0 * reach : 0, pit = w * 0.32;
        double e[4], t[4], v[3], r[3];
        q_euler(-pit, 0, 0, e);                  /* pitch in the body's own frame: yaw * pitch * the rest */
        { double yq[4], yi[4]; q_euler(0, kt.f, 0, yq); memcpy(yi, yq, sizeof yi); yi[1] = -yi[1];
          double m[4]; q_mul(yi, q0, m); q_mul(e, m, t); q_mul(yq, t, L[0]); }
        memcpy(L[9], q9, sizeof q9);
        kt_pre(L[9], -w, 0, 0);
        const double sp = 467 * sin(pit * rad), cp = 467 * (1 - cos(pit * rad));   /* the knees stay where they are */
        hip[0] = kt.x + sf * sp; hip[1] = pa_didi.pos[1] + bob + cp; hip[2] = kt.z + cf * sp;
        kt_rot(L[0], O[9], v); for (int k = 0; k < 3; k++) P[0][k] = hip[k] + v[k];
        q_mul(L[0], L[9], WQ);
        double far = 0;
        for (int h = 0; h < 2; h++) {
            kt_rot(WQ, O[arm[h][0]], r);
            double d = 0;
            for (int k = 0; k < 3; k++) { P[1 + h][k] = P[0][k] + r[k]; d += (W[h][k] - P[1 + h][k]) * (W[h][k] - P[1 + h][k]); }
            if (d > far) far = d;
        }
        best = w;
        memcpy(B0, e, sizeof e);
        if (reach <= 0 || sqrt(far) < 850) break;
    }
    if (reach > 0) {
        const double pit = best * 0.32;
        for (int b = 1; b <= 5; b += 4) if (has[b]) kt_pre(L[b], pit, 0, 0);
        if (has[16]) kt_pre(L[16], best * 0.6, 0, 0);
        for (int h = 0; h < 2; h++) {
            const int a = arm[h][0], b = arm[h][1], c = arm[h][2];
            if (!has[a] || !has[b] || !has[c]) continue;
            const double *S = P[1 + h];
            double la = 0, lb = 0, d = 0, D[3], pole[3], E[3];
            for (int k = 0; k < 3; k++) { la += O[b][k] * O[b][k]; lb += O[c][k] * O[c][k]; D[k] = W[h][k] - S[k]; d += D[k] * D[k]; }
            la = sqrt(la); lb = sqrt(lb); d = sqrt(d);
            for (int k = 0; k < 3; k++) D[k] /= d;
            if (d > 0.985 * (la + lb)) d = 0.985 * (la + lb);
            const double out = h ? 1 : -1;       /* elbows down and out */
            pole[0] = cf * out * 0.7 - sf * 0.3; pole[1] = 1; pole[2] = -sf * out * 0.7 - cf * 0.3;
            double pd = pole[0] * D[0] + pole[1] * D[1] + pole[2] * D[2], pl = 0;
            for (int k = 0; k < 3; k++) { pole[k] -= pd * D[k]; pl += pole[k] * pole[k]; }
            pl = sqrt(pl);
            const double ca = (la * la + d * d - lb * lb) / (2 * la * d), sa = sqrt(ca * ca < 1 ? 1 - ca * ca : 0);
            for (int k = 0; k < 3; k++) E[k] = D[k] * la * ca + (pl > 1e-6 ? pole[k] / pl : 0) * la * sa;
            double up[4], fo[4], inv[4], n[4], dir[3];
            q_mul(WQ, L[a], up);
            kt_aim(up, O[b], E);
            inv[0] = -WQ[0]; inv[1] = -WQ[1]; inv[2] = -WQ[2]; inv[3] = WQ[3];
            q_mul(inv, up, n); kt_mix(L[a], n, reach);
            q_mul(up, L[b], fo);
            for (int k = 0; k < 3; k++) dir[k] = D[k] * d - E[k];
            kt_aim(fo, O[c], dir);
            inv[0] = -up[0]; inv[1] = -up[1]; inv[2] = -up[2]; inv[3] = up[3];
            q_mul(inv, fo, n); kt_mix(L[b], n, reach);
        }
    }
    for (int b = 0; b < 32; b++) if (has[b]) {
        const uint32_t p = skel + mem_r8(skel + 0x14 + (uint32_t)b) * 40u + 0x38u;
        for (int k = 0; k < 4; k++) mem_w32(p + 4 * k, (uint32_t)(int32_t)lround(L[b][k] * (k < 3 ? -4095 : 4095)));
    }
    for (int k = 0; k < 3; k++) mem_w32(obj + 0x18 + 4 * k, (uint32_t)(int32_t)lround(hip[k]));
}

/* ---- the sequence */
static void kt_go(int ph) { if (kt_lg()) rt_logf("kt: vbl %u phase %d -> %d after %.2f s\n", hooks_frame(), kt.ph, ph, kt.t); kt.ph = ph; kt.t = 0; }
static double kt_face(double to, double dt) {    /* turn her towards `to`; what is left */
    const double d = kt_wrap(to - kt.f), m = 260 * dt;
    double s = d * 7 * dt;
    s = s > m ? m : s < -m ? -m : s;
    kt.f = kt_wrap(kt.f + s);
    return fabs(d);
}
static double kt_to(double x, double z, double dt) {   /* walk her to a spot; distance left */
    const double dx = x - kt.x, dz = z - kt.z, d = sqrt(dx * dx + dz * dz);
    const double a = kt_face(d > 60 ? atan2(dx, dz) * 180 / 3.14159265358979 : kt.f, dt);
    double v = sqrt(2 * 2600 * d) + 60;          /* slows down before the spot; turns first, then goes */
    const double top = a > 70 ? 0 : 2300 * (1 - a / 90);
    if (v > top) v = top;
    if (v > kt.v + 4200 * dt) v = kt.v + 4200 * dt;
    kt.v = v;
    const double st = v * dt < d ? v * dt : d;
    if (d > 0) { kt.x += dx / d * st; kt.z += dz / d * st; }
    return d - st;
}
static const double kt_spot[2][3] = { { 20500, 13000, 135 }, { 17750, 16050, -30 } };   /* x, z, where she puts him down (facing) */
uint32_t hub_table_cam;          /* the gameplay camera (rt_hook_8002953c), eye at +0x14 */
static int kt_side(double px, double pz) {       /* the side of the table nearer to him, but not between him and the camera */
    { static int e = -2; if (e == -2) { const char *v = getenv("RUGRATS_KTSPOT"); e = v ? atoi(v) & 1 : -1; } if (e >= 0) return e; }   /* tests */
    double cost[2];
    for (int k = 0; k < 2; k++) {
        const double x = kt_spot[k][0], z = kt_spot[k][1];
        cost[k] = sqrt((x - px) * (x - px) + (z - pz) * (z - pz));
        if (!hub_table_cam) continue;
        const double ex = (int32_t)mem_r32(hub_table_cam + 0x14), ez = (int32_t)mem_r32(hub_table_cam + 0x1c);
        const double dx = px - ex, dz = pz - ez, l = dx * dx + dz * dz, t = l > 0 ? ((x - ex) * dx + (z - ez) * dz) / l : 0;
        const double w = t < 0 ? 0 : t > 1 ? 1 : t, ox = ex + dx * w - x, oz = ez + dz * w - z, d = sqrt(ox * ox + oz * oz);
        if (d < 1300) cost[k] += (1300 - d) * 4;
        if (kt_lg()) rt_logf("kt: spot %d: %.0f off the camera's line, cost %.0f (camera %.0f %.0f)\n", k, d, cost[k], ex, ez);
    }
    return cost[1] < cost[0];
}
int spu_didi_line(int play);      /* didi_voice.h: "Tommy!" */
static void kt_held(double dt) {          /* Tommy in her hands: his place, facing, legs */
    const uint32_t o = RCAM_PLAYER;
    for (int k = 0; k < 3; k++) mem_w32(o + 0x18 + 4 * k, (uint32_t)(int32_t)lround(kt.p[k]));
    mem_w16(o + 0x24, (uint16_t)((int)lround(kt.yaw * 4096 / 360) & 0xfff));
    mem_w16(o + 0x2c, mem_r16(o + 0x24));
    if (kt.ph > KT_GRAB) {           /* off the table: else he pops back up to it when she lets go */
        mem_w32(o + 0x1cc, 0); mem_w32(o + 0xf4, 0); mem_w32(o + 0xf8, 0);
        mem_w32(o + 0x148, (uint32_t)(int32_t)KT_FLOORY + 245);     /* the ground he stands on */
    }
    gcall(0x80078cbcu, f_8004a34c, o, 0, 0, 0);
    if (opt.first_person && fp_on) {     /* first person: the view turns to her */
        const double d = kt_wrap((atan2(kt.z - kt.p[2], kt.x - kt.p[0]) - fp_yaw) * 180 / 3.14159265358979) * 3.14159265358979 / 180;
        const double w = 6 * dt < 1 ? 6 * dt : 1;
        fp_yaw += d * w; fp_pitch += (0.1 - fp_pitch) * w;
    }
}
static void kt_step(double dt) {
    const uint32_t o = RCAM_PLAYER;
    const double r2d = 180 / 3.14159265358979;
    const double px = (int32_t)mem_r32(o + 0x18), py = (int32_t)mem_r32(o + 0x1c), pz = (int32_t)mem_r32(o + 0x20);
    const double tx = px - KT_TX, tz = pz - KT_TZ;
    const int up = tx * tx + tz * tz < 2250.0 * 2250.0 && py < -640 && py > -2400;
    const int still = mem_r8(o + 0x18d) <= 2;
    if (up) { kt.on += dt; kt.off = 0; } else { kt.off += dt; kt.on = 0; }
    kt.t += dt;
    kt_step_on = 0;
    const double him = atan2(px - kt.x, pz - kt.z) * r2d;
    double walk = 0, sink = 0, reach = 0, left;
    switch (kt.ph) {
    case KT_WASH:
        sink = 1;
        if (kt.on > 0.35 && still) { kt.said = 0; kt.x = pa_didi.pos[0]; kt.z = pa_didi.pos[2]; kt.f = KT_SINKF; kt.sink = 1; kt.walk = kt.wph = kt.reach = kt.v = 0; spu_didi_line(0); kt_go(KT_NOTICE); }
        break;
    case KT_NOTICE:
        if (kt.t < 0.2) { sink = kt.sink; break; }
        left = kt_face(him, dt);
        if (left > 15) { walk = 0.5; kt.wph += dt * 9; }
        if (!kt.said && left < 70) { kt.said = 1; spu_didi_line(1); }
        if (kt.t > 1.7 && left < 20) {
            if (kt.off > 0.4) { kt_go(KT_WATCH); break; }
            kt.spot = kt_side(px, pz);
            kt.v = 0;
            kt_go(KT_COME);
        }
        break;
    case KT_COME:
        left = kt_to(kt_spot[kt.spot][0], kt_spot[kt.spot][1], dt);
        walk = kt.v / 1500; kt.wph += kt.v * dt / KT_STRIDE * KT_CYC;
        if (kt.off > 0.4) kt_go(KT_WATCH);
        else if (left < 25) { kt.v = 0; kt.hold = 1; kt_go(KT_CALL); }
        break;
    case KT_CALL: {              /* he turns to her and comes to the edge */
        left = kt_face(him, dt);
        if (left > 15) { walk = 0.5; kt.wph += dt * 9; }
        if (kt.hold == 1) {                      /* a jump or fall ends first */
            if (kt.off > 0.4) { kt.hold = 0; kt_go(KT_WATCH); break; }
            if (!still || !up || py < KT_TOPY - 120) break;
            kt.hold = 2;
            kt.p[0] = px; kt.p[1] = py; kt.p[2] = pz;
            kt.yaw = (int16_t)mem_r16(o + 0x24) * 360.0 / 4096;
        }
        const double dx = kt.x - kt.p[0], dz = kt.z - kt.p[2], d = sqrt(dx * dx + dz * dz);
        const double s = kt_wrap(atan2(dx, dz) * r2d - kt.yaw), m = 420 * dt;
        kt.yaw = kt_wrap(kt.yaw + (s > m ? m : s < -m ? -m : s));
        kt.p[1] += (KT_TOPY - kt.p[1]) * (12 * dt < 1 ? 12 * dt : 1);
        if (d > 800 && fabs(s) < 20) {
            const double st = 3800 * dt < d - 800 ? 3800 * dt : d - 800;
            kt.p[0] += dx / d * st; kt.p[2] += dz / d * st;
            kt_step_on = d - 800 > 30;
        }
        if (d < 830 && fabs(s) < 4 && left < 8 && kt.t > 0.5) { memcpy(kt.p0, kt.p, sizeof kt.p0); kt_go(KT_GRAB); }
        break; }
    case KT_GRAB:
        reach = 1; kt_face(him, dt);
        if (kt.t > 0.65) kt_go(KT_LIFT);
        break;
    case KT_LIFT: case KT_TURN: case KT_DOWN: {
        reach = 1;
        if (kt.ph == KT_TURN) {
            left = kt_face(kt_spot[kt.spot][2], dt);
            if (left > 10) { walk = 0.5; kt.wph += dt * 9; }
        }
        const double sf = sin(kt.f / r2d), cf = cos(kt.f / r2d);
        const double C[3] = { kt.x + sf * 740, -960, kt.z + cf * 740 };          /* held up in front of her */
        const double D[3] = { kt.x + sf * 800, KT_FLOORY, kt.z + cf * 800 };
        if (kt.ph == KT_LIFT) {
            const double w = kt_ease(kt.t / 0.8), wy = kt_ease(kt.t / 0.5);      /* up first, clear of the edge */
            for (int k = 0; k < 3; k++) kt.p[k] = kt.p0[k] + (C[k] - kt.p0[k]) * (k == 1 ? wy : w);
            if (kt.t >= 0.8) kt_go(KT_TURN);
        } else if (kt.ph == KT_TURN) {
            memcpy(kt.p, C, sizeof C);
            if (left < 4) kt_go(KT_DOWN);
        } else {
            const double w = kt_ease(kt.t / 0.9);
            for (int k = 0; k < 3; k++) kt.p[k] = C[k] + (D[k] - C[k]) * w;
            if (kt.t >= 1.0) { kt_held(dt); kt.hold = 0; kt.on = 0; kt_wi = 0; kt_go(KT_WATCH); }
        }
        kt.yaw = kt_wrap(atan2(kt.x - kt.p[0], kt.z - kt.p[2]) * r2d);
        break; }
    case KT_WATCH:
        kt.v = 0;
        if (kt.t > 0.4) { left = kt_face(him, dt); if (left > 15) { walk = 0.5; kt.wph += dt * 9; } }
        if (kt.on > 0.35 && still) { kt.said = 0; kt_go(KT_NOTICE); kt.t = 0.2; }
        else if (kt.t > 1.2) kt_go(KT_BACK);
        break;
    case KT_BACK:
        left = kt_to(pa_home[0], pa_home[1], dt);
        walk = kt.v / 1500; kt.wph += kt.v * dt / KT_STRIDE * KT_CYC;
        if (kt.on > 0.35 && still) { kt.said = 0; kt.v = 0; kt_go(KT_NOTICE); kt.t = 0.2; }
        else if (left < 15) { kt.x = pa_home[0]; kt.z = pa_home[1]; kt.v = 0; kt_go(KT_SINK); }
        break;
    case KT_SINK:
        left = kt_face(KT_SINKF, dt);
        if (left > 15) { walk = 0.5; kt.wph += dt * 9; } else sink = 1;
        if (kt.sink > 0.999 && left < 0.3) kt_go(KT_WASH);
        break;
    }
    if (walk > 1) walk = 1;
    const double e = 9 * dt < 1 ? 9 * dt : 1;
    kt.walk += (walk - kt.walk) * e;
    kt.wph = fmod(kt.wph, KT_CYC);
    const double rs = dt / 0.45, ss = dt / 0.5;
    kt.reach += reach > kt.reach ? (reach - kt.reach < rs ? reach - kt.reach : rs) : (kt.reach - reach < rs ? reach - kt.reach : -rs);
    kt.sink += sink > kt.sink ? (sink - kt.sink < ss ? sink - kt.sink : ss) : (kt.sink - sink < ss ? sink - kt.sink : -ss);
}
void hooks_table_frame(void) {       /* once per game frame, after hooks_didi_frame (rt_hook_80072bf0) */
    static int tn = -1, tp[5];
    if (tn < 0) { const char *e = getenv("RUGRATS_KTPUT"); tn = e ? sscanf(e, "%d,%d,%d,%d,%d", &tp[0], &tp[1], &tp[2], &tp[3], &tp[4]) : 0; }
    uint32_t save[32];
    memcpy(save, cpu.r, sizeof save);
    if (tn == 5 && (int)hooks_frame() >= tp[0]) {
        tn = 0;
        for (int k = 0; k < 3; k++) mem_w32(RCAM_PLAYER + 0x18 + 4 * k, (uint32_t)tp[1 + k]);
        mem_w32(RCAM_PLAYER + 0x148, (uint32_t)(tp[2] + 245));
        mem_w16(RCAM_PLAYER + 0x24, (uint16_t)tp[4]); mem_w16(RCAM_PLAYER + 0x2c, (uint16_t)tp[4]);
        gcall(0x80078cbcu, f_8004a34c, RCAM_PLAYER, 0, 0, 0);
    }
    if (mem_r32(0x800C5678u) != 1 || hooks_cutscene_running() || !kt_on() || !pa_didi.obj || pa_didi.ok <= 0 || !pa_on(&pa_didi)) {
        if (kt.ph) { kt.ph = KT_WASH; kt.hold = 0; kt.on = 0; pa_didi.pos[0] = (int32_t)pa_home[0]; pa_didi.pos[2] = (int32_t)pa_home[1]; pa_didi.yaw = 0; }
        memcpy(cpu.r, save, sizeof save);
        return;
    }
    if (kt.ph == KT_WASH && pa_home[2] == 0) { pa_home[0] = pa_didi.pos[0]; pa_home[1] = pa_didi.pos[2]; pa_home[2] = 1; }
    kt_table = kt_find();
    double dt = mem_r32(0x800C3F1Cu) / 300.0;
    kt_step(dt > 0.1 ? 0.1 : dt);
    if (kt.ph) { pa_load(&kt_walk); kt_pose(); }
    if (kt.hold == 2) kt_held(dt > 0.1 ? 0.1 : dt);
    pa_didi.pos[0] = (int32_t)lround(kt.ph ? kt.x : pa_home[0]);
    pa_didi.pos[2] = (int32_t)lround(kt.ph ? kt.z : pa_home[1]);
    pa_didi.yaw = kt.ph ? KT_SINKF - kt.f : 0;
    if (kt_lg()) {
        const uint32_t o = RCAM_PLAYER;
        static int32_t last[5];
        const int32_t now[5] = { (int32_t)mem_r32(o + 0x18), (int32_t)mem_r32(o + 0x1c), (int32_t)mem_r32(o + 0x20), mem_r8(o + 0x18c), mem_r8(o + 0x18d) };
        if (kt.ph || memcmp(last, now, sizeof now)) {
            memcpy(last, now, sizeof now);
            rt_logf("kt: vbl %u pos %d %d %d rot %d st %d %d anim %d room %d | ph %d didi %.0f %.0f f %.0f v %.0f walk %.2f reach %.2f sink %.2f\n", hooks_frame(), now[0], now[1], now[2],
                    (int16_t)mem_r16(o + 0x24), now[3], now[4], (int16_t)mem_r16(o + 0xa8), mem_r8(o + 0x3b), kt.ph, kt.x, kt.z, kt.f, kt.v, kt.walk, kt.reach, kt.sink);
        }
    }
    memcpy(cpu.r, save, sizeof save);
}
