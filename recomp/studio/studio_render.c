/* Rugrats: Studio Tour: what the shared renderer needs to know about the 3D it is given (Reptar hooks.c dcls_run and
   the room / object face hooks around it; the reasons and measurements are in the comments there).

   Renderer Fixes, Perspective textures, Ambient occlusion and the room part of Sub-pixel 3D all need to know, per
   GTE point, whether it is room geometry or a world object. The renderer is Reptar's at other addresses (2026-12-24:
   instruction for instruction, but for the farthest ordering-table slot, 13250 here, 16000 / 16250 there):
       800112a8  room geometry renderer (Reptar 80010e14), from the room draw 800348f4 (80033818)
       80010084  model renderer (80010000), from the object draws 80032184 (80031b84) and 80032554 (8003205c) = world
                 objects, and from 8007b16c / 8008b8b4 / 8008b9b4 = other models: never depth tested
       800101f8 / 80010360  object face setup, triangle / quad (80010174 / 800102dc)
       8001174c / 80011838  room face setup, triangle / quad (800112dc / 800113c8)
       800127ac / 80011e24 / 80011ff8  2D split of a triangle / quad, a quad's texture coordinates (800120fc / 80011854
                 / 80011a28)
   800348f4 draws a room's props (list +0x48, calls return to 80034b38) and then its characters (+0x4c, 80034ba4).
   Left out: everything that names one of Reptar's levels or objects (gap colours, back faces, posed parents, the
   flashlight, sign panels) and the near-side object rule. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hw.h"

#define ROOM_OTZ 13250   /* the game's own limits in its face setups */
#define OBJ_OTZ 13250
#define ACTOR_LIST_RA 0x80034ba4u
#define ACTOR_STILL 10

uint32_t hooks_frame(void);
extern uint32_t cam_player;   /* studio_hooks.c: the object the gameplay camera follows */

int gte_dcls = DCLS_NONE;
unsigned gte_oid_bits, gte_oid_fixed;
int gte_obj_backface;
uint32_t gte_backface_frame = ~0u;

int hooks_actor_front(void) {
    static int m = -1;
    if (m < 0) { const char *e = getenv("RUGRATS_ACTORFRONT"); m = e ? atoi(e) : 1; }
    return opt.objsort ? m : 0;
}
static int prop_still(uint32_t obj) {
    static struct { uint32_t obj, sum, seen; int n, moved; } t[256];
    uint32_t sum = 0;
    for (uint32_t o = 0x10; o < 0x40; o += 4) sum = sum * 31u + mem_r32(obj + o);
    const unsigned i = (obj >> 2) * 2654435761u >> 24;
    const uint32_t now = hooks_frame();
    if (t[i].obj != obj || now - t[i].seen > 300) { t[i].obj = obj; t[i].sum = sum; t[i].n = 0; t[i].moved = 0; }
    t[i].seen = now;
    if (t[i].sum != sum) { t[i].sum = sum; t[i].moved = 1; }
    if (t[i].moved) return 0;
    if (t[i].n < ACTOR_STILL) t[i].n++;
    return t[i].n >= ACTOR_STILL;
}
static int dcls_run(void (*fn)(void), int *inside, int cls) {
    if (*inside || !opt.depthfix) return 0;
    const int prev = gte_dcls;
    const unsigned prev_bits = gte_oid_bits;
    *inside = 1; gte_dcls = cls;
    if (cls == DCLS_OBJ) {
        const int m = hooks_actor_front(), actors = cpu.r[31] == ACTOR_LIST_RA, player = cam_player && cpu.r[4] == cam_player;
        const int actor = m == 2 ? actors : player;
        const int still = !actors && !player ? prop_still(cpu.r[4]) : 0;
        gte_oid_bits = !m ? 0 : actor ? OID_ACTOR : actors ? 0 : (m == 2 || still) ? OID_STATIC : 0;
    }
    fn();                                   /* the original */
    *inside = 0; gte_dcls = prev; gte_oid_bits = prev_bits;
    return 1;
}
void f_800112a8(void);
void f_80032184(void);
void f_80032554(void);
int rt_hook_800112a8(void) { static int in; return dcls_run(f_800112a8, &in, DCLS_ROOM); }
int rt_hook_80032184(void) { static int in; return dcls_run(f_80032184, &in, DCLS_OBJ); }
void fp_draw_set(uint32_t obj);   /* studio_opts.c: First Person Camera */
int rt_hook_80032554(void) {
    static int in;
    if (in) return 0;
    fp_draw_set(cpu.r[4]);
    const int r = dcls_run(f_80032554, &in, DCLS_OBJ);
    if (!r) { in = 1; f_80032554(); in = 0; }
    fp_draw_set(0);
    return 1;
}

