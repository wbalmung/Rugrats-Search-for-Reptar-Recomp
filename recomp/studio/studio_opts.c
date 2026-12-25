/* Rugrats: Studio Tour: F1 options that work through the game's own code: Skip intro, Skip scenes with, Analog
   Movement, Golf aim speed, Debug Freecam, Smooth Cutscenes, the GTE-drawn HUD quads and the controller screen's arrows in
   widescreen.
   Ported from Search for Reptar's hooks.c (the long explanations are there, at the Reptar function named in each
   comment); every address, field offset and register here is Studio Tour's. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hw.h"
#include "savestate.h"

uint32_t hooks_frame(void);
#define GP 0x800C7138u
#define GP_TICKS (GP + 0xa4u)

/* ---- Skip intro (Reptar skip_boot) ----------------------------------------------------------------------------------
   The boot function 80017abc shows three stills with 8009120c(picture, seconds, ...): 0x82 for 15 s, 0xf1 and 0xf0
   for 5 s, then the logo movie through 80071fc4. Only those four calls (by return address) are skipped; the title
   (8009120c from 80017edc) and the attract movies are not. */
static int skip_boot(void) {
    if (!opt.skip_intro) return 0;
    static int logged;
    if (!logged++) rt_logf("skip intro: boot stills and logo movie skipped\n");
    cpu.r[2] = 0;
    return 1;
}
int rt_hook_8009120c(void) {
    const uint32_t ra = cpu.r[31];
    return (ra == 0x80017bb8u || ra == 0x80017bccu || ra == 0x80017be0u) && skip_boot();
}
int rt_hook_80071fc4(void) { return cpu.r[31] == 0x80017be8u && skip_boot(); }

/* ---- HUD quads projected through the GTE (Reptar rt_hook_8002407c) --------------------------------------------------
   800738f0 draws spinning HUD pictures (the coin beside the counter) by projecting 4 corners with 8002515c. The
   widescreen squeeze is for the 3D world: the HUD is 2D here and gets its width from the picture (or from Stretch 2D
   off), so these corners are projected as on a 4:3 screen. RUGRATS_HUDGTE=0 = off. */
void f_8002515c(void);
int rt_hook_8002515c(void) {
    static int inside, env = -1;
    if (env < 0) { const char *e = getenv("RUGRATS_HUDGTE"); env = e ? atoi(e) != 0 : 1; }
    if (inside || !env || !opt.widescreen || cpu.r[31] != 0x80073a38u) return 0;
    const int ws = opt.widescreen;
    inside = 1; opt.widescreen = WS_OFF;
    f_8002515c();
    opt.widescreen = ws; inside = 0;
    return 1;
}

/* ---- Controller screen arrows ------------------------------------------------------------------------------------
   The stage menu's controller screen (state in 8003d4a0) shows a 3D controller and, for the button pressed, an arrow:
   one font glyph ({ up, | down, } left, ~ right) in the text entry 0x800E70B8, at a fixed x from the screen centre
   (8003f354). The widescreen squeeze pulls the controller toward the centre but not the 2D arrow, which then pointed
   beside its button. The arrow's middle gets the same squeeze for the draw; its shape and the entry stay as they are.
   Not with Stretch 2D off: the whole 2D layer is squeezed there. RUGRATS_PADARROWS=0 = off. */
#define FONT_GLYPHS 0x800BA524u   /* 4 bytes a character from ' ': u, v, width */
int32_t gte_ws_x(int32_t x);
int gpu_sq_mode(void);
void f_8002ff2c(void);
int rt_hook_8002ff2c(void) {
    static int inside, env = -1;
    if (inside || cpu.r[31] != 0x8003e8acu || !opt.widescreen) return 0;
    if (env < 0) { const char *e = getenv("RUGRATS_PADARROWS"); env = e ? atoi(e) != 0 : 1; }
    const uint32_t t = cpu.r[4], str = mem_r32(t + 12);
    const uint32_t c = str ? mem_r8(str) : 0;
    if (!env || gpu_sq_mode() || c < '{' || c > '~') return 0;
    const int32_t x = (int16_t)mem_r16(t + 8), half = mem_r8(FONT_GLYPHS + (c - ' ') * 4 + 2) / 2;
    mem_w16(t + 8, (uint32_t)(gte_ws_x(x + half) - half));
    inside = 1;
    f_8002ff2c();                 /* copies the entry into the frame's text list */
    inside = 0;
    mem_w16(t + 8, (uint32_t)x);
    return 1;
}

/* ---- Skip scenes with, Analog Movement (Reptar rt_hook_8001acc0) ----------------------------------------------------
   Pad decoder 8001af5c: libpad's buffers 0x800D0970, 28 bytes a port (+0 status, 0 = ok, +1 pad ID, +2/+3 buttons
   active low, +4..+7 RX RY LX LY), into the slots 0x800D0748 (21 words a port: slot n+1 = button bit n's history),
   then the axis objects through 8001a910. Per player (obj+0x189): d-pad axes *(0x800D0940) x, *(0x800D09D8) y, stick
   axes *(0x800D09A8) x, *(0x800D0A08) y; the first word is the value, -4096..4096. Every reader (movement 800529d4, air
   800583a0, karts 80084cac / 800850f4 / 800859b0 / 80088790, golf) takes the larger of the two, and the decoder also sets the
   d-pad slots once the stick passes 52 / 203, so a real DualShock snaps to 8 directions. With the option on the host's
   stick is shown as a DualShock (ID 0x73) and, while it is live, player 0's d-pad axes are zeroed after the decode: the
   stick alone steers, on foot and in the karts. Menus read the d-pad slots and are unchanged. */
#define PADBUF 0x800D0970u
#define PADSLOT 0x800D0748u
int hooks_cutscene_running(void);
int hooks_freecam_engaged(void);
static int analog_live;
static int32_t analog_want_prev = -1;
static double analog_rate;

static uint8_t analog_byte(float c) {
    float a = c < 0 ? -c : c;
    if (a > 1) a = 1;
    int d = (int)(a * 103.0f + 0.5f);
    if (d <= 0) return 127;
    return (uint8_t)(c < 0 ? 127 - 24 - d : 127 + 24 + d);
}

