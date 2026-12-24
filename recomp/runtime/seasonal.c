/* Seasonal Decorations (2026-12-18, user: "a Christmas tree in the space in front of Tommy, with a few presents
   underneath"; F1 Enhancements, ini [game] seasonal, default 1 On; RUGRATS_SEASONAL=0/1 overrides it).

   The models are our own, built here from code (no game data): untextured flat-shaded polygons in the game's model
   record format, so the game draws them like any other prop. hubrooms.c puts them into the house's model bank and adds
   one spawn record for each when the house (db 1) loads.

   Model record (a DBxxMOD.BIN bank entry, offsets from the record start):
     +0x00 0                 +0x04 0x441800 + 4 * colours (the authoring tool's value; kept the same)
     +0x08 boxes << 16 | radius            +0x0c 0x24 = offset of the boxes
     +0x10 colours << 16 | vertices        +0x14 vertices offset (8 bytes each: x, y, z, 0)
     +0x18 colour table offset (4 bytes each: r, g, b, 0)     +0x1c face groups offset      +0x20 0
     +0x24 boxes, 16 bytes each: min x, y, z, 0, max x, y, z, radius
   Face groups: u16 type, u16 count, then count faces; 0x00ff ends the list. Flat triangle 0x20 / flat quad 0x28,
   12 bytes: +0 flags (bit 0 = double sided), +4 corner indices (u8; quads are a strip: 0,1,2 and 1,2,3), +8 r, g, b,
   GP0 code. y is down (negative = up). A face is front-facing when cross(v1 - v0, v2 - v0) points into the model
   (checked on the hub's milk bottle, bank 521). Lighting is not applied by the game to these colours (they are drawn
   as they are, as the bottle's), so the shading is baked in per face from one light direction.

   Objects: the game's global object table (56-byte records, +0 = bank id) has many static-prop records the hub never
   spawns whose bank ids are not in the hub's bank; laid out exactly as the bedside table's (object 66). The tree is
   object 24 (bank 631), the presents object 25 (bank 607).

   Placement: the living room floor (room 23, floor y 1024), against the wall (x 0) ahead of where the user's save (Test Build
   slot 1, 2026-12-18 18:41, Tommy at 2848,779,13902, camera looking along x -0.46, z +0.89) has Tommy, to the right of
   the toy guitar (1874,958,16583).

   Wreath (2026-12-24, user: "a Christmas wreath on the inside of the front door"): the same kind of model, but not a
   spawned object: the game would give it the props' round blocker (~1130) and Tommy could not walk up to the door.
   hooks.c draws it after the front room like the family portrait (decor[] there).

   Stockings on the fireplace mantel and string lights around the stair banister (2026-12-24, user): drawn the same
   way. The lights are four models, one per rail piece, each in two versions: every other bulb lit / dim (hooks.c
   swaps them, so they twinkle).

   Garlands around the doorways and a mistletoe in the opening between the front room and the living room (2026-12-24,
   user): the same way; three garland shapes (doorway, wide opening, kitchen arch), each used on several doorways.

   A fire in the living room's fireplace (2026-12-24, user): the same way, eight poses shown in a loop. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "hw.h"
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define MAXV 256
#define MAXF 512
typedef struct {
    int16_t v[MAXV][3]; int nv;
    struct { uint8_t n, ds, i[4], c[3]; } f[MAXF]; int nf;
} Mdl;

static const double LX = 0.35, LY = -0.85, LZ = 0.40;   /* toward the light: from above, front, a bit right */

#define TREE_SCALE    2.0    /* 2026-12-18 user: "make the tree bigger", then "bigger than that" (1.0 = 2455 tall with
                                the star; 2.0 = 4910, the room is 5120 floor to ceiling) */
#define WREATH_SCALE  1.2    /* 2026-12-24 user: "a bit bigger" (1.0 = 1250 across; 1.2 = 1500, the door is 2087) */
#define PRESENT_SCALE 1.5    /* the presents with it (sizes and distances from the trunk) */
static double vscale = 1;     /* every vertex is scaled by this (the tree's parts are laid out at size 1.0) */
static int vtx(Mdl *m, double x, double y, double z) {
    if (m->nv >= MAXV) return 0;
    x *= vscale; y *= vscale; z *= vscale;
    m->v[m->nv][0] = (int16_t)lround(x); m->v[m->nv][1] = (int16_t)lround(y); m->v[m->nv][2] = (int16_t)lround(z);
    return m->nv++;
}
static void sub3(const int16_t *a, const int16_t *b, double *o) { for (int k = 0; k < 3; k++) o[k] = (double)a[k] - b[k]; }
static void cross3(const double *a, const double *b, double *o) {
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
/* shade: base colour * (ambient + diffuse) from the outward normal; emissive = as given */
static void shade(const double n[3], const uint8_t rgb[3], int emissive, uint8_t out[3]) {
    double l = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), d = 0;
    const double ll = sqrt(LX * LX + LY * LY + LZ * LZ);
    if (l > 0) d = (n[0] * LX + n[1] * LY + n[2] * LZ) / (l * ll);
    double k = emissive ? 0.85 + 0.15 * fabs(d) : 0.55 + 0.45 * (d > 0 ? d : 0) + 0.1 * (d < 0 ? -d : 0) * 0.5;
    for (int c = 0; c < 3; c++) { double v = rgb[c] * k; out[c] = (uint8_t)(v > 255 ? 255 : v < 0 ? 0 : v); }
}
/* face with corners a..(d) in perimeter order; out = a point inside the piece (orients the face outward) */
static void face(Mdl *m, int n, const int *p, const double out[3], const uint8_t rgb[3], int ds, int emissive) {
    if (m->nf >= MAXF) return;
    double e1[3], e2[3], nr[3], cen[3] = { 0, 0, 0 };
    sub3(m->v[p[1]], m->v[p[0]], e1); sub3(m->v[p[2]], m->v[p[0]], e2); cross3(e1, e2, nr);
    for (int k = 0; k < n; k++) for (int c = 0; c < 3; c++) cen[c] += m->v[p[k]][c] / (double)n;
    const double dir[3] = { cen[0] - out[0], cen[1] - out[1], cen[2] - out[2] };
    double s = nr[0] * dir[0] + nr[1] * dir[1] + nr[2] * dir[2];   /* > 0: this perimeter's normal points outward */
    int q[4];
    for (int k = 0; k < n; k++) q[k] = p[k];
    if (s > 0) {                       /* front faces need the normal of the first three pointing inward: reverse */
        for (int k = 0; k < n; k++) q[k] = p[(n - k) % n];
        for (int c = 0; c < 3; c++) nr[c] = -nr[c];
    }
    const double outn[3] = { -nr[0], -nr[1], -nr[2] };
    m->f[m->nf].n = (uint8_t)n; m->f[m->nf].ds = (uint8_t)ds;
    if (n == 4) { m->f[m->nf].i[0] = (uint8_t)q[0]; m->f[m->nf].i[1] = (uint8_t)q[1]; m->f[m->nf].i[2] = (uint8_t)q[3]; m->f[m->nf].i[3] = (uint8_t)q[2]; }
    else for (int k = 0; k < 3; k++) m->f[m->nf].i[k] = (uint8_t)q[k];
    shade(outn, rgb, emissive, m->f[m->nf].c);
    m->nf++;
}
static void tri(Mdl *m, int a, int b, int c, const double o[3], const uint8_t rgb[3], int ds, int em) { const int p[3] = { a, b, c }; face(m, 3, p, o, rgb, ds, em); }
static void quad(Mdl *m, int a, int b, int c, int d, const double o[3], const uint8_t rgb[3], int ds, int em) { const int p[4] = { a, b, c, d }; face(m, 4, p, o, rgb, ds, em); }