/* ---- split points: depth and texture fractions of their ends ---- */
void subpx_split(int n, const uint32_t *v, const uint32_t *src, int nm, const int (*mids)[3]);
void subpx_split_uv(const uint32_t *uv);
void f_800127ac(void);
void f_80011e24(void);
void f_80011ff8(void);
int rt_hook_800127ac(void) {
    static int in;
    if (in || !opt.depthfix) return 0;
    const uint32_t v[3] = { cpu.r[17], cpu.r[18], cpu.r[19] }, src[3] = { tag_ld[17], tag_ld[18], tag_ld[19] };
    in = 1; f_800127ac(); in = 0;
    static const int mids[3][3] = { { 9, 0, 1 }, { 11, 0, 2 }, { 10, 1, 2 } };   /* register, ends */
    subpx_split(3, v, src, 3, mids);
    return 1;
}
int rt_hook_80011e24(void) {
    static int in;
    if (in || !opt.depthfix) return 0;
    const uint32_t v[4] = { cpu.r[17], cpu.r[18], cpu.r[19], cpu.r[20] };
    const uint32_t src[4] = { tag_ld[17], tag_ld[18], tag_ld[19], tag_ld[20] };
    in = 1; f_80011e24(); in = 0;
    static const int mids[5][3] = { { 9, 0, 1 }, { 12, 0, 2 }, { 11, 2, 3 }, { 10, 1, 3 }, { 25, 7, 5 } };
    subpx_split(4, v, src, 5, mids);
    return 1;
}
int rt_hook_80011ff8(void) {
    static int in;
    if (in || !opt.depthfix || !opt.perspective) return 0;
    const uint32_t uv[4] = { cpu.r[17], cpu.r[18], cpu.r[19], cpu.r[20] };
    in = 1; f_80011ff8(); in = 0;
    subpx_split_uv(uv);
    return 1;
}