/* a streamed scene (80076118) ends on a new press of Triangle (slot 13): a new Start or Cross reads as Triangle too */
static void skip_scene_press(void) {
    enum { START = 3, TRIANGLE = 12, CROSS = 14 };
    if (!opt.skip_scenes || !hooks_cutscene_running() || mem_r8(PADBUF) != 0) return;
    const uint32_t up = mem_r16(PADBUF + 2);
    if ((!(up >> START & 1) && !(mem_r32(PADSLOT + 4 * (START + 1)) & 1)) ||
        (!(up >> CROSS & 1) && !(mem_r32(PADSLOT + 4 * (CROSS + 1)) & 1)))
        mem_w16(PADBUF + 2, up & ~(1u << TRIANGLE));
}
static void analog_pad(void) {
    analog_live = 0;
    if (!opt.analog_move) return;
    const uint32_t b = PADBUF;
    /* 0x73 = our own rewrite, still there when the decoder runs again before libpad's next vblank */
    if (mem_r8(b) != 0 || (mem_r8(b + 1) != 0x41 && mem_r8(b + 1) != 0x73)) return;
    /* Not before the game has accepted the pad: when libpad reports it ready, 8001ac60 sets the port's state +0x1a to
       1 (use it) for ID 0x41 only; any other ID gets 3 (still identifying), where the decoder drops all input, and our
       digital pad never leaves that. (Reptar's 8001abd4 takes 0x73 there too.) Seen from boot: no input at all. */
    if (mem_r8(b + 0x1a) != 1) {
        if (mem_r8(b + 1) == 0x73) mem_w8(b + 1, 0x41);
        return;
    }
    float x = 0, y = 0;
    if (!hooks_freecam_engaged()) host_lstick(&x, &y);   /* x right, y up */
    const float m = sqrtf(x * x + y * y);
    if (m > 0.9f) { x /= m; y /= m; }                    /* a push past 90% counts as full */
    const uint8_t lx = analog_byte(x), ly = analog_byte(-y);
    analog_live = lx != 127 || ly != 127;
    if (!analog_live) { analog_want_prev = -1; analog_rate = 0; }
    mem_w8(b + 1, 0x73);
    mem_w8(b + 4, 127); mem_w8(b + 5, 127);
    mem_w8(b + 6, lx); mem_w8(b + 7, ly);
    static int lg = -1;
    if (lg < 0) lg = getenv("RUGRATS_ANALOGLOG") != NULL;
    if (lg && analog_live) rt_logf("analog: stick %.3f %.3f -> LX %u LY %u (frame %u)\n", x, y, lx, ly, hooks_frame());
}
void f_8001af5c(void);
int rt_hook_8001af5c(void) {
    static int inside;
    if (inside) return 0;
    skip_scene_press();
    analog_pad();
    if (!analog_live) return 0;
    inside = 1; f_8001af5c(); inside = 0;
    static const uint32_t dpad[2] = { 0x800D0940u, 0x800D09D8u };
    for (int i = 0; i < 2; i++) {
        const uint32_t o = mem_r32(dpad[i]);
        if (o >= 0x80000000u && o < 0x80200000u) mem_w32(o, 0);
    }
    return 1;
}
/* Walk animation hitch (Reptar rt_hook_80076784): the stick vector's length comes out 4038..4095 off the axes, which
   flips the walk between its slow and normal animation; within 5% of full it counts as full. */
void f_80067254(void);
int rt_hook_80067254(void) {
    static int inside;
    if (inside || cpu.r[31] != 0x80052ec4u || !analog_live || mem_r8(cpu.r[17] + 0x189) != 0) return 0;
    inside = 1; f_80067254(); inside = 0;
    if ((int32_t)cpu.r[2] >= 3900 && (int32_t)cpu.r[2] < 4096) cpu.r[2] = 4096;
    return 1;
}
/* Circling the stick fast (Reptar rt_load_8005c798): "stop and turn in place" past 90 degrees is skipped while the
   wanted heading (s2) goes round smoothly at 120..2000 degrees a second. The load is the speed limit gp+0x358 the
   rule compares with: 0 = never slow enough to stop. RUGRATS_ANALOGTURN=0 = the game's rule. */
uint32_t rt_load_800532a8(uint32_t v) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_ANALOGTURN"); on = e ? atoi(e) != 0 : 1; }
    const int32_t want = (int32_t)(cpu.r[18] & 0xfff), prev = analog_want_prev;
    analog_want_prev = want;
    if (!on || !opt.analog_move || !analog_live || mem_r8(cpu.r[17] + 0x189) != 0) { analog_want_prev = -1; return v; }
    if (prev < 0) return v;
    uint32_t ticks = mem_r32(GP_TICKS);
    if (ticks < 1) ticks = 1;
    if (ticks > 40) ticks = 40;
    int32_t d = ((want - prev + 2048) & 4095) - 2048;
    if (d < 0) d = -d;
    const double a = ticks / (ticks + 30.0);
    analog_rate = analog_rate * (1 - a) + (double)d / ticks * a;
    return analog_rate < 4.6 || analog_rate > 75.9 ? v : 0;
}

/* ---- Golf aim speed, aim lock (Reptar rt_hook_8005be24) -------------------------------------------------------------
   Movement 800529d4. Lining up a golf shot (state obj+0x180 == 11) adds +-25 (fine mode +-8) to the target heading
   obj+0x2c every GAME FRAME, so aiming sped up with the frame rate: rescaled to the time that passed (a PS1 frame
   = 10 ticks) and the option's percentage (0 = leave the game alone). Aim lock (obj+0x17c bit 0) eases the heading by 1/8
   (fine 1/16) of what is left per game frame, or by the stick's cap: rescaled the same way, no option.
   RUGRATS_LOCKAIM=0 = off, RUGRATS_GOLFLOG=1 logs both.
   Camera-cut latch: obj+0x17c bit 0x80 makes movement use a mirrored copy of the camera of before a cut while a
   direction stays held; with the right-stick camera in charge the cut never shows, so it is dropped then. */
static double golf_rem, lockaim_rem;
int rcam_owns_view(void);
void f_800529d4(void);
int rt_hook_800529d4(void) {
    static int inside, lock = -1, lg = -1;
    if (inside) return 0;
    if (lock < 0) { const char *e = getenv("RUGRATS_LOCKAIM"); lock = !(e && *e == '0'); lg = getenv("RUGRATS_GOLFLOG") != NULL; }
    const uint32_t pl = cpu.r[4], fl = mem_r32(pl + 0x17c);
    if (rcam_owns_view() && (fl & 0x80)) mem_w32(pl + 0x17c, fl & ~0x80u);
    const int golf = mem_r8(pl + 0x180) == 11;
    if (golf ? opt.golf_aim <= 0 : !((fl & 1) && lock && opt.fixed_timestep)) return 0;
    const int32_t before = (int16_t)mem_r16(pl + 0x2c);
    uint32_t ticks = mem_r32(GP_TICKS);
    if (ticks > 40) ticks = 40;
    inside = 1; f_800529d4(); inside = 0;
    const int32_t d = (((int16_t)mem_r16(pl + 0x2c) - before + 2048) & 0xFFF) - 2048, ad = d < 0 ? -d : d;
    double *rem = golf ? &golf_rem : &lockaim_rem, scale;
    if (d == 0 || ad > (golf ? 25 : 640)) { *rem = 0; return 1; }
    if (golf) scale = (ticks / 10.0) * (opt.golf_aim / 100.0);
    else {
        const int32_t cap = ((int16_t)mem_r16(pl + 0x194) * (int32_t)(ticks < 10 ? 10 : ticks)) >> 6;
        const uint32_t fp = mem_r32(0x800D07F0u + mem_r8(pl + 0x189) * 4u);   /* the fine mode button's slot */
        const double k = mem_r32(fp) & 1 ? 16.0 : 8.0;
        scale = ad >= cap ? ticks / 10.0 : k * (1.0 - pow((k - 1.0) / k, ticks / 10.0));
    }
    const double x = d * scale + *rem;
    const int32_t n = (int32_t)x;                 /* toward zero */
    *rem = x - n;
    mem_w16(pl + 0x2c, (uint32_t)((before + n) & 0xFFF));
    if (lg) rt_logf("%s: step %d ticks %u -> %d (target %d)\n", golf ? "golf" : "lockaim", d, ticks, n, (before + n) & 0xFFF);
    return 1;
}

/* ---- Golf power meter speed (Reptar meter_step) ---------------------------------------------------------------------
   Lined-up state 8007cf0c: the meter obj+0x228 (1 = at rest, 220 = full, then back) moves by 3 every GAME FRAME, so it
   ran 2x too fast at 60 fps and 4x at 120. The two step instructions get 3 x ticks / 10 (a PS1 frame = 10 ticks), the
   fraction carried over. Going back it must land on exactly 1 (the game's "at rest" test), so it stops there. */
