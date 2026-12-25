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

   A fire in the living room's fireplace (2026-12-24, user): the same way, eight poses shown in a loop.

   Light snow outside (2026-12-24, user): flakes in the backyard's air and on the window panes, built anew every frame
   (seasonal_yard_snow / seasonal_pane_snow; hooks.c snow_*). */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "hw.h"
#include "gpu_d3d11.h"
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
/* face with corners a..(d) in perimeter order; out = a point inside the piece (orients the face outward), at size 1.0 like
   the corners given to vtx (until 2026-12-24 it was not scaled with them: holes in the tree's ornaments) */
static void face(Mdl *m, int n, const int *p, const double out[3], const uint8_t rgb[3], int ds, int emissive) {
    if (m->nf >= MAXF) return;
    double e1[3], e2[3], nr[3], cen[3] = { 0, 0, 0 };
    sub3(m->v[p[1]], m->v[p[0]], e1); sub3(m->v[p[2]], m->v[p[0]], e2); cross3(e1, e2, nr);
    for (int k = 0; k < n; k++) for (int c = 0; c < 3; c++) cen[c] += m->v[p[k]][c] / (double)n;
    const double dir[3] = { cen[0] - out[0] * vscale, cen[1] - out[1] * vscale, cen[2] - out[2] * vscale };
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

/* a wrapped box: as box(), with the two ribbons (rw wide) as parts of its faces. Ribbons laid over the box (7 out)
   flickered while walking (2026-12-24, user): too close to the box for the depth test. Here nothing overlaps. */
static void gift(Mdl *m, double cx, double cz, double w, double d, double h, double rw, double yaw, const uint8_t rgb[3], const uint8_t rib[3]) {
    const double c = cos(yaw), s = sin(yaw), gx[4] = { -w / 2, -rw / 2, rw / 2, w / 2 }, gz[4] = { -d / 2, -rw / 2, rw / 2, d / 2 };
    int v[2][4][4];                      /* top / bottom, z, x (the bottom only around the edge) */
    for (int b = 0; b < 2; b++)
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 4; i++)
                if (!b || i % 3 == 0 || j % 3 == 0) v[b][j][i] = vtx(m, cx + gx[i] * c - gz[j] * s, b ? 0 : -h, cz + gx[i] * s + gz[j] * c);
    const double o[3] = { cx, -h / 2, cz };
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) quad(m, v[0][j][i], v[0][j][i + 1], v[0][j + 1][i + 1], v[0][j + 1][i], o, i == 1 || j == 1 ? rib : rgb, 0, 0);
    for (int i = 0; i < 3; i++)
        for (int e = 0; e < 4; e += 3) {
            quad(m, v[1][e][i], v[1][e][i + 1], v[0][e][i + 1], v[0][e][i], o, i == 1 ? rib : rgb, 0, 0);
            quad(m, v[1][i][e], v[1][i + 1][e], v[0][i + 1][e], v[0][i][e], o, i == 1 ? rib : rgb, 0, 0);
        }
}
typedef struct { double w, d, h; uint8_t box[3], rib[3]; } Wrap;
static void wrapped(Mdl *m, double cx, double cz, double yaw, const Wrap *g) {   /* a present: the box and its bow */
    const double e = 7;
    gift(m, cx, cz, g->w, g->d, g->h, g->w * 0.16, yaw, g->box, g->rib);
    /* bow: two loops leaning out from the top centre, double sided */
    const double c = cos(yaw), s = sin(yaw), top = -(g->h + e), L = g->w * 0.24;
    const int k0 = vtx(m, cx, top - 4, cz);
    int lp[4];
    for (int k = 0; k < 4; k++) {
        const double lx = (k < 2 ? -L : L), lz = (k & 1 ? 0.35 : -0.35) * L;
        lp[k] = vtx(m, cx + lx * c - lz * s, top - L * 0.55, cz + lx * s + lz * c);
    }
    const double o[3] = { cx, top + 50, cz };
    tri(m, k0, lp[0], lp[1], o, g->rib, 1, 0);
    tri(m, k0, lp[2], lp[3], o, g->rib, 1, 0);
}
static void build_presents(Mdl *m) {
    /* placed around the tree's front (local +z) at its skirt's edge; size, box colour, ribbon colour */
    static const struct { double a, r, yaw; Wrap g; } p[] = {
        {  0.05, 640,  0.20, { 360, 300, 260, { 200,  28,  36 }, { 245, 200,  60 } } },
        {  0.75, 700, -0.35, { 280, 280, 330, {  40, 140,  70 }, { 220,  30,  40 } } },
        { -0.70, 690,  0.55, { 400, 260, 200, {  50,  90, 220 }, { 240, 240, 240 } } },
        {  1.45, 640,  0.10, { 240, 240, 200, { 240, 190,  50 }, { 200,  30,  40 } } },
        { -1.40, 620, -0.20, { 300, 220, 270, { 150,  60, 190 }, { 225, 225, 235 } } },
        { -0.35, 980,  0.80, { 220, 200, 170, { 235, 235, 235 }, {  40, 140,  70 } } },
    };
    for (size_t i = 0; i < sizeof p / sizeof p[0]; i++) wrapped(m, p[i].r * sin(p[i].a), p[i].r * cos(p[i].a), p[i].yaw, &p[i].g);
}
/* The presents to carry to the tree (hooks.c gq_*): one each, the box's middle = the origin, as the house's toys */
static const Wrap carry_g[2] = {
    { 330, 300, 270, { 200,  28,  36 }, { 240, 240, 240 } },
    { 310, 310, 300, {  36, 130,  64 }, { 245, 200,  60 } },
};
static void build_carry(Mdl *m, int k) {
    wrapped(m, 0, 0, 0, &carry_g[k]);
    for (int i = 0; i < m->nv; i++) m->v[i][1] = (int16_t)(m->v[i][1] + lround(carry_g[k].h / 2 * vscale));
}
int seasonal_gift_half(int k) { return (int)lround(carry_g[k].h / 2 * PRESENT_SCALE); }   /* its middle above the floor */

/* The poof a delivered present goes in, t = 0..1 of its time: ten puffs (20-sided) that fly apart, swell and shrink away.
   Origin = where the present was. */