/* box turned by yaw about its centre (cx, cz), bottom at y0, height h (up = -y); bottom face left out */
static void box(Mdl *m, double cx, double y0, double cz, double w, double d, double h, double yaw, const uint8_t rgb[3]) {
    const double c = cos(yaw), s = sin(yaw);
    int v[8];
    for (int k = 0; k < 8; k++) {
        const double lx = (k & 1 ? 0.5 : -0.5) * w, lz = (k & 2 ? 0.5 : -0.5) * d, y = k & 4 ? y0 - h : y0;
        v[k] = vtx(m, cx + lx * c - lz * s, y, cz + lx * s + lz * c);
    }
    const double o[3] = { cx, y0 - h / 2, cz };
    quad(m, v[4], v[5], v[7], v[6], o, rgb, 0, 0);   /* top */
    quad(m, v[0], v[1], v[5], v[4], o, rgb, 0, 0);
    quad(m, v[2], v[3], v[7], v[6], o, rgb, 0, 0);
    quad(m, v[0], v[2], v[6], v[4], o, rgb, 0, 0);
    quad(m, v[1], v[3], v[7], v[5], o, rgb, 0, 0);
}
static void octa(Mdl *m, double x, double y, double z, double r, const uint8_t rgb[3]) {   /* ornament */
    const int t = vtx(m, x, y - r, z), b = vtx(m, x, y + r, z);
    int e[4];
    for (int k = 0; k < 4; k++) e[k] = vtx(m, x + r * cos(k * M_PI / 2 + 0.4), y, z + r * sin(k * M_PI / 2 + 0.4));
    const double o[3] = { x, y, z };
    for (int k = 0; k < 4; k++) { tri(m, t, e[k], e[(k + 1) % 4], o, rgb, 0, 1); tri(m, b, e[k], e[(k + 1) % 4], o, rgb, 0, 1); }
}
/* five-pointed star in the plane through the y axis at angle a (a = 0: the x-y plane) */
static void star(Mdl *m, double cy, double ro, double ri, double th, double a) {
    static const uint8_t gold[3] = { 255, 214, 40 };
    const double nx = -sin(a), nz = cos(a), ux = cos(a), uz = sin(a);   /* plane normal, in-plane horizontal */
    const int f = vtx(m, nx * th, cy, nz * th), b = vtx(m, -nx * th, cy, -nz * th);
    int r[10];
    for (int k = 0; k < 10; k++) {
        const double ang = -M_PI / 2 + k * M_PI / 5, rr = k & 1 ? ri : ro;
        r[k] = vtx(m, ux * rr * cos(ang), cy + rr * sin(ang), uz * rr * cos(ang));
    }
    const double o[3] = { 0, cy, 0 };
    for (int k = 0; k < 10; k++) { tri(m, f, r[k], r[(k + 1) % 10], o, gold, 0, 1); tri(m, b, r[k], r[(k + 1) % 10], o, gold, 0, 1); }
}