static double meter_rem;
static int32_t meter_step(int32_t imm) {
    const uint32_t t = mem_r32(GP_TICKS), ticks = t > 40 ? 40 : t;
    if (!opt.fixed_timestep || ticks == 10 || ticks == 0) { meter_rem = 0; return imm; }
    const int32_t v = (int32_t)(cpu.r[3] & 0xffff), room = imm < 0 ? v - 1 : 220 - v;   /* v1 = the meter */
    const double x = 3.0 * ticks / 10.0 + meter_rem;
    int32_t n = (int32_t)x;
    meter_rem = x - n;
    if (n > room) { n = room; meter_rem = 0; }
    return imm < 0 ? -n : n;
}
/* 8007d020 (-3, going back) sits in the branch's delay slot, so it also runs while filling, before 8007d024: its value is
   thrown away then (v0 = +0x22a, the direction, is still 0), and it must not use up the carried fraction (it did: 4 per
   PS1 frame instead of 3 at 60 / 120 fps) */
int32_t rt_step_8007d020(int32_t imm) { return cpu.r[2] == 0 ? imm : meter_step(imm); }
int32_t rt_step_8007d024(int32_t imm) { return meter_step(imm); }

/* ---- Debug Freecam (Reptar fc_*) ------------------------------------------------------------------------------------
   The gameplay camera's LookAt (80022210 from 8001f114, called by the camera update 8002b3b0) gets our eye and
   direction; the game's own eye is put back at the next 8002b3b0 (rcam_game / rcam_ours in studio_hooks.c). The pad
   goes to the camera, not the game, meanwhile. Up / Down fly, Left / Right strafe (or the left stick), right stick
   looks, R1 / L1 up / down, Cross x4, Square x1/4. RUGRATS_FREECAM=1 = on from the start, RUGRATS_FCLOG=1. */
extern uint32_t rcam_cam;
extern int32_t rcam_game[3], rcam_ours[3];
int hooks_freecam, rcam_in_lookat;
static int fc_on;
static double wrap_pi(double a) { while (a > 3.141592653589793) a -= 6.283185307179586; while (a < -3.141592653589793) a += 6.283185307179586; return a; }
void f_80022210(void);

static uint32_t fc_seen = 0x80000000u;  /* vblank of the last gameplay camera update */
static double fc_eye[3], fc_yaw, fc_pitch, fc_vel[3], fc_turn[2];   /* vel: units/s, turn: rad/s (eased) */
int hooks_freecam_engaged(void) { return hooks_freecam && fc_on && hooks_frame() - fc_seen < 30u; }
static void fc_matrix(uint32_t m, const double eye[3], const double tgt[3]) {   /* rows as in 80022210 */
    double f[3] = { tgt[0] - eye[0], tgt[1] - eye[1], tgt[2] - eye[2] };
    double fl = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (fl < 1e-9) return;
    for (int a = 0; a < 3; a++) f[a] /= fl;
    double r0[3] = { f[2], 0, -f[0] }, r1[3] = { -f[0] * f[1], f[0] * f[0] + f[2] * f[2], -f[1] * f[2] };
    double r2[3] = { r0[1] * r1[2] - r0[2] * r1[1], r0[2] * r1[0] - r0[0] * r1[2], r0[0] * r1[1] - r0[1] * r1[0] };
    double q0[3] = { r1[1] * r2[2] - r1[2] * r2[1], r1[2] * r2[0] - r1[0] * r2[2], r1[0] * r2[1] - r1[1] * r2[0] };
    double *rows[3] = { q0, r1, r2 };
    for (int i = 0; i < 3; i++) {
        double l = sqrt(rows[i][0] * rows[i][0] + rows[i][1] * rows[i][1] + rows[i][2] * rows[i][2]);
        if (l < 1e-9) return;
        for (int j = 0; j < 3; j++) mem_w16(m + (uint32_t)(i * 3 + j) * 2, (uint16_t)(int16_t)lround(rows[i][j] / l * 4096.0));
    }
}
/* once per game frame from 8002b3b0 (gameplay camera update): input -> eye / angles */
void fc_update(uint32_t cam) {
    static int lg = -1;
    if (lg < 0) { const char *e = getenv("RUGRATS_FREECAM"); if (e && atoi(e)) hooks_freecam = 1; lg = getenv("RUGRATS_FCLOG") != NULL; }
    uint32_t ticks = mem_r32(GP_TICKS);
    if (ticks > 40) ticks = 40;
    if (hooks_frame() - fc_seen > 60u) fc_on = 0;   /* camera gone > 1 s (level change, cutscene): start again from it */
    fc_seen = hooks_frame();
    if (!hooks_freecam) { fc_on = 0; return; }
    if (!fc_on) {   /* start where the camera is: its eye, looking along the matrix's view row (row 2 = forward) */
        for (int a = 0; a < 3; a++) fc_eye[a] = (int32_t)mem_r32(cam + 0x14 + 4u * a);
        double fx = (int16_t)mem_r16(cam + 12), fy = (int16_t)mem_r16(cam + 14), fz = (int16_t)mem_r16(cam + 16);
        fc_yaw = atan2(fz, fx);
        fc_pitch = atan2(-fy, sqrt(fx * fx + fz * fz));   /* y is down: positive pitch = looking up */
        {   /* debug: RUGRATS_FCPOS=x,y,z,yaw,pitch (degrees) = start pose (tests: look at a spot from a set place) */
            const char *e = getenv("RUGRATS_FCPOS");
            double p[5];
            if (e && sscanf(e, "%lf,%lf,%lf,%lf,%lf", &p[0], &p[1], &p[2], &p[3], &p[4]) == 5) {
                for (int a = 0; a < 3; a++) fc_eye[a] = p[a];
                fc_yaw = p[3] / 57.2958; fc_pitch = p[4] / 57.2958;
            }
        }
        fc_vel[0] = fc_vel[1] = fc_vel[2] = fc_turn[0] = fc_turn[1] = 0;
        fc_on = 1;
        rt_logf("freecam: on at %.0f %.0f %.0f yaw %.1f pitch %.1f\n", fc_eye[0], fc_eye[1], fc_eye[2],
                fc_yaw * 57.2958, fc_pitch * 57.2958);
    }
    const double dt = ticks / 300.0;
    /* Smooth control (2026-11-24): stick / button input sets a target velocity (move) and turn rate (look); the
       actual ones ease toward it (time constants FC_MOVE_TAU / FC_TURN_TAU), so starts, stops and direction
       changes glide instead of jumping. The left stick is analog (host_lstick: half-way = half speed); without
       it the d-pad / keys give full speed. Forward + strafe together are limited to full speed (no faster
       diagonals). */
    float sx = 0, sy = 0;
    host_rstick(&sx, &sy);
    if (opt.rcam_invert) sy = -sy;
    const double kt = 1 - exp(-dt / 0.06), km = 1 - exp(-dt / 0.12);   /* FC_TURN_TAU, FC_MOVE_TAU (s) */
    fc_turn[0] += (sx * 2.5 - fc_turn[0]) * kt;
    fc_turn[1] += (sy * 1.8 - fc_turn[1]) * kt;
    fc_yaw = wrap_pi(fc_yaw - fc_turn[0] * dt);         /* stick right = turn right (as the right-stick camera) */
    fc_pitch += fc_turn[1] * dt;
    if (fc_pitch > 1.5) fc_pitch = 1.5;
    if (fc_pitch < -1.5) fc_pitch = -1.5;
    const uint16_t b = (uint16_t)~host_pad_raw(0);      /* active high */
    double speed = 3000;                                 /* world units per second (camera follow distance ~4096) */
    if (b & 0x4000) speed *= 4;                          /* Cross */
    if (b & 0x8000) speed /= 4;                          /* Square */
    const double cp = cos(fc_pitch), f[3] = { cp * cos(fc_yaw), -sin(fc_pitch), cp * sin(fc_yaw) };
    /* screen right = the view matrix's x row (fc_matrix r0 = {f.z, 0, -f.x}). Before 2026-11-24 this was the
       opposite vector, so Right strafed left and Left strafed right. */
    const double r[3] = { sin(fc_yaw), 0, -cos(fc_yaw) };
    float lx = 0, ly = 0;
    host_lstick(&lx, &ly);
    double mv, st;
    if (lx != 0 || ly != 0) { mv = ly; st = lx; }       /* analog left stick */
    else {
        mv = ((b & 0x0010) ? 1 : 0) - ((b & 0x0040) ? 1 : 0);
        st = ((b & 0x0020) ? 1 : 0) - ((b & 0x0080) ? 1 : 0);
    }
    const double ml = sqrt(mv * mv + st * st);
    if (ml > 1) { mv /= ml; st /= ml; }
    double up = ((b & 0x0800) ? 1 : 0) - ((b & 0x0400) ? 1 : 0);
    for (int a = 0; a < 3; a++) {
        const double want = (f[a] * mv + r[a] * st) * speed - (a == 1 ? up * speed : 0);   /* y down */
        fc_vel[a] += (want - fc_vel[a]) * km;
        fc_eye[a] += fc_vel[a] * dt;
    }
    if (lg) rt_logf("freecam f%u eye %.0f %.0f %.0f yaw %.1f pitch %.1f buttons %04x\n", hooks_frame(), fc_eye[0], fc_eye[1],
                    fc_eye[2], fc_yaw * 57.2958, fc_pitch * 57.2958, b);
}
/* the gameplay LookAt 80022210 from our eye and direction instead of the game's */
static void view_from(uint32_t cam, const double eye[3], double yaw, double pitch) {
    const uint32_t pe = cpu.r[4], pt = cpu.r[5], m = cpu.r[6];
    const double cp = cos(pitch);
    const double tg[3] = { eye[0] + cp * cos(yaw) * 4096, eye[1] - sin(pitch) * 4096, eye[2] + cp * sin(yaw) * 4096 };
    for (int i = 0; i < 3; i++) {
        const int32_t e = (int32_t)lround(eye[i]);
        rcam_game[i] = (int32_t)mem_r32(cam + 0x14 + i * 4);
        mem_w32(pe + i * 4, (uint32_t)e);
        mem_w32(pt + i * 4, (uint32_t)(int32_t)lround(tg[i]));
        mem_w32(cam + 0x14 + i * 4, (uint32_t)e);
        rcam_ours[i] = e;
    }
    rcam_cam = cam;
    rcam_in_lookat = 1;
    f_80022210();                /* the original: its side effects (GTE registers, stack) */
    rcam_in_lookat = 0;
    fc_matrix(m, eye, tg);
}
/* the gameplay LookAt: 1 = the freecam is on and drew it (our eye and direction) */
int fc_lookat(uint32_t cam) {
    if (!hooks_freecam || !fc_on) return 0;
    view_from(cam, fc_eye, fc_yaw, fc_pitch);
    return 1;
}