static void build_poof(Mdl *m, double t) {
    static const uint8_t col[3][3] = { { 255, 255, 255 }, { 236, 240, 250 }, { 255, 246, 226 } };
    static const int tr[20][3] = { {0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},
                                   {3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1} };
    const double out = 1 - (1 - t) * (1 - t), size = t < 0.25 ? 0.45 + 2.2 * t : (1 - t) / 0.75, g = 1.618034, l = sqrt(1 + g * g);
    for (int k = 0; k < 10; k++) {
        const double y = 1 - (k + 0.5) / 5, r = sqrt(1 - y * y), a = k * 2.399963, R = (185 + 55 * (k % 3)) * size, D = 130 + 400 * out;
        const double c[3] = { D * r * cos(a), -D * 0.75 * y - 130 * out, D * r * sin(a) };
        const double p[12][3] = { {-1,g,0},{1,g,0},{-1,-g,0},{1,-g,0},{0,-1,g},{0,1,g},{0,-1,-g},{0,1,-g},{g,0,-1},{g,0,1},{-g,0,-1},{-g,0,1} };
        int v[12];
        if (R < 4) continue;
        for (int i = 0; i < 12; i++) v[i] = vtx(m, c[0] + R * p[i][0] / l, c[1] + R * p[i][1] / l, c[2] + R * p[i][2] / l);
        for (int i = 0; i < 20; i++) tri(m, v[tr[i][0]], v[tr[i][1]], v[tr[i][2]], c, col[k % 3], 0, 0);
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
static uint8_t *pack(const Mdl *m, uint32_t *len, uint32_t *radius);
static int gm_id(int which);
static void hang_keep(const Mdl *m, int k);
uint8_t *seasonal_poof(double t, uint32_t *len) {   /* NULL = nothing (left) to draw */
    Mdl *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    uint32_t R;
    build_poof(m, t < 0 ? 0 : t > 1 ? 1 : t);
    uint8_t *r = m->nf ? pack(m, len, &R) : NULL;
    free(m);
    return r;
}

/* Not a decoration: the arrow over the player's basket in Egg Hunt (hooks.c eb_arrow). Points down, its tip = origin */
uint8_t *seasonal_arrow(double yaw, uint32_t *len) {
    static const uint8_t col[3] = { 255, 214, 20 };
    Mdl *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    const double o[3] = { 0, -250, 0 };
    const int tip = vtx(m, 0, 0, 0);
    int e[4];
    for (int k = 0; k < 4; k++) e[k] = vtx(m, 330 * cos(yaw + (k + 0.5) * M_PI / 2), -380, 330 * sin(yaw + (k + 0.5) * M_PI / 2));
    for (int k = 0; k < 4; k++) tri(m, tip, e[k], e[(k + 1) % 4], o, col, 0, 1);
    quad(m, e[0], e[1], e[2], e[3], o, col, 0, 0);
    box(m, 0, -380, 0, 210, 210, 340, yaw, col);
    uint32_t R;
    uint8_t *r = pack(m, len, &R);
    free(m);
    return r;
}

/* which: 0 = tree, 1 = presents, 2 = front door wreath, 3 = stockings, 4..7 = string lights by
   rail piece (+ 8: the other bulbs lit), 8 / 9 = a present to carry, 16..18 = garland by shape, 19 = mistletoe, 20 + 8 * pose = fire. Returns a malloc'd model record, NULL on failure. */
uint8_t *seasonal_model(int which, uint32_t *len) {
    Mdl *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    vscale = which == 0 ? TREE_SCALE : which == 1 || which == 8 || which == 9 ? PRESENT_SCALE : which == 2 ? WREATH_SCALE : 1;
    if (which == 0) build_tree(m); else if (which == 8 || which == 9) build_carry(m, which - 8); else if (which == 1) build_presents(m); else if (which == 2) build_wreath(m);
    else if (which >= 20) build_fire(m, (which - 20) >> 3); else if (which == 19) build_mistletoe(m); else if (which >= 16) build_garland(m, which - 16);
    else if (which == 3) build_stockings(m); else build_lights(m, which & 3, which >> 3);
    vscale = 1;
    if (m->nv >= MAXV || m->nf >= MAXF) { rt_logf("seasonal: model %d too big (%d vertices, %d faces)\n", which, m->nv, m->nf); free(m); return NULL; }
    uint32_t R = 0, n = 0;
    uint8_t *r = pack(m, &n, &R);
    if (r) {
        int nq = 0;
        for (int i = 0; i < m->nf; i++) nq += m->f[i].n == 4;
        *len = n;
        if (gm_id(which) >= 0) hang_keep(m, gm_id(which));
        rt_logf("seasonal: %s model %d vertices, %d triangles, %d quads, radius %u, %u bytes\n", which >= 20 ? "fire" : which == 19 ? "mistletoe" : which >= 16 ? "garland" : which == 8 || which == 9 ? "present to carry" : which >= 4 ? "lights" : which == 3 ? "stockings" : which == 2 ? "wreath" : which ? "presents" : "tree",
                m->nv, m->nf - nq, nq, R, n);
    }
    free(m);
    return r;
}

/* a finished model in the game's format; offsets, not addresses */
static uint8_t *pack(const Mdl *m, uint32_t *len, uint32_t *radius) {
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
    if (!r) return NULL;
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
    *len = n; *radius = R;
    return r;
}

/* ---- Snow ---- */
static double rnd(uint32_t k, uint32_t c) {                 /* 0..1, fixed per flake k and property c */
    uint32_t h = k * 2654435761u ^ (c + 1) * 0x9E3779B1u;
    h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h / 4294967296.0;
}
static double wrap(double v, double l) { v = fmod(v, l); return v < 0 ? v + l : v; }
#define FLAKES 63                                           /* per model: four corners each, a byte per corner number */

/* The air of the backyard. The flakes live in a box that repeats in the world and is read around the point 5000 ahead of
   the eye, so they stay where they are when the camera moves. Only those in view and inside lim (min x y z, max x y z)
   are built, facing the eye, smaller toward the box's edges and right in front of the eye. t = seconds. Fills up to max
   models around *org; returns how many. */
int seasonal_yard_snow(const double eye[3], const double fwd[3], double t, const int32_t lim[6], int32_t org[3], uint8_t **rec, uint32_t *len, int max) {
    static const double L[3] = { 12000, 8000, 12000 };
    static const uint8_t col[2][3] = { { 252, 252, 255 }, { 222, 230, 246 } };
    Mdl *m = calloc(1, sizeof *m);
    int n = 0;
    uint32_t R;
    if (!m) return 0;
    for (int c = 0; c < 3; c++) org[c] = (int32_t)lround(eye[c] + 5000 * fwd[c]);
    for (uint32_t k = 0; k < 1050 && n < max; k++) {
        const double ph = 6.2832 * rnd(k, 4), w = 0.7 + 0.8 * rnd(k, 5);
        const double at[3] = { rnd(k, 0) * L[0] + 160 * t + 130 * sin(w * t + ph), rnd(k, 1) * L[1] + (620 + 330 * rnd(k, 3)) * t,
                               rnd(k, 2) * L[2] + 130 * cos(0.8 * w * t + ph) };
        double p[3], d[3], size = 22 + 20 * rnd(k, 6), edges = 1, dep = 0, dd = 0;
        int in = 1;
        for (int c = 0; c < 3; c++) {
            const double q = wrap(at[c] - org[c] + L[c] / 2, L[c]) - L[c] / 2, edge = (L[c] / 2 - fabs(q)) / 1200;
            if (edge < 1) edges *= edge;
            p[c] = q; d[c] = org[c] + q - eye[c]; dep += d[c] * fwd[c]; dd += d[c] * d[c];
            if (org[c] + q < lim[c] || org[c] + q > lim[c + 3]) in = 0;
        }
        if (!in || dep < 350 || dd - dep * dep > (dep + 300) * (dep + 300)) continue;
        size = fmin(fmax(size, dep * 0.0055), dep * 0.013) * edges;   /* seen neither as a blob nor as less than a dot */
        if (size < 3) continue;
        const double h = hypot(d[0], d[2]), l = sqrt(dd);
        if (h < 1) continue;
        const double r[3] = { d[2] / h * size, 0, -d[0] / h * size };
        const double u[3] = { d[0] * d[1] / (h * l) * size, -h / l * size, d[2] * d[1] / (h * l) * size };
        const int a = vtx(m, p[0] + u[0], p[1] + u[1], p[2] + u[2]), b = vtx(m, p[0] + r[0], p[1], p[2] + r[2]);
        const int e = vtx(m, p[0] - u[0], p[1] - u[1], p[2] - u[2]), f = vtx(m, p[0] - r[0], p[1], p[2] - r[2]);
        const double o[3] = { p[0] + d[0], p[1] + d[1], p[2] + d[2] };
        quad(m, a, b, e, f, o, col[k & 1], 1, 1);
        if (m->nf == FLAKES) { if ((rec[n] = pack(m, &len[n], &R))) n++; m->nv = m->nf = 0; }
    }
    if (m->nf && n < max && (rec[n] = pack(m, &len[n], &R))) n++;
    free(m);
    return n;
}

/* One window of the house: cols x rows tiles of 1024, its panes a picture on the wall. Origin = the middle of the top
   edge, on the wall, front toward +z. Flakes only show on the glass, cut at the bars and the frame, bluish as the picture
   is nearly white; dim = the picture is in shadow: white ones. */
uint8_t *seasonal_pane_snow(int cols, int rows, int dim, uint32_t seed, double t, uint32_t *len) {
    static const uint8_t col[3][3] = { { 150, 186, 226 }, { 172, 204, 236 }, { 190, 216, 242 } }, white[3] = { 232, 238, 246 };
    Mdl *m = calloc(1, sizeof *m);
    uint32_t R;
    if (!m) return NULL;
    int n = cols * rows * 7;
    if (n > FLAKES) n = FLAKES;
    for (uint32_t k = 0; k < (uint32_t)n; k++) {
        const uint32_t s = seed * 100 + k;
        const double W = cols * 1024.0, H = rows * 1024.0, size = 15 + 17 * rnd(s, 3);
        const double x = wrap(rnd(s, 0) * W + 40 * t + 50 * sin((0.7 + rnd(s, 4)) * t + 6.2832 * rnd(s, 5)), W);
        const double y = wrap(rnd(s, 1) * H + (190 + 9 * size) * t, H);
        const int c = (int)(x / 1024), r = (int)(y / 1024);
        const int mid = cols == 4;                          /* the wide window has a thicker bar in its middle */
        const double x0 = c * 1024 + (c == 0 ? 165 : mid && c == 2 ? 34 : 14), x1 = (c + 1) * 1024 - (c == cols - 1 ? 165 : mid && c == 1 ? 34 : 14);
        const double y0 = r * 1024 + (r == 0 ? 165 : 26), y1 = (r + 1) * 1024 - (r == rows - 1 ? 235 : 58);
        const double q[4][2] = { { x, y - size }, { x + size, y }, { x, y + size }, { x - size, y } };
        int v[4];
        if (x + size <= x0 || x - size >= x1 || y + size <= y0 || y - size >= y1) continue;
        for (int j = 0; j < 4; j++) v[j] = vtx(m, fmin(fmax(q[j][0], x0), x1) - W / 2, fmin(fmax(q[j][1], y0), y1), 45);
        const double o[3] = { x - W / 2, y, -1000 };
        quad(m, v[0], v[1], v[2], v[3], o, dim ? white : col[k % 3], 1, 1);
    }
    uint8_t *rec = m->nf ? pack(m, len, &R) : NULL;
    free(m);
    return rec;
}

/* ---- Ceiling decorations in the living room (2026-12-24, user) --------------------------------------------------
   Paper chains (rings of red, green and white paper) draped from each part's corners to its middle, paper snowflakes on
   threads, turning slowly, and Reptar in a sleigh behind four toy reindeer, flying rounds under the ceiling with a trail of
   sparkles. No objects of the house: drawn after the room they are in, as hooks.c's wall decorations (no collision, there at
   once, also in older quick saves). The models are built once and turned by their object's matrix; only the trail and the
   reins are new every frame. The clock is the snow's. The living room is three rooms in the game's list, one flat ceiling
   at y -4096. RUGRATS_CEILING=0 = none; 1 / 2 / 4 = only chains / snowflakes / sleigh (added up).
   Xmas Paper Chains (opt.paper_chains, 2026-12-25, user) leaves out only the chains. */
#define HANG_RAM  0x807A0000u     /* 0x100 per object, from + 0x4000 the models, 0x1000 each (up to 0x807B1000; mods.c ends at 0x8079CA80) */
#define HANG_MESH(m) (HANG_RAM + 0x4000u + (uint32_t)(m) * 0x1000u)
#define CEIL_Y    (-4096.0)
enum { HM_CHAIN_S, HM_CHAIN_L = 2, HM_FLAKE = 4, HM_DEER = 6, HM_SLEIGH = 10, HM_REPTAR, HM_TRAIL, HM_N };

/* six-sided block: middle, size, the top's size by (tx, tz) times the bottom's, shifted by sz along z */
static void brick(Mdl *m, double x, double y, double z, double w, double h, double d, double tx, double tz, double sz, const uint8_t rgb[3]) {
    int v[8];
    for (int k = 0; k < 8; k++) {
        const int up = k >> 2;
        v[k] = vtx(m, x + (k & 1 ? 0.5 : -0.5) * w * (up ? tx : 1), y + (up ? -0.5 : 0.5) * h, z + (k & 2 ? 0.5 : -0.5) * d * (up ? tz : 1) + (up ? sz : 0));
    }
    const double o[3] = { x, y, z + sz / 2 };
    quad(m, v[0], v[1], v[3], v[2], o, rgb, 0, 0);
    quad(m, v[4], v[5], v[7], v[6], o, rgb, 0, 0);
    quad(m, v[0], v[1], v[5], v[4], o, rgb, 0, 0);
    quad(m, v[2], v[3], v[7], v[6], o, rgb, 0, 0);
    quad(m, v[0], v[2], v[6], v[4], o, rgb, 0, 0);
    quad(m, v[1], v[3], v[7], v[5], o, rgb, 0, 0);
}
/* half a chain: from the hanging point (origin, just under the ceiling) along +x to its lowest place, half long, sag deep */
static void build_chain(Mdl *m, double half, double sag, int n, int col0) {
    static const uint8_t col[3][3] = { { 214, 34, 40 }, { 34, 140, 62 }, { 240, 240, 236 } };
    const double r = half / n * 0.64, hw = 62;
    for (int k = 0; k < n; k++) {
        const double x = (k + 0.5) * half / n, q = 1 - x / half, y = sag * (1 - q * q), a = atan(2 * sag * q / half);
        const double ux = cos(a), uy = sin(a), vx = k & 1 ? 0 : -uy, vy = k & 1 ? 0 : ux, vz = k & 1, wx = k & 1 ? -uy : 0, wy = k & 1 ? ux : 0, wz = !(k & 1);
        int v[6][2];
        for (int i = 0; i < 6; i++) {
            const double c = r * cos(i * M_PI / 3), s = r * 0.82 * sin(i * M_PI / 3);
            for (int j = 0; j < 2; j++) {
                const double w = j ? hw : -hw;
                v[i][j] = vtx(m, x + c * ux + s * vx + w * wx, y + c * uy + s * vy + w * wy, s * vz + w * wz);
            }
        }
        const double o[3] = { x, y, 0 };
        for (int i = 0; i < 6; i++) quad(m, v[i][0], v[(i + 1) % 6][0], v[(i + 1) % 6][1], v[i][1], o, col[(col0 ? 2 * n - 1 - k : k) % 3], 1, 0);
    }
}
/* paper snowflake, flat (both sides), its middle = the origin, on a thread up to the ceiling */
static void build_flake(Mdl *m, double R, double hang, int kind) {
    static const uint8_t white[3] = { 252, 254, 255 }, ice[3] = { 206, 230, 250 };
    const double o[3] = { 0, 0, 100 };
    int c = vtx(m, 0, 0, 0), h[6];
    for (int k = 0; k < 6; k++) h[k] = vtx(m, R * 0.26 * cos((k + 0.5) * M_PI / 3), R * 0.26 * sin((k + 0.5) * M_PI / 3), 0);
    for (int k = 0; k < 6; k++) tri(m, c, h[k], h[(k + 1) % 6], o, ice, 1, 1);
    for (int k = 0; k < 6; k++) {
        const double a = k * M_PI / 3 + M_PI / 6, ux = cos(a), uy = sin(a), vx = -uy, vy = ux;
#define P(l, w) vtx(m, R * ((l) * ux + (w) * vx), R * ((l) * uy + (w) * vy), 0)
        const int s0 = P(0.225, -0.055), s1 = P(0.225, 0.055), s2 = P(0.9, 0.04), s3 = P(0.9, -0.04);
        quad(m, s0, s1, s2, s3, o, white, 1, 1);
        for (int b = 0; b < 2; b++) {
            const double l = b ? 0.68 : 0.42, e = (b ? 0.24 : 0.32) * (kind ? 0.8 : 1);
            for (int g = -1; g <= 1; g += 2) {
                const int q0 = P(l, g * 0.045), q1 = P(l + 0.11, g * 0.045), q2 = P(l + e * 0.75 + 0.08, g * e), q3 = P(l + e * 0.75 - 0.03, g * e);
                quad(m, q0, q1, q2, q3, o, kind && b ? ice : white, 1, 1);
            }
        }
        if (kind) { const int t0 = P(0.84, 0), t1 = P(0.92, 0.085), t2 = P(1.04, 0), t3 = P(0.92, -0.085); quad(m, t0, t1, t2, t3, o, white, 1, 1); }
#undef P
    }
    const int t0 = vtx(m, -7, -R * 0.8, 0), t1 = vtx(m, 7, -R * 0.8, 0), t2 = vtx(m, 7, -hang, 0), t3 = vtx(m, -7, -hang, 0);
    quad(m, t0, t1, t2, t3, o, ice, 1, 1);
}
/* a pair of toy reindeer side by side, front = +z, the middle of their bodies = the origin; phase 0..3 of the gallop */
#define DEER_X 210.0
static void build_deer(Mdl *m, int phase) {
    static const uint8_t fur[3] = { 158, 100, 52 }, dark[3] = { 104, 64, 34 }, cream[3] = { 232, 206, 160 }, horn[3] = { 214, 180, 120 }, nose[3] = { 236, 30, 30 }, sash[3] = { 206, 32, 40 };
    for (int g = -1; g <= 1; g += 2) {
        const double x = g * DEER_X, w = sin((phase + (g > 0)) * M_PI / 2) * 110;
        brick(m, x, 0, 0, 170, 180, 400, 0.85, 0.94, 0, fur);
        brick(m, x, -6, 60, 184, 200, 70, 0.85, 1, 0, sash);
        brick(m, x, -160, 210, 100, 230, 120, 0.9, 0.9, 60, fur);
        brick(m, x, -300, 310, 140, 130, 220, 0.8, 0.75, -20, fur);
        brick(m, x, -270, 440, 84, 76, 60, 0.9, 0.9, 0, nose);
        brick(m, x, -60, -225, 60, 90, 60, 0.7, 0.7, -30, cream);
        for (int k = 0; k < 4; k++) brick(m, x + (k & 1 ? 55 : -55), 180, (k & 2 ? 145 : -145) + (k & 2 ? w : -w) * 0.5, 44, 220, 48, 1.2, 1.2, k & 2 ? -w * 0.5 : w * 0.5, dark);
        for (int s = -1; s <= 1; s += 2) {       /* antler: a stem and a branch */
            const double o[3] = { x, -300, 400 };
            const int a0 = vtx(m, x + s * 30, -350, 270), a1 = vtx(m, x + s * 56, -350, 270), a2 = vtx(m, x + s * 150, -570, 220), a3 = vtx(m, x + s * 116, -570, 220);
            const int b0 = vtx(m, x + s * 74, -440, 250), b1 = vtx(m, x + s * 88, -474, 242), b2 = vtx(m, x + s * 190, -470, 330);
            quad(m, a0, a1, a2, a3, o, horn, 1, 0); tri(m, b0, b1, b2, o, horn, 1, 0);
        }
    }
}
/* the sleigh, front = +z, its floor's middle = the origin */
static void build_sleigh(Mdl *m) {
    static const uint8_t red[3] = { 204, 26, 36 }, deep[3] = { 150, 16, 28 }, gold[3] = { 246, 200, 66 }, seat[3] = { 96, 48, 26 }, green[3] = { 36, 140, 66 }, white[3] = { 240, 240, 240 };
    static const double z[5] = { -430, -200, 60, 280, 420 }, top[5] = { -430, -330, -200, -230, -380 }, bot[5] = { -90, 0, 0, -20, -170 };
    const double W = 290, o[3] = { 0, -150, 0 };
    for (int s = -1; s <= 1; s += 2) {
        int t[5], g[5], b[5];
        for (int k = 0; k < 5; k++) { b[k] = vtx(m, s * W * 0.9, bot[k], z[k]); g[k] = vtx(m, s * W, top[k] + 52, z[k]); t[k] = vtx(m, s * W, top[k], z[k]); }
        for (int k = 0; k < 4; k++) { quad(m, b[k], b[k + 1], g[k + 1], g[k], o, red, 1, 0); quad(m, g[k], g[k + 1], t[k + 1], t[k], o, gold, 1, 0); }
        brick(m, s * 210, 130, 30, 44, 34, 1040, 1, 1, 0, gold);                     /* runner, its curl, two struts */
        brick(m, s * 210, 70, 590, 44, 150, 40, 1, 1, 60, gold);
        brick(m, s * 210, 56, -200, 36, 118, 40, 1, 1, 0, gold);
        brick(m, s * 210, 56, 180, 36, 118, 40, 1, 1, 0, gold);
    }
    int f[5][2];
    for (int k = 0; k < 5; k++) for (int j = 0; j < 2; j++) f[k][j] = vtx(m, (j ? 0.9 : -0.9) * W, bot[k], z[k]);
    for (int k = 0; k < 4; k++) quad(m, f[k][0], f[k][1], f[k + 1][1], f[k + 1][0], o, deep, 1, 0);
    const int bk0 = vtx(m, -W, top[0], z[0]), bk1 = vtx(m, W, top[0], z[0]), fr0 = vtx(m, -W, top[4], z[4]), fr1 = vtx(m, W, top[4], z[4]);
    quad(m, f[0][0], f[0][1], bk1, bk0, o, red, 1, 0);
    quad(m, f[4][0], f[4][1], fr1, fr0, o, red, 1, 0);
    brick(m, 0, -90, -60, 480, 150, 190, 1, 1, 0, seat);
    brick(m, -110, -370, -300, 190, 210, 180, 1, 1, 0, green); brick(m, 110, -340, -300, 170, 150, 170, 1, 1, 0, white);   /* presents behind him */
}
/* Reptar sitting in it (same origin) */
static void build_reptar(Mdl *m) {
    static const uint8_t skin[3] = { 78, 168, 52 }, belly[3] = { 214, 214, 96 }, plate[3] = { 60, 110, 210 }, mouth[3] = { 176, 30, 40 }, white[3] = { 248, 248, 248 }, black[3] = { 20, 20, 24 }, hat[3] = { 220, 26, 34 };
    brick(m, 0, -320, -40, 330, 330, 260, 0.72, 0.75, 0, skin);
    brick(m, 0, -320, 96, 210, 270, 50, 0.75, 1, -30, belly);
    brick(m, 0, -610, 20, 270, 250, 270, 0.86, 0.86, 0, skin);           /* head, snout, jaw */
    brick(m, 0, -590, 220, 210, 110, 190, 0.8, 0.85, -10, skin);
    brick(m, 0, -528, 200, 170, 22, 150, 1, 1, 0, white);
    brick(m, 0, -480, 170, 180, 50, 170, 1, 1, 0, skin);
    brick(m, 0, -510, 120, 150, 40, 60, 1, 1, 0, mouth);
    for (int s = -1; s <= 1; s += 2) {
        brick(m, s * 78, -700, 150, 76, 76, 60, 0.8, 1, 0, white);
        brick(m, s * 74, -698, 186, 32, 40, 20, 1, 1, 0, black);
        brick(m, s * 175, -370, 130, 70, 70, 250, 1, 1, 0, skin);        /* arms, forward to the reins */
        brick(m, s * 170, -376, 270, 84, 84, 60, 1, 1, 0, belly);
    }
    for (int k = 0; k < 3; k++) {                                          /* plates down his back */
        const double y = -620 + k * 140, zz = -120 - 20 * k, o[3] = { 0, y, 0 };
        const int a = vtx(m, 0, y - 60, zz), b = vtx(m, 0, y + 60, zz), c = vtx(m, 0, y - 20, zz - 120);
        tri(m, a, b, c, o, plate, 1, 0);
    }
    brick(m, 0, -750, 10, 280, 60, 280, 1, 1, 0, white);                 /* Santa hat: band, two bends, bobble */
    brick(m, 0, -840, 0, 230, 130, 230, 0.62, 0.62, -20, hat);
    brick(m, 0, -950, -50, 140, 100, 140, 0.45, 0.45, -60, hat);
    brick(m, 0, -1010, -120, 90, 90, 90, 0.8, 0.8, 0, white);
}

static uint8_t *hang_rec[HM_N];   /* built models, offsets already turned into addresses; the last word = their sum */
static uint32_t hang_len[HM_N];
static int hang_bad[HM_N];
static uint32_t rd4(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint8_t *hang_pack(Mdl *m, int mesh, uint32_t *len) {
    uint32_t R;
    uint8_t *r = m->nf && m->nv < MAXV && m->nf < MAXF ? pack(m, len, &R) : NULL;
    if (r && *len > 0xff0) { rt_logf("seasonal: ceiling model %d too big (%u bytes)\n", mesh, *len); free(r); r = NULL; }
    if (!r) return NULL;
    w32(r, 1); w32(r + 4, 0);
    for (int i = 0xc; i <= 0x1c; i += 4) if (i != 0x10) w32(r + i, HANG_MESH(mesh) + rd4(r + i));
    return r;
}
#define CHAIN_HS 3106.0           /* half a chain's length: corner to middle 5200, 3400 / 4744, 7456 */
#define CHAIN_HL 4418.0
#define FLAKE_R  400.0
/* Chains and snowflakes on the SDL_GPU renderer (2026-12-25, user: "make the decorations only render through the GPU
   renderer to prevent choking the CPU"): their triangles are uploaded once (hw_mesh_set) and the game's object draw, instead
   of projecting and sorting ~80 faces per piece, only culls the piece and sets up its transform; seasonal_mesh_draw
   (hooks.c, at the model draw) then puts one empty packet with that transform into the game's list (gpu.c mesh_mark).
   Every other renderer and option (Renderer Fixes off) keeps the polygons. RUGRATS_GPUDECO=0 = polygons everywhere.
   The garlands and the string lights go the same way (hooks.c rt_hook_80033818 names the model: seasonal_piece);
   RUGRATS_GPUDECO=2 = only the chains and snowflakes. */
enum { GM_LIGHT = HM_DEER, GM_GARLAND = GM_LIGHT + 8, GM_N = GM_GARLAND + 3 };   /* before them the chains and flakes, by HM_ number */
static int gm_id(int which) {     /* seasonal_model's number -> ours; -1 = always polygons */
    if (which >= 4 && which < 8) return GM_LIGHT + which - 4;
    if (which >= 12 && which < 16) return GM_LIGHT + 4 + which - 12;      /* the other bulbs lit */
    return which >= 16 && which < 19 ? GM_GARLAND + which - 16 : -1;
}
#define SLABS (GPU_MESH_COVER / 2)
static struct { HwMeshVert *v; int n, up; float mid[3], box[SLABS][2][3]; } hang_gm[GM_N];   /* up: 1 on the GPU, -1 failed */
static int hang_now = -1;         /* the piece being drawn */
void seasonal_piece(int which) { hang_now = which < 0 ? -1 : gm_id(which); }
static void hang_tri(HwMeshVert *o, const Mdl *m, int f, int a, int b, int c) {
    const int p[3] = { a, b, c };
    for (int i = 0; i < 3; i++) {
        const int16_t *v = m->v[m->f[f].i[p[i]]];
        o[i].x = v[0]; o[i].y = v[1]; o[i].z = v[2];
        memcpy(o[i].c, m->f[f].c, 3); o[i].c[3] = 255;
    }
}
static void hang_keep(const Mdl *m, int k) {
    HwMeshVert *o = hang_gm[k].v ? NULL : malloc((size_t)m->nf * 12 * sizeof *o);
    int n = 0, ax = 0;
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    if (!o) return;
    for (int f = 0; f < m->nf; f++) for (int s = 0; s <= m->f[f].ds; s++) {   /* double sided: both ways round */
        hang_tri(o + n, m, f, 0, 1 + s, 2 - s); n += 3;
        if (m->f[f].n == 4) { hang_tri(o + n, m, f, 1, 3 - s, 2 + s); n += 3; }
    }
    for (int i = 0; i < m->nv; i++) for (int c = 0; c < 3; c++) {
        if (m->v[i][c] < lo[c]) lo[c] = m->v[i][c];
        if (m->v[i][c] > hi[c]) hi[c] = m->v[i][c];
    }
    for (int c = 0; c < 3; c++) { hang_gm[k].mid[c] = (lo[c] + hi[c]) / 2; if (hi[c] - lo[c] > hi[ax] - lo[ax]) ax = c; }
    for (int s = 0; s < SLABS; s++) for (int c = 0; c < 3; c++) { hang_gm[k].box[s][0][c] = 1e9f; hang_gm[k].box[s][1][c] = -1e9f; }
    for (int i = 0; i < n; i += 3) {                                      /* boxes along the longest side */
        const float *p[3] = { &o[i].x, &o[i + 1].x, &o[i + 2].x };
        int s = (int)(((p[0][ax] + p[1][ax] + p[2][ax]) / 3 - lo[ax]) / (hi[ax] - lo[ax] + 1) * SLABS);
        if (s < 0) s = 0; if (s >= SLABS) s = SLABS - 1;
        if (k >= GM_GARLAND) {                                            /* an arch: four along the top, two down each side */
            const float x = (p[0][0] + p[1][0] + p[2][0]) / 3, y = (p[0][1] + p[1][1] + p[2][1]) / 3;
            s = y > 300 ? 4 + 2 * (x > 0) + (y > 2000) : x < -600 ? 0 : x < 0 ? 1 : x < 600 ? 2 : 3;
        }
        for (int j = 0; j < 3; j++) for (int c = 0; c < 3; c++) {
            if (p[j][c] < hang_gm[k].box[s][0][c]) hang_gm[k].box[s][0][c] = p[j][c];
            if (p[j][c] > hang_gm[k].box[s][1][c]) hang_gm[k].box[s][1][c] = p[j][c];
        }
    }
    hang_gm[k].v = o; hang_gm[k].n = n;
}
int seasonal_mesh_draw(void) {    /* 1 = done; the GTE holds the transform, a1 = ordering table, a2 = draw parameters, a3 = its bits in use */
    static int env = -1;
    const int k = hang_now;
    if (k < 0 || k >= GM_N || !hang_gm[k].v || hang_gm[k].up < 0) return 0;
    if (env < 0) { const char *e = getenv("RUGRATS_GPUDECO"); env = e ? atoi(e) : 1; }
    if (!env || env == 2 && k >= HM_DEER || !opt.depthfix || !gpu_hw_on() || !hw_mesh_on()) return 0;
    if (!hang_gm[k].up) hang_gm[k].up = hw_mesh_set(k, hang_gm[k].v, hang_gm[k].n) ? 1 : -1;
    if (hang_gm[k].up < 0) return 0;
    void gte_proj_params(double *ox, double *oy, double *h, double *w), gte_cam(double r[9], double t[3]);
    double ox, oy, h, w, r[9], t[3];
    float m[12], cover[GPU_MESH_COVER][3][2];
    int n = 0;
    gte_proj_params(&ox, &oy, &h, &w); gte_cam(r, t);
    for (int j = 0; j < 4; j++) {
        const double x = j < 3 ? r[j] / 4096 : t[0], y = j < 3 ? r[3 + j] / 4096 : t[1], z = j < 3 ? r[6 + j] / 4096 : t[2];
        m[j] = (float)(h * w * x + ox * z); m[4 + j] = (float)(h * y + oy * z); m[8 + j] = (float)z;
    }
    for (int s = 0; s < SLABS; s++) {
        float a[4] = { 1e9f, 1e9f, -1e9f, -1e9f };
        int near = 0, front = 0;
        if (hang_gm[k].box[s][0][0] > hang_gm[k].box[s][1][0]) continue;
        for (int c = 0; c < 8; c++) {
            const float p[4] = { hang_gm[k].box[s][c & 1][0], hang_gm[k].box[s][c >> 1 & 1][1], hang_gm[k].box[s][c >> 2][2], 1 };
            float q[3] = { 0, 0, 0 };
            for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) q[i] += m[i * 4 + j] * p[j];
            if (q[2] < 64) { near = 1; continue; }
            front = 1;
            const float x = q[0] / q[2], y = q[1] / q[2];
            if (x < a[0]) a[0] = x; if (y < a[1]) a[1] = y; if (x > a[2]) a[2] = x; if (y > a[3]) a[3] = y;
        }
        if (!front) continue;                                             /* all behind the eye */
        if (near) { a[0] = a[1] = -1024; a[2] = a[3] = 1024; }            /* through the eye's plane: anywhere */
        if (a[2] < -1024 || a[3] < -1024 || a[0] > 1024 || a[1] > 1024) continue;
        for (int i = 0; i < 4; i++) a[i] = a[i] < -1024 ? -1024 : a[i] > 1024 ? 1024 : a[i];
        a[0] -= 1; a[1] -= 1; a[2] += 1; a[3] += 1;
        const float t0[3][2] = { { a[0], a[1] }, { a[2], a[1] }, { a[0], a[3] } }, t1[3][2] = { { a[2], a[1] }, { a[2], a[3] }, { a[0], a[3] } };
        memcpy(cover[n++], t0, sizeof t0); memcpy(cover[n++], t1, sizeof t1);
    }
    if (!n) return 1;
    /* the packet, linked in as the game links a face (800104b4): at the depth of the piece's middle */
    double z = m[11];
    for (int j = 0; j < 3; j++) z += m[8 + j] * hang_gm[k].mid[j];
    int key = z > 0 ? (int)(z * 3 * (int32_t)gte_read(61) / 4096) : 0;
    key = (key > 15999 ? 15999 : key) >> 3;
    const uint32_t par = cpu.r[6], ot = cpu.r[5] + (uint32_t)key * 8u, used = cpu.r[7] + (uint32_t)(key >> 5) * 4u;
    uint32_t p = mem_r32(par);
    if ((int32_t)(p + 8) >= (int32_t)mem_r32(par + 8)) p = mem_r32(par + 4);
    const uint32_t old = mem_r32(ot);
    mem_w32(p + 4, gpu_mesh_put(k, m, (const float (*)[3][2])cover, n, p + 4));
    mem_w32(p, 1u << 24 | (old & 0xFFFFFFu));
    mem_w32(ot, p);
    if (!old) { mem_w32(ot + 4, p); mem_w32(used, mem_r32(used) | 0x80000000u >> (key & 31)); }
    mem_w32(par, p + 8);
    return 1;
}
static int hang_mesh(int k) {     /* in the extension? put it there */
    if (hang_bad[k]) return 0;
    if (!hang_rec[k]) {
        Mdl *m = calloc(1, sizeof *m);
        if (!m) return 0;
        if (k < HM_CHAIN_L) build_chain(m, CHAIN_HS, 560, 9, k & 1);
        else if (k < HM_FLAKE) build_chain(m, CHAIN_HL, 510, 13, k & 1);
        else if (k < HM_DEER) build_flake(m, FLAKE_R, k == HM_FLAKE ? 1300 : 1900, k - HM_FLAKE);
        else if (k < HM_SLEIGH) build_deer(m, k - HM_DEER);
        else if (k == HM_SLEIGH) build_sleigh(m); else build_reptar(m);
        hang_rec[k] = hang_pack(m, k, &hang_len[k]);
        if (k < HM_DEER && hang_rec[k]) hang_keep(m, k);
        rt_logf("seasonal: ceiling model %d: %d vertices, %d faces, %u bytes\n", k, m->nv, m->nf, hang_len[k]);
        free(m);
        if (!hang_rec[k]) { hang_bad[k] = 1; return 0; }
    }
    uint32_t sum = 2166136261u;                     /* what a quick save of another build brought is replaced */
    for (uint32_t i = 0; i < hang_len[k]; i += 4) sum = (sum ^ rd4(hang_rec[k] + i)) * 16777619u;
    if (mem_r32(HANG_MESH(k)) != 1 || mem_r32(HANG_MESH(k) + 0xffc) != sum) {
        memcpy(ram + (HANG_MESH(k) & 0x7FFFFF), hang_rec[k], hang_len[k]);
        mem_w32(HANG_MESH(k) + 0xffc, sum);
    }
    return 1;
}
void f_80031b84(void);
void hooks_decor_flat(int kind);
/* model `mesh` with its origin at p, its +z turned toward (sin a, cos a) */
static void hang_draw(int obj, int mesh, const double p[3], double a, uint32_t cam, uint32_t rect, uint32_t room) {
    const uint32_t o = HANG_RAM + (uint32_t)obj * 0x100u;
    double e[3], d = 0, s = 1;
    for (int i = 0; i < 3; i++) { e[i] = (int32_t)mem_r32(cam + 0x14 + 4 * (uint32_t)i); d += (p[i] - e[i]) * (p[i] - e[i]); }
    d = sqrt(d);
    if (!gpu_hw_on() && d > 1) { s = 1 - 250 / d; if (s < 0.5) s = 0.5; }   /* as hooks.c obj_place */
    for (uint32_t i = 0; i < 0x100; i += 4) mem_w32(o + i, 0);
    const int c4 = (int)lround(4096 * s * cos(a)), s4 = (int)lround(4096 * s * sin(a));
    mem_w16(o + 0x04, (uint16_t)c4); mem_w16(o + 0x08, (uint16_t)-s4); mem_w16(o + 0x0c, (uint16_t)lround(4096 * s));
    mem_w16(o + 0x10, (uint16_t)s4); mem_w16(o + 0x14, (uint16_t)c4);
    for (int i = 0; i < 3; i++) mem_w32(o + 0x18 + 4 * (uint32_t)i, (uint32_t)(int32_t)lround(e[i] + s * (p[i] - e[i])));
    mem_w32(o + 0x40, 0x80031b84u); mem_w32(o + 0x88, HANG_MESH(mesh)); mem_w16(o + 0x96, 569);
    mem_w8(o + 0x3b, (uint8_t)room);
    mem_w32(o + 0x60, mem_r32(0x800C3F24u) - 1u);
    cpu.r[4] = o; cpu.r[5] = cam; cpu.r[6] = rect;
    hooks_decor_flat(mesh >= HM_CHAIN_S && mesh < HM_CHAIN_S + 2 || mesh >= HM_CHAIN_L && mesh < HM_CHAIN_L + 2 ? 24 :
                     mesh >= HM_FLAKE && mesh < HM_FLAKE + 2 ? 25 : mesh == HM_SLEIGH ? 26 : mesh == HM_REPTAR ? 27 : mesh == HM_TRAIL ? 29 : 28);
    hang_now = mesh < HM_DEER ? mesh : -1;
    f_80031b84();
    hang_now = -1;
    hooks_decor_flat(-1);
}

/* the sleigh's round: an ellipse in the living room's big middle part, at even speed */
#define FLY_X 6144.0
#define FLY_Z 6144.0
#define FLY_Y (-1800.0)           /* lowest part of it: 290 below; clears Grandpa's chair (top -1247) */
#define FLY_HOP 400.0             /* higher over the arc lamp (x 2467..4832, z 1685..3603, top -1802), under the paper chain */
#define FLY_LAMP 3.88             /* the lamp's place on the ellipse */
#define FLY_RX 4000.0
#define FLY_RZ 6300.0
#define FLY_LAP 26.0              /* seconds */
static double fly_len;
static void fly_at(double dist, double p[3], double *yaw) {   /* dist = way flown, in units */
    static float at[257];
    if (!fly_len) {
        double x = FLY_RX, z = 0, l = 0;
        for (int i = 1; i <= 256; i++) {
            const double a = i * M_PI / 128, nx = FLY_RX * cos(a), nz = FLY_RZ * sin(a);
            l += sqrt((nx - x) * (nx - x) + (nz - z) * (nz - z)); at[i] = (float)l; x = nx; z = nz;
        }
        fly_len = l;
    }
    const double w = wrap(dist, fly_len);
    int lo = 0, hi = 256;
    while (hi - lo > 1) { const int c = (lo + hi) / 2; if (at[c] <= w) lo = c; else hi = c; }
    const double a = (lo + (w - at[lo]) / (at[hi] - at[lo])) * M_PI / 128;
    p[0] = FLY_X + FLY_RX * cos(a); p[2] = FLY_Z + FLY_RZ * sin(a);
    double q = fabs(wrap(a - FLY_LAMP + M_PI, 2 * M_PI) - M_PI);      /* 0.45 each side at full height, 0.9 to get there */
    q = q < 0.45 ? 1 : q > 1.35 ? 0 : (1.35 - q) / 0.9;
    q = q * q * (3 - 2 * q);
    p[1] = FLY_Y - FLY_HOP * q + 80 * (1 - q) * sin(w / fly_len * 2 * M_PI * 5);
    if (yaw) *yaw = atan2(-FLY_RX * sin(a), FLY_RZ * cos(a));
}
#define FLY_D1 1080.0             /* the deer pairs before the sleigh */
#define FLY_D2 1840.0
static void strip(Mdl *m, const double a[3], const double b[3], const uint8_t rgb[3]) {   /* a rein */
    const double o[3] = { a[0], a[1] + 100, a[2] };
    const int v0 = vtx(m, a[0], a[1] - 11, a[2]), v1 = vtx(m, a[0], a[1] + 11, a[2]), v2 = vtx(m, b[0], b[1] + 11, b[2]), v3 = vtx(m, b[0], b[1] - 11, b[2]);
    quad(m, v0, v1, v2, v3, o, rgb, 1, 0);
}
static void build_trail(Mdl *m, double dist, double t) {      /* world directions, origin = the sleigh's */
    static const uint8_t gold[3] = { 255, 226, 96 }, pale[3] = { 255, 252, 214 }, rein[3] = { 92, 40, 24 };
    double p[3][3], y[3];
    fly_at(dist, p[0], &y[0]); fly_at(dist + FLY_D1, p[1], &y[1]); fly_at(dist + FLY_D2, p[2], &y[2]);
    for (int s = -1; s <= 1; s += 2) {
        double q[4][3];
        static const double at[4][4] = { { 170, -376, 300, 0 }, { DEER_X + 92, -20, 60, 1 }, { DEER_X + 92, -20, 60, 2 }, { 0 } };   /* hand, first pair, second pair */
        for (int k = 0; k < 3; k++) {
            const int w = (int)at[k][3];
            const double x = s * at[k][0], z = at[k][2];
            q[k][0] = p[w][0] - p[0][0] + x * cos(y[w]) + z * sin(y[w]);
            q[k][1] = p[w][1] - p[0][1] + at[k][1];
            q[k][2] = p[w][2] - p[0][2] - x * sin(y[w]) + z * cos(y[w]);
        }
        strip(m, q[0], q[1], rein); strip(m, q[1], q[2], rein);
    }
    const double v = fly_len / FLY_LAP, rate = 11, life = 2.2;                /* sparkles: 11 a second, each lives 2.2 */
    const double first = floor(t * rate);
    for (int k = 0; k < 24; k++) {
        const double n = first - k, age = t - n / rate;
        if (age < 0 || age > life) continue;
        const uint32_t id = (uint32_t)(int64_t)fmod(n, 1e6);
        double c[3];
        fly_at(dist - age * v - 420, c, NULL);
        for (int i = 0; i < 3; i++) c[i] += -p[0][i] + (rnd(id, (uint32_t)(20 + i)) - 0.5) * 420;
        c[1] += -60 + 190 * age * age;
        const double r = 62 * (1 - age / life) * (0.6 + 0.4 * fabs(sin(age * 9 + (double)(id % 7)))), a = rnd(id, 24) * M_PI + age * 2, o[3] = { c[0], c[1], c[2] };
        int e[8];
        if (r < 3) continue;
        for (int i = 0; i < 4; i++) {        /* a four-pointed star, twice, crossed */
            const double g = i * M_PI / 2, rr = i & 1 ? r * 0.38 : r;
            e[i] = vtx(m, c[0] + rr * cos(g) * cos(a), c[1] + rr * sin(g), c[2] + rr * cos(g) * sin(a));
            const double r2 = i & 1 ? r : r * 0.38;
            e[4 + i] = vtx(m, c[0] - r2 * cos(g) * sin(a), c[1] + r2 * sin(g), c[2] + r2 * cos(g) * cos(a));
        }
        quad(m, e[0], e[1], e[2], e[3], o, id & 1 ? gold : pale, 1, 1);
        quad(m, e[4], e[5], e[6], e[7], o, id & 1 ? gold : pale, 1, 1);
    }
}

static const struct { int32_t box[4]; double x, z; int big, skip; } hang_part[3] = {
    { {     0, 14336, 12288, 22528 }, 6144, 18432, 0, 1 },     /* skip = the corner with the tree */
    { {     0, -2048, 12288, 14336 }, 6144,  6144, 1, -1 },
    { {     0, -10240, 12288, -2048 }, 6144, -6144, 0, -1 },
};
static const struct { uint8_t part, kind; double x, z, turn; } hang_flake[] = {
    { 0, 1,  8900, 16500,  0.31 }, { 0, 0,  4300, 20900, -0.24 }, { 0, 0, 10500, 20300,  0.27 }, { 0, 1, 6500, 20600, 0.22 },
    { 1, 1,  5100,  3200, -0.29 }, { 1, 0,  7300,  8900,  0.25 }, { 1, 0, 11300,  -900, -0.33 }, { 1, 0, 11300, 12900, 0.21 }, { 1, 1, 6900, 5600, -0.2 },
    { 2, 1,  3600, -4400,  0.28 }, { 2, 0,  8900, -7800, -0.26 }, { 2, 1, 9000, -4300, 0.23 },
};
static int hang_env(void) {
    static int env = -1;
    if (env < 0) { const char *e = getenv("RUGRATS_CEILING"); env = e ? atoi(e) & 7 : 7; }
    return env;
}
int seasonal_ceiling_want(uint32_t room) {   /* 1 + the living room's part this room is, 0 = another room */
    static const uint8_t at[4] = { 0x10, 0x18, 0x20, 0x28 };
    const uint32_t tbl = mem_r32(0x800C4A8Cu), n = mem_r32(0x800C4A9Cu);
    if ((tbl >> 24) != 0x80u || room >= n || n > 128 || !hang_env()) return 0;
    for (int k = 0; k < 3; k++) {
        int i = 0;
        while (i < 4 && (int32_t)mem_r32(tbl + room * 0x70u + at[i]) == hang_part[k].box[i]) i++;
        if (i == 4) return k + 1;
    }
    return 0;
}
void seasonal_ceiling_draw(int part, uint32_t cam, uint32_t rect, uint32_t room, double t) {
    const int g = --part, on = hang_env();
    int ob = g * 20;                              /* 8 chain halves, up to 5 snowflakes, 5 for the sleigh */
    if (on & 1 && opt.paper_chains) for (int c = 0; c < 4; c++, ob += 2) {
        if (c + 1 == hang_part[g].skip) continue;
        const int big = hang_part[g].big, mesh = big ? HM_CHAIN_L : HM_CHAIN_S;
        const double sx = c & 1 ? 1 : -1, sz = c & 2 ? 1 : -1, dx = sx * (big ? 4744 : 5200), dz = sz * (big ? 7456 : 3400);
        const double mid[3] = { hang_part[g].x, CEIL_Y + 240, hang_part[g].z }, cor[3] = { mid[0] + dx, mid[1], mid[2] + dz };
        /* the models run along +x: +x to (cos a, -sin a) */
        if (hang_mesh(mesh)) hang_draw(ob, mesh, cor, atan2(dz, -dx), cam, rect, room);
        if (hang_mesh(mesh + 1)) hang_draw(ob + 1, mesh + 1, mid, atan2(-dz, dx), cam, rect, room);
    }
    ob = g * 20 + 8;
    if (on & 2) for (size_t k = 0; k < sizeof hang_flake / sizeof hang_flake[0]; k++) {
        if (hang_flake[k].part != g) continue;
        const int mesh = HM_FLAKE + hang_flake[k].kind;
        const double p[3] = { hang_flake[k].x, CEIL_Y + (hang_flake[k].kind ? 1900 : 1300), hang_flake[k].z };
        if (hang_mesh(mesh)) hang_draw(ob++, mesh, p, wrap(t * hang_flake[k].turn * 2 + (double)k, 2 * M_PI), cam, rect, room);
    }
    ob = g * 20 + 14;
    if (on & 4 && g == 1) {
        double p[3], a;
        fly_at(0, p, &a);
        const double dist = wrap(t, FLY_LAP) / FLY_LAP * fly_len;
        for (int k = 0; k < 2; k++) {
            const int mesh = HM_DEER + ((int)fmod(t * 9, 4) + 2 * k) % 4;
            fly_at(dist + (k ? FLY_D2 : FLY_D1), p, &a);
            if (hang_mesh(mesh)) hang_draw(ob++, mesh, p, a, cam, rect, room);
        }
        fly_at(dist, p, &a);
        if (hang_mesh(HM_SLEIGH)) hang_draw(ob++, HM_SLEIGH, p, a, cam, rect, room);
        if (hang_mesh(HM_REPTAR)) hang_draw(ob++, HM_REPTAR, p, a, cam, rect, room);
        Mdl *m = calloc(1, sizeof *m);
        if (!m) return;
        build_trail(m, dist, t);
        uint32_t len;
        uint8_t *r = hang_pack(m, HM_TRAIL, &len);
        if (r) { memcpy(ram + (HANG_MESH(HM_TRAIL) & 0x7FFFFF), r, len); hang_draw(ob, HM_TRAIL, p, 0, cam, rect, room); free(r); }
        free(m);
    }
}

int seasonal_on(void) {
    static int env = -2;
    if (env == -2) { const char *e = getenv("RUGRATS_SEASONAL"); env = e ? atoi(e) != 0 : -1; }
    return env >= 0 ? env : opt.seasonal;
}