static void build_tree(Mdl *m) {
    static const uint8_t skirt_r[3] = { 200, 30, 36 }, skirt_w[3] = { 235, 235, 235 }, bark[3] = { 104, 62, 30 };
    static const uint8_t green[3][3] = { { 30, 112, 46 }, { 36, 128, 52 }, { 24, 96, 40 } };
    static const uint8_t orn[5][3] = { { 225, 30, 30 }, { 245, 190, 40 }, { 50, 90, 235 }, { 210, 210, 225 }, { 170, 60, 200 } };
    /* tree skirt: 12 slices, red and white, just above the floor */
    {
        const int c = vtx(m, 0, -10, 0);
        int r[12];
        for (int k = 0; k < 12; k++) r[k] = vtx(m, 760 * cos(k * M_PI / 6), -10, 760 * sin(k * M_PI / 6));
        const double o[3] = { 0, 100, 0 };
        for (int k = 0; k < 12; k++) tri(m, c, r[k], r[(k + 1) % 12], o, k & 1 ? skirt_w : skirt_r, 0, 0);
    }
    /* trunk: hexagonal, floor to the lowest branches */
    {
        int lo[6], hi[6];
        for (int k = 0; k < 6; k++) {
            lo[k] = vtx(m, 85 * cos(k * M_PI / 3), -10, 85 * sin(k * M_PI / 3));
            hi[k] = vtx(m, 85 * cos(k * M_PI / 3), -340, 85 * sin(k * M_PI / 3));
        }
        const double o[3] = { 0, -170, 0 };
        for (int k = 0; k < 6; k++) quad(m, lo[k], lo[(k + 1) % 6], hi[(k + 1) % 6], hi[k], o, bark, 0, 0);
    }
    /* four tiers of branches: cones whose rim zigzags in and out and droops at the tips */
    static const double tier[4][3] = { { 680, -300, -1150 }, { 545, -760, -1520 }, { 410, -1160, -1860 }, { 270, -1520, -2160 } };
    int on = 0;
    for (int t = 0; t < 4; t++) {
        const double R = tier[t][0], yb = tier[t][1], yt = tier[t][2], tw = t * 0.26;
        const int ap = vtx(m, 0, yt, 0), un = vtx(m, 0, yb - 140, 0);
        int r[12];
        for (int k = 0; k < 12; k++) {
            const double a = k * M_PI / 6 + tw, rr = k & 1 ? R * 0.80 : R;
            r[k] = vtx(m, rr * cos(a), k & 1 ? yb - 50 : yb + 25, rr * sin(a));
        }
        const double oc[3] = { 0, yb + 60, 0 }, ou[3] = { 0, yb - 500, 0 };
        for (int k = 0; k < 12; k++) {
            tri(m, ap, r[k], r[(k + 1) % 12], oc, green[(k + t) % 3], 0, 0);
            tri(m, un, r[k], r[(k + 1) % 12], ou, green[2], 0, 0);
        }
        /* ornaments on the cone, 62% of the way down from the tip, a little out from its surface */
        const int no = t == 3 ? 2 : 4;
        for (int k = 0; k < no; k++) {
            const double a = k * 2 * M_PI / no + (t & 1) * M_PI / no + tw + 0.3, f = 0.66;
            const double rr = R * f + 38, y = yt + (yb - yt) * f + 10;
            octa(m, rr * cos(a), y, rr * sin(a), t == 0 ? 62 : 52, orn[on++ % 5]);
        }
    }
    star(m, -2280, 175, 72, 34, 0);
    star(m, -2280, 175, 72, 34, M_PI / 2);
}

static void build_presents(Mdl *m) {
    /* box colour, ribbon colour; placed around the tree's front (local +z) at its skirt's edge */
    static const struct { double a, r, w, d, h, yaw; uint8_t box[3], rib[3]; } p[] = {
        {  0.05, 640, 360, 300, 260,  0.20, { 200,  28,  36 }, { 245, 200,  60 } },
        {  0.75, 700, 280, 280, 330, -0.35, {  40, 140,  70 }, { 220,  30,  40 } },
        { -0.70, 690, 400, 260, 200,  0.55, {  50,  90, 220 }, { 240, 240, 240 } },
        {  1.45, 640, 240, 240, 200,  0.10, { 240, 190,  50 }, { 200,  30,  40 } },
        { -1.40, 620, 300, 220, 270, -0.20, { 150,  60, 190 }, { 225, 225, 235 } },
        { -0.35, 980, 220, 200, 170,  0.80, { 235, 235, 235 }, {  40, 140,  70 } },
    };
    for (size_t i = 0; i < sizeof p / sizeof p[0]; i++) {
        const double cx = p[i].r * sin(p[i].a), cz = p[i].r * cos(p[i].a), e = 7, rw = p[i].w * 0.16;
        box(m, cx, 0, cz, p[i].w, p[i].d, p[i].h, p[i].yaw, p[i].box);
        box(m, cx, 0, cz, p[i].w + 2 * e, rw, p[i].h + e, p[i].yaw, p[i].rib);   /* ribbons, over the top and down */
        box(m, cx, 0, cz, rw, p[i].d + 2 * e, p[i].h + e, p[i].yaw, p[i].rib);
        {   /* bow: two loops leaning out from the top centre, double sided */
            const double c = cos(p[i].yaw), s = sin(p[i].yaw), top = -(p[i].h + e), L = p[i].w * 0.24;
            const int k0 = vtx(m, cx, top - 4, cz);
            int lp[4];
            for (int k = 0; k < 4; k++) {
                const double lx = (k < 2 ? -L : L), lz = (k & 1 ? 0.35 : -0.35) * L;
                lp[k] = vtx(m, cx + lx * c - lz * s, top - L * 0.55, cz + lx * s + lz * c);
            }
            const double o[3] = { cx, top + 50, cz };
            tri(m, k0, lp[0], lp[1], o, p[i].rib, 1, 0);
            tri(m, k0, lp[2], lp[3], o, p[i].rib, 1, 0);
        }
    }
}

/* Front door wreath: centre = origin, back at z 0 (the door), front toward +z. A ring of fir in three layers of
   points (outer, inner, crest), loose sprigs on it, gold and red balls, a red bow at the bottom. No back faces: it
   hangs flat on the door. */