/* ---- room faces reaching behind the camera, and whole faces with perspective textures (hooks.c near_room) ---- */
int gte_sxp(int s, double out[3]);
void gte_proj_params(double *ox, double *oy, double *h, double *w);
static int nr_clip(double (*in)[3], int n, double (*out)[3], double a0, double a1, double a2) {   /* keep a.p >= 0 */
    int m = 0;
    for (int i = 0; i < n && m < 12; i++) {
        const double *A = in[i], *B = in[(i + 1) % n];
        const double fa = a0 * A[0] + a1 * A[1] + a2 * A[2], fb = a0 * B[0] + a1 * B[1] + a2 * B[2];
        if (fa >= 0) { memcpy(out[m], A, sizeof out[m]); m++; }
        if (((fa < 0 && fb > 0) || (fa > 0 && fb < 0)) && m < 12) {
            const double t = fa / (fa - fb);
            for (int k = 0; k < 3; k++) out[m][k] = A[k] + (B[k] - A[k]) * t;
            m++;
        }
    }
    return m;
}
static void near_room(void (*fn)(void), int *in, int nv) {
    static int on = -1, lg = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_NEARROOM"); on = e ? atoi(e) != 0 : 1; }
    if (lg < 0) lg = getenv("RUGRATS_NEARROOMLOG") != NULL;
    *in = 1; fn(); *in = 0;
    const uint32_t w = mem_r32(cpu.r[16]), tab = cpu.r[14];
    const uint32_t off[4] = { (w & 0xffu) << 3, (w >> 5) & 0x7f8u, (w >> 13) & 0x7f8u, (w >> 21) & 0x7f8u };
    if (gte_dcls != DCLS_ROOM) return;   /* an object face (traced above): nothing else here */
    /* No 2D split with perspective textures (2026-11-20, user: Grandpa's Teeth, the bricks along the hedge border
       bend upward past a certain camera position). The caller splits a face that passed in 2D (flags 0x20: all
       corners SZ < 8192 -> 2 pieces, 0x40: < 4096 -> 4; t7 bits 21 / 22), with each new corner at the average
       texture coordinate, to hide the PS1's affine warp. The garden wall's quads have texture coordinates that are
       not a flat function of their 3D corners (trapezoid stretch, up to ~30 texels off), so with perspective-correct
       pieces the bricks bend along whatever cut the pieces have, and the cut changes when the camera crosses the
       split distance: the texture jumps there. With perspective textures on, a face that is not at the lens (every
       corner SZ >= RUGRATS_NOSPLITZ, default 160: below ~158 = H / 2 the GTE divide overflows; 1000 until 2026-12-22,
       the Pig Cop's LAPD text jumped there) and within the PS1's polygon size limit (< 1024 x 512) is drawn
       whole (first try capped it at 512 x 256: tall hedge faces beside the wall kept their splits and still bent).
       RUGRATS_NOSPLIT=0 = the game's splits (old). */
    if ((int32_t)cpu.r[25] > 0 && (cpu.r[23] & (3u << 21)) && opt.perspective && gte_dcls == DCLS_ROOM) {
        static int ns = -1, zmin = -1;
        if (ns < 0) { const char *e = getenv("RUGRATS_NOSPLIT"); ns = e ? atoi(e) != 0 : 1; }
        if (zmin < 0) { const char *e = getenv("RUGRATS_NOSPLITZ"); zmin = e ? atoi(e) : 160; }
        if (ns) {
            int x0 = 1 << 20, x1 = -(1 << 20), y0 = 1 << 20, y1 = -(1 << 20), ok = 1;
            for (int k = 0; k < nv && ok; k++) {
                const uint32_t sxy = mem_r32(tab + off[k]), fl = mem_r32(tab + off[k] + 4);
                const int sx = (int16_t)sxy, sy = (int16_t)(sxy >> 16);
                ok = (int)(fl & 0xffffu) >= zmin && sx > -1024 && sx < 1023 && sy > -1024 && sy < 1023;
                if (sx < x0) x0 = sx;
                if (sx > x1) x1 = sx;
                if (sy < y0) y0 = sy;
                if (sy > y1) y1 = sy;
            }
            if (ok && x1 - x0 < 1024 && y1 - y0 < 512) cpu.r[23] &= ~(3u << 21);
            else if (lg) {
                int zm = 1 << 30;
                for (int k = 0; k < nv; k++) { const int z = (int)(mem_r32(tab + off[k] + 4) & 0xffffu); if (z < zm) zm = z; }
                rt_logf("f%u nosplit kept split: %s min SZ %d bbox %d,%d..%d,%d\n", present_count, ok ? "size" : "near/pinned", zm, x0, y0, x1, y1);
            }
        }
    }
    if ((int32_t)cpu.r[25] > 0 || !on || gte_dcls != DCLS_ROOM || !opt.subpixel) return;
    uint32_t all = 0xffffffffu, anynear = 0;
    for (int k = 0; k < nv; k++) { const uint32_t fl = mem_r32(tab + off[k] + 4); all &= fl; anynear |= fl & (1u << 20); }
    if (lg && atoi(getenv("RUGRATS_NEARROOMLOG")) == 2) {   /* debug: every culled room face */
        char b[300]; int m = 0;
        for (int k = 0; k < nv; k++) {
            const uint32_t fl = mem_r32(tab + off[k] + 4), sxy = mem_r32(tab + off[k]);
            m += snprintf(b + m, sizeof b - m, " (%d,%d sz%u fl%02x)", (int16_t)sxy, (int16_t)(sxy >> 16), fl & 0xffffu, (fl >> 16) & 0x7f);
        }
        rt_logf("f%u roomcull %s and %02x t23 %08x%s\n", present_count, nv == 4 ? "quad" : "tri", (all >> 16) & 0x7f, cpu.r[23], b);
    }
    if (!((all >> 16) & 0x1f) || ((all >> 16) & 0x10)) return;   /* culled for another reason / all near */
    if (!anynear) {
        /* Just outside the room rect (2026-11-20, same bar, the actual cause): the far room was entered through a
           portal whose rect ends at the street; that room's next row of street tiles lies a little in front of the
           portal plane, projects just below the rect's bottom edge, and every corner's "below" outcode culled it,
           while the near room's floor ends before it. A face culled only by "below the rect" passes when it reaches
           within RUGRATS_ROOMRECTPAD native pixels (default 16, 0 = off) of the rect's bottom edge; it then goes
           through the game's own pass path (OTZ limit, double-sided flag, NCLIP). Below only: padding every side
           also let far buildings poke up past a near roofline in 16 px ragged bits. */
        static int pad = -1;
        if (pad < 0) { const char *e = getenv("RUGRATS_ROOMRECTPAD"); pad = e ? atoi(e) : 16; }
        if (pad <= 0 || ((all >> 16) & 0xf) != 8) return;   /* below the rect only (floor in front of the doorway) */
        const uint32_t ry = mem_r32(cpu.r[6] + 0x1c);
        const int y1 = (int16_t)(ry >> 16) + pad;
        int below = 1;
        for (int k = 0; k < nv && below; k++) below = (int16_t)(mem_r32(tab + off[k]) >> 16) > y1;
        if (below) return;
        gte_mtc2_sxy(12, cpu.r[17], tag_ld[17]);
        gte_mtc2_sxy(13, cpu.r[18], tag_ld[18]);
        gte_mtc2_sxy(14, cpu.r[19], tag_ld[19]);
        const int32_t otz = (int32_t)cpu.r[21] >> 2;
        cpu.r[21] = (uint32_t)otz;
        if (otz >= ROOM_OTZ) { cpu.r[25] = 0; return; }
        if (cpu.r[23] & 0x200u) { cpu.r[25] = 1; }
        else {
            gte_op(0x1400006u);
            int32_t a = (int32_t)gte_read(24);
            if (nv == 4) {
                gte_mtc2_sxy(12, cpu.r[20], tag_ld[20]);
                if (a <= 0) { gte_op(0x1400006u); a = -(int32_t)gte_read(24); }
            }
            cpu.r[25] = (uint32_t)a;
        }
        if (lg) rt_logf("f%u roomrect %s outside the rect by < %d px: %s\n", present_count, nv == 4 ? "quad" : "tri", pad,
                        (int32_t)cpu.r[25] > 0 ? "drawn" : "back face");
        return;
    }
    /* camera-space points: load the corners through the GTE's tag path (R17..R20 hold them with their sources) */
    double P[4][3];
    static const int reg[4] = { 17, 18, 19, 20 };
    for (int k = 0; k < nv; k++) {
        gte_mtc2_sxy(12, cpu.r[reg[k]], tag_ld[reg[k]]);
        if (!gte_sxp(0, P[k])) return;
    }
    /* facing: det(P0, P1, P2) > 0 = front (same sign as the screen area when all are in front); quads also try the
       game's second triangle (v3, v1, v2), negated */
    #define DET3(a, b, c) ((a)[0] * ((b)[1] * (c)[2] - (b)[2] * (c)[1]) - (a)[1] * ((b)[0] * (c)[2] - (b)[2] * (c)[0]) + (a)[2] * ((b)[0] * (c)[1] - (b)[1] * (c)[0]))
    const int front = DET3(P[0], P[1], P[2]) > 0 || (nv == 4 && -DET3(P[3], P[1], P[2]) > 0);
    #undef DET3
    if (!front) return;
    /* anything left inside the room rect in front of the lens? (quad corner order 0 1 3 2 around) */
    double ox, oy, hh, ww;
    gte_proj_params(&ox, &oy, &hh, &ww);
    const uint32_t rx = mem_r32(cpu.r[6] + 0x18), ry = mem_r32(cpu.r[6] + 0x1c);
    const double x0 = (int16_t)rx, x1 = (int16_t)(rx >> 16), y0 = (int16_t)ry, y1 = (int16_t)(ry >> 16);
    double a[12][3], b[12][3];
    static const int ring4[4] = { 0, 1, 3, 2 };
    int n = nv;
    for (int k = 0; k < nv; k++) memcpy(a[k], P[nv == 4 ? ring4[k] : k], sizeof a[k]);
    n = nr_clip(a, n, b, 0, 0, 1);  for (int k = 0; k < n; k++) b[k][2] -= 16;   /* z >= 16: shift, clip, shift back */
    n = nr_clip(b, n, a, 0, 0, 1);  for (int k = 0; k < n; k++) a[k][2] += 16;
    n = nr_clip(a, n, b, hh * ww, 0, ox - x0);     /* sx >= x0 */
    n = nr_clip(b, n, a, -hh * ww, 0, x1 - ox);    /* sx <= x1 */
    n = nr_clip(a, n, b, 0, hh, oy - y0);          /* sy >= y0 */
    n = nr_clip(b, n, a, 0, -hh, y1 - oy);         /* sy <= y1 */
    if (lg) {
        rt_logf("f%u nearroom %s %d corners z %.0f %.0f %.0f%s%.0f -> %d left (rect %.0f,%.0f..%.0f,%.0f", present_count,
                nv == 4 ? "quad" : "tri", nv, P[0][2], P[1][2], P[2][2], nv == 4 ? " " : "", nv == 4 ? P[3][2] : 0.0, n, x0, y0, x1, y1);
        for (int k = 0; k < nv; k++)
            if (P[k][2] > 1) rt_logf(" c%d %.0f,%.0f", k, ox + hh * ww * P[k][0] / P[k][2], oy + hh * P[k][1] / P[k][2]);
        rt_logf(")\n");
    }
    if (n < 3) return;
    /* the game's pass path: SXY0-2 = corners 0-2, OTZ check, draw */
    gte_mtc2_sxy(12, cpu.r[17], tag_ld[17]);
    gte_mtc2_sxy(13, cpu.r[18], tag_ld[18]);
    gte_mtc2_sxy(14, cpu.r[19], tag_ld[19]);
    const int32_t otz = (int32_t)cpu.r[21] >> 2;
    if (otz >= ROOM_OTZ) return;
    cpu.r[21] = (uint32_t)otz;
    cpu.r[25] = 1;
}
void f_8001174c(void);
void f_80011838(void);
int rt_hook_8001174c(void) { static int in; if (in || gte_dcls != DCLS_ROOM) return 0; near_room(f_8001174c, &in, 3); return 1; }
int rt_hook_80011838(void) { static int in; if (in || gte_dcls != DCLS_ROOM) return 0; near_room(f_80011838, &in, 4); return 1; }