/* No collision for the freecam (Reptar rt_hook_8002b660): "which room holds the eye" (8002d3a0 from 8002bdd8) answers
   -1 inside a wall or outside, which would clamp the eye into the last room: answered with that last room instead. */
void f_8002d3a0(void);
int rt_hook_8002d3a0(void) {
    static int inside;
    if (inside || !(hooks_freecam && fc_on) || cpu.r[31] != 0x8002bde0u) return 0;
    const uint32_t hint = cpu.r[5];
    inside = 1; f_8002d3a0(); inside = 0;
    if ((int32_t)cpu.r[2] == -1 && (int32_t)hint >= 0) cpu.r[2] = hint;
    return 1;
}

/* ---- Disable Stage Timers (Reptar rt_hook_8007f5a8) ------------------------------------------------------------------
   One countdown for every stage: 8009022c, gp+0x84c (0x800C7984) in ticks of 1/300 s, minus the frame's ticks (loaded at
   80090254). At 0: 80093488 (stages 38-41, 51-54) or 8008f79c. With one player that is state 22, the stage is lost, and
   the clock stands still here (it is still drawn). Left running, because there running out is how the game goes on:
   two players (more points wins), 0x800C7E00 set (time up = won, 8008f930) and stages 39 / 54 (each timeout is
   one of five tries, 800932a0). RUGRATS_NOTIMERS=0/1 overrides the option. */
uint32_t rt_load_80090254(uint32_t v) {
    static int env = -2;
    if (env == -2) { const char *e = getenv("RUGRATS_NOTIMERS"); env = e ? atoi(e) != 0 : -1; }
    if (!(env >= 0 ? env : opt.no_timers)) return v;
    const int stage = (int16_t)mem_r16(0x800C92B4u);
    if ((int32_t)mem_r32(0x800C7580u) >= 2 || mem_r32(0x800C7E00u) || stage == 39 || stage == 54) return v;
    return 0;
}

/* ---- First Person Camera (Reptar fp_*) -------------------------------------------------------------------------------
   As the freecam, but the eye sits at the player's head joint and the pad stays with the game. Joints: *(player+0x14c),
   32 bytes each, position at +0x14; the draw 80032554 goes through the parts in the same order. Standing still the
   player faces the view. Off (the game's own view): two players, golf line-up and swing, karts, a camera that
   looks at something else than the player, cutscenes.
   Body: 80032554 gives up when the player's depth (8001f428, ra 80032880) is under the near limit or the skeleton
   update 8004be40 (ra 800327bc) answers non-zero; both are run and answered "visible", so the held object keeps following the hand.
   Then the mesh of each part (80010084, ra 80032acc) that is the head or closer than the limit is left out, and with
   First Person Limbs Hidden every part from the head on (hips and torso come first). RUGRATS_FPLOG=1 logs. */