static void build_wreath(Mdl *m) {
    static const uint8_t green[4][3] = { { 34, 124, 50 }, { 26, 100, 42 }, { 44, 142, 58 }, { 30, 112, 46 } };
    static const uint8_t red[3] = { 214, 26, 34 }, dred[3] = { 176, 18, 28 }, gold[3] = { 250, 200, 48 };
    enum { N = 32 };
    int o[N], c[N], i[N];
    for (int k = 0; k < N; k++) {
        const double a = k * 2 * M_PI / N, t = k & 1 ? 1 : 0, w = 14 * sin(k * 2.4);
        o[k] = vtx(m, (t ? 610 + w : 505) * cos(a), (t ? 610 + w : 505) * sin(a), t ? 26 : 12);
        c[k] = vtx(m, (450 + w) * cos(a), (450 + w) * sin(a), t ? 96 : 124);
        i[k] = vtx(m, (t ? 345 : 288 + w) * cos(a), (t ? 345 : 288 + w) * sin(a), t ? 12 : 26);
    }
    for (int k = 0; k < N; k++) {
        const int n = (k + 1) % N;
        const double a = (k + 0.5) * 2 * M_PI / N, in[3] = { 450 * cos(a), 450 * sin(a), -300 };
        tri(m, o[k], o[n], c[k], in, green[k % 4], 0, 0);
        tri(m, c[k], o[n], c[n], in, green[(k + 1) % 4], 0, 0);
        tri(m, i[k], i[n], c[k], in, green[(k + 2) % 4], 0, 0);
        tri(m, c[k], i[n], c[n], in, green[(k + 3) % 4], 0, 0);
    }
    /* sprigs: thin leaves lying along the ring, tips lifted off it, alternately outward and inward */
    for (int k = 0; k < 20; k++) {
        const double a = k * 2 * M_PI / 20 + 0.1, b = a + 0.30, r1 = k & 1 ? 560 : 350;
        const int p0 = vtx(m, 490 * cos(a), 490 * sin(a), 108), p1 = vtx(m, 410 * cos(a), 410 * sin(a), 108);
        const int p2 = vtx(m, r1 * cos(b), r1 * sin(b), 146);
        const double in[3] = { 450 * cos(a), 450 * sin(a), -300 };
        tri(m, p0, p1, p2, in, green[k & 1 ? 2 : 0], 1, 0);
    }
    /* balls, clear of the bow (the bottom is +y: angle 90 degrees) */
    for (int k = 0; k < 7; k++) {
        const double a = M_PI / 2 + (k + 1) * 2 * M_PI / 8;
        octa(m, 455 * cos(a), 455 * sin(a), 140, 58, k & 1 ? gold : red);
    }
    /* bow: two loops (front fold and back fold), two tails, the knot */
    for (int s = -1; s <= 1; s += 2) {
        const double y = 450, in[3] = { s * 150, y, -300 };
        const int k0 = vtx(m, s * 20, y - 34, 176), k1 = vtx(m, s * 20, y + 34, 176);
        const int a0 = vtx(m, s * 265, y - 135, 200), a1 = vtx(m, s * 285, y + 85, 200);
        const int b0 = vtx(m, s * 150, y - 10, 232);
        tri(m, k0, a0, b0, in, red, 1, 0); tri(m, a0, a1, b0, in, dred, 1, 0);
        tri(m, a1, k1, b0, in, red, 1, 0); tri(m, k1, k0, b0, in, dred, 1, 0);
        const int t0 = vtx(m, s * 10, y + 20, 168), t1 = vtx(m, s * 60, y + 10, 168);
        const int t2 = vtx(m, s * 120, y + 330, 120), t3 = vtx(m, s * 225, y + 290, 120);
        quad(m, t0, t1, t3, t2, in, dred, 1, 0);
    }
    octa(m, 0, 450, 200, 62, red);
}

/* Four stockings (Tommy, Didi, Stu, Grandpa) on the mantel's front edge (fireplace object 815: shelf front x 1313, y
   -1169..-1009, z 8063..11339; the stone below it x 1234, the opening's top y -282). Origin = the middle of that edge;
   front toward +x, +z is to the right when looking at it. */
static void build_stockings(Mdl *m) {
    static const uint8_t white[3] = { 240, 240, 236 }, gold[3] = { 250, 200, 48 };
    static const struct { uint8_t body[3], toe[3]; } st[4] = {
        { {  60, 130, 226 }, { 245, 205,  60 } }, { { 206,  26,  36 }, {  38, 140,  62 } },
        { {  38, 140,  62 }, { 206,  26,  36 } }, { { 146,  64, 190 }, { 240, 240, 236 } } };
    /* outline (right, down), then the middle line that stands out */
    static const int16_t ol[9][2] = { { -100, 90 }, { -98, 420 }, { -96, 600 }, { -10, 690 }, { 235, 688 }, { 318, 600 },
                                      { 255, 500 }, { 115, 440 }, { 100, 90 } };
    static const int16_t mid[4][2] = { { 0, 90 }, { 4, 440 }, { 60, 580 }, { 225, 592 } };
    const double T = 1.12;
    for (int k = 0; k < 4; k++) {
        const double z0 = (k - 1.5) * 780 - 60;
        int o[9], c[4], v[8];
        for (int i = 0; i < 9; i++) o[i] = vtx(m, 14, ol[i][1] * T, z0 + ol[i][0] * T);
        for (int i = 0; i < 4; i++) c[i] = vtx(m, i == 0 ? 90 : 118, mid[i][1] * T, z0 + mid[i][0] * T);
        const double in[3] = { -500, 380 * T, z0 };
        const uint8_t *b = st[k].body, *t = st[k].toe;
        quad(m, o[0], o[1], c[1], c[0], in, b, 1, 0);
        tri(m, o[1], o[2], c[1], in, b, 1, 0); tri(m, o[2], c[2], c[1], in, t, 1, 0);      /* heel */
        tri(m, o[2], o[3], c[2], in, t, 1, 0); quad(m, o[3], o[4], c[3], c[2], in, b, 1, 0);
        tri(m, o[4], o[5], c[3], in, t, 1, 0); tri(m, o[5], o[6], c[3], in, t, 1, 0);      /* toe */
        quad(m, o[6], o[7], c[2], c[3], in, b, 1, 0); tri(m, o[7], c[1], c[2], in, b, 1, 0);
        quad(m, o[7], o[8], c[0], c[1], in, b, 1, 0);
        /* cuff: a box, wider than the leg */
        for (int i = 0; i < 8; i++) v[i] = vtx(m, i & 4 ? 136 : 8, (i & 2 ? 145 : -10) * T, z0 + (i & 1 ? 138 : -138) * T);
        const double cc[3] = { 60, 70 * T, z0 };
        quad(m, v[4], v[5], v[7], v[6], cc, white, 0, 1); quad(m, v[0], v[1], v[5], v[4], cc, white, 0, 1);
        quad(m, v[2], v[3], v[7], v[6], cc, white, 0, 1); quad(m, v[0], v[2], v[6], v[4], cc, white, 0, 1);
        quad(m, v[1], v[3], v[7], v[5], cc, white, 0, 1);
        octa(m, 34, -40, z0, 34, gold);                 /* the hook it hangs from */
    }
}

/* String lights: one wire wound around the banister's rail from the landing to the foot of the stairs, a bulb at every
   corner it turns. The rail (world): four pieces, objects 865 / 574 / 573 / 129, z 34..284, about 100 thick; its top
   line below. Node j is at x = 13580 + 120 j, at corner j % 4. Origins: hooks.c decor[]. */