/* ---- object faces reaching behind the camera (hooks.c obj_lens_rescue) ---- */
static int obj_lens_on(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_OBJLENS"); on = e ? atoi(e) != 0 : 1; }
    return on && opt.subpixel && opt.objsort && opt.depthfix && (gte_dcls == DCLS_OBJ || on == 2);   /* part of "Fix model sort glitches" */
}
static void obj_lens_rescue(int nv) {
    static int lg = -1;
    if (lg < 0) { const char *e = getenv("RUGRATS_OBJLENSLOG"); lg = e ? atoi(e) : 0; }
    const uint32_t w = mem_r32(cpu.r[16] + 4), flags = mem_r32(cpu.r[16]), tab = cpu.r[14];
    const uint32_t off[4] = { (w & 0xffu) << 3, (w >> 5) & 0x7f8u, (w >> 13) & 0x7f8u, (w >> 21) & 0x7f8u };
    /* a corner at / behind the lens: object vertices get no "near" outcode bit; SZ below the projection distance H
       (0 when behind the camera) or a position pinned at the GTE's +-1024 screen limit */
    uint32_t anynear = 0;
    const uint32_t hproj = gte_read(58) & 0xffffu;
    for (int k = 0; k < nv; k++) {
        const uint32_t sxy = mem_r32(tab + off[k]), sz = mem_r32(tab + off[k] + 4) & 0xffffu;
        const int sx = (int16_t)sxy, sy = (int16_t)(sxy >> 16);
        anynear |= sz < hproj || sx <= -1024 || sx >= 1023 || sy <= -1024 || sy >= 1023;
    }
    if (lg > 1) {
        rt_logf("f%u objlens? %s dcls %d flags %08x", present_count, nv == 4 ? "quad" : "tri", gte_dcls, flags);
        for (int k = 0; k < nv; k++) { const uint32_t sxy = mem_r32(tab + off[k]), fl = mem_r32(tab + off[k] + 4);
            rt_logf(" (%d,%d sz%u fl%02x)", (int16_t)sxy, (int16_t)(sxy >> 16), fl & 0xffffu, (fl >> 16) & 0x7f); }
        rt_logf("\n");
    }
    if (!anynear) return;
    double P[4][3];
    static const int reg[4] = { 17, 18, 19, 20 };
    for (int k = 0; k < nv; k++) {
        gte_mtc2_sxy(12, cpu.r[reg[k]], tag_ld[reg[k]]);
        if (!gte_sxp(0, P[k])) return;
    }
    if (!(flags & 1)) {
        #define DET3(a, b, c) ((a)[0] * ((b)[1] * (c)[2] - (b)[2] * (c)[1]) - (a)[1] * ((b)[0] * (c)[2] - (b)[2] * (c)[0]) + (a)[2] * ((b)[0] * (c)[1] - (b)[1] * (c)[0]))
        const int front = DET3(P[0], P[1], P[2]) > 0 || (nv == 4 && -DET3(P[3], P[1], P[2]) > 0);
        #undef DET3
        if (!front) return;
    }
    double ox, oy, hh, ww;
    gte_proj_params(&ox, &oy, &hh, &ww);
    const double x0 = -400, x1 = 400, y0 = -200, y1 = 200;   /* the drawing area (16:9 too) plus a band */
    double a[12][3], b[12][3];
    static const int ring4[4] = { 0, 1, 3, 2 };
    int n = nv;
    for (int k = 0; k < nv; k++) memcpy(a[k], P[nv == 4 ? ring4[k] : k], sizeof a[k]);
    n = nr_clip(a, n, b, 0, 0, 1);  for (int k = 0; k < n; k++) b[k][2] -= 16;   /* z >= 16 */
    n = nr_clip(b, n, a, 0, 0, 1);  for (int k = 0; k < n; k++) a[k][2] += 16;
    n = nr_clip(a, n, b, hh * ww, 0, ox - x0);
    n = nr_clip(b, n, a, -hh * ww, 0, x1 - ox);
    n = nr_clip(a, n, b, 0, hh, oy - y0);
    n = nr_clip(b, n, a, 0, -hh, y1 - oy);
    if (lg) rt_logf("f%u objlens %s z %.0f %.0f %.0f%s%.0f -> %d left\n", present_count, nv == 4 ? "quad" : "tri",
                    P[0][2], P[1][2], P[2][2], nv == 4 ? " " : "", nv == 4 ? P[3][2] : 0.0, n);
    if (n < 3) return;
    gte_mtc2_sxy(12, cpu.r[17], tag_ld[17]);
    gte_mtc2_sxy(13, cpu.r[18], tag_ld[18]);
    gte_mtc2_sxy(14, cpu.r[19], tag_ld[19]);
    gte_op(0x158002du);   /* AVSZ3 over SZ1-3 (written by the setup), as the game does for both */
    const int32_t otz = (int32_t)gte_read(7);
    if (otz >= OBJ_OTZ) return;
    cpu.r[21] = (uint32_t)otz;
    cpu.r[25] = 1;
}
static int near_face(void (*fn)(void), int *in, int nv) {
    if (*in || !obj_lens_on()) return 0;
    *in = 1; fn(); *in = 0;
    if ((int32_t)cpu.r[25] <= 0) obj_lens_rescue(nv);
    return 1;
}
void f_800101f8(void);
void f_80010360(void);
int rt_hook_800101f8(void) { static int in; return near_face(f_800101f8, &in, 3); }
int rt_hook_80010360(void) { static int in; return near_face(f_80010360, &in, 4); }