extern uint32_t cam_player;              /* studio_hooks.c: the object the gameplay camera follows */
static int fp_on, fp_headj = -1, fp_draw;
static uint32_t fp_look = 0x80000000u;   /* vblank of the last view set from the eye */
static uint32_t fp_seen = 0x80000000u;
static double fp_yaw, fp_pitch, fp_turn[2], fp_eye[3], fp_dy = 500;
static int32_t fp_depth;
static int fp_head(uint32_t pl, double out[3]) {
    const uint32_t b = mem_r32(pl + 0x14c), skel = mem_r32(pl + 0x148);
    if (b >> 24 != 0x80 || skel >> 24 != 0x80) return 0;
    int n = (int16_t)mem_r16(skel);
    if (n < 3) return 0;
    if (n > 24) n = 24;
    double j[24][3];
    for (int k = 0; k < n; k++) for (int a = 0; a < 3; a++) j[k][a] = (int32_t)mem_r32(b + 0x20u * (uint32_t)k + 0x14u + 4u * (uint32_t)a);
    const double px = j[0][0] - (int32_t)mem_r32(pl + 0x18), pz = j[0][2] - (int32_t)mem_r32(pl + 0x20);
    if (px * px + pz * pz > 1000.0 * 1000.0) return 0;   /* not drawn yet in this level */
    int best = -1;
    for (int k = 1; k < n; k++) {   /* the highest joint near the body's centre line */
        const double dx = j[k][0] - j[0][0], dz = j[k][2] - j[0][2];
        if (dx * dx + dz * dz > 300.0 * 300.0 || j[0][1] - j[k][1] < 100) continue;
        if (best < 0 || j[k][1] < j[best][1]) best = k;
    }
    if (best < 0) return 0;
    if (fp_headj < 0 || fp_headj >= n || j[0][1] - j[fp_headj][1] < 100 || j[best][1] < j[fp_headj][1] - 150) fp_headj = best;
    if (j[0][1] - j[fp_headj][1] > 4000) return 0;
    fp_dy = j[0][1] - j[fp_headj][1];
    for (int a = 0; a < 3; a++) out[a] = j[fp_headj][a];
    return 1;
}
void fp_update(uint32_t cam) {
    static int lg = -1;
    if (lg < 0) lg = getenv("RUGRATS_FPLOG") != NULL;
    uint32_t ticks = mem_r32(GP_TICKS);
    if (ticks > 40) ticks = 40;
    if (hooks_frame() - fp_seen > 60u) fp_on = 0;
    fp_seen = hooks_frame();
    const uint32_t pl = cam_player;
    if (!opt.first_person || hooks_freecam || pl >> 24 != 0x80 || (int32_t)mem_r32(0x800C7580u) >= 2) { fp_on = 0; return; }
    const int st = mem_r8(pl + 0x180);
    if (st == 11 || st == 12 || !(mem_r32(pl) & 0x10000u)) { if (lg) rt_logf("fp off: state %d flags %08x\n", st, mem_r32(pl)); fp_on = 0; return; }
    double head[3];
    if (!fp_head(pl, head)) {   /* no joints: over the position at the last head height */
        if (lg) rt_logf("fp f%u no head joint\n", hooks_frame());
        if (!fp_on) return;
        head[0] = (int32_t)mem_r32(pl + 0x18); head[1] = (int32_t)mem_r32(pl + 0x1c) - fp_dy; head[2] = (int32_t)mem_r32(pl + 0x20);
    }
    const double behind = wrap_pi(1.5707963267948966 - (int16_t)mem_r16(pl + 0x24) * (6.283185307179586 / 4096.0));
    if (!fp_on) {
        fp_yaw = atan2((int16_t)mem_r16(cam + 16), (int16_t)mem_r16(cam + 12));
        fp_pitch = fp_turn[0] = fp_turn[1] = 0;
        fp_on = 1;
    }
    const double dt = ticks / 300.0, kt = 1 - exp(-dt / 0.05);
    float sx = 0, sy = 0, lx = 0, ly = 0;
    host_rstick(&sx, &sy);
    if (opt.rcam_invert) sy = -sy;
    fp_turn[0] += (sx * 2.6 - fp_turn[0]) * kt;
    fp_turn[1] += (sy * 1.8 - fp_turn[1]) * kt;
    fp_yaw = wrap_pi(fp_yaw - fp_turn[0] * dt);
    fp_pitch += fp_turn[1] * dt;
    if (fp_pitch > 1.3) fp_pitch = 1.3;
    if (fp_pitch < -1.45) fp_pitch = -1.45;
    static int r1p;
    const int r1 = !(host_pad_buttons(0) & 0x0800);   /* R1: face the way the player does */
    if (r1 && !r1p) { fp_yaw = behind; fp_pitch = 0; }
    r1p = r1;
    host_lstick(&lx, &ly);
    if (st == 0 && hooks_frame() - fp_look <= 4u && !(~host_pad_buttons(0) & 0xF0) && lx * lx + ly * ly < 0.04f)   /* standing: the body follows the view (not a kart: its camera is another one) */
        mem_w16(pl + 0x24, (uint16_t)((int)lround((1.5707963267948966 - fp_yaw) * (4096.0 / 6.283185307179586)) & 0xFFF));
    fp_eye[0] = head[0] + cos(fp_pitch) * cos(fp_yaw) * fp_dy * 0.11;
    fp_eye[1] = head[1] - fp_dy * 0.25;
    fp_eye[2] = head[2] + cos(fp_pitch) * sin(fp_yaw) * fp_dy * 0.11;
    if (lg) rt_logf("fp f%u st %d eye %.0f %.0f %.0f yaw %.1f pitch %.1f headj %d dy %.0f face %.1f pos %d %d %d\n", hooks_frame(), st,
                    fp_eye[0], fp_eye[1], fp_eye[2], fp_yaw * 57.2958, fp_pitch * 57.2958, fp_headj, fp_dy, behind * 57.2958,
                    (int32_t)mem_r32(pl + 0x18), (int32_t)mem_r32(pl + 0x1c), (int32_t)mem_r32(pl + 0x20));
}
/* the gameplay LookAt: 1 = drawn from the player's eye */
int fp_lookat(uint32_t cam) {
    if (!fp_on || !opt.first_person || hooks_frame() - fp_seen > 4u) return 0;
    const double dx = (int32_t)mem_r32(cpu.r[5]) - (int32_t)mem_r32(cam_player + 0x18), dz = (int32_t)mem_r32(cpu.r[5] + 8) - (int32_t)mem_r32(cam_player + 0x20);
    if (dx * dx + dz * dz > 2500.0 * 2500.0) { fp_on = 0; return 0; }   /* the camera shows something else */
    view_from(cam, fp_eye, fp_yaw, fp_pitch);
    fp_look = hooks_frame();
    return 1;
}
/* the player's draw (rt_hook_80032554 in studio_render.c) */
void fp_draw_set(uint32_t obj) { fp_draw = obj && obj == cam_player && fp_on && opt.first_person && hooks_frame() - fp_look <= 4u; fp_depth = 0; }
void f_8001f428(void);
int rt_hook_8001f428(void) {
    static int in;
    if (in || !fp_draw || (cpu.r[31] != 0x80032880u && cpu.r[31] != 0x80032a54u)) return 0;
    const int whole = cpu.r[31] == 0x80032880u;
    const int32_t lim = (int32_t)mem_r32(cpu.r[29] + 0x70);
    in = 1; f_8001f428(); in = 0;
    fp_depth = (int32_t)cpu.r[2] - lim;
    if (whole && fp_depth < 0) cpu.r[2] = (uint32_t)lim;
    return 1;
}
void f_8004be40(void);
int rt_hook_8004be40(void) {
    static int in;
    if (in || !fp_draw || cpu.r[31] != 0x800327bcu) return 0;
    in = 1; f_8004be40(); in = 0;   /* it also poses the joints */
    cpu.r[2] = 0;
    return 1;
}
/* hips / torso: joints between the root and the head, close to the centre line (Angelica's head is part 14 of 17) */
static int fp_trunk(int part) {
    if (part == 0) return 1;
    const uint32_t b = mem_r32(cam_player + 0x14c), j = b + 0x20u * (uint32_t)part, h = b + 0x20u * (uint32_t)fp_headj;
    if (b >> 24 != 0x80 || fp_headj < 0) return 0;
    const double dx = (int32_t)mem_r32(j + 0x14) - (int32_t)mem_r32(b + 0x14), dz = (int32_t)mem_r32(j + 0x1c) - (int32_t)mem_r32(b + 0x1c);
    const int32_t y = (int32_t)mem_r32(j + 0x18), y0 = (int32_t)mem_r32(b + 0x18), y1 = (int32_t)mem_r32(h + 0x18);
    return y <= y0 && y > y1 && dx * dx + dz * dz < 100.0 * 100.0;
}
int rt_hook_80010084(void) {
    if (!fp_draw || cpu.r[31] != 0x80032accu) return 0;
    const int part = (int)cpu.r[16];
    return part == fp_headj || fp_depth < 0 || (!opt.fp_limbs && !fp_trunk(part));   /* 1 = not drawn */
}