static double rail_top(double x) {
    static const int16_t p[][2] = { { 13564, -6839 }, { 14807, -6209 }, { 15698, -5771 }, { 16677, -5267 }, { 17918, -4635 },
        { 18809, -4197 }, { 19788, -3693 }, { 21033, -3067 }, { 21853, -2651 }, { 22832, -2150 }, { 24077, -1464 }, { 25306, -982 } };
    const int n = sizeof p / sizeof p[0];
    int i = 0;
    while (i < n - 2 && x > p[i + 1][0]) i++;
    return p[i][1] + (x - p[i][0]) * (p[i + 1][1] - p[i][1]) / (double)(p[i + 1][0] - p[i][0]);
}
static void build_lights(Mdl *m, int piece, int phase) {
    static const int from[5] = { 0, 26, 52, 77, 97 };
    static const int16_t org[4][3] = { { 15189, -5954, 161 }, { 18308, -4423, 161 }, { 21119, -2875, 161 }, { 24130, -1312, 161 } };
    static const uint8_t wire[3] = { 14, 52, 26 };
    static const uint8_t col[5][3] = { { 255, 48, 40 }, { 255, 214, 60 }, { 70, 130, 255 }, { 70, 235, 90 }, { 255, 110, 220 } };
    int pr[3] = { 0, 0, 0 };
    double px = 0, py = 0, pz = 0;
    for (int j = from[piece]; j <= from[piece + 1]; j++) {
        const int side = j & 3, up = side == 1 || side == 2, back = side >= 2;    /* front low, front top, back top, back low */
        const double wx = 13580 + 120.0 * j, x = wx - org[piece][0], z = (back ? 302 : 16) - org[piece][2];
        const double y = rail_top(wx) + (up ? -18 : 118) - org[piece][1];
        const int q[3] = { vtx(m, x + 9, y - 13, z), vtx(m, x - 9, y + 7, z + 13), vtx(m, x - 5, y + 7, z - 13) };
        if (j > from[piece]) {
            const double in[3] = { (x + px) / 2, (y + py) / 2, (z + pz) / 2 };
            for (int k = 0; k < 3; k++) quad(m, pr[k], pr[(k + 1) % 3], q[(k + 1) % 3], q[k], in, wire, 1, 0);
        }
        memcpy(pr, q, sizeof pr); px = x; py = y; pz = z;
        if (j == from[piece + 1] && piece < 3) break;                              /* the next piece has this bulb */
        const uint8_t *c = col[j % 5], dim[3] = { (uint8_t)(c[0] * 0.5), (uint8_t)(c[1] * 0.5), (uint8_t)(c[2] * 0.5) };
        octa(m, x, y + (up ? -40 : 36), z + (back ? 32 : -32), 60, (j & 1) == phase ? c : dim);
    }
}

/* Garland around an opening: up one side, over the top, down the other. Origin = the middle of the opening's top edge
   (for the arch: of the line where its curve starts), back at z 0 (the wall), front toward +z, y down.
   shape 0 = the house's doorways, 2048 wide and 4096 high; 1 = 3072 wide; 2 = the kitchen's arches (objects 205 / 416:
   2090 wide, curve from y -3085 up to -3715). */
#define GAR_OFF  130.0      /* its middle line is this far outside the opening's edge */
#define GAR_DOWN 3740.0     /* down to here (the floor is at 4096) */
static void build_garland(Mdl *m, int shape) {
    static const uint8_t green[4][3] = { { 34, 124, 50 }, { 26, 100, 42 }, { 44, 142, 58 }, { 30, 112, 46 } };
    static const uint8_t red[3] = { 214, 26, 34 }, dred[3] = { 176, 18, 28 }, gold[3] = { 250, 200, 48 };
    enum { N = 35, P = 64 };
    double px[P], py[P], len[P];
    int np = 0;
    const double hw = (shape == 1 ? 1536 : shape == 2 ? 1045 : 1024) + GAR_OFF;
    px[np] = -hw; py[np++] = GAR_DOWN;
    if (shape == 2) {
        static const int16_t arch[7][2] = { { -1175, 40 }, { -1130, -150 }, { -740, -580 }, { 0, -765 }, { 740, -580 }, { 1130, -150 }, { 1175, 40 } };
        for (int k = 0; k < 7; k++) { px[np] = arch[k][0]; py[np++] = arch[k][1]; }
    } else                                                  /* two swags, high at the corners and the middle */
        for (int k = 0; k <= 24; k++) { px[np] = -hw + 2 * hw * k / 24; py[np++] = -GAR_OFF - 130 * fabs(cos(k * M_PI / 12)); }
    px[np] = hw; py[np++] = GAR_DOWN;
    len[0] = 0;
    for (int k = 1; k < np; k++) len[k] = len[k - 1] + hypot(px[k] - px[k - 1], py[k] - py[k - 1]);
    double nx[N], ny[N], ox[N], oy[N];                      /* nodes at even distances; (ox, oy) = away from the opening */
    int o[N], c[N], i[N];
    for (int k = 0, a = 0; k < N; k++) {
        const double at = len[np - 1] * k / (N - 1);
        while (a < np - 2 && at > len[a + 1]) a++;
        const double sl = len[a + 1] - len[a], t = (at - len[a]) / sl;
        nx[k] = px[a] + t * (px[a + 1] - px[a]); ny[k] = py[a] + t * (py[a + 1] - py[a]);
    }
    for (int k = 0; k < N; k++) {                           /* from the neighbours, so the corners are mitred */
        const int p0 = k ? k - 1 : 0, p1 = k < N - 1 ? k + 1 : k;
        const double dx = nx[p1] - nx[p0], dy = ny[p1] - ny[p0], l = hypot(dx, dy);
        ox[k] = dy / l; oy[k] = -dx / l;
    }
    for (int k = 0; k < N; k++) {
        const int e = k & 1;
        const double end = k == 0 || k == N - 1 ? 0.25 : 1, w = 18 * sin(k * 2.4);
        const double a = (e ? 170 + w : 92) * end, b = (e ? 78 : 112 + w) * end;
        o[k] = vtx(m, nx[k] + ox[k] * a, ny[k] + oy[k] * a, e ? 24 : 10);
        c[k] = vtx(m, nx[k] + ox[k] * w * 0.6, ny[k] + oy[k] * w * 0.6, (e ? 88 : 116) * end);
        i[k] = vtx(m, nx[k] - ox[k] * b, ny[k] - oy[k] * b, e ? 10 : 24);
    }
    for (int k = 0; k + 1 < N; k++) {
        const double in[3] = { (nx[k] + nx[k + 1]) / 2, (ny[k] + ny[k + 1]) / 2, -300 };
        tri(m, o[k], o[k + 1], c[k], in, green[k % 4], 0, 0);
        tri(m, c[k], o[k + 1], c[k + 1], in, green[(k + 1) % 4], 0, 0);
        tri(m, i[k], i[k + 1], c[k], in, green[(k + 2) % 4], 0, 0);
        tri(m, c[k], i[k + 1], c[k + 1], in, green[(k + 3) % 4], 0, 0);
    }
    /* sprigs, alternately outward and inward (only the bow is double sided, the user's wish: from behind,
       through the opening, single sprigs and balls would float at the edges) */
    for (int j = 0; j < 20; j++) {
        const int k = 1 + j * (N - 3) / 19, sd = j & 1 ? 1 : -1;
        const double dx = nx[k + 1] - nx[k], dy = ny[k + 1] - ny[k], in[3] = { nx[k], ny[k], -300 };
        const int p0 = vtx(m, nx[k] + ox[k] * 34, ny[k] + oy[k] * 34, 100), p1 = vtx(m, nx[k] - ox[k] * 34, ny[k] - oy[k] * 34, 100);
        const double r = sd > 0 ? 165 : 105;
        const int p2 = vtx(m, nx[k] + dx * 0.75 + ox[k] * r * sd, ny[k] + dy * 0.75 + oy[k] * r * sd, 138);
        tri(m, p0, p1, p2, in, green[j & 1 ? 2 : 0], 0, 0);
    }
    for (int j = 0; j < 8; j++) {                           /* balls: four on each half, clear of the bow */
        const int k = j < 4 ? 2 + j * 4 : N - 3 - (j - 4) * 4;
        const int f0 = m->nf;
        octa(m, nx[k], ny[k], 128, 60, j & 1 ? gold : red);
        int n = f0;                                         /* only their front halves */
        for (int f = f0; f < m->nf; f++) {
            const uint8_t *v = m->f[f].i;
            if (m->v[v[0]][2] + m->v[v[1]][2] + m->v[v[2]][2] > 3 * 128) m->f[n++] = m->f[f];
        }
        m->nf = n;
    }
    const double y = ny[N / 2];                             /* bow on the middle of the top */
    for (int s = -1; s <= 1; s += 2) {
        const double in[3] = { s * 150, y, -300 };
        const int k0 = vtx(m, s * 20, y - 34, 156), k1 = vtx(m, s * 20, y + 34, 156);
        const int a0 = vtx(m, s * 265, y - 125, 180), a1 = vtx(m, s * 285, y + 85, 180), b0 = vtx(m, s * 150, y - 10, 212);
        tri(m, k0, a0, b0, in, red, 1, 0); tri(m, a0, a1, b0, in, dred, 1, 0);
        tri(m, a1, k1, b0, in, red, 1, 0); tri(m, k1, k0, b0, in, dred, 1, 0);
        const int t0 = vtx(m, s * 10, y + 20, 148), t1 = vtx(m, s * 60, y + 10, 148);
        const int t2 = vtx(m, s * 110, y + 300, 120), t3 = vtx(m, s * 205, y + 262, 120);
        quad(m, t0, t1, t3, t2, in, dred, 1, 0);
    }
    octa(m, 0, y, 180, 60, red);
}

/* Mistletoe: a bunch hanging on a ribbon from the origin (the top of the opening), seen from both sides (along x):
   pale leaves drooping all around, white berries, a red bow (in the y-z plane) where they are tied. */
static void build_mistletoe(Mdl *m) {
    static const uint8_t leaf[3][3] = { { 118, 170, 76 }, { 96, 150, 64 }, { 138, 188, 92 } };
    static const uint8_t white[3] = { 248, 248, 236 }, red[3] = { 214, 26, 34 }, dred[3] = { 176, 18, 28 };
    const double Y = 230;                                   /* where the bunch is tied */
    {
        const int a = vtx(m, 0, 0, -16), b = vtx(m, 0, 0, 16), c = vtx(m, 0, Y, 16), d = vtx(m, 0, Y, -16);
        const double in[3] = { -300, Y / 2, 0 };
        quad(m, a, b, c, d, in, dred, 1, 0);
    }
    for (int k = 0; k < 14; k++) {                          /* leaves: base, two edges, tip; folded along the middle */
        const int low = k >= 8;
        const double a = low ? (k - 8) * 2 * M_PI / 6 + 0.35 : k * 2 * M_PI / 8, ca = cos(a), sa = sin(a);
        const double r = low ? 170 : 330, d = low ? 480 : 330, w = low ? 62 : 74;
        const int p0 = vtx(m, 14 * ca, Y + 10, 14 * sa), p3 = vtx(m, r * ca, Y + d, r * sa);
        const int p1 = vtx(m, r * 0.62 * ca - w * sa, Y + d * 0.60, r * 0.62 * sa + w * ca);
        const int p2 = vtx(m, r * 0.62 * ca + w * sa, Y + d * 0.60, r * 0.62 * sa - w * ca);
        const int pm = vtx(m, r * 0.70 * ca, Y + d * 0.48, r * 0.70 * sa);
        const double in[3] = { 0, Y + 600, 0 };
        const uint8_t *g = leaf[k % 3];
        tri(m, p0, p1, pm, in, g, 1, 0); tri(m, p0, pm, p2, in, g, 1, 0);
        tri(m, p1, p3, pm, in, g, 1, 0); tri(m, pm, p3, p2, in, g, 1, 0);
    }
    static const int16_t be[8][3] = { { 95, 150, 30 }, { -90, 165, 45 }, { 60, 235, -80 }, { -70, 240, -60 }, { 20, 300, 60 },
                                      { 120, 260, 70 }, { -120, 290, 20 }, { 0, 190, 110 } };
    for (int k = 0; k < 8; k++) octa(m, be[k][0], Y + be[k][1], be[k][2], 44, white);
    for (int s = -1; s <= 1; s += 2) {                      /* bow */
        const double in[3] = { -300, Y, s * 100 };
        const int k0 = vtx(m, 0, Y - 24, s * 14), k1 = vtx(m, 0, Y + 24, s * 14);
        const int a0 = vtx(m, 26, Y - 95, s * 190), a1 = vtx(m, -26, Y + 60, s * 205);
        quad(m, k0, a0, a1, k1, in, red, 1, 0);
        const int t0 = vtx(m, 30, Y + 10, s * 10), t1 = vtx(m, 30, Y + 4, s * 44), t2 = vtx(m, 60, Y + 190, s * 90), t3 = vtx(m, 60, Y + 165, s * 150);
        quad(m, t0, t1, t3, t2, in, dred, 1, 0);
    }
    octa(m, 0, Y, 0, 46, red);
}