/* ---- Smooth Cutscenes (Reptar hooks.c "Smooth cutscenes") -----------------------------------------------------------
   The streamed scene player 80076118 draws one frame per CD packet (18.75 a second). Its packet fetch 80075ff8 waits for the
   CD callback 80019d70's flag gp+0x6c and takes the packet at gp+0x64; frame number gp+0xc44, record pointer gp+0xc50.
   Packet layout = Reptar's. Players: camera 80075a2c, objects 80075b58 (45028 finds by id, 8002094c quaternion ->
   matrix obj+4, 800480f0 files it in its room), characters 80075d40 (skeleton obj+0x148, bone matrices 8002d11c).
   With the option on, the player is paced like gameplay (studio_hooks.c menu_loop) and the passes between packets show
   camera, objects and bones blended between the last ones. No scene in this game has per-frame callbacks (table
   0x800BE974, all counts 0), so extra passes run nothing twice; the fade-out step is undone on them.
   RUGRATS_CUTSMOOTH=0 = off, RUGRATS_CUTSMLOG=1..4 logs. RUGRATS_CUTPAD=0 = keep the stream's empty padding sectors. */
#define CUT_FLAG (GP + 0x6cu)
#define CUT_PKT (GP + 0x64u)
#define CUT_FRAME (GP + 0xc44u)
static uint32_t cut_last_vbl; static int cut_seen;
/* a streamed scene is running (80075ff8 called in the last 10 vblanks) */
int hooks_cutscene_running(void) { return cut_seen && hooks_frame() - cut_last_vbl <= 10; }

#define CUTP_MAX 2048
#define CUTH 4
static uint8_t cuth[CUTH][CUTP_MAX];       /* the last packets (copies: the CD ring gets reused), oldest first */
static int32_t cuth_f[CUTH];               /* their frame numbers */
static uint8_t cuth_cut[CUTH];             /* 1: camera cut / frame gap from the copy before it (no blend) */
static int cutp_n;                         /* valid copies */
#define CUTA 32
static int32_t ca_f[CUTA]; static uint64_t ca_t[CUTA]; static int ca_n;   /* arrivals (frame, time), oldest first */
static uint32_t cut_ready_cyc;             /* when the CD callback last set the packet-ready flag */
static uint64_t cclk64; static uint32_t cclk32;
static uint64_t cut_now64(void) { cclk64 += (uint32_t)(cpu.cycles - cclk32); cclk32 = cpu.cycles; return cclk64; }
static uint32_t cutsm_last_vbl;
static int cutsm_lg = -1;
int cutsm_active(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_CUTSMOOTH"); on = e ? atoi(e) != 0 : 1; }
    return on && opt.fixed_timestep && opt.cut_smooth;
}
static uint32_t cutp_r32(const uint8_t *p, uint32_t o) { uint32_t v; memcpy(&v, p + o, 4); return v; }
static int32_t sx13(uint32_t v) { return (int32_t)(v << 19) >> 19; }
/* packet length from its record counts, 0 if malformed */
static uint32_t cutp_len(uint32_t p) {
    uint32_t n = 0x18, no = mem_r32(p + 0x10) >> 26, nc = mem_r32(p + 0x14) >> 26;
    n += no * 0x18;
    for (uint32_t i = 0; i < nc; i++) {
        if (n + 0x10 > CUTP_MAX) return 0;
        n += 0x10 + mem_r8(p + n + 0xe) * 8u;
    }
    return n <= CUTP_MAX ? n : 0;
}
static void q_unpack(uint32_t w0, uint32_t w1, int32_t q[4]) {
    q[0] = sx13(w0); q[1] = sx13(w0 >> 13); q[2] = sx13(w1); q[3] = sx13(w1 >> 13);
}
/* nlerp a -> b by t, keeping b's length (the game normalises anyway; this keeps 13-bit range) */
static void q_blend(const int32_t a[4], const int32_t b[4], double t, int32_t r[4]) {
    double d = 0, lb = 0, o[4], lo = 0;
    for (int i = 0; i < 4; i++) { d += (double)a[i] * b[i]; lb += (double)b[i] * b[i]; }
    const double s = d < 0 ? -1.0 : 1.0;
    for (int i = 0; i < 4; i++) { o[i] = s * a[i] + (b[i] - s * a[i]) * t; lo += o[i] * o[i]; }
    const double k = lo > 0 ? sqrt(lb / lo) : 1.0;
    for (int i = 0; i < 4; i++) {
        double v = o[i] * k; v = v > 4095 ? 4095 : v < -4096 ? -4096 : v;
        r[i] = (int32_t)lround(v);
    }
}
static int32_t lerp32(int32_t a, int32_t b, double t) { return (int32_t)lround(a + ((double)b - a) * t); }
static uint32_t gcall(uint32_t fn_ra, void (*fn)(void), uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    cpu.r[4] = a0; cpu.r[5] = a1; cpu.r[6] = a2; cpu.r[7] = a3; cpu.r[31] = fn_ra;
    fn();
    return cpu.r[2];
}

void f_80075a2c(void); void f_80045028(void); void f_8002094c(void); void f_800480f0(void); void f_80047fe0(void);
void f_8002d11c(void); void f_80019d70(void); void f_80075ff8(void);