/* Fire in the living room's fireplace (object 815: the firebox is 1327 wide, 1290 high, 994 deep). Origin = the middle of
   its floor, front toward +z. pose 0..7 = one turn of the flicker (hooks.c shows them in a loop). The grey box is lined
   with warm panels, brighter toward the fire; flames are three layers, red to yellow, each tongue ridged toward the front. */
static void fire_tongue(Mdl *m, double x, double z, double w, double h, double sway, const uint8_t rgb[3]) {
    const double Y = -180;
    uint8_t dk[3];
    for (int c = 0; c < 3; c++) dk[c] = (uint8_t)(rgb[c] * 0.86);
    const int c0 = vtx(m, x, Y + 40, z + w * 0.22), c1 = vtx(m, x + sway * 0.15, Y - h * 0.32, z + w * 0.30), c2 = vtx(m, x + sway * 0.5, Y - h * 0.68, z + w * 0.14);
    const int tip = vtx(m, x + sway, Y - h, z);
    for (int s = -1; s <= 1; s += 2) {
        const double in[3] = { x, Y - h * 0.4, z - 1000 };
        const int b = vtx(m, x + s * w * 0.34, Y + 40, z), e = vtx(m, x + s * w * 0.50 + sway * 0.15, Y - h * 0.28, z);
        const int u = vtx(m, x + s * w * 0.24 + sway * 0.5, Y - h * 0.66, z);
        const uint8_t *g = s < 0 ? dk : rgb;
        quad(m, b, e, c1, c0, in, g, 0, 1); quad(m, e, u, c2, c1, in, g, 0, 1); tri(m, u, tip, c2, in, g, 0, 1);
    }
}
static void fire_log(Mdl *m, double x0, double y0, double z0, double x1, double y1, double z1, double r) {
    static const uint8_t bark[2][3] = { { 120, 66, 34 }, { 92, 48, 26 } }, cut[3] = { 214, 160, 96 };
    const double l = hypot(x1 - x0, z1 - z0), nx = -(z1 - z0) / l, nz = (x1 - x0) / l, o[3] = { (x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2 };
    int a[6], b[6];
    for (int k = 0; k < 6; k++) {
        const double c = r * cos(k * M_PI / 3), s = r * sin(k * M_PI / 3);
        a[k] = vtx(m, x0 + nx * c, y0 + s, z0 + nz * c); b[k] = vtx(m, x1 + nx * c, y1 + s, z1 + nz * c);
    }
    for (int k = 0; k < 6; k++) quad(m, a[k], a[(k + 1) % 6], b[(k + 1) % 6], b[k], o, bark[k & 1], 0, 0);
    quad(m, a[0], a[1], a[2], a[3], o, cut, 0, 0); quad(m, a[0], a[3], a[4], a[5], o, cut, 0, 0);
    quad(m, b[0], b[1], b[2], b[3], o, cut, 0, 0); quad(m, b[0], b[3], b[4], b[5], o, cut, 0, 0);
}
static void build_fire(Mdl *m, int pose) {
    const double t = pose * 2 * M_PI / 8, g = 0.90 + 0.07 * sin(t) + 0.05 * sin(2 * t + 1);
    static const uint8_t wall[5][3] = { { 150, 62, 26 }, { 204, 96, 34 }, { 126, 54, 28 }, { 88, 44, 34 }, { 70, 38, 34 } };
    uint8_t c[5][3];
    for (int k = 0; k < 5; k++) for (int j = 0; j < 3; j++) c[k][j] = (uint8_t)(wall[k][j] * g);
    const double W = 618, H = -1244, F = -100, B = -408, M = 40, E = 524;   /* 45 inside the box: closer, its own walls show through */
    int v[3][4];                                            /* back, middle, front: left / right at the floor, right / left at the top */
    for (int k = 0; k < 3; k++) {
        const double z = k == 0 ? B : k == 1 ? M : E;
        v[k][0] = vtx(m, -W, F, z); v[k][1] = vtx(m, W, F, z); v[k][2] = vtx(m, W, H, z); v[k][3] = vtx(m, -W, H, z);
    }
    { const double o[3] = { 0, -640, -5000 }; quad(m, v[0][0], v[0][1], v[0][2], v[0][3], o, c[0], 0, 1); }
    { const double o[3] = { 0, 5000, 0 }; quad(m, v[0][0], v[0][1], v[2][1], v[2][0], o, c[0], 0, 1); }   /* floor: one piece, as the box's (CPU renderer's order), raised: a hearth slab */
    {
        const double o[3] = { 0, -50, -5000 };
        const int a = vtx(m, -W, -4, E), b = vtx(m, W, -4, E);
        quad(m, v[2][0], v[2][1], b, a, o, c[3], 0, 1);
    }
    for (int k = 0; k < 2; k++) for (int j = 1; j < 4; j++) {
        const double o[3] = { j == 1 ? 5000 : j == 3 ? -5000 : 0, j == 2 ? -6000 : -640, 0 };
        quad(m, v[k][j], v[k][(j + 1) % 4], v[k + 1][(j + 1) % 4], v[k + 1][j], o, c[j == 2 ? 3 + k : 2 + k], 0, 1);
    }
    {                                                       /* glow on the back wall */
        const double o[3] = { 0, -500, -5000 }, s = 0.94 + 0.06 * sin(t + 2);
        int e[8];
        for (int k = 0; k < 8; k++) e[k] = vtx(m, 520 * s * cos((k + 0.5) * M_PI / 4), -520 - 480 * s * sin((k + 0.5) * M_PI / 4), B + 40);
        for (int k = 1; k < 6; k += 2) quad(m, e[0], e[k], e[k + 1], e[k + 2], o, c[1], 0, 1);
    }
    fire_log(m, -430, -185, -40, 400, -185, -80, 88);
    fire_log(m, -400, -185, 190, 440, -185, 210, 88);
    fire_log(m, -300, -315, 210, 270, -325, -70, 76);
    /* flames: x, width, height, depth, where in the turn; the back layer first */
    static const uint8_t col[3][3] = { { 226, 62, 20 }, { 255, 138, 24 }, { 255, 226, 92 } };
    static const struct { int16_t x, w, h, z; uint8_t c, ph; } fl[] = {
        { -330, 300, 560, -190, 0, 0 }, { -130, 360, 860, -200, 0, 3 }, { 110, 380, 960, -190, 0, 6 }, { 330, 300, 620, -200, 0, 1 },
        { -230, 270, 500,  -20, 1, 5 }, {   10, 320, 700,  -10, 1, 2 }, { 240, 270, 520,  -20, 1, 7 },
        { -120, 180, 330,  110, 2, 4 }, {   70, 210, 430,  120, 2, 0 }, { 220, 150, 260, 110, 2, 6 } };
    for (int k = 0; k < (int)(sizeof fl / sizeof fl[0]); k++) {
        const double a = t + fl[k].ph * M_PI / 4;
        fire_tongue(m, fl[k].x, fl[k].z, fl[k].w * (1 + 0.06 * sin(2 * a)), fl[k].h * 0.95 * (1 + 0.13 * sin(a) + 0.06 * sin(2 * a + 1)), fl[k].w * (0.30 * sin(a + 1.5) + 0.10 * sin(2 * a)), col[fl[k].c]);
    }
}

static void w16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
static void w32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
/* which: 0 = tree, 1 = presents, 2 = front door wreath, 3 = stockings, 4..7 = string lights by
   rail piece (+ 8: the other bulbs lit), 16..18 = garland by shape, 19 = mistletoe, 20 + 8 * pose = fire. Returns a malloc'd model record, NULL on failure. */
uint8_t *seasonal_model(int which, uint32_t *len) {
    Mdl *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    vscale = which == 0 ? TREE_SCALE : which == 1 ? PRESENT_SCALE : which == 2 ? WREATH_SCALE : 1;
    if (which == 0) build_tree(m); else if (which == 1) build_presents(m); else if (which == 2) build_wreath(m);
    else if (which >= 20) build_fire(m, (which - 20) >> 3); else if (which == 19) build_mistletoe(m); else if (which >= 16) build_garland(m, which - 16);
    else if (which == 3) build_stockings(m); else build_lights(m, which & 3, which >> 3);
    vscale = 1;
    if (m->nv >= MAXV || m->nf >= MAXF) { rt_logf("seasonal: model %d too big (%d vertices, %d faces)\n", which, m->nv, m->nf); free(m); return NULL; }
    int mn[3] = { 32767, 32767, 32767 }, mx[3] = { -32768, -32768, -32768 };
    double rad = 0;
    for (int i = 0; i < m->nv; i++) {
        double d = 0;
        for (int k = 0; k < 3; k++) {
            if (m->v[i][k] < mn[k]) mn[k] = m->v[i][k];
            if (m->v[i][k] > mx[k]) mx[k] = m->v[i][k];
            d += (double)m->v[i][k] * m->v[i][k];
        }
        if (sqrt(d) > rad) rad = sqrt(d);
    }
    int nt = 0, nq = 0;
    for (int i = 0; i < m->nf; i++) { if (m->f[i].n == 3) nt++; else nq++; }
    const uint32_t nc = 1, vo = 0x24 + 16, co = vo + 8u * m->nv, fo = co + 4 * nc;
    const uint32_t n = fo + (nt ? 4 : 0) + 12u * nt + (nq ? 4 : 0) + 12u * nq + 4;
    uint8_t *r = calloc(1, n);
    if (!r) { free(m); return NULL; }
    const uint32_t R = (uint32_t)ceil(rad) + 1;
    w32(r + 4, 0x441800u + 4 * nc);
    w32(r + 8, 1u << 16 | R);
    w32(r + 0xc, 0x24);
    w32(r + 0x10, nc << 16 | (uint32_t)m->nv);
    w32(r + 0x14, vo); w32(r + 0x18, co); w32(r + 0x1c, fo);
    for (int k = 0; k < 3; k++) { w16(r + 0x24 + 2 * k, (uint16_t)(int16_t)mn[k]); w16(r + 0x2c + 2 * k, (uint16_t)(int16_t)mx[k]); }
    w16(r + 0x32, (uint16_t)R);
    for (int i = 0; i < m->nv; i++) for (int k = 0; k < 3; k++) w16(r + vo + 8 * i + 2 * k, (uint16_t)m->v[i][k]);
    w32(r + co, 0x00808080u);
    uint8_t *a = r + fo;
    for (int g = 0; g < 2; g++) {
        const int want = g ? 4 : 3, cnt = g ? nq : nt;
        if (!cnt) continue;
        w16(a, g ? 0x28 : 0x20); w16(a + 2, (uint16_t)cnt); a += 4;
        for (int i = 0; i < m->nf; i++) {
            if (m->f[i].n != want) continue;
            w32(a, m->f[i].ds);
            for (int k = 0; k < want; k++) a[4 + k] = m->f[i].i[k];
            a[8] = m->f[i].c[0]; a[9] = m->f[i].c[1]; a[10] = m->f[i].c[2]; a[11] = (uint8_t)(g ? 0x28 : 0x20);
            a += 12;
        }
    }
    w16(a, 0xff); w16(a + 2, 1);
    *len = n;
    rt_logf("seasonal: %s model %d vertices, %d triangles, %d quads, radius %u, %u bytes\n", which >= 20 ? "fire" : which == 19 ? "mistletoe" : which >= 16 ? "garland" : which >= 4 ? "lights" : which == 3 ? "stockings" : which == 2 ? "wreath" : which ? "presents" : "tree",
            m->nv, nt, nq, R, n);
    free(m);
    return r;
}

int seasonal_on(void) {
    static int env = -2;
    if (env == -2) { const char *e = getenv("RUGRATS_SEASONAL"); env = e ? atoi(e) != 0 : -1; }
    return env >= 0 ? env : opt.seasonal;
}