/* camera pair a/b: a cut when the eye jumps or turns a lot between two packets */
static int cut_is_cut(const uint8_t *a, const uint8_t *b) {
    int32_t qa[4], qb[4];
    q_unpack(cutp_r32(a, 0x10), cutp_r32(a, 0x14), qa); q_unpack(cutp_r32(b, 0x10), cutp_r32(b, 0x14), qb);
    double d = 0, la = 0, lb = 0;
    for (int i = 0; i < 4; i++) { d += (double)qa[i] * qb[i]; la += (double)qa[i] * qa[i]; lb += (double)qb[i] * qb[i]; }
    const double c = (la > 0 && lb > 0) ? fabs(d) / sqrt(la * lb) : 1.0;   /* cos(half angle) */
    int64_t dp = 0;
    for (int i = 0; i < 3; i++) { int64_t e = (int64_t)(int32_t)cutp_r32(b, 4 + i * 4) - (int32_t)cutp_r32(a, 4 + i * 4); dp += e * e; }
    if (cutsm_lg) rt_logf("cutsm cam frame %u->%u move %.0f turn %.2f deg\n", cutp_r32(a, 0) & 0xFFFF,
                          cutp_r32(b, 0) & 0xFFFF, sqrt((double)dp), 2 * acos(c > 1 ? 1 : c) * 57.29578);
    return dp > (int64_t)1500 * 1500 || c < 0.9659;   /* > 1500 units or > 30 degrees in one packet */
}
/* write camera / object / character transforms blended between packets A and B (t = 0: A, 1: B) */
static void cut_apply(const uint8_t *A, const uint8_t *B, double t) {
    const uint32_t sp0 = cpu.r[29], ra0 = cpu.r[31];
    uint32_t r2 = cpu.r[2], r3 = cpu.r[3], r4 = cpu.r[4], r5 = cpu.r[5], r6 = cpu.r[6], r7 = cpu.r[7];
    const uint32_t buf = (sp0 - 0x80u) & ~7u;
    cpu.r[29] = buf - 0x10u;
    /* camera: a blended header through the game's own camera setup */
    {
        int32_t qa[4], qb[4], q[4];
        q_unpack(cutp_r32(A, 0x10), cutp_r32(A, 0x14), qa); q_unpack(cutp_r32(B, 0x10), cutp_r32(B, 0x14), qb);
        q_blend(qa, qb, t, q);
        for (int i = 0; i < 3; i++)
            mem_w32(buf + 4 + i * 4, (uint32_t)lerp32((int32_t)cutp_r32(A, 4 + i * 4), (int32_t)cutp_r32(B, 4 + i * 4), t));
        const uint32_t w10 = cutp_r32(B, 0x10), w14 = cutp_r32(B, 0x14);
        mem_w32(buf + 0x10, (w10 & 0xFC000000u) | ((uint32_t)(q[1] & 0x1FFF) << 13) | (uint32_t)(q[0] & 0x1FFF));
        mem_w32(buf + 0x14, (w14 & 0xFC000000u) | ((uint32_t)(q[3] & 0x1FFF) << 13) | (uint32_t)(q[2] & 0x1FFF));
        gcall(0x80076080u, f_80075a2c, buf, 0, 0, 0);
    }
    const uint32_t noA = cutp_r32(A, 0x10) >> 26, noB = cutp_r32(B, 0x10) >> 26;
    const uint32_t ncA = cutp_r32(A, 0x14) >> 26, ncB = cutp_r32(B, 0x14) >> 26;
    /* objects */
    for (uint32_t i = 0; i < noB; i++) {
        const uint8_t *rb = B + 0x18 + i * 0x18, *ra = NULL;
        const int16_t id = (int16_t)(cutp_r32(rb, 0x14) & 0xFFFF);
        for (uint32_t j = 0; j < noA; j++)
            if ((int16_t)(cutp_r32(A + 0x18 + j * 0x18, 0x14) & 0xFFFF) == id) { ra = A + 0x18 + j * 0x18; break; }
        int32_t qb[4], q[4], pos[3];
        q_unpack(cutp_r32(rb, 0), cutp_r32(rb, 4), qb);
        for (int k = 0; k < 3; k++) pos[k] = (int32_t)cutp_r32(rb, 8 + k * 4);
        if (ra) {
            int32_t qa[4], pa[3]; int64_t dp = 0;
            q_unpack(cutp_r32(ra, 0), cutp_r32(ra, 4), qa);
            for (int k = 0; k < 3; k++) { pa[k] = (int32_t)cutp_r32(ra, 8 + k * 4); dp += (int64_t)(pos[k] - pa[k]) * (pos[k] - pa[k]); }
            if (dp > (int64_t)2000 * 2000) ra = NULL;   /* teleported: snap */
            else { q_blend(qa, qb, t, q); for (int k = 0; k < 3; k++) pos[k] = lerp32(pa[k], pos[k], t); }
        }
        if (!ra) memcpy(q, qb, sizeof q);
        const uint32_t obj = gcall(0x80075b90u, f_80045028, (uint32_t)(int32_t)id, 0, 0, 0);
        if (cutsm_lg > 3) rt_logf("cutsm obj id %x obj %08x pos %d %d %d q %d %d %d %d blend %d t %.2f\n", id, obj, pos[0], pos[1],
                                  pos[2], q[0], q[1], q[2], q[3], ra != NULL, t);
        if (!obj) continue;
        for (int k = 0; k < 4; k++) mem_w32(buf + 0x20 + k * 4, (uint32_t)q[k]);
        gcall(0x80075cf8u, f_8002094c, buf + 0x20, obj + 4, 0, 0);
        for (int k = 0; k < 3; k++) mem_w32(obj + 0x18 + k * 4, (uint32_t)pos[k]);
        gcall(0x80075d20u, f_800480f0, obj, 0, 0, 0);
    }
    /* characters: position + bones */
    uint32_t ob = 0x18 + noB * 0x18;
    for (uint32_t i = 0; i < ncB; i++) {
        const uint8_t *rb = B + ob, *ra = NULL;
        const uint32_t nbB = rb[0xe];
        ob += 0x10 + nbB * 8;
        const int16_t id = (int16_t)(cutp_r32(rb, 0xc) & 0xFFFF);
        uint32_t oa = 0x18 + noA * 0x18;
        for (uint32_t j = 0; j < ncA; j++) {
            const uint8_t *r = A + oa;
            if ((int16_t)(cutp_r32(r, 0xc) & 0xFFFF) == id) { ra = r; break; }
            oa += 0x10 + r[0xe] * 8u;
        }
        int32_t pos[3];
        for (int k = 0; k < 3; k++) pos[k] = (int32_t)cutp_r32(rb, k * 4);
        if (ra) {
            int64_t dp = 0; int32_t pa[3];
            for (int k = 0; k < 3; k++) { pa[k] = (int32_t)cutp_r32(ra, k * 4); dp += (int64_t)(pos[k] - pa[k]) * (pos[k] - pa[k]); }
            if (dp > (int64_t)2000 * 2000) ra = NULL;
            else for (int k = 0; k < 3; k++) pos[k] = lerp32(pa[k], pos[k], t);
        }
        const uint32_t obj = gcall(0x80075db4u, f_80045028, (uint32_t)(int32_t)id, 0, 0, 0);
        if (!obj || mem_r8(obj + 0x95) != 1) continue;
        const uint32_t skel = mem_r32(obj + 0x148);
        if (!skel) continue;
        mem_w16(obj + 0x24, 0); mem_w16(obj + 0x26, 0); mem_w16(obj + 0x28, 0);
        for (int k = 0; k < 3; k++) mem_w32(obj + 0x18 + k * 4, (uint32_t)pos[k]);
        gcall(0x80075f00u, f_80047fe0, obj, 0, 0, 0);
        const uint32_t nbA = ra ? ra[0xe] : 0;
        for (uint32_t b = 0; b < nbB; b++) {
            const uint8_t *bb = rb + 0x10 + b * 8, *ba = NULL;
            const uint32_t bi = cutp_r32(bb, 0) >> 26;
            for (uint32_t c = 0; c < nbA; c++) if ((cutp_r32(ra + 0x10 + c * 8, 0) >> 26) == bi) { ba = ra + 0x10 + c * 8; break; }
            const uint32_t slot = mem_r8(skel + 0x14 + bi);
            if (slot == 0xff) continue;
            int32_t qb[4], q[4];
            q_unpack(cutp_r32(bb, 0), cutp_r32(bb, 4), qb);
            if (ba) { int32_t qa[4]; q_unpack(cutp_r32(ba, 0), cutp_r32(ba, 4), qa); q_blend(qa, qb, t, q); }
            else memcpy(q, qb, sizeof q);
            const uint32_t at = skel + slot * 40u + 0x38u;
            if (cutsm_lg > 3) rt_logf("cutsm bone id %x obj %08x skel %08x bone %u slot %u at %08x q %d %d %d %d blend %d t %.2f\n",
                                      id, obj, skel, bi, slot, at, q[0], q[1], q[2], q[3], ba != NULL, t);
            for (int k = 0; k < 4; k++) mem_w32(at + k * 4, (uint32_t)q[k]);
        }
        gcall(0x80075fccu, f_8002d11c, obj + 0x18, obj + 0x134, obj + 0x130, obj + 0x7c);
        mem_w32(obj + 0x13c, mem_r32(obj + 0x130));
    }
    cpu.r[29] = sp0; cpu.r[31] = ra0;
    cpu.r[2] = r2; cpu.r[3] = r3; cpu.r[4] = r4; cpu.r[5] = r5; cpu.r[6] = r6; cpu.r[7] = r7;
}
/* The packets are authored at an even rate but arrive unevenly (1.6 - 2.8 vblanks apart in OPEN.BIN: sectors of
   other streams interleave). Fit an even frame clock to the last CUTA arrivals (period P from the window's first and
   last, base = the earliest arrival line) and show the frame position that trails it by the window's lateness spread
   + 1.1 frames, so the packet pair needed is nearly always in already. Blend the two copies around that position. */
static void cut_show(void) {
    if (cutp_n <= 0) return;
    const uint64_t now = cut_now64();
    double P = (double)CPU_HZ * 4 / 75;
    if (ca_n >= 2 && ca_f[ca_n - 1] > ca_f[0]) P = (double)(ca_t[ca_n - 1] - ca_t[0]) / (ca_f[ca_n - 1] - ca_f[0]);
    double base = 1e300, hi = -1e300;
    for (int i = 0; i < ca_n; i++) {
        const double o = (double)ca_t[i] - ca_f[i] * P;
        if (o < base) base = o;
        if (o > hi) hi = o;
    }
    const double lag = (hi - base) / P + 1.1;   /* one frame behind the latest line, plus the spread and 10% */
    const double sp = ((double)now - base) / P - lag;   /* display position in frames */
    int a = 0;
    while (a + 1 < cutp_n && cuth_f[a + 1] <= sp) a++;
    int b = a + 1 < cutp_n ? a + 1 : a;
    double t = 0;
    if (b != a) {
        if (sp <= cuth_f[a]) t = 0;
        else t = (sp - cuth_f[a]) / (cuth_f[b] - cuth_f[a]);
        if (t > 1) t = 1;
        if (cuth_cut[b]) t = 0;
    }
    if (cutsm_lg > 1) rt_logf("cutsm show f%u pos %.2f newest %d pair %d-%d t %.2f lag %.2f\n", present_count, sp,
                              cuth_f[cutp_n - 1], cuth_f[a], cuth_f[b], t, lag);
    cut_apply(cuth[a], cuth[b], t);
}

/* CD callback (stream sector ready): note when a packet became ready, for the blend timing */
int rt_hook_80019d70(void) {
    static int inside;
    if (inside) return 0;
    const uint8_t was = mem_r8(CUT_FLAG);
    inside = 1; f_80019d70(); inside = 0;
    if (!was && mem_r8(CUT_FLAG)) cut_ready_cyc = cpu.cycles;
    return 1;
}
/* a ready packet whose first 8 bytes are 0 is a padding sector, never a real one */
static int cut_padding(void) {
    const uint32_t p = mem_r32(CUT_PKT);
    return p && mem_r32(p) == 0 && mem_r32(p + 4) == 0;
}
int rt_hook_80075ff8(void) {
    static int pad = -1, inside;
    if (inside) return 0;
    if (cutsm_lg < 0) { const char *e = getenv("RUGRATS_CUTSMLOG"); cutsm_lg = e ? atoi(e) : 0; }
    if (pad < 0) { const char *e = getenv("RUGRATS_CUTPAD"); pad = e ? atoi(e) != 0 : 1; }
    cut_last_vbl = hooks_frame(); cut_seen = 1;
    const int sm = cutsm_active();
    if (mem_r16(CUT_FRAME) == 0 || hooks_frame() - cutsm_last_vbl > 30) cutp_n = 0;   /* a new scene */
    cutsm_last_vbl = hooks_frame();
    if (sm && cutp_n > 0) {
        while (mem_r8(CUT_FLAG) && cut_padding()) mem_w8(CUT_FLAG, 0);
        if (!mem_r8(CUT_FLAG)) {   /* no packet yet: an extra pass with blended transforms, no wait */
            /* undo this pass's fade-out step (80076534: s6 += 25 when fewer than 13 frames are left) */
            if ((int32_t)cpu.r[21] - (int16_t)mem_r16(CUT_FRAME) < 13 && !(mem_r8(cpu.r[20] + 3) & 1)) {
                cpu.r[22] -= 25;
                mem_w16(0x800C71ECu, (int32_t)cpu.r[22] < 256 ? cpu.r[22] : 0xff);
            }
            cut_show();
            cpu.r[2] = 0;
            return 1;
        }
    }
    if (pad) {   /* wait for a real packet here (at most 2 s of game time, then the original's own wait) */
        const uint64_t budget = (uint64_t)CPU_HZ * 2;
        for (uint64_t spent = 0; spent < budget;) {
            if (mem_r8(CUT_FLAG)) {
                if (!cut_padding()) break;
                mem_w8(CUT_FLAG, 0);
                continue;
            }
            const uint32_t c0 = cpu.cycles;
            if ((int32_t)(cpu.next_event - cpu.cycles) > 0) cpu.cycles = cpu.next_event;
            else cpu.cycles += 64;
            rt_event();
            spent += (uint32_t)(cpu.cycles - c0);
        }
    }
    static uint8_t tmp[CUTP_MAX];
    const uint32_t pk = mem_r8(CUT_FLAG) ? mem_r32(CUT_PKT) : 0;
    uint32_t pl = 0;
    if (sm && pk && mem_r32(pk) != 0xDDDDDDDDu && (pl = cutp_len(pk)) != 0)
        for (uint32_t i = 0; i < pl; i += 4) { const uint32_t w = mem_r32(pk + i); memcpy(tmp + i, &w, 4); }
    inside = 1; f_80075ff8(); inside = 0;
    if (!sm || !pl || cpu.r[2] != 0) return 1;
    const uint64_t now = cut_now64();
    const uint32_t ago = (uint32_t)(cpu.cycles - cut_ready_cyc);
    const uint64_t arr = ago < CPU_HZ / 4 ? now - ago : now;
    const int32_t f = (int32_t)(cutp_r32(tmp, 0) & 0xFFFF);
    if (cutp_n > 0 && f <= cuth_f[cutp_n - 1]) cutp_n = 0;   /* numbering restarted */
    if (cutp_n == CUTH) {
        memmove(cuth[0], cuth[1], sizeof cuth[0] * (CUTH - 1));
        memmove(cuth_f, cuth_f + 1, sizeof cuth_f[0] * (CUTH - 1)); memmove(cuth_cut, cuth_cut + 1, CUTH - 1);
        cutp_n--;
    }
    memcpy(cuth[cutp_n], tmp, CUTP_MAX);
    cuth_f[cutp_n] = f;
    cuth_cut[cutp_n] = cutp_n == 0 || f - cuth_f[cutp_n - 1] > 4 || cut_is_cut(cuth[cutp_n - 1], cuth[cutp_n]);
    if (++cutp_n == 1) ca_n = 0;
    if (ca_n == CUTA) { memmove(ca_f, ca_f + 1, sizeof ca_f[0] * (CUTA - 1)); memmove(ca_t, ca_t + 1, sizeof ca_t[0] * (CUTA - 1)); ca_n--; }
    ca_f[ca_n] = f; ca_t[ca_n] = arr; ca_n++;
    if (cutsm_lg && ca_n >= 2) rt_logf("cutsm pkt %d ivl %.2f vbl\n", f, (double)(ca_t[ca_n - 1] - ca_t[ca_n - 2]) * 60.0 / CPU_HZ);
    cut_show();
    cpu.r[2] = 0;
    return 1;
}

void opts_state(StateIO *s) {
    st_prefix(s, "studio_opts");
    ST(s, golf_rem); ST(s, lockaim_rem); ST(s, meter_rem); ST(s, cut_last_vbl); ST(s, cut_seen);
    if (st_loading(s)) { cutp_n = 0; ca_n = 0; analog_want_prev = -1; }   /* the blend starts over from the next packet */
}
