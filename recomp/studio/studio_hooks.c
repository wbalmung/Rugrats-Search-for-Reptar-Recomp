/* Rugrats: Studio Tour: the native side of its hooks, and what the shared runtime asks of a game.

   The shared device runtime (recomp/runtime) calls a few functions that Search for Reptar gives in hooks.c, mods.c and
   its level files (hubrooms.c, icecream.c ...). None of those are built for Studio Tour; this file gives the same
   functions with plain behaviour: no level known, no movie flag, no mods, no packet ring, frames counted per vblank.
   As Studio Tour's own hooks are added (tables.py HOOKS), their rt_hook_XXXXXXXX functions go here too. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hw.h"
#include "savestate.h"

void state_safe_point(void);

/* ---- frame clock and level ---------------------------------------------- */
static uint32_t frame_counter;
uint32_t hooks_frame(void) { return frame_counter; }
static uint32_t game_clock;   /* game ticks since start (kart takeoff history) */
static uint32_t tr_ticks, tr_frames;   /* RUGRATS_TRACE=4: game speed and game fps every 2 s */
static void level_vblank(void);
void hooks_vblank(void) {
    frame_counter++;
    level_vblank();
    static int on = -1;
    if (on < 0) on = getenv("RUGRATS_TRACE") && getenv("RUGRATS_TRACE")[0] == '4';
    if (on && frame_counter % 120 == 0) {
        rt_logf("2s @%u: game fps %.1f, game speed %.0f%%\n", frame_counter, tr_frames / 2.0, tr_ticks * 100.0 / 600.0);
        tr_ticks = tr_frames = 0;
    }
}
/* ---- levels (F1 Debug > Level Select, RUGRATS_LSELSEQ) ------------------------------------------------------
   Main loop (in 80017abc): gp+0x10 = the level ("database") running; each pass v0 = 80016c54(gp+0x10) runs it and
   gp+0x10 = v0 (stops when < 0). Inside, the level loop 80017f40 sets gp+0x8ec = -1 and loops while it stays -1 (a
   door / exit / menu choice writes the next level there), tears the level down and returns it (Reptar: 80018c38 and
   gp+0xa98). Level Select writes the wanted level there at the next vblank, during gameplay, while it is -1: the level
   ends as if through its own exit. Seen 2026-12-24: the stage menu leads to 47 Captain Cookies, 48 Lazy Saddles,
   49 Diapies of Thunder, 50 "Exit to Options Menu"; the boot's first level is the studio with the stage menu. */
#define GP 0x800C7138u
#define LVL_NOW (GP + 0x10u)
#define LVL_NEXT (GP + 0x8ecu)
int hooks_level = -1;             /* the game's database running now; -1 = not known */
int hooks_gameplay(void);   /* below: high-fps gameplay frames */
static int level_want = -1;
static uint32_t level_at;         /* frame at which to ask (0 = none) */
void hooks_level_request(int db) {
    level_want = db;
    level_at = frame_counter + 1;
    rt_logf("level: level select asks for db %d (now db %d)\n", db, hooks_level);
}
static void file_slots(void);
static void level_vblank(void) {
    {   /* debug: RUGRATS_RAMDUMP=<vblank>,... writes the first 2 MB of RAM to ram_<vblank>.bin */
        static const char *e; static int init;
        if (!init) { init = 1; e = getenv("RUGRATS_RAMDUMP"); }
        for (const char *p = e; p && *p;) {
            unsigned v; int n;
            if (sscanf(p, "%u%n", &v, &n) != 1) break;
            if (v == frame_counter) {
                char nm[32]; snprintf(nm, sizeof nm, "ram_%u.bin", v);
                FILE *f = fopen(nm, "wb");
                if (f) { for (uint32_t a = 0; a < 0x200000; a += 4) { uint32_t w = mem_r32(0x80000000u + a); fwrite(&w, 4, 1, f); } fclose(f); }
            }
            p += n; if (*p == ',') p++;
        }
    }
    { static int fs = -1; if (fs < 0) fs = getenv("RUGRATS_FILESLOT") != NULL; if (fs) file_slots(); }
    if (mem_r32(LVL_NEXT) == 0xFFFFFFFFu) hooks_level = (int)mem_r32(LVL_NOW);   /* a level runs (also after a state load) */
    {   /* debug: RUGRATS_LSELSEQ=<frame>:<db>,... = Level Select requests at those frames (hooks_frame) */
        static const char *seq; static int init;
        if (!init) { init = 1; seq = getenv("RUGRATS_LSELSEQ"); }
        unsigned f; int db, n;
        if (seq && sscanf(seq, "%u:%d%n", &f, &db, &n) == 2 && frame_counter >= f) {
            hooks_level_request(db);
            seq += n; if (*seq == ',') seq++; else seq = NULL;
        }
    }
    if (!level_at || frame_counter < level_at) return;
    if (mem_r32(LVL_NEXT) != 0xFFFFFFFFu) { level_at = frame_counter + 1; return; }   /* not in the loop yet: wait */
    level_at = 0;
    rt_logf("level: leaving db %d for db %d\n", hooks_level, level_want);
    mem_w32(LVL_NEXT, (uint32_t)level_want);
}
/* movie player entry 800722ec(index, ...) (Reptar 8008b448): a movie is playing. Its frames are MDEC pictures put
   straight into VRAM, which the widescreen squeeze can't reach, so the widest picture is 4:3 then (black bars). */
static int movie_active;
void f_800722ec(void);
int rt_hook_800722ec(void) {
    static int inside;
    if (inside) return 0;
    inside = 1; movie_active = 1;
    {   /* debug: RUGRATS_MOVIE=<n> plays movie n of the list 0x800BD148 ({frames, LBA} x 6; 2 = logo, 3-5 = the
           DEMO01-03 movies) in place of the first one asked for */
        static int once; const char *e = getenv("RUGRATS_MOVIE");
        if (e && !once) { once = 1; cpu.r[4] = (uint32_t)atoi(e); }
    }
    rt_logf("movie: play a0 %08x a1 %08x a2 %08x a3 %08x ra %08x vbl %u\n", cpu.r[4], cpu.r[5], cpu.r[6], cpu.r[7],
            cpu.r[31], hooks_frame());
    f_800722ec();   /* the original */
    rt_logf("movie: ended v0 %08x vbl %u\n", cpu.r[2], hooks_frame());
    inside = 0; movie_active = 0;
    return 1;
}
int hooks_movie_active(void) { return movie_active; }
double hooks_max_aspect(void) { return movie_active && !opt.stretch2d ? 4.0 / 3.0 : 21.0 / 9.0; }
static uint32_t pace_present = 0xFFFFFFF0u, frame_present, step_last_cycles, step_init;
static uint64_t acc_ticks, acc_secs;
void hooks_state(StateIO *s) {
    st_prefix(s, "studio");
    ST(s, frame_counter);
    ST(s, level_want); ST(s, level_at); { void rate_state(StateIO *); rate_state(s); }   /* a Level Select request pending in the state (none from before the load) */
    ST(s, step_last_cycles); ST(s, step_init); ST(s, acc_ticks); ST(s, acc_secs);
    void rcam_state(StateIO *s); rcam_state(s);
    void blink_state(StateIO *s); blink_state(s);
    void timer_state(StateIO *s); timer_state(s);
    void opts_state(StateIO *s); opts_state(s);   /* studio_opts.c */
}

/* ---- high frame rate: frame pacing, game time step, flips (Reptar hooks.c 8001ceb4 / 8001ce48 / 8001d3c4 / 8001d0d8,
   the same code here at other addresses; Studio Tour's frame variables sit 8 bytes further along gp) -----------------
   The game's frame function 8001d64c ends with the pacing call 8001d4bc(last vblank count gp+0x9c, 2, 8) = wait until
   2 vblanks have passed (30 fps), then 8001d450(vblanks) sets the frame's time step:
       gp+0xa4 = vblanks * 5          (ticks of 1/300 s)
       gp+0xa8 = vblanks * 5 * 4096 / 300 (seconds, 4.12)
       gp+0xa2 = ring index 0..31, ring 0x800D1070[idx] = ticks
   High fps (opt.fixed_timestep = "real-time step"): one game frame per presented frame, the step = the virtual time
   that really passed. Only in gameplay: 8001d64c called from 8001dbc8 ("next frame", ra 8001dbe0) called from the level
   loop in 80017f40 (ra 80018d84; the stage-select stage is a level too). Every other caller (cutscene scripts, menus,
   the boot stills) keeps the original 60 Hz pacing, as in Reptar; the streamed scene player 80076118 (ra 8007671c) is
   paced like gameplay while Smooth Cutscenes is on (studio_opts.c).
   The vblank callback 8001d888 is the same two-step pipeline as Reptar's 8001d0d8 (gp+0x8c bit 1 = a finished frame
   waits to be drawn, bit 0 = the drawn buffer waits to be shown): above 60 fps the pacing hook runs it once at the end
   of every game frame and the interrupt's own calls are skipped. */
#define GP_FLIP 0x8cu
#define GP_TICKS 0xa4u
#define GP_SECS 0xa8u
#define GP_RING_IDX 0xa2u
#define TICK_RING 0x800D1070u
#define VBLANK_COUNTER 0x800C3288u   /* libetc's vblank count (v_wait 8009cbdc) */
#define RA_PACING 0x8001d790u        /* in 8001d64c */
#define RA_NEXT_FRAME 0x8001dbe0u    /* 8001d64c called from 8001dbc8 */
#define RA_LEVEL_LOOP 0x80018d84u    /* 8001dbc8 called from the level loop */
#define RA_SCENE 0x8007671cu         /* 8001dbc8 called from the streamed scene player */
int cutsm_active(void);              /* studio_opts.c */

unsigned fp_pace;   /* RUGRATS_FRAMEPROF: game frames (pacing calls) this present (host_win32.c) */
static int cb_inside;

static void chain_log(void);
/* 1 = not a gameplay frame: original pacing. At the pacing call sp = 8001d64c's frame (0x20, ra at +0x18); 8001dbc8's
   frame (0x18, ra at +0x14) above it. */
static int menu_loop(void) {
    static int last = -1;
    const uint32_t sp = cpu.r[29];
    const uint32_t up = mem_r32(sp + 0x20 + 0x14);
    const int m = cpu.r[31] != RA_PACING || mem_r32(sp + 0x18) != RA_NEXT_FRAME ||
                  (up != RA_LEVEL_LOOP && !(up == RA_SCENE && cutsm_active()));
    if (m != last) {
        rt_logf("pacing: %s at vblank %u\n", m ? "menu/cutscene loop, original 60 Hz" : "gameplay, real-time step", hooks_frame());
        last = m;
    }
    return m;
}
static int cb_hifps(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_FRAMECB"); on = e ? atoi(e) != 0 : 1; }   /* 0 = old behaviour */
    return on && opt.fixed_timestep && PRESENT_FPS > 60 && present_count - pace_present <= 1;
}
static void run_frame_cb(void) {
    Cpu save = cpu;
    cpu.sr &= ~0x401u;
    cpu.r[31] = 0;
    cb_inside = 1;
    rt_dispatch(0x8001d888u);
    cb_inside = 0;
    const uint32_t c = cpu.cycles;
    cpu = save;
    cpu.cycles = c;
}
int hooks_gameplay(void) { return present_count - pace_present <= 2; }

/* vblank callback */
int rt_hook_8001d888(void) { return !cb_inside && cb_hifps(); }

/* "flip done?" poll: above 60 fps the flip happens now, not at the next vblank */
int rt_hook_8001dba4(void) {
    if (!opt.fixed_timestep || PRESENT_FPS <= 60 || present_count - pace_present > 1) return 0;
    if (mem_r8(cpu.r[28] + GP_FLIP) & 2) run_frame_cb();
    return 0;
}

int rt_hook_8001d4bc(void) {
    fp_pace++;
    state_safe_point();   /* quick save / load requests: start of a frame (savestate.c walks any chain) */
    chain_log();
    if (!opt.fixed_timestep) return 0;
    if (menu_loop() && !getenv("RUGRATS_MENU_FAST")) return 0;
    pace_present = present_count;
    if (cb_hifps() && (mem_r8(cpu.r[28] + GP_FLIP) & 3)) run_frame_cb();
    int guard = 0;   /* wait for the next presented frame (fast-forward idle virtual time) */
    while (present_count == frame_present && guard++ < 100000) {
        if ((int32_t)(cpu.next_event - cpu.cycles) > 0) cpu.cycles = cpu.next_event;
        rt_event();
    }
    frame_present = present_count;
    cpu.r[2] = 1;   /* passed on to 8001d450, replaced below */
    return 1;
}

/* time step: in high-fps gameplay the virtual time since the last step (clamped to 8 vblanks like the original) */
/* ---- turn rate table 0x800B71D0 (2026-12-24, kart races) ---------------------------------------------------------
   The game's per-frame rate = table[ticks] (u16 every 4 bytes, ticks capped at 40) ~ ticks * 10/3 rounded down: 10
   ticks (the PS1's 30 fps) = 33, but 2 = 6 and 3 = 10, so at 120 fps (2 or 3 ticks a frame) every use of it got
   3.2 per tick instead of 3.3 (kart turning 5% slower at 120, 9% at 144: the later per-frame divisions lose more on
   the smaller steps). It is read at 7 places (load hooks in tables.py: karts 80084cac / 800850f4 / 800859b0, on foot
   800529d4, 8006b968, 8006bd34, 80094984) into obj+0x2f6, then turns the kart (80088790: heading += f(stick, rate)),
   ramps its steering (+0x2ec) and more. High fps: the rate carries its remainder from frame to frame, so every 10
   ticks give the PS1's 33 (rate_now for this game frame; all objects see the same ticks). RUGRATS_RATEFIX=0 = off. */
static int rate_now = -1;      /* the rate for this frame, -1 = use the table (30 fps path) */
static uint32_t rate_carry;    /* remainder, in 1/10 units */
static uint32_t rate_ticks;   /* this frame's ticks: a read under other ticks (the probe's 10) keeps the table value */
static void rate_step(uint32_t ticks) {
    rate_ticks = ticks;
    rate_carry += ticks * 33;
    rate_now = (int)(rate_carry / 10);
    rate_carry %= 10;
}
static uint32_t rate_load(uint32_t v, uint32_t site) {
    static int on = -1;
    static uint32_t seen[8]; static int nseen;
    if (on < 0) { const char *e = getenv("RUGRATS_RATEFIX"); on = e ? atoi(e) != 0 : 1; }
    {   int k = 0; while (k < nseen && seen[k] != site) k++;
        if (k == nseen && nseen < 8) { seen[nseen++] = site; rt_logf("ratefix: table read at %08x first in db %d (table %u, ours %d)\n", site, hooks_level, v, rate_now); } }
    if (!on || rate_now < 0 || mem_r32(0x800C71DCu) != rate_ticks) return v;
    return (uint32_t)rate_now;
}
void rate_state(StateIO *s) { ST(s, rate_now); ST(s, rate_carry); ST(s, rate_ticks); }
/* Kart steering 80088790 (called from the kart update 80084cac): heading obj+0x2c changes by
   (|obj+0x2e4| >> 10) * rate / 45 (steady turns) or ramp obj+0x2ec * rate / 768, rounded toward zero every frame:
   at 2-3 ticks a frame the dropped fraction is a bigger share (60 * 10 / 45 = 13.3 -> 13). High fps: the remainder of
   whichever division gave this frame's step is carried per kart and adds 1 when it fills; the 30 fps path and frames
   whose step matches neither (other branches) are left as they are. RUGRATS_RATEFIX=0 = off (with the table carry). */
void f_80088790(void);
int rt_hook_80088790(void) {
    static int inside, on = -1;
    static struct { uint32_t obj; int32_t carry; int dir; } kc[8];
    if (on < 0) { const char *e = getenv("RUGRATS_RATEFIX"); on = e ? atoi(e) != 0 : 1; }
    if (inside || !on || rate_now < 0) return 0;
    const uint32_t o = cpu.r[4];
    const int16_t h0 = (int16_t)mem_r16(o + 0x2c);
    inside = 1; f_80088790(); inside = 0;
    const int d = (int16_t)((int16_t)mem_r16(o + 0x2c) - h0), ad = d < 0 ? -d : d;
    int k = 0; while (k < 8 && kc[k].obj && kc[k].obj != o) k++;
    if (k == 8) { k = 0; kc[0].obj = 0; }
    if (!kc[k].obj) { kc[k].obj = o; kc[k].carry = 0; kc[k].dir = 0; }
    const int dir = d > 0 ? 1 : d < 0 ? -1 : 0;
    if (!dir || dir != kc[k].dir) kc[k].carry = 0;   /* new turn: start from nothing */
    kc[k].dir = dir;
    if (!dir) return 1;
    const int32_t rate = (int16_t)mem_r16(o + 0x2f6);
    int32_t s = (int32_t)mem_r32(o + 0x2e4); if (s < 0) s = -s;
    const int32_t nb = (s >> 10) * rate, na = (int16_t)mem_r16(o + 0x2ec) * rate;
    int32_t rem, den;
    if (nb / 45 == ad) { rem = nb % 45; den = 45; }
    else if ((na < 0 ? -na : na) / 768 == ad) { rem = (na < 0 ? -na : na) % 768; den = 768; }
    else return 1;
    kc[k].carry += rem * (768 / den);   /* in 1/768 units */
    if (kc[k].carry >= 768) { kc[k].carry -= 768; mem_w16(o + 0x2c, (uint16_t)((int16_t)mem_r16(o + 0x2c) + dir)); }
    return 1;
}

/* Kart wall slide finish (off by default; RUGRATS_SLIDEFIX=1 = on: mixed results: some races bounce less, some more). A kart that touches a wall at a glancing angle slides along
   it: the probe 8005d74c finds the wall (+0x2e0 0x200), 80054900 probes along it (8005e394) and moves on. Head on, or
   when that probe is blocked too, 80084cac bounces it (8008ad74, speed x -0.6). Found 2026-12-24 in race db 19 (state
   kart_race_db19_wall, Cross held into the first wall): sliding there the kart meets a small step in the wall (z
   23298). At 30 fps the 85-unit slide moves pass it within one frame (z 23329 -> 23244) and it slides on; with the
   finer moves of 60 / 120 / 144 fps it stands on the step, reads it as head on, and bounces back and stops (the
   kart update reads the flag at the start of the next frame: 80054900 runs after it). Here,
   below 10 ticks, a kart that slid within the last PS1 frame and now would bounce goes on along its slide for one PS1
   frame (10 ticks of its last slide speed) instead, where the PS1 kart would be. Again within the same PS1 frame
   only after a slide that worked in between, so a real wall (the slide probe blocked too) still bounces it. */
#define NSL 8
static struct { uint32_t obj, slid, hop; int seen; double vx, vz; } sl[NSL];
static int sl_on = -1, sl_log;
static int sl_slot(uint32_t o) {
    int f = -1;
    for (int i = 0; i < NSL; i++) { if (sl[i].obj == o) return i; if (f < 0 && !sl[i].obj) f = i; }
    if (f < 0) f = (int)(o / 0x3d8u % NSL);
    memset(&sl[f], 0, sizeof sl[f]); sl[f].obj = o; sl[f].hop = game_clock - 100;
    return f;
}
void f_8005e394(void);
int rt_hook_8005e394(void) {
    static int inside;
    if (inside) return 0;
    const uint32_t ra = cpu.r[31], o = cpu.r[4];
    inside = 1; f_8005e394(); inside = 0;
    if (ra == 0x800553d8u && (cpu.r[2] & 0xff)) { const int i = sl_slot(o); sl[i].slid = game_clock; sl[i].seen = 1; }
    return 1;
}
uint32_t rt_load_80084ed0(uint32_t v) {
    if (sl_on < 0) { const char *e = getenv("RUGRATS_SLIDEFIX"); sl_on = e && atoi(e) != 0; sl_log = getenv("RUGRATS_KARTS") != NULL; }
    if (!sl_on) return v;
    const uint32_t o = cpu.r[17], t = mem_r32(0x800C71DCu);
    const int i = sl_slot(o);
    const int recent = sl[i].seen && game_clock - sl[i].slid <= 10;   /* it slid within the last PS1 frame */
    if (!(v & 0x200)) {
        if (recent && t > 0) {   /* its move along the wall (80054900 runs after this), per tick */
            const double k = t >= 10 ? 1.0 : t / 10.0;   /* averaged over about a PS1 frame: short moves round coarsely */
            sl[i].vx += ((int32_t)mem_r32(o + 0x290) / (double)t - sl[i].vx) * k;
            sl[i].vz += ((int32_t)mem_r32(o + 0x298) / (double)t - sl[i].vz) * k;
        }
        return v;
    }
    if (t >= 10 || !recent || (game_clock - sl[i].hop < 10 && (int32_t)(sl[i].slid - sl[i].hop) <= 0) ||
        (int16_t)mem_r16(o + 0x35e) > 0 || (sl[i].vx == 0 && sl[i].vz == 0)) return v;
    const int32_t dx = (int32_t)lround(sl[i].vx * 10), dz = (int32_t)lround(sl[i].vz * 10);
    mem_w32(o + 0x18, mem_r32(o + 0x18) + (uint32_t)dx);
    mem_w32(o + 0x20, mem_r32(o + 0x20) + (uint32_t)dz);
    mem_w32(o + 0x290, mem_r32(o + 0x290) + (uint32_t)dx);
    mem_w32(o + 0x298, mem_r32(o + 0x298) + (uint32_t)dz);
    v &= ~0x200u; mem_w32(o + 0x2e0, v);
    sl[i].hop = game_clock;
    if (sl_log) rt_logf("slide finish: kart %08x T %u ticks %u moved %d %d\n", o, game_clock, t, dx, dz);
    return v;
}

uint32_t rt_load_80084ce4(uint32_t v) { return rate_load(v, 0x80084ce4u); }
uint32_t rt_load_8008512c(uint32_t v) { return rate_load(v, 0x8008512cu); }
uint32_t rt_load_800859ec(uint32_t v) { return rate_load(v, 0x800859ecu); }
uint32_t rt_load_80052a5c(uint32_t v) { return rate_load(v, 0x80052a5cu); }
uint32_t rt_load_8006ba2c(uint32_t v) { return rate_load(v, 0x8006ba2cu); }
uint32_t rt_load_8006bd7c(uint32_t v) { return rate_load(v, 0x8006bd7cu); }
uint32_t rt_load_800949f0(uint32_t v) { return rate_load(v, 0x800949f0u); }

/* debug: RUGRATS_KARTS=1 logs the 4 race karts once per game frame (0x800E7420 + k * 0x3d8, k 0 = the player):
   game tick total, then x z heading of each, then the player's speed (+0x178 per tick, +0x300) and flags +0x2e0 */
/* Kart and boat races in PS1 steps (RUGRATS_KARTSTEP=0 = off). The kart update 80083aa8 (obj+0x40, all four karts;
   it runs the kart's own collision obj+0x270 too) and the boats' 80091b50 (db 36) / 80091fd4 (db 37) (the player update 8004f930 + a boat part; boat turns were ~2x fast at 60+ fps, it stopped 36 units further into a bank) are the PS1's at 10 ticks a frame. At high fps the finer moves meet wall
   details the PS1 steps over (race 19's first wall: a step the 30 fps kart passes in one move, bounced off at 60+;
   slide finish above). Here, below 10 ticks a frame, the karts' clock collects the frame's ticks and every kart runs
   its update once per 10 ticks with ticks = 10, as on the PS1 (the player's, from the object loop; the computer
   karts run off timers that already gather ticks). Between steps each kart is drawn eased from its last
   step to its newest (position, yaw, pitch: up to one PS1 frame behind); its own state goes back before the next
   step. A kart moved by anything else (start, respawn, a state load) keeps that as its state. */
#define NKS 8
#define KSF 7   /* fields: pos x y z, yaw, pitch; with aim (the shooting stages) also the crosshair +0x1e4 / +0x1e8 */
static struct { uint32_t obj, ret; int have, ran; int32_t prev[KSF], cur[KSF], shown[KSF]; } ks[NKS];
static int ks_on = -1, ks_n;          /* steps this frame */
static uint32_t ks_frame = ~0u, ks_acc;
static const uint16_t ks_off[KSF] = { 0x18, 0x1c, 0x20, 0x24, 0x26, 0x1e4, 0x1e8 };
static int ks_nf = 5;   /* fields of the update being stepped */
static void ks_read(uint32_t o, int32_t v[KSF]) {
    for (int k = 0; k < ks_nf; k++) v[k] = k == 3 || k == 4 ? (int16_t)mem_r16(o + ks_off[k]) : (int32_t)mem_r32(o + ks_off[k]);
}
static void ks_write(uint32_t o, const int32_t v[KSF]) {
    for (int k = 0; k < ks_nf; k++) { if (k == 3 || k == 4) mem_w16(o + ks_off[k], (uint32_t)v[k]); else mem_w32(o + ks_off[k], (uint32_t)v[k]); }
}
static int ks_slot(uint32_t o) {
    int f = -1;
    for (int i = 0; i < NKS; i++) { if (ks[i].obj == o) return i; if (f < 0 && !ks[i].obj) f = i; }
    if (f < 0) f = (int)(o / 0x3d8u % NKS);
    memset(&ks[f], 0, sizeof ks[f]); ks[f].obj = o;
    return f;
}
static int ks_stepping;   /* inside a kart step: the other kart fixes see ticks = 10 and stay out */
/* Buttons in kart steps. The pad decoder 8001af5c keeps each button as a history word (0x800D0748 + 0x54 x player,
   words 1..16: shifted left once a game frame, bit 0 = down now), so "just pressed" (low bits 01) lasts one frame:
   at high fps only the frame of the press, which a kart step on a later frame would miss. During a step the words
   show a history shifted once a step, as on the PS1, with a press since the last step counting as down. */
#define KS_PAD 0x800D0748u
extern uint32_t cam_player;
static uint32_t ks_hist[2][16], ks_down[2][16], ks_padframe = ~0u, ks_stepid, ks_padstep = ~0u;
static int ks_padok;
static uint32_t ks_padw(int p, int b) { return KS_PAD + 0x54u * (uint32_t)p + 4u * (uint32_t)(b + 1); }
static void ks_pad_frame(void) {   /* once a frame: note what is down */
    if (ks_padframe == game_clock) return;
    ks_padframe = game_clock;
    for (int p = 0; p < 2; p++) for (int b = 0; b < 16; b++) {
        const uint32_t w = mem_r32(ks_padw(p, b));
        if (!ks_padok) { ks_hist[p][b] = w; ks_down[p][b] = 0; }
        ks_down[p][b] |= w & 1;
    }
    ks_padok = 1;
}
static uint32_t ks_padsave[2][16];
static void ks_pad_step_begin(uint32_t id) {   /* id: the step's number (two players: both karts share a step) */
    const int adv = id != ks_padstep;
    ks_padstep = id;
    for (int p = 0; p < 2; p++) for (int b = 0; b < 16; b++) {
        const uint32_t a = ks_padw(p, b), w = mem_r32(a);
        ks_padsave[p][b] = w;
        if (adv) { ks_hist[p][b] = (ks_hist[p][b] << 1) | ks_down[p][b] | (w & 1); ks_down[p][b] = 0; }
        mem_w32(a, ks_hist[p][b]);
    }
}
static void ks_pad_step_end(void) {
    for (int p = 0; p < 2; p++) for (int b = 0; b < 16; b++) mem_w32(ks_padw(p, b), ks_padsave[p][b]);
}
void f_80083aa8(void);
void f_80091b50(void);
void f_80091fd4(void);
void f_800936b8(void);
#define KS_TICKS 0x800C71DCu   /* gp+0xa4 */
static int ks_hook(void (*fn)(void), int nf) {
    if (ks_stepping) return 0;
    ks_nf = nf;
    if (ks_on < 0) { const char *e = getenv("RUGRATS_KARTSTEP"); ks_on = !(e && *e == '0'); }
    const uint32_t t = mem_r32(KS_TICKS), o = cpu.r[4];
    if (!ks_on || t >= 10 || cpu.r[31] != 0x80018808u) {
        /* the PS1's own rate (or slower): as it is. Only the object loop 80017f40 (ra 80018808) is stepped here: the
           computer karts come from 8006b790 (ra 8006b80c) off the timer list, which already gathers ticks per call */
        for (int i = 0; i < NKS; i++) if (ks[i].obj == o) ks[i].have = ks[i].ran = 0;
        if (o == cam_player) ks_padok = 0;
        return 0;
    }
    if (ks_frame != game_clock) { ks_frame = game_clock; ks_acc += t; ks_n = (int)(ks_acc / 10); ks_acc %= 10; ks_stepid += (uint32_t)ks_n; }
    ks_pad_frame();
    const int i = ks_slot(o);
    if (!ks[i].ran && ks_n == 0) {   /* before its first step: run with no time passing (as the game's first frame after
                                        a load), for the update's v0, which the loop keeps (no moves at a fine rate) */
        const uint32_t ra0 = cpu.r[31], sp0 = cpu.r[29];
        mem_w32(KS_TICKS, 0);
        ks_stepping = 1; fn(); ks_stepping = 0;
        mem_w32(KS_TICKS, t);
        cpu.r[31] = ra0; cpu.r[29] = sp0;
        ks[i].ret = cpu.r[2]; ks[i].ran = 1;
        return 1;
    }
    int32_t now[KSF] = {0}; ks_read(o, now);
    int jump = !ks[i].have;
    for (int k = 0; k < 3 && !jump; k++) jump = abs(now[k] - ks[i].shown[k]) > 2000;
    if (jump) {   /* new, or put somewhere else (start, respawn, a state load) */
        memcpy(ks[i].prev, now, sizeof now); memcpy(ks[i].cur, now, sizeof now); ks[i].have = 1;
    } else {      /* nudged by something else since it was drawn (ground, other karts): that goes to its state too */
        for (int k = 0; k < nf; k++) {
            int32_t d = now[k] - ks[i].shown[k];
            if (k == 3 || k == 4) d = ((d + 2048) & 4095) - 2048;
            ks[i].prev[k] += d; ks[i].cur[k] += d;
        }
    }
    ks_write(o, ks[i].cur);
    const uint32_t ra = cpu.r[31], sp = cpu.r[29];
    for (int n = 0; n < ks_n; n++) {
        memcpy(ks[i].prev, ks[i].cur, sizeof now);
        mem_w32(KS_TICKS, 10);
        cpu.r[4] = o; cpu.r[31] = ra; cpu.r[29] = sp;
        ks_pad_step_begin(ks_stepid - (uint32_t)ks_n + (uint32_t)n);
        ks_stepping = 1; fn(); ks_stepping = 0;
        ks_pad_step_end();
        mem_w32(KS_TICKS, t);
        ks_read(o, ks[i].cur);
        ks[i].ret = cpu.r[2]; ks[i].ran = 1;
    }
    cpu.r[31] = ra; cpu.r[29] = sp; cpu.r[2] = ks[i].ret;   /* v0: the loop hands it to the camera (gp+0x8ec, 8002b3b0) */
    /* drawn: eased from the last step to the newest by the ticks gathered since */
    const double a = ks_acc / 10.0;
    int32_t v[KSF] = {0};
    for (int k = 0; k < nf; k++) if (k != 3 && k != 4) v[k] = ks[i].prev[k] + (int32_t)lround((ks[i].cur[k] - ks[i].prev[k]) * a);
    for (int k = 3; k < 5; k++) {
        const int32_t d = (((ks[i].cur[k] - ks[i].prev[k]) + 2048) & 4095) - 2048;
        v[k] = (int16_t)(ks[i].prev[k] + (int32_t)lround(d * a));
        if (abs(ks[i].cur[k] - ks[i].prev[k]) > 4096) v[k] = ks[i].cur[k];   /* not an angle in 0..4095 */
    }
    ks_write(o, v); memcpy(ks[i].shown, v, sizeof v);
    return 1;
}
int rt_hook_80083aa8(void) { return ks_hook(f_80083aa8, 5); }   /* kart */
int rt_hook_80091b50(void) { return ks_hook(f_80091b50, 5); }   /* boat, race db 36 */
int rt_hook_80091fd4(void) { return ks_hook(f_80091fd4, 5); }   /* boat, race db 37 */
/* shooter, stages 38 / 40 / 41 / 53: the crosshair (80094c38: speed +0x16c gains 24 x stick a call, not a tick, the
   step is held to 5..32 a call) swept to the edge in 150 ticks at 30 fps, 110 at 60, 70 at 120 */
int rt_hook_800936b8(void) { return ks_hook(f_800936b8, 7); }
/* Body list in PS1 steps (RUGRATS_BODYSTEP=0 = off). 8008d804(ticks) (level loop, after the timer list) moves every
   body on the list gp+0x808 by 8008d374(body, ticks): the position steps are scaled by the ticks, but the ground /
   wall tests and the slowing down are once a call. The golf ball is one (body +0x2c = where its position goes, the
   ball object 80107a64 +0x18; the ball's own 8007d380 off the timer list only checks / steers it): the same shot
   (meter 94) rolled 5712 units into the cup at 30 fps, 6169 at 60, 24640 past it at 120. Now the list runs in steps
   of 10 ticks and each body's position is drawn eased between the last two; the true one is put back before the
   timer list (the ball's checks) and before the next steps, and a body moved by anything else meanwhile starts
   from there. */
#define NBS 16
static struct { uint32_t body, out; int have; uint32_t pass; int32_t prev[3], cur[3], shown[3]; } bs[NBS];
static int bs_on = -1, bs_acc, bs_stepping;
static uint32_t bs_frame = ~0u, bs_pass;
static void bs_rd(uint32_t a, int32_t v[3]) { for (int k = 0; k < 3; k++) v[k] = (int32_t)mem_r32(a + 4u * k); }
static void bs_wr(uint32_t a, const int32_t v[3]) { for (int k = 0; k < 3; k++) mem_w32(a + 4u * k, (uint32_t)v[k]); }
static void bs_restore(void) {   /* true positions back (where still ours) */
    for (int i = 0; i < NBS; i++) if (bs[i].have) {
        int32_t now[3]; bs_rd(bs[i].out, now);
        if (memcmp(now, bs[i].shown, sizeof now)) { memcpy(bs[i].prev, now, sizeof now); memcpy(bs[i].cur, now, sizeof now); }
        else bs_wr(bs[i].out, bs[i].cur);
        memcpy(bs[i].shown, bs[i].cur, sizeof now);
    }
}
static void bs_ease(void) {
    const double a = bs_acc / 10.0;
    for (int i = 0; i < NBS; i++) if (bs[i].have) {
        int32_t v[3];
        for (int k = 0; k < 3; k++) v[k] = bs[i].prev[k] + (int32_t)lround((bs[i].cur[k] - bs[i].prev[k]) * a);
        bs_wr(bs[i].out, v); memcpy(bs[i].shown, v, sizeof v);
    }
}
void f_8008d374(void);
int rt_hook_8008d374(void) {   /* one body, one step: note where it was and where it went */
    if (!bs_stepping) return 0;
    static int inside;
    if (inside) return 0;
    const uint32_t body = cpu.r[4], out = mem_r32(body + 0x2c);
    if (out < 0x80000000u || out >= 0x80200000u) return 0;
    int i = -1, f = -1;
    for (int k = 0; k < NBS; k++) { if (bs[k].have && bs[k].body == body) { i = k; break; } if (f < 0 && !bs[k].have) f = k; }
    if (i >= 0 && bs[i].out != out) bs[i].have = 0;
    if (i < 0 || !bs[i].have) { if (i < 0) i = f; if (i < 0) return 0; memset(&bs[i], 0, sizeof bs[i]); bs[i].body = body; bs[i].out = out; }
    int32_t before[3]; bs_rd(out, before);
    if (!bs[i].have || bs[i].pass != bs_pass) memcpy(bs[i].prev, before, sizeof before);   /* first step of this pass */
    const uint32_t ra = cpu.r[31], sp = cpu.r[29];
    inside = 1; f_8008d374(); inside = 0;
    cpu.r[31] = ra; cpu.r[29] = sp;
    bs_rd(out, bs[i].cur); memcpy(bs[i].shown, bs[i].cur, sizeof before);
    bs[i].have = 1; bs[i].pass = bs_pass;
    return 1;
}
void f_8008d804(void);
int rt_hook_8008d804(void) {
    if (bs_stepping) return 0;
    if (bs_on < 0) { const char *e = getenv("RUGRATS_BODYSTEP"); bs_on = !(e && *e == '0'); }
    const uint32_t t = cpu.r[4];
    if (!bs_on || !opt.fixed_timestep || t >= 10 || !hooks_gameplay()) {
        if (bs_frame != ~0u) { bs_restore(); memset(bs, 0, sizeof bs); bs_acc = 0; bs_frame = ~0u; }
        return 0;
    }
    if (bs_frame == game_clock) return 1;
    bs_frame = game_clock;
    bs_restore();
    bs_acc += (int)t;
    const uint32_t ra = cpu.r[31], sp = cpu.r[29];
    if (bs_acc >= 10) {
        bs_pass++;
        for (int i = 0; i < NBS; i++) if (bs[i].have) memcpy(bs[i].prev, bs[i].cur, sizeof bs[i].cur);
        while (bs_acc >= 10) {
            bs_acc -= 10;
            mem_w32(KS_TICKS, 10);
            cpu.r[4] = 10; cpu.r[31] = ra; cpu.r[29] = sp;
            bs_stepping = 1; f_8008d804(); bs_stepping = 0;
            mem_w32(KS_TICKS, t);
        }
        for (int i = 0; i < NBS; i++) if (bs[i].have && bs[i].pass != bs_pass) bs[i].have = 0;   /* off the list */
    }
    cpu.r[31] = ra; cpu.r[29] = sp;
    bs_ease();
    return 1;
}
void hooks_body_restore(void) { if (bs_frame != ~0u) bs_restore(); }   /* before the timer list */

/* the karts' own state while they are drawn eased (for logs comparing paths) */
static int ks_true(uint32_t o, int32_t *x, int32_t *z) {
    for (int i = 0; i < NKS; i++) if (ks[i].obj == o && ks[i].have) { *x = ks[i].cur[0]; *z = ks[i].cur[2]; return 1; }
    return 0;
}

static void karts_log(uint32_t ticks) {
    static int lg = -1; static uint32_t ttot;
    if (lg < 0) lg = getenv("RUGRATS_KARTS") != NULL;
    if (!lg) return;
    ttot += ticks;
    char b[256]; int k = 0;
    for (int i = 0; i < 4; i++) { const uint32_t o = 0x800E7420u + (uint32_t)i * 0x3d8;
        int32_t x = (int32_t)mem_r32(o + 0x18), z = (int32_t)mem_r32(o + 0x20); ks_true(o, &x, &z);   /* not the eased draw */
        k += snprintf(b + k, sizeof b - k, " %d %d %d", (int)x, (int)z, (int16_t)mem_r16(o + 0x2c)); }
    rt_logf("karts T %u%s v %d s %d f %x\n", ttot, b, (int)mem_r32(0x800E7420u + 0x178), (int)mem_r32(0x800E7420u + 0x300),
            mem_r32(0x800E7420u + 0x2e0));
}

int rt_hook_8001d450(void) {
    tr_frames++;
    if (!opt.fixed_timestep || present_count - pace_present > 1) {
        step_init = 0; rate_now = -1; tr_ticks += cpu.r[4] * 5; game_clock += cpu.r[4] * 5;
        karts_log(cpu.r[4] * 5);
        return 0;
    }
    if (!step_init) { step_init = 1; step_last_cycles = cpu.cycles - CYCLES_PER_FRAME; }
    uint32_t elapsed = cpu.cycles - step_last_cycles;
    step_last_cycles = cpu.cycles;
    if (elapsed > CYCLES_PER_FRAME * 8) elapsed = CYCLES_PER_FRAME * 8;
    const uint64_t frame60 = CYCLES_PER_FRAME;
    acc_ticks += (uint64_t)elapsed * 5;
    acc_secs += (uint64_t)elapsed * 4096;
    uint32_t ticks = (uint32_t)(acc_ticks / frame60);
    acc_ticks -= (uint64_t)ticks * frame60;
    uint32_t secs = (uint32_t)(acc_secs / (frame60 * 60));
    acc_secs -= (uint64_t)secs * frame60 * 60;
    {   /* debug: RUGRATS_TICKS=<n> forces n ticks per game frame (10 = the PS1's 30 fps steps) */
        static int force = -1;
        if (force < 0) { const char *e = getenv("RUGRATS_TICKS"); force = e ? atoi(e) : 0; }
        if (force > 0) { ticks = (uint32_t)force; secs = (uint32_t)force * 4096 / 300; }
    }
    tr_ticks += ticks; game_clock += ticks;
    rate_step(ticks);
    karts_log(ticks);
    const uint32_t gp = cpu.r[28];
    uint32_t idx = (mem_r16(gp + GP_RING_IDX) + 1) & 0xFFFF;
    if ((int16_t)idx >= 32) idx = 0;
    mem_w32(gp + GP_TICKS, ticks);
    mem_w32(gp + GP_SECS, secs);
    mem_w16(gp + GP_RING_IDX, idx);
    mem_w32(TICK_RING + idx * 4, ticks);
    return 1;
}

/* libetc v_wait(target, timeout): our fast virtual CPU ran its give-up count out before the vblank came (Reptar
   8009b0c0, see hooks.c): advance virtual time to the vblank instead, ~40 PS1 cycles per loop pass. Not in high-fps
   gameplay, where the pacing hook owns the timing. RUGRATS_VWAIT=0 = off. */
int rt_hook_8009cbdc(void) {
    static int env = -1;
    if (env < 0) { const char *e = getenv("RUGRATS_VWAIT"); env = e ? atoi(e) != 0 : 1; }
    if (!env || present_count - pace_present <= 2) return 0;
    const int32_t target = (int32_t)cpu.r[4];
    const uint32_t passes = cpu.r[5] << 15;
    if (!passes) return 0;
    const uint64_t budget = (uint64_t)passes * 40 * clk_mul;
    uint64_t spent = 0;
    while ((int32_t)mem_r32(VBLANK_COUNTER) < target && spent < budget) {
        const uint32_t c0 = cpu.cycles;
        if ((int32_t)(cpu.next_event - cpu.cycles) > 0) cpu.cycles = cpu.next_event;
        else cpu.cycles += 64;
        rt_event();
        spent += (uint32_t)(cpu.cycles - c0);
    }
    return (int32_t)mem_r32(VBLANK_COUNTER) >= target;
}

/* debug: RUGRATS_CHAINLOG=<every N calls> logs the guest call chain at the pacing call (savestate.c walks it) */
static void chain_log(void) {
    static int every = -1; static unsigned n;
    if (every < 0) { const char *e = getenv("RUGRATS_CHAINLOG"); every = e ? atoi(e) : 0; }
    if (every <= 0 || n++ % (unsigned)every) return;
    uint32_t r[24];
    int state_chain(uint32_t *out, int max);
    const int k = state_chain(r, 24);
    char b[400]; int m = snprintf(b, sizeof b, "chain (%d):", k);
    for (int i = 0; i < (k < 0 ? -k : k) && m < (int)sizeof b - 10; i++) m += snprintf(b + m, sizeof b - m, " %08x", r[i]);
    rt_logf("%s\n", b);
}

/* ---- timer list 80066550 (Reptar 80072bf0, exact match; hooks.c timer_pass) ------------------------------------------
   Head gp+0x3ec; node +0 next, +8 period, +12 countdown (4.12 s), +16 object; a fire calls obj+0x40(obj) and a
   negative result unlinks (80066454) and frees (80066420) the node. Countdowns run on the frame's seconds gp+0xa8, so
   the callbacks run every 1/30 s of game time at any frame rate. Callbacks that move things by the frame's ticks
   (gp+0xa4) then moved by only one frame's worth per 1/30 s: 1/4 speed at 120 fps (Reptar's "third pattern"). In
   high-fps gameplay a native copy of the pass gives each callback the ticks / seconds accumulated since that timer last
   fired. At 30 fps (one fire per frame) it is the same as the game's. RUGRATS_TIMERSTEP=0 = off, RUGRATS_TIMERLOG=1. */
#define TM_MAX 256
static uint32_t tm_node[TM_MAX], tm_ticks[TM_MAX], tm_secs[TM_MAX], tm_n;
/* Text from timer callbacks (2026-12-24, the backstage doors' "Dressing Room / Press Triangle to exit", 800494a4):
   8002ff2c copies a text entry into this frame's list (count gp+0x168 of 0x45, entries 0x800E2C10 x 16 bytes, string at
   +0xc; bytes used gp+0x16c of 2048, strings 0x800E2410) and drawing empties the list (80030658). A callback fires on
   every PS1 frame, but only on every 4th at 120 fps, so its text flashed 30 times a second. What a timer's last call
   queued is kept here and put in the list again on the frames until it fires next; a removed timer's text goes with it.
   Not in save states (the text is back within 1/30 s of a load). RUGRATS_TIMERTEXT=0 = off. */
#define TXT_N 0x168u
#define TXT_USED 0x16cu
#define TXT_LIST 0x800E2C10u
#define TXT_BUF 0x800E2410u
#define TXT_MAX 0x45u
#define TXT_BYTES 2048u
#define TT_MAX 32
static struct { uint32_t node, obj, w[3], len, seen; char str[256]; } tt[TT_MAX];
static int tt_n;
static void tt_drop(uint32_t node) {
    int k = 0;
    for (int i = 0; i < tt_n; i++) if (tt[i].node != node) { if (k != i) tt[k] = tt[i]; k++; }
    tt_n = k;
}
static void tt_keep(uint32_t node, uint32_t obj, uint32_t from) {   /* list entries from..count are this call's */
    const uint32_t n = mem_r32(cpu.r[28] + TXT_N);
    for (uint32_t i = from; i < n && i < TXT_MAX && tt_n < TT_MAX; i++) {
        const uint32_t e = TXT_LIST + i * 16, str = mem_r32(e + 12);
        uint32_t len = 0;
        while (len < sizeof tt[0].str && (tt[tt_n].str[len] = (char)mem_r8(str + len))) len++;
        if (len == sizeof tt[0].str) continue;   /* longer than any prompt: not kept */
        tt[tt_n].node = node; tt[tt_n].obj = obj; tt[tt_n].len = len + 1; tt[tt_n].seen = 1;
        for (uint32_t a = 0; a < 3; a++) tt[tt_n].w[a] = mem_r32(e + a * 4);
        tt_n++;
    }
}
static void tt_again(uint32_t node, uint32_t obj) {
    const uint32_t gp = cpu.r[28];
    for (int i = 0; i < tt_n; i++) {
        if (tt[i].node != node || tt[i].obj != obj) continue;
        tt[i].seen = 1;
        const uint32_t n = mem_r32(gp + TXT_N), used = mem_r32(gp + TXT_USED);
        if (n >= TXT_MAX || used + tt[i].len >= TXT_BYTES) return;   /* 8002ff2c's own limits */
        const uint32_t e = TXT_LIST + n * 16;
        for (uint32_t c = 0; c < tt[i].len; c++) mem_w8(TXT_BUF + used + c, (uint8_t)tt[i].str[c]);
        for (uint32_t a = 0; a < 3; a++) mem_w32(e + a * 4, tt[i].w[a]);
        mem_w32(e + 12, TXT_BUF + used);
        mem_w32(gp + TXT_N, n + 1); mem_w32(gp + TXT_USED, used + tt[i].len);
    }
}
void f_80066454(void);
void f_80066420(void);
static void timer_pass(void) {
    const uint32_t gp = cpu.r[28], ticks = mem_r32(gp + GP_TICKS), secs = mem_r32(gp + GP_SECS);
    uint32_t keep_n = 0, keep_node[TM_MAX], keep_t[TM_MAX], keep_s[TM_MAX];
    static int tlog = -1;
    if (tlog < 0) tlog = getenv("RUGRATS_TIMERLOG") != NULL;
    static int text = -1;
    if (text < 0) { const char *e = getenv("RUGRATS_TIMERTEXT"); text = e ? atoi(e) != 0 : 1; }
    for (int i = 0; i < tt_n; i++) tt[i].seen = 0;
    int guard = 0;
    for (uint32_t node = mem_r32(gp + 0x3ec); node && guard < 4096; guard++) {
        const uint32_t next = mem_r32(node);
        int32_t cd = (int32_t)(mem_r32(node + 0xc) - secs);
        mem_w32(node + 0xc, (uint32_t)cd);
        uint32_t at = ticks, as = secs;   /* time since this timer last fired, this frame included */
        for (uint32_t i = 0; i < tm_n; i++)
            if (tm_node[i] == node) { at += tm_ticks[i]; as += tm_secs[i]; break; }
        if (cd > 0) {
            if (keep_n < TM_MAX) { keep_node[keep_n] = node; keep_t[keep_n] = at; keep_s[keep_n] = as; keep_n++; }
            if (tt_n) tt_again(node, mem_r32(node + 0x10));
            node = next;
            continue;
        }
        const int32_t period = (int32_t)mem_r32(node + 8);
        int g2 = 0;
        do { cd += period; mem_w32(node + 0xc, (uint32_t)cd); } while (cd <= 0 && ++g2 < 100000);
        const uint32_t obj = mem_r32(node + 0x10), cb = obj ? mem_r32(obj + 0x40) : 0;
        if (cb) {
            if (tlog) rt_logf("timer f%u node %08x obj %08x cb %08x period %d ticks %u\n", present_count, node, obj, cb, period, at);
            mem_w32(gp + GP_TICKS, at); mem_w32(gp + GP_SECS, as);
            const uint32_t text_from = mem_r32(gp + TXT_N);
            cpu.r[4] = obj;
            cpu.r[31] = 0x800665c4u;
            rt_dispatch(cb);
            if (tt_n) tt_drop(node);
            if (text && (int32_t)cpu.r[2] >= 0) tt_keep(node, obj, text_from);
            mem_w32(gp + GP_TICKS, ticks); mem_w32(gp + GP_SECS, secs);
            if ((int32_t)cpu.r[2] < 0) {
                cpu.r[4] = node; cpu.r[31] = 0x800665d4u; f_80066454();
                cpu.r[4] = node; cpu.r[31] = 0x800665dcu; f_80066420();
            }
        }
        node = next;
    }
    for (int i = tt_n - 1; i >= 0; i--) if (i < tt_n && !tt[i].seen) tt_drop(tt[i].node);   /* removed timers */
    tm_n = keep_n;
    memcpy(tm_node, keep_node, keep_n * 4); memcpy(tm_ticks, keep_t, keep_n * 4); memcpy(tm_secs, keep_s, keep_n * 4);
}
int rt_hook_80066550(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_TIMERSTEP"); on = e ? atoi(e) != 0 : 1; }
    if (!on || !opt.fixed_timestep || !hooks_gameplay()) { tm_n = 0; tt_n = 0; return 0; }
    uint32_t save[32];
    memcpy(save, cpu.r, sizeof save);
    hooks_body_restore();   /* the ball's checks see its true position */
    timer_pass();
    memcpy(cpu.r, save, sizeof save);
    return 1;
}
/* Proximity checker 80066698(full, player) (Reptar 80072d38): full == 0, once per game frame, steps through its list
   a few objects at a time and calls their came-in-range / left callbacks on each check. In Reptar a door's "left"
   callback replayed its closing sound on every re-check, so at high fps the sound stacked up. The incremental pass
   runs at the PS1's 30 Hz game rate: once per 10 ticks of game time (remainder carried, at most one pass a frame).
   RUGRATS_PROXRATE=0 = every frame. */
static int prox_acc;
int rt_hook_80066698(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_PROXRATE"); on = e ? atoi(e) != 0 : 1; }
    if (!on || !opt.fixed_timestep || (cpu.r[4] & 0xff) || !hooks_gameplay()) return 0;
    prox_acc += (int32_t)mem_r32(cpu.r[28] + GP_TICKS);
    if (prox_acc < 10) return 1;   /* skip this frame's pass */
    prox_acc -= 10;
    if (prox_acc > 10) prox_acc = 10;
    return 0;
}
/* Frame-counter clocks (Reptar's "fourth pattern", its arrow blink 80031a28): the game frame counter gp+0xac (+1 per
   game frame, in 8001dbc8) is also used as a clock by its bits: 80030174 (& 0x10), 80098548 (& 0x8).
   At 120 fps those cycles ran 4x as fast as on a PS1 (30 game frames a second). In high-fps gameplay these functions
   see a 30 Hz real-time count (vblanks / 2) instead, the real counter put back right after. Its other readers compare
   it with stamps the game stored from it (drawn-this-frame marks) and keep the real value: 800348f4 stores it in the
   room it draws (+0x44), and a fake value there hid Susie in Lazy Saddles at 120 fps. RUGRATS_BLINK=0 = off. */
#define FRAME_COUNTER 0x800C71E4u   /* gp+0xac */
static int clock_wrap(void (*fn)(void), int *inside) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_BLINK"); on = e ? atoi(e) != 0 : 1; }
    if (*inside || !on || !opt.fixed_timestep || PRESENT_FPS <= 30 || !hooks_gameplay()) return 0;
    const uint32_t fc = mem_r32(FRAME_COUNTER);
    mem_w32(FRAME_COUNTER, hooks_frame() / 2);
    *inside = 1;
    fn();
    *inside = 0;
    if (mem_r32(FRAME_COUNTER) == hooks_frame() / 2) mem_w32(FRAME_COUNTER, fc);
    return 1;
}
void f_80030174(void);
void f_80098548(void);
int rt_hook_80030174(void) { static int in; return clock_wrap(f_80030174, &in); }
int rt_hook_80098548(void) { static int in; return clock_wrap(f_80098548, &in); }

/* Player collision probe look-ahead (Reptar's 80064a34 fix, rt_hook_80064a34): 8005d74c(obj, mode, ..) is the
   movement collision probe (no match in the address map: same code, Studio's object has the speed 12 bytes lower, at
   obj+0x178). Its look-ahead is bbox extent + speed x ticks (gp+0xa4). The PS1 never runs a frame shorter than 10
   ticks, so it always looked at least that far ahead; at 120 fps a quarter of that. Found 2026-12-24 backstage in
   Captain Cookies (Angelica, the crates at the end of the red carpet): walking left into a crate, at 30 fps she slides
   along it and climbs it, at 120 fps she stopped dead at x -3947; RUGRATS_TICKS=10 at 120 fps slides as at 30. With
   the fix she slides and climbs at every rate (where she climbs depends on the exact approach line, as on the PS1). Fix: while the player's probe runs it sees max(ticks, 10). RUGRATS_PROBEFIX=0 = original. */
uint32_t cam_player;  /* the object the gameplay camera follows (8002b3b0 a1): the player */
void f_8005d74c(void);
int rt_hook_8005d74c(void) {
    static int inside, on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_PROBEFIX"); on = e ? atoi(e) != 0 : 1; }
    if (inside || !on || !cam_player || cpu.r[4] != cam_player) return 0;
    const uint32_t tp = cpu.r[28] + GP_TICKS, t = mem_r32(tp);
    if (t >= 10) return 0;
    mem_w32(tp, 10);
    inside = 1;
    f_8005d74c();                                    /* the original, with the PS1's minimum frame step */
    inside = 0;
    mem_w32(tp, t);
    return 1;
}

/* Kart takeoff check 80085c94(kart): leaves the ground (+0x2e0 |= 0x1000, sets the jump) when the ground ahead
   drops away. "Ahead" = speed (+0x178) x ticks (gp+0xa4) + 0x2ee, or with +0x16a set the same scaled by the turn
   rate +0x2f6 (the rate table, also ticks). The PS1 never steps under 10 ticks, so it always looked a 30 fps frame
   ahead; at 120 fps a quarter of that, and the crest never qualifies. Found 2026-12-24 in race db 20 (first bend,
   Cross held from Action): at 30 fps the kart flies off the crest at T 1910 for ~0.5 s, at 120/144 it stays on the
   ground and the race goes differently. Second part: the launch angle. Leaving a ramp (pitch +0x26 back under 161)
   it launches at 0.875 x last frame's pitch (+0x2da, copied from +0x26 each frame) + 20; on the PS1 last frame is
   10 ticks back, still on the ramp (302 -> angle 284, v0 48543, ~0.5 s in the air). At 120 fps last frame was
   already flat (angle 20, v0 3537, lands next frame). Fix: while it runs it sees max(ticks, 10), the rate for 10
   ticks (33), and as +0x2da the pitch from 10 ticks back (a short history per kart). RUGRATS_JUMPFIX=0 = original. */
void f_80085c94(void);
int rt_hook_80085c94(void) {
    static int inside, on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_JUMPFIX"); on = e ? atoi(e) != 0 : 1; }
    if (inside || !on) return 0;
    const uint32_t tp = cpu.r[28] + GP_TICKS, t = mem_r32(tp), o = cpu.r[4];
    if (t >= 10) return 0;
    /* +0x2da history: the value now is the pitch at the end of the last frame (game_clock - t) */
    enum { NK = 8, NH = 8 };
    static struct { uint32_t obj; uint32_t at[NH]; int16_t p[NH]; int n; } h[NK];
    int k = 0;
    while (k < NK && h[k].obj && h[k].obj != o) k++;
    if (k == NK) { k = 0; h[0].obj = 0; }
    if (!h[k].obj) { h[k].obj = o; h[k].n = 0; }
    const uint32_t now = game_clock - t;
    if (h[k].n && (int32_t)(now - h[k].at[(h[k].n - 1) % NH]) <= 0) h[k].n = 0;   /* clock went back: state load */
    h[k].at[h[k].n % NH] = now; h[k].p[h[k].n % NH] = (int16_t)mem_r16(o + 0x2da); h[k].n++;
    /* the pitch 10 ticks back (the PS1's last frame); if that is already off the ramp (< 161) but the kart was on it
       (>= 161) within the last 20 ticks, that ramp pitch: at high fps the drop can qualify a few ticks after the
       pitch flattens (seen at 144: 12 ticks), where the PS1 caught both in one frame */
    int16_t prev = (int16_t)mem_r16(o + 0x2da);
    for (int i = h[k].n - 1; i >= 0 && i > h[k].n - 1 - NH; i--)
        if ((int32_t)(game_clock - 10 - h[k].at[i % NH]) >= 0) { prev = h[k].p[i % NH]; break; }
    if (prev < 161)
        for (int i = h[k].n - 1; i >= 0 && i > h[k].n - 1 - NH; i--) {
            if ((int32_t)(game_clock - 20 - h[k].at[i % NH]) > 0) break;
            if (h[k].p[i % NH] >= 161) { prev = h[k].p[i % NH]; break; }
        }
    const uint16_t r = mem_r16(o + 0x2f6), pv = mem_r16(o + 0x2da);
    mem_w32(tp, 10); mem_w16(o + 0x2f6, 33); mem_w16(o + 0x2da, (uint16_t)prev);
    inside = 1;
    f_80085c94();                                    /* the original, with the PS1's minimum frame step */
    inside = 0;
    mem_w32(tp, t); mem_w16(o + 0x2f6, r); mem_w16(o + 0x2da, pv);
    return 1;
}

/* Kart flight step 800862ac(kart), each frame: +0x278 is the flight (+0xc time, adds the rate +0x2f6 a frame; +8
   launch speed; +0x10 height, +0 its step = -(v0 - g x time) x ticks). Its first frame (time == rate) is special:
   no gravity yet, and if the kart is under the ground (+0x130) it is put on it instead of landing. On the PS1 that
   first frame is 10 ticks long and carries the kart up the rest of the ramp lip (db 20: ground -393 -> -512 in it).
   At 120 fps it is 2-3 ticks; the ground keeps rising under the kart in the next frames and it lands at once.
   Fix (part of RUGRATS_JUMPFIX): while the flight time is under the rate for 10 ticks (33) and the rate is less,
   each frame runs as a first frame (time seen as 0), then the time is put back plus this frame's rate. */
void f_800862ac(void);
int rt_hook_800862ac(void) {
    static int inside, on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_JUMPFIX"); on = e ? atoi(e) != 0 : 1; }
    if (inside || !on) return 0;
    const uint32_t o = cpu.r[4], f = mem_r32(o + 0x278);
    if (!(mem_r32(o + 0x2e0) & 0x1000u) || f >> 24 != 0x80) return 0;
    const int32_t e = (int32_t)mem_r32(f + 0xc), r = (int16_t)mem_r16(o + 0x2f6);
    if (r >= 33 || e <= 0 || e >= 33) return 0;
    mem_w32(f + 0xc, 0);
    inside = 1;
    f_800862ac();
    inside = 0;
    if ((int32_t)mem_r32(f + 0xc) == r) mem_w32(f + 0xc, (uint32_t)(e + r));   /* still flying: real flight time */
    return 1;
}

/* Kart acceleration 80088ef0(kart): in the kart races (db 19-21, 61, 62) with gp-0x6e88... (0x800C92B8) == 1, while
   the player holds accelerate and the counter gp+0xcd0 is under 128, the player gets extra acceleration (a start
   boost: +1188 a frame on top of its own +594 at 30 fps). The counter goes up once a call, i.e. once a frame: on the
   PS1 128 frames = 4.3 s, at 144 fps under 1 s. Found 2026-12-24 in race db 19, Cross held from Action: top speed
   (28/tick) at T ~1590 at 30 fps; at 144 the boost ended at ~98600 (of 115000) and the rest took ~400 ticks more
   (the kart was 480 units behind at the first bend and hit its wall). Fix (RUGRATS_BOOSTFIX=0 = original): each step
   of the counter is kept for 10 ticks of game time (a carry), so it counts PS1 frames. */
static uint32_t boost_carry;   /* under 10 ticks, not in states (a load just restarts it) */
void f_80088ef0(void);
int rt_hook_80088ef0(void) {
    static int inside, on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_BOOSTFIX"); on = e ? atoi(e) != 0 : 1; }
    if (inside || !on) return 0;
    const uint32_t gp = cpu.r[28], t = mem_r32(gp + GP_TICKS);
    if (t >= 10) return 0;
    const uint16_t c0 = mem_r16(gp + 0xcd0);
    inside = 1;
    f_80088ef0();
    inside = 0;
    if (mem_r16(gp + 0xcd0) == (uint16_t)(c0 + 1)) {
        boost_carry += t;
        if (boost_carry >= 10) boost_carry -= 10;
        else mem_w16(gp + 0xcd0, c0);
    }
    return 1;
}

/* Kart step 8008489c(kart): this frame's move = direction x (speed +0x178 x ticks), scaled by the engine's
   80067414 (cut toward zero), on the ground times the slope's sine (cut again); added to +0xcc/+0xce/+0xd0, which
   80053868 then adds to the position. The PS1 cuts a 10-tick step; at 120 fps four quarter steps, each cut, and a
   small sideways part is lost. Found 2026-12-24 in race db 19, Cross held from Action, no steering: heading -1018
   is 0.5 degrees off the x axis; at 30 fps z goes 23194 -> 23498 over the straight (+2 a frame), at 120/144 it stays
   23194 (+0.5 a frame, cut to 0), and the kart meets the first wall elsewhere. Fix (RUGRATS_STEPFIX=0 = original):
   the step is worked out as on the PS1, for 10 ticks (gp+0xa4 seen as 10 during the call), and handed out by ticks:
   after n of the 10 ticks the kart has moved n/10 of it (cut toward zero), the rest goes on the next frames. */
void f_8008489c(void);
int rt_hook_8008489c(void) {
    static int inside, on = -1;
    static struct { uint32_t obj, ticks; int32_t full[3], given[3]; } c[4];
    if (on < 0) { const char *e = getenv("RUGRATS_STEPFIX"); on = e ? atoi(e) != 0 : 1; }
    if (inside || !on) return 0;
    const uint32_t o = cpu.r[4], tp = cpu.r[28] + GP_TICKS, t = mem_r32(tp);
    if (t >= 10 || t == 0) return 0;
    int k = 0;
    while (k < 4 && c[k].obj && c[k].obj != o) k++;
    if (k == 4) { k = 0; c[0].obj = 0; }
    if (!c[k].obj) { memset(&c[k], 0, sizeof c[k]); c[k].obj = o; }
    int16_t v0[3];
    for (int a = 0; a < 3; a++) v0[a] = (int16_t)mem_r16(o + 0xcc + 2 * a);
    mem_w32(tp, 10);
    inside = 1;
    f_8008489c();                                    /* the PS1's step for 10 ticks */
    inside = 0;
    mem_w32(tp, t);
    /* this 10-tick step replaces the one in progress; what was handed out of the old one stays given */
    const uint32_t n = c[k].ticks + t;
    for (int a = 0; a < 3; a++) {
        const int32_t full = (int16_t)(mem_r16(o + 0xcc + 2 * a) - v0[a]);
        if (full != c[k].full[a]) {   /* new step: keep the handed-out fraction of the ticks */
            c[k].given[a] = (int32_t)((int64_t)full * c[k].ticks / 10);
            c[k].full[a] = full;
        }
        const int32_t want = (int32_t)((int64_t)full * (n > 10 ? 10 : n) / 10);   /* C division cuts toward zero */
        mem_w16(o + 0xcc + 2 * a, (uint16_t)(v0[a] + (want - c[k].given[a])));
        c[k].given[a] = want;
    }
    c[k].ticks = n;
    if (c[k].ticks >= 10) {   /* a PS1 frame done: start the next with the ticks over */
        c[k].ticks -= 10;
        for (int a = 0; a < 3; a++) c[k].given[a] = (int32_t)((int64_t)c[k].full[a] * c[k].ticks / 10);
        if (c[k].ticks) for (int a = 0; a < 3; a++) {   /* the ticks over move now, from the same step */
            const int16_t cur = (int16_t)mem_r16(o + 0xcc + 2 * a);
            mem_w16(o + 0xcc + 2 * a, (uint16_t)(cur + c[k].given[a]));
        }
    }
    return 1;
}

/* Player turn step (Reptar's rt_load_8005c7ec): in the player movement 800529d4 the turn step is rate (R23) x ticks
   >> 6, clamped to what is left of the turn; when the rest is small the target heading snaps to the stick's
   direction, otherwise it is stepped from its own last value. On the PS1 (10 ticks) a full-stick turn snaps in its
   first frame; with fewer ticks it can keep stepping round (Reptar: Spike shook in place for ~0.75 s). That one tick
   read sees max(ticks, 10); the facing still eases at real-time speed (its own code). RUGRATS_TURNFIX=0 = original. */
uint32_t rt_load_800532fc(uint32_t v) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_TURNFIX"); on = e ? atoi(e) != 0 : 1; }
    return on && v < 10 ? 10 : v;
}

/* Facing ease 8005165c (player 8004f930, 8007c99c, kart 80083aa8; 2026-12-24, adventure areas): the facing +0x24
   moves toward the wanted heading +0x2c by at most gp+0x3b8 (114) a call, no ticks in it: at 120 fps a turn
   finished 4x as fast, so walks set off sooner and took other lines (areas 22-32, 46, 59). That limit (loaded at
   80051698, and again at 800516d8 for left turns in the same call) is now 114 x ticks / 10, the remainder carried
   per object; 10 ticks (30 fps, the kart's steps) = 114 as before. RUGRATS_FACEFIX=0 = original. */
static struct { uint32_t obj, carry; } fc[8];
static uint32_t fc_now;
uint32_t rt_load_80051698(uint32_t v) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_FACEFIX"); on = e ? atoi(e) != 0 : 1; }
    const uint32_t t = mem_r32(0x800C71DCu);
    if (!on || t == 10 || t > 80 || (int32_t)v <= 0) return fc_now = v;
    const uint32_t o = cpu.r[5];
    int k = 0; while (k < 8 && fc[k].obj && fc[k].obj != o) k++;
    if (k == 8) { k = 0; fc[0].obj = 0; }
    if (!fc[k].obj) { fc[k].obj = o; fc[k].carry = 0; }
    const uint32_t a = v * t + fc[k].carry;
    fc[k].carry = a % 10;
    return fc_now = a / 10;
}
uint32_t rt_load_800516d8(uint32_t v) { (void)v; return fc_now; }

/* level loop 80017f40: which level runs (hooks_level; also restored from gp+0x10 after a state load) */
void f_80017f40(void);
int rt_hook_80017f40(void) {
    static int inside;
    if (inside) return 0;
    hooks_level = (int)mem_r32(LVL_NOW);
    rt_logf("level: run db %d at vblank %u\n", hooks_level, hooks_frame());
    inside = 1; f_80017f40(); inside = 0;
    rt_logf("level: db %d ends, next %d\n", hooks_level, (int)cpu.r[2]);
    return 1;
}

/* ---- disc file table (debug) -------------------------------------------------------------------------------------
   0x800B52D4: 914 entries {LBA - 23, size} by file id (the exe names no files). Readers 80019894 / 80019b3c / 80019e8c /
   8001a150 take the id in a0. RUGRATS_FILELOG=1 logs each read; RUGRATS_FILESLOT=<id>:<lba>:<size>,... points ids
   at other disc files (written before every read, so a level change can't undo it). Music = 3 ids in a row: VB
   (samples), VH (instrument header), SEP (sequence). Ids 102-127 movies, 132-136 text, 137-237 music, 243 logo movie,
   246+ level files in groups of 66 (db 0..65: MOD, ANM, FRM, ROT, HIE, LP, LEVEL, COL, A.RAW, TEXPOS). */
#define FILE_TAB 0x800B52D4u
static void file_slots(void) {   /* RUGRATS_FILESLOT (also once per vblank: movies are found without the readers) */
    static char slots[512]; static int init;
    if (!init) { init = 1; const char *e = getenv("RUGRATS_FILESLOT"); if (e) snprintf(slots, sizeof slots, "%s", e); }
    for (const char *p = slots; *p;) {
        unsigned i, l, z; int n;
        if (sscanf(p, "%u:%u:%u%n", &i, &l, &z, &n) != 3) break;
        if (i < 914) { mem_w32(FILE_TAB + i * 8, l - 23); mem_w32(FILE_TAB + i * 8 + 4, z); }
        p += n; if (*p == ',') p++;
    }
}
static void file_read(uint32_t id, const char *who) {
    static int log = -1;
    if (log < 0) log = getenv("RUGRATS_FILELOG") != NULL;
    file_slots();
    if (log && id < 914)
        rt_logf("file: %s id %u lba %u size %u (db %d)\n", who, id, mem_r32(FILE_TAB + id * 8) + 23,
                mem_r32(FILE_TAB + id * 8 + 4), hooks_level);
}
int rt_hook_80019894(void) { file_read(cpu.r[4], "read1"); return 0; }
int rt_hook_80019b3c(void) { file_read(cpu.r[4], "read2"); return 0; }
int rt_hook_80019e8c(void) { file_read(cpu.r[4], "read3"); return 0; }
int rt_hook_8001a150(void) { file_read(cpu.r[4], "read4"); return 0; }

void timer_state(StateIO *s) { ST(s, prox_acc); ST(s, tm_node); ST(s, tm_ticks); ST(s, tm_secs); ST(s, tm_n); if (st_loading(s)) tt_n = 0; }

/* ---- widescreen culling (Reptar hooks.c 8009fd08 / 80031834; opt.widecull) --------------------------------------
   The GTE squeezes x for 16:9, but two visibility tests project on the CPU and so culled against the 4:3 picture:
   things vanished in the side bands. */
#define SCREEN_W 0x800C7AFCu   /* screen width / height halfwords the object test scales the radius by (Reptar 0x800C4A04) */
#define SCREEN_H 0x800C7AFEu

/* ReadGeomScreen 800a2224, from the room/portal test 80034354: that test clips a portal quad's camera-space corners
   (scratchpad 0x1F8000C0, 16 bytes each, count in s2) and projects them as x*H/z: squeeze their x first. */
int rt_hook_800a2224(void) {
    if (cpu.r[31] == 0x80034490u && opt.widescreen && opt.widecull) {
        int n = (int)cpu.r[18];
        if (n > 16) n = 16;
        for (int i = 0; i < n; i++) {
            const uint32_t a = 0x1F8000C0u + (uint32_t)i * 16;
            mem_w32(a, (uint32_t)gte_ws_x((int32_t)mem_r32(a)));
        }
    }
    return 0;
}

static int32_t div_trunc(int32_t a, int32_t b) {
    if (b == 0) return a >= 0 ? -1 : 1;
    if (a == INT32_MIN && b == -1) return INT32_MIN;
    return a / b;
}
/* Before an object is dropped, its sphere against the planes through the eye and the rect's edges (true distance; the
   game scales the radius at the centre's depth, so a big near object was dropped with its near end still on screen).
   Only ever keeps more than the game's test. RUGRATS_EDGECULL=0 = the game's test. */
static int sphere_outside(double x, double y, double z, double r, double h, double rx0, double ry0, double rw, double rh) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_EDGECULL"); on = e ? atoi(e) != 0 : 1; }
    if (!on) return 1;
    const double ax = (int16_t)mem_r16(SCREEN_W) / 320.0, ay = (int16_t)mem_r16(SCREEN_H) / 240.0;
    if (ax <= 0 || ay <= 0) return 1;
    const double kx = h * ax * (opt.widescreen ? gte_ws_x(4096) / 4096.0 : 1.0), ky = h * ay;
    const double px = x / ax * kx, py = y / ay * ky, x1 = rx0 + rw, y1 = ry0 + rh;
    return px - x1 * z > r * sqrt(kx * kx + x1 * x1) || rx0 * z - px > r * sqrt(kx * kx + rx0 * rx0) ||
           py - y1 * z > r * sqrt(ky * ky + y1 * y1) || ry0 * z - py > r * sqrt(ky * ky + ry0 * ry0);
}
/* Object visibility test 80031bf8(radius, rect*) with the object's camera-space centre in GTE TR: native copy of the
   game's integer maths, the projected x and x radius squeezed in widescreen. RUGRATS_OBJCULLLOG=1 logs objects whose
   result differs between 16:9 and 4:3. */
int rt_hook_80031bf8(void) {
    const int32_t z = (int32_t)gte_read(39), x = (int32_t)gte_read(37), y = (int32_t)gte_read(38), h = (int32_t)gte_read(58);
    const int32_t r = (int32_t)cpu.r[4];
    const uint32_t rect = cpu.r[5];
    cpu.r[2] = 0;
    if (z < -r) return 1;                               /* behind the camera */
    if (z < r) { cpu.r[2] = 1; return 1; }              /* touches the camera plane: draw */
    int32_t sx = div_trunc((int32_t)((uint32_t)x * (uint32_t)h), z);
    const int32_t sy = div_trunc((int32_t)((uint32_t)y * (uint32_t)h), z);
    const int32_t t = (int32_t)((uint32_t)r * (uint32_t)(int32_t)(int16_t)mem_r16(SCREEN_W));
    int32_t rx = div_trunc((int32_t)((uint32_t)(t / 320) * (uint32_t)h), z);
    const int32_t u = (int32_t)((uint32_t)r * (uint32_t)(int32_t)(int16_t)mem_r16(SCREEN_H));
    const int32_t ry = div_trunc((int32_t)((uint32_t)(u / 240) * (uint32_t)h), z);
    const int32_t sx43 = sx, rx43 = rx;
    if (opt.widescreen && opt.widecull) { sx = gte_ws_x(sx); rx = gte_ws_x(rx); }
    const int32_t rx0 = (int16_t)mem_r16(rect), ry0 = (int16_t)mem_r16(rect + 2);
    const int32_t rw = (int16_t)mem_r16(rect + 4), rh = (int16_t)mem_r16(rect + 6);
    int out = sx < rx0 - rx || rx0 + rw + rx < sx || sy < ry0 - ry || ry0 + rh + ry < sy;
    if (out && opt.widecull) out = sphere_outside(x, y, z, r, h, rx0, ry0, rw, rh);
    static int lg = -1;
    if (lg < 0) lg = getenv("RUGRATS_OBJCULLLOG") != NULL;
    if (lg) {
        const int p43 = !(sx43 < rx0 - rx43 || rx0 + rw + rx43 < sx43), pw = !(sx < rx0 - rx || rx0 + rw + rx < sx);
        if (p43 != pw) rt_logf("f%u objcull ra %08x s0 %08x r %d z %d sx %d/%d: %s\n", present_count, cpu.r[31], cpu.r[16],
                               r, z, sx43, sx, pw ? "16:9 only" : "4:3 only");
    }
    if (!out) cpu.r[2] = 1;
    return 1;
}

/* Eye blink (Reptar 80075698, the same state machine; user 2026-12-24: facial animations run very fast). 80073f94(face,
   character id) is called once per game frame per character (player 8004f930, other characters, cutscene packets) and
   counts calls: obj+0x94 0 = open -> 1-in-32 chance -> 1 = shut, 2 calls -> 2 = half, 2 calls -> 0; the eye picture is
   only uploaded on a change. At 120 fps blinks were 4x shorter and 4x more often. Steps at the PS1's 30 Hz (every 2
   vblanks, decided once per game frame for all characters); the calls between do nothing. By vblanks, not by the
   frame's ticks as in Reptar, so a caller that skips frames (cutscene packets) is not slowed down. Mouths need
   nothing: cutscene packets set them (80073f30), or a timer in game ticks (80072c1c). RUGRATS_EYEBLINK=0 = old,
   RUGRATS_BLINKLOG=1. */
static uint32_t blink_next, blink_fc = 0xFFFFFFFFu, blink_vbl;
static uint8_t blink_step = 1;
int rt_hook_80073f94(void) {
    static int on = -1, lg = -1;
    if (on < 0) { const char *e = getenv("RUGRATS_EYEBLINK"); on = e ? atoi(e) != 0 : 1; lg = getenv("RUGRATS_BLINKLOG") != NULL; }
    int skip = 0;
    if (on && opt.fixed_timestep) {
        const uint32_t fc = mem_r32(cpu.r[28] + 0xacu), v = hooks_frame();
        if (fc != blink_fc || v - blink_vbl >= 2u) {
            blink_fc = fc; blink_vbl = v;
            const int32_t late = (int32_t)(v - blink_next);
            blink_step = late >= 0 || late < -2;                          /* < -2: the clock went back (another state) */
            if (blink_step) blink_next = late == 0 || late == 1 ? blink_next + 2 : v + 2;
        }
        skip = !blink_step;
    }
    if (lg) rt_logf("blink v%u id %d %s\n", hooks_frame(), (int16_t)cpu.r[5], skip ? "skip" : "step");
    return skip;
}
void blink_state(StateIO *s) { ST(s, blink_next); ST(s, blink_fc); ST(s, blink_vbl); ST(s, blink_step); }

/* ---- right-stick camera (Reptar hooks.c rcam_*, all of it since 2026-12-24) ------------------------------------------
   The gameplay camera update 8002b3b0(cam 0x800E20F0, player) moves the eye (cam+0x14); 8001f114(cam) copies it to
   its stack with the target and calls LookAt 80022210 (ra 8001f204; 8001f114's frame 0xd8 holds its ra 8002bdb0 at
   +0xd0), then places the view at cam+0x14. The hook places the eye in both, and puts the game's own eye back at the
   next 8002b3b0, so the game's follow camera never sees ours. Once the stick turns it, the yaw is an ABSOLUTE world
   direction (why: see Reptar's comment). No stick = untouched. opt.rcam 2 = eases back behind the player after 1.5 s.
   The first version only pulled the eye in when the line to it met a cell without floor: walking past the backstage
   barn doors (level 48) with the stick held up dropped the camera from ~4900 to ~1250 units in one step (user,
   2026-12-24). Now as Reptar: aims at the player, not the swinging pivot; the game's follow distance; the collision
   grid with heights; a blocked direction turns to the nearest open one at full distance, thin edges are ignored, sliding
   along room walls before pulling in; eased distance and direction; R1 points our view behind the player.
   Studio's addresses for Reptar's: player+0x1f4 = its camera (+0x224), camera data *(cam+0xac): +0x28 follow distance
   (gp+0xbcc), grid 8002d11c (8002b240, same code), rooms gp+0xa24 / +0xa34 (gp+0xc0c / +0xc1c), fixed views = modes
   4 and 6 (8002b3b0 gives both a zero offset). Not handled yet (Reptar has it): in-level cutscene shots.
   RUGRATS_RCAMLOG=1, RUGRATS_RCAMEXACT=0. */
static uint32_t rcam_active, rcam_r1_prev;
uint32_t rcam_cam;                         /* camera whose eye (+0x14) holds ours this frame, 0 = none */
int32_t rcam_game[3], rcam_ours[3];        /* (also used by the freecam, studio_opts.c) */
extern int rcam_in_lookat; int fc_lookat(uint32_t cam); void fc_update(uint32_t cam);
int rcam_owns_view(void) { return rcam_active != 0; }
static double rcam_az, rcam_pitch, rcam_idle, rcam_w;
static double rcam_have;                   /* 1 once rcam_eye is valid (Reptar rcam_pull) */
static double rcam_eye[3];                 /* eye actually used (follows the placed eye with ~0.06 s lag) */
static double rcam_h, rcam_dy;             /* smoothed horizontal distance / height of eye over target */
static double rcam_rest_h, rcam_rest_dy;   /* the game's distance / height while the player stands still */
static double rcam_pp[3], rcam_still;      /* player x/z, target y last frame; seconds standing still */
static double rcam_tprev[3];               /* target last frame (teleport test) */
static double rcam_r, rcam_dn;             /* smoothed eye distance (0 = take the placed one); placed distance (debug) */
static float rcam_sx, rcam_sy;             /* stick this frame */
static double rcam_dt;
static uint32_t rcam_recenter, rcam_miss;  /* R1: 2 = pressed, 1 = snap frame; ticks
                                              without the gameplay camera's LookAt */
static double wrap_pi(double a) { while (a > 3.141592653589793) a -= 6.283185307179586; while (a < -3.141592653589793) a += 6.283185307179586; return a; }
static int rcam_fixed(uint32_t cam) { const int m = (int16_t)mem_r16(cam + 0x4a); return m == 4 || m == 6; }
static void rcam_off(void) { rcam_active = 0; rcam_pitch = 0; rcam_have = 0; rcam_recenter = 0; }
/* once per game frame from 8002b3b0: stick, R1, times */
static void rcam_update(uint32_t cam) {
    rcam_sx = rcam_sy = 0;
    rcam_dt = 0;
    if (!opt.rcam || rcam_fixed(cam)) { rcam_off(); return; }
    uint32_t ticks = mem_r32(cpu.r[28] + GP_TICKS);
    if (ticks > 40) ticks = 40;
    rcam_dt = ticks / 300.0;
    host_rstick(&rcam_sx, &rcam_sy);
    if (opt.rcam_invert) rcam_sy = -rcam_sy;
    const uint32_t r1 = !(host_pad_buttons(0) & 0x0800);
    if (r1 && !rcam_r1_prev && (rcam_active || rcam_pitch != 0)) { rcam_recenter = 2; }
    rcam_r1_prev = r1;
    if (rcam_sx != 0 || rcam_sy != 0) { rcam_idle = 0; rcam_recenter = 0; }
    else rcam_idle += rcam_dt;
    if (rcam_miss < 1000000) rcam_miss += ticks;
    if (rcam_miss > 300) { rcam_off(); rcam_rest_h = 0; }   /* camera call gone for 1 s: back to the game */
}
/* Collision grid 8002d11c(pos*, &ceiling, &floor, &cell) = Reptar's 8002b240: 0 = pos in open space, 1 = inside solid,
   2 = outside the grid. Run on scratch below the guest stack, all registers restored. The rest of the wall handling is
   Reptar's text (reasons and history there). */
void f_8002d11c(void);
static int32_t rcam_grid_ceil, rcam_grid_floor;   /* spans of the last rcam_grid call */
static int rcam_grid(const double p[3]) {
    uint32_t save[32], hi = cpu.hi, lo = cpu.lo;
    memcpy(save, cpu.r, sizeof save);
    uint32_t b = (save[29] - 0x100u) & ~7u;
    for (int a = 0; a < 3; a++) mem_w32(b + 0x10 + a * 4, (uint32_t)(int32_t)lround(p[a]));
    cpu.r[29] = b;
    cpu.r[4] = b + 0x10; cpu.r[5] = b + 0x20; cpu.r[6] = b + 0x24; cpu.r[7] = b + 0x28;
    cpu.r[31] = save[31];
    f_8002d11c();
    int res = (int32_t)cpu.r[2];
    rcam_grid_ceil = (int32_t)mem_r32(b + 0x20); rcam_grid_floor = (int32_t)mem_r32(b + 0x24);
    memcpy(cpu.r, save, sizeof save);
    cpu.hi = hi; cpu.lo = lo;
    return res;
}

/* Level rooms are axis-aligned boxes: table *(gp+0xc0c), count *(gp+0xc1c), 0x70 bytes each, min x/y/z at +0x10,
   max at +0x20. After 8001f114 the game asks 8002d3a0(eye, cam+0x80 room) which room holds the eye (that room, its
   portal neighbours, then all rooms; -1 = none) and, when none, CLAMPS the eye into the box of room cam+0x80. A
   manual eye behind a wall therefore got pinned to a corner of the last room until the player walked far enough
   for the orbit point to land in a room again. rcam_room() is the same test (hint first, then all rooms). */
static int rcam_room(const double p[3], int hint) {
    uint32_t gp = cpu.r[28], tbl = mem_r32(gp + 0xa24);
    int n = (int32_t)mem_r32(gp + 0xa34);
    if (n <= 0 || n > 4096) return -1;
    for (int k = -1; k < n; k++) {
        int i = k < 0 ? hint : k;
        if (i < 0 || i >= n) continue;
        uint32_t b = tbl + (uint32_t)i * 0x70 + 0x10;
        int in = 1;
        for (int a = 0; a < 3 && in; a++) {
            double lo = (int32_t)mem_r32(b + a * 4), hi = (int32_t)mem_r32(b + 0x10 + a * 4);
            in = p[a] >= lo && p[a] <= hi;
        }
        if (in) return i;
    }
    return -1;
}
/* Is the eye at azimuth az (elevation el, distance r) clear of solid ground by the collision grid? Tests the line
   from the target to 300 units past the eye, and points 300 units left and right of the eye (the 16:9 view is wide;
   an eye right next to a tunnel wall still shows the outside past the wall's edge). */
static int rcam_az_open(const double t[3], double az, double el, double r) {
    double ch = cos(el), sh = sin(el), dx = ch * cos(az), dy = -sh, dz = ch * sin(az);
    double len = r + 300;
    int n = (int)(len / 150) + 1;
    for (int i = 1; i <= n; i++) {
        double s = len * i / n, p[3] = { t[0] + dx * s, t[1] + dy * s, t[2] + dz * s };
        if (rcam_grid(p) == 1) return 0;
    }
    double lx = -sin(az), lz = cos(az);
    for (int k = -1; k <= 1; k += 2) {
        double p[3] = { t[0] + dx * r + lx * 300 * k, t[1] + dy * r, t[2] + dz * r + lz * 300 * k };
        if (rcam_grid(p) == 1) return 0;
    }
    return 1;
}
/* how far (0..1) along t->e the line stays in open space: inside the room boxes (if the target is in one) and not
   inside solid ground by the collision grid (rcam_grid == 1; outside the grid counts as open). 1 = all the way.
   *last = the room of the last open point (-1 if the target is in no room); *solid = the line was stopped by the grid */
static int rcam_open(const double p[3], int room, int *r2) {
    *r2 = room < 0 ? -1 : rcam_room(p, room);
    if (room >= 0 && *r2 < 0) return 0;
    return rcam_grid(p) != 1;
}
static double rcam_reach(const double t[3], const double e[3], int hint, int *last, int *solid) {
    int room = rcam_room(t, hint), r2;
    *last = room;
    *solid = 0;
    if (rcam_grid(t) == 1) return 1;  /* target itself in solid (shouldn't happen): leave the eye alone */
    /* fixed 100-unit steps: with 24 steps over ~5000 units a thin pillar was hit on some frames and missed on
       others, so the eye jumped in and out for single frames */
    double len = sqrt((e[0] - t[0]) * (e[0] - t[0]) + (e[1] - t[1]) * (e[1] - t[1]) + (e[2] - t[2]) * (e[2] - t[2]));
    int N = (int)(len / 100) + 1;
    if (N < 24) N = 24;
    if (N > 200) N = 200;
    double ok = 0, bad = -1;
    for (int i = 1; i <= N; i++) {
        double s = (double)i / N, p[3];
        for (int a = 0; a < 3; a++) p[a] = t[a] + (e[a] - t[a]) * s;
        if (!rcam_open(p, room, &r2)) {
            int grid = room < 0 || r2 >= 0;
            if (grid) { /* thin solid (shelf edge, box corner; <= ~250 units along the line) with open space past it:
                           ignore it like the game's camera does. Grazing such edges pulled the eye in and out
                           while walking (toy store, 2026-11-07). Thick tunnel walls still stop the line. */
                int j = i + 1, maxrun = (int)(250.0 / (len / N)), r3 = -1, past = 0;
                for (; j <= N && j - i <= maxrun; j++) {
                    double q[3];
                    for (int a = 0; a < 3; a++) q[a] = t[a] + (e[a] - t[a]) * ((double)j / N);
                    if (rcam_open(q, room, &r3)) { past = 1; break; }
                }
                if (past) { i = j; room = r3; ok = (double)j / N; continue; }
            }
            bad = s; *solid = grid; break;
        }
        room = r2;
        ok = s;
    }
    *last = room;
    if (bad < 0) return 1;
    for (int it = 0; it < 6; it++) { /* refine the edge */
        double s = (ok + bad) / 2, p[3];
        for (int a = 0; a < 3; a++) p[a] = t[a] + (e[a] - t[a]) * s;
        if (!rcam_open(p, room, &r2)) bad = s;
        else { ok = s; room = r2; }
    }
    *last = room;
    return ok;
}
/* Where to put the eye: the wanted spot if the line from the target stays open; else slide it along the walls
   (clamp into the box of the room the line was in, like the game's own clamp but with the right room and a margin);
   if that is blocked too, pull it in along the line (never closer than ~700 units when that spot is open; solid
   ground from the grid keeps 250 units of margin, room walls 120). */
static void rcam_place(const double t[3], const double want[3], int hint, double out[3]) {
    int last, solid, l2, s2;
    double f = rcam_reach(t, want, hint, &last, &solid);
    for (int a = 0; a < 3; a++) out[a] = want[a];
    if (f >= 1) return;
    if (last >= 0 && !solid) {
        uint32_t b = mem_r32(cpu.r[28] + 0xa24) + (uint32_t)last * 0x70 + 0x10;
        double c[3];
        const double m = 120;
        for (int a = 0; a < 3; a++) {
            double lo = (int32_t)mem_r32(b + a * 4) + m, hi = (int32_t)mem_r32(b + 0x10 + a * 4) - m;
            if (lo > hi) lo = hi = (lo + hi) / 2;
            c[a] = want[a] < lo ? lo : want[a] > hi ? hi : want[a];
        }
        double dx = c[0] - t[0], dz = c[2] - t[2];
        if (rcam_reach(t, c, hint, &l2, &s2) >= 1 && dx * dx + dz * dz > 900.0 * 900.0) {
            for (int a = 0; a < 3; a++) out[a] = c[a];
            return;
        }
    }
    double len = sqrt((want[0] - t[0]) * (want[0] - t[0]) + (want[1] - t[1]) * (want[1] - t[1]) +
                      (want[2] - t[2]) * (want[2] - t[2]));
    double g = f - (solid ? 250.0 : 120.0) / len, gmin = 700.0 / len;
    if (g < gmin) {
        double pm[3];
        for (int a = 0; a < 3; a++) pm[a] = t[a] + (want[a] - t[a]) * gmin;
        if (gmin <= 1 && rcam_reach(t, pm, hint, &l2, &s2) >= 1) g = gmin;
        else if (g < 150.0 / len) g = 150.0 / len;
    }
    if (g > 1) g = 1;
    for (int a = 0; a < 3; a++) out[a] = t[a] + (want[a] - t[a]) * g;
}

void f_80022210(void);
int fp_lookat(uint32_t cam);     /* studio_opts.c */
void fp_update(uint32_t cam);
int rt_hook_80022210(void) {
    if (rcam_in_lookat) return 0;   /* the freecam's own call of the original */
    {   /* debug: RUGRATS_LOOKATLOG=1 logs every LookAt call with the guest call chain */
        static int lg = -1;
        if (lg < 0) lg = getenv("RUGRATS_LOOKATLOG") != NULL;
        if (lg) {
            uint32_t r[16]; int state_chain(uint32_t *out, int max); const int k = state_chain(r, 16);
            char b[300]; int m = snprintf(b, sizeof b, "lookat f%u a0 %08x a1 %08x a2 %08x chain:", present_count, cpu.r[4], cpu.r[5], cpu.r[6]);
            for (int i = 0; i < (k < 0 ? -k : k) && m < 280; i++) m += snprintf(b + m, sizeof b - m, " %08x", r[i]);
            rt_logf("%s\n", b);
        }
    }
    if (cpu.r[31] != 0x8001f204u || mem_r32(cpu.r[29] + 0xd0) != 0x8002bdb0u) return 0;   /* gameplay camera only */
    const uint32_t cam = cpu.r[18], pe = cpu.r[4], pt = cpu.r[5];
    if (fc_lookat(cam) || fp_lookat(cam)) { rcam_off(); return 1; }   /* the freecam / first person drew this view */
    if (!opt.rcam || !hooks_gameplay() || rcam_fixed(cam)) { rcam_off(); return 0; }
    rcam_miss = 0;
    double e[3], t[3];
    for (int i = 0; i < 3; i++) {
        e[i] = (int32_t)mem_r32(pe + i * 4);
        t[i] = (int32_t)mem_r32(pt + i * 4);
    }
    double dx = e[0] - t[0], dy = e[1] - t[1], dz = e[2] - t[2];
    double h = sqrt(dx * dx + dz * dz);
    if (h < 1) return 0;
    double game_az = atan2(dz, dx);
    const double yaw_speed = 3.0, pitch_speed = 1.6; /* radians per second at full tilt */
    {   /* The game's eye only shows its real follow distance once the player has stood still for a moment:
           while walking it lags behind or (in some rooms) barely moves, so its distance grew to ~6000 instead of
           ~4000 when the player walked away from it with the camera turned (toy store, 2026-11-07). Learn the
           distance / height only after 1 s standing still (tracked also while the game is in charge, so turning
           the stick mid-walk starts from the resting distance). */
        double px = (int32_t)mem_r32(cam_player + 0x18), pz = (int32_t)mem_r32(cam_player + 0x20);
        double mx = px - rcam_pp[0], mz = pz - rcam_pp[1], my = t[1] - rcam_pp[2];
        rcam_pp[0] = px; rcam_pp[1] = pz; rcam_pp[2] = t[1];
        if (mx * mx + mz * mz > 4.0 * 4.0 || fabs(my) > 4.0 || rcam_dt <= 0) rcam_still = 0;
        else if (rcam_still < 100) rcam_still += rcam_dt;
        if (rcam_rest_h <= 0) { rcam_rest_h = h; rcam_rest_dy = dy; }
        else if (rcam_still >= 1.0) {
            double k = 1 - exp(-rcam_dt / 0.5);
            rcam_rest_h += (h - rcam_rest_h) * k;
            rcam_rest_dy += (dy - rcam_rest_dy) * k;
        }
    }
    double az_before = rcam_az;   /* azimuth before this frame's stick turn (open last frame) */
    int was_active = rcam_active != 0;
    if (rcam_sx != 0) {
        if (!rcam_active) { rcam_active = 1; rcam_az = game_az; rcam_h = h; rcam_dy = rcam_rest_dy; rcam_w = 1; }
        rcam_az = wrap_pi(rcam_az - rcam_sx * yaw_speed * rcam_dt); /* stick right = view turns right */
        rcam_w = 1;
    }
    rcam_pitch += rcam_sy * pitch_speed * rcam_dt;
    if (rcam_active && rcam_h <= 0) { rcam_h = h; rcam_dy = rcam_rest_dy; }   /* a state from before the full port */
    if (rcam_active) { /* ease toward the game's own follow distance (camera data +0x28: 4096, Reptar gp+0xbcc) and the
                          resting height (time constant ~1 s), moving or not */
        double k = 1 - exp(-rcam_dt / 1.0);
        int32_t ideal = (int32_t)mem_r32(mem_r32(cam + 0xac) + 0x28);
        double def_h = ideal >= 1000 && ideal <= 20000 ? ideal : rcam_rest_h;
        rcam_h += (def_h - rcam_h) * k;
        rcam_dy += (rcam_rest_dy - rcam_dy) * k;
    }
    if (opt.rcam == 2 && rcam_idle > 1.5) { /* 1.5 s untouched: ease back to the game's camera */
        double k = exp(-rcam_dt * 3.0);
        if (rcam_active) {
            double d = wrap_pi(game_az - rcam_az);
            rcam_az = wrap_pi(rcam_az + d * (1 - k));
            rcam_w *= k;
            if (fabs(d) < 0.01 && rcam_w < 0.01) rcam_active = 0;
        }
        rcam_pitch *= k;
        if (fabs(rcam_pitch) < 0.005) rcam_pitch = 0;
    }
    if (rcam_recenter == 1) rcam_recenter = 0; /* last frame's snap is placed */
    if (rcam_recenter == 2) { /* R1: behind the player in one frame. Reptar waits for its game's own snap and takes that
                                 direction; this game's follow camera does not snap, it swings round over seconds, so the
                                 direction comes from the player's facing (+0x24) */
        if (rcam_active) rcam_az = wrap_pi(-1.5707963267948966 - (int16_t)mem_r16(cam_player + 0x24) * (6.283185307179586 / 4096.0));
        rcam_pitch = 0;                       /* the game's height too */
        rcam_have = 0;                        /* place the eye at once (no 0.06 s follow / distance easing) */
        rcam_recenter = 1;                    /* this frame: no wall search (rcam_place still keeps the eye inside) */
    }
    {   /* debug: RUGRATS_RCAMLOG=1 logs the camera inputs every game frame */
        static int lg = -1;
        if (lg < 0) lg = getenv("RUGRATS_RCAMLOG") != NULL;
        if (lg)
            rt_logf("rcam f%u act %u w %.2f az %.1f game_az %.1f pitch %.2f | game eye %.0f %.0f %.0f tgt %.0f %.0f %.0f "
                    "h %.0f dy %.0f sm %.0f %.0f | player %d %d %d | mode %d flags %08x room %d\n", present_count, rcam_active, rcam_w,
                    rcam_az * 57.2958, game_az * 57.2958, rcam_pitch, e[0], e[1], e[2], t[0], t[1], t[2], h, dy, rcam_h,
                    rcam_dy, (int32_t)mem_r32(cam_player + 0x18), (int32_t)mem_r32(cam_player + 0x1c),
                    (int32_t)mem_r32(cam_player + 0x20), (int16_t)mem_r16(cam + 0x4a), mem_r32(mem_r32(cam + 0xac) + 0x30), (int32_t)mem_r32(cam + 0x80));
    }
    if (!rcam_active && rcam_pitch == 0) { rcam_have = 0; return 0; }
    double az = game_az, w = 0;
    if (rcam_active) {
        az = rcam_az;
        w = rcam_w;
        if (mem_r32(cam_player + 0x1f4) == cam) { /* aim at the player, not the swinging pivot */
            double px = (int32_t)mem_r32(cam_player + 0x18), pz = (int32_t)mem_r32(cam_player + 0x20);
            t[0] += (px - t[0]) * w;
            t[2] += (pz - t[2]) * w;
        }
        h += (rcam_h - h) * w;
        dy += (rcam_dy - dy) * w;
    }
    double r = sqrt(h * h + dy * dy);
    double el = atan2(-dy, h);                  /* y is down: eye above the target = positive elevation */
    const double el_min = -0.17, el_max = 1.35; /* about -10 .. 77 degrees */
    double want = el - rcam_pitch;              /* rcam_pitch > 0 = look up = eye lower */
    if (want > el_max) { rcam_pitch += want - el_max; want = el_max; }
    if (want < el_min) { rcam_pitch -= el_min - want; want = el_min; }
    if (!rcam_az_open(t, az, want, r) && fabs(el - want) > 0.01) { /* tilted into a ceiling / floor: tilt back first */
        double w2 = el;
        for (int k = 1; k <= 20; k++) {
            double c = want + (el - want) * k / 20;
            if (rcam_az_open(t, az, c, r)) { w2 = c; break; }
        }
        if (rcam_az_open(t, az, w2, r)) { rcam_pitch = el - w2; want = w2; }
    }
    double nh = r * cos(want);
    /* R1 snap frame: the game's own direction is valid, the edge search would stop it short (a hub pillar edge 65
       degrees short, 2026-11-22); rcam_place still keeps the eye out of walls */
    if (!rcam_recenter && !rcam_az_open(t, az, want, r)) { /* turned into solid ground (tunnels): nearest open direction, else the game's */
        double sg = wrap_pi(game_az - az) >= 0 ? 1 : -1, found = game_az;
        /* the stick just turned it from an open azimuth: stop at the edge between the two. The 6-degree search below
           snapped the view back one whole step every few frames while the stick was held against a pillar (whole
           picture shaking, toy store blocks, 2026-11-08). */
        double d0 = wrap_pi(az - az_before);
        int edge = rcam_active && was_active && fabs(d0) > 1e-6 && fabs(d0) < 0.5 && rcam_az_open(t, az_before, want, r);
        if (edge) {
            double lo = 0, hi = 1;   /* lo: open fraction of the turn, hi: blocked */
            for (int it = 0; it < 10; it++) {
                double m = (lo + hi) / 2;
                if (rcam_az_open(t, wrap_pi(az_before + d0 * m), want, r)) lo = m; else hi = m;
            }
            found = wrap_pi(az_before + d0 * lo);
        }
        else for (int k = 1; k <= 30; k++) {
            double d = k * (6.0 / 57.2958);
            if (rcam_az_open(t, az + sg * d, want, r)) { found = wrap_pi(az + sg * d); break; }
            if (rcam_az_open(t, az - sg * d, want, r)) { found = wrap_pi(az - sg * d); break; }
        }
        az = found;
        if (rcam_active) rcam_az = found; /* the stick can't wind past the wall */
    }
    double want_e[3] = { t[0] + nh * cos(az), t[1] - r * sin(want), t[2] + nh * sin(az) };
    /* keep the eye inside the level's rooms (slide along walls); moves toward the result quickly but not in one jump
       when the wall handling switches between sliding and pulling in */
    double pe2[3];
    rcam_place(t, want_e, (int32_t)mem_r32(cam + 0x80), pe2);
    double dd = 0, off[3]; /* teleport = the target jumped (a wall pull-in used to count too and popped for one frame) */
    for (int a = 0; a < 3; a++) dd += (t[a] - rcam_tprev[a]) * (t[a] - rcam_tprev[a]);
    for (int a = 0; a < 3; a++) { off[a] = rcam_eye[a] - rcam_tprev[a]; rcam_tprev[a] = t[a]; }
    if (rcam_have <= 0 || dd > 2000.0 * 2000.0) { /* first frame / teleport */
        for (int a = 0; a < 3; a++) rcam_eye[a] = pe2[a];
        rcam_r = 0;
    }
    else {
        /* distance from the target: in fast (walls), back out slowly. An edge the line clips on and off (climbing
           onto a box) made the distance pump between ~1500 and ~4000 every few frames. Direction is not slowed. */
        double dn = sqrt((pe2[0] - t[0]) * (pe2[0] - t[0]) + (pe2[1] - t[1]) * (pe2[1] - t[1]) +
                         (pe2[2] - t[2]) * (pe2[2] - t[2]));
        if (rcam_r <= 0) rcam_r = dn;
        rcam_r += (dn - rcam_r) * (1 - exp(-rcam_dt / (dn > rcam_r ? 0.5 : 0.04)));
        rcam_dn = dn;
        if (dn > 1) for (int a = 0; a < 3; a++) pe2[a] = t[a] + (pe2[a] - t[a]) * (rcam_r / dn);
        /* the lag is on the offset from the target, not on the world position: a world-space lag let the
           eye trail the (fast) player, so walking toward / away from it changed the distance by ~400 */
        double k = 1 - exp(-rcam_dt / 0.06);
        double no[3], lo = 0, ln = 0, lw = 0;
        for (int a = 0; a < 3; a++) {
            no[a] = off[a] + (pe2[a] - t[a] - off[a]) * k;
            lo += off[a] * off[a]; ln += no[a] * no[a]; lw += (pe2[a] - t[a]) * (pe2[a] - t[a]);
        }
        /* keep the length on a big swing (the wall search flips the azimuth): easing straight across the arc cut
           the corner and dipped the distance by ~400 for a few frames */
        double L = sqrt(lo) + (sqrt(lw) - sqrt(lo)) * k;
        if (ln > 1) for (int a = 0; a < 3; a++) no[a] *= L / sqrt(ln);
        for (int a = 0; a < 3; a++) rcam_eye[a] = t[a] + no[a];
    }
    rcam_have = 1;
    static int lgd = -1; /* debug: RUGRATS_RCAMLOG also logs the placed eye */
    if (lgd < 0) lgd = getenv("RUGRATS_RCAMLOG") != NULL;
    if (lgd) {
        double ex = rcam_eye[0] - t[0], ey = rcam_eye[1] - t[1], ez = rcam_eye[2] - t[2];
        int l3, s3;
        double f3 = rcam_reach(t, want_e, (int32_t)mem_r32(cam + 0x80), &l3, &s3);
        rt_logf("rcamd f%u dist %.0f h %.0f dy %.0f want %.0f %.0f %.0f placed %.0f %.0f %.0f | t %.0f %.0f %.0f reach %.3f last %d solid %d gridt %d hint %d rest %.0f %.0f still %.2f\n", present_count,
                sqrt(ex * ex + ey * ey + ez * ez), sqrt(ex * ex + ez * ez), ey, want_e[0] - t[0], want_e[1] - t[1],
                want_e[2] - t[2], pe2[0] - t[0], pe2[1] - t[1], pe2[2] - t[2], t[0], t[1], t[2], f3, l3, s3,
                rcam_grid(t), (int32_t)mem_r32(cam + 0x80), rcam_rest_h, rcam_rest_dy, rcam_still);
        rt_logf("rcame eye %.2f %.2f %.2f r %.2f dn %.2f dt %.5f\n", rcam_eye[0], rcam_eye[1], rcam_eye[2], rcam_r, rcam_dn, rcam_dt);
    }
    int32_t ne[3] = { (int32_t)lround(rcam_eye[0]), (int32_t)lround(rcam_eye[1]), (int32_t)lround(rcam_eye[2]) };
    for (int i = 0; i < 3; i++) {
        rcam_game[i] = (int32_t)mem_r32(cam + 0x14 + i * 4);
        mem_w32(pe + i * 4, (uint32_t)ne[i]);
        mem_w32(pt + i * 4, (uint32_t)(int32_t)lround(t[i]));
        mem_w32(cam + 0x14 + i * 4, (uint32_t)ne[i]);
        rcam_ours[i] = ne[i];
    }
    rcam_cam = cam;
    /* The original LookAt now aims from the moved eye at the (moved) target. It builds the rotation from the whole-unit
       difference target - eye, so while walking (eye ~4300 away, its distance easing by ~0.1 unit a frame) the x and z
       of that difference stepped by one unit on different frames and the view direction zigzagged by ~0.01 degrees
       frame to frame: the whole picture shifted a pixel back and forth and thin edge-on faces (door frame inner face,
       db 5 doorway, 2026-11-12) flickered; also while the eye settled after a load or a stop. The game's own camera
       does not do this. Fix: after the original, rebuild the same matrix (rows as in 80022210, then MatrixNormal
       800a18a4-style normalise) from the exact direction, so a steady direction gives a steady matrix. Position stays whole units
       (<= 0.5 unit off, invisible). RUGRATS_RCAMEXACT=0 = old. */
    static int exact = -1;
    if (exact < 0) { const char *e = getenv("RUGRATS_RCAMEXACT"); exact = e ? atoi(e) != 0 : 1; }
    if (!exact) return 0;
    uint32_t m = cpu.r[6];
    rcam_in_lookat = 1;
    f_80022210();                /* the original: keeps all its side effects (GTE registers, stack) */
    rcam_in_lookat = 0;
    double f[3] = { t[0] - rcam_eye[0], t[1] - rcam_eye[1], t[2] - rcam_eye[2] };
    double fl = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (fl < 1) return 1;
    for (int a = 0; a < 3; a++) f[a] /= fl;
    double r0[3] = { f[2], 0, -f[0] }, r1[3] = { -f[0] * f[1], f[0] * f[0] + f[2] * f[2], -f[1] * f[2] };
    double r2[3] = { r0[1] * r1[2] - r0[2] * r1[1], r0[2] * r1[0] - r0[0] * r1[2], r0[0] * r1[1] - r0[1] * r1[0] };
    double q0[3] = { r1[1] * r2[2] - r1[2] * r2[1], r1[2] * r2[0] - r1[0] * r2[2], r1[0] * r2[1] - r1[1] * r2[0] };
    double *rows[3] = { q0, r1, r2 };
    int16_t mv[9], gv[9];
    for (int i = 0; i < 3; i++) {
        double l = sqrt(rows[i][0] * rows[i][0] + rows[i][1] * rows[i][1] + rows[i][2] * rows[i][2]);
        if (l < 1e-9) return 1;
        for (int j = 0; j < 3; j++) mv[i * 3 + j] = (int16_t)lround(rows[i][j] / l * 4096.0);
    }
    for (int k = 0; k < 9; k++) { gv[k] = (int16_t)mem_r16(m + (uint32_t)k * 2); mem_w16(m + (uint32_t)k * 2, (uint16_t)mv[k]); }
    if (lgd) rt_logf("rcamm game %d %d %d %d %d %d %d %d %d ours %d %d %d %d %d %d %d %d %d\n", gv[0], gv[1], gv[2], gv[3],
                     gv[4], gv[5], gv[6], gv[7], gv[8], mv[0], mv[1], mv[2], mv[3], mv[4], mv[5], mv[6], mv[7], mv[8]);
    return 1;
}
/* gameplay camera update 8002b3b0(cam, player): the game's own eye back in cam+0x14 before its follow camera runs */
static uint64_t pos_gtime;   /* RUGRATS_POSLOG: game ticks summed since start / load */
int rt_hook_8002b3b0(void) {
    const uint32_t cam = cpu.r[4];
    cam_player = cpu.r[5];
    {   /* debug: RUGRATS_POSLOG=1 logs the player (a1) every game frame: game time (1/300 s), position, facing */
        static int lg = -1;
        if (lg < 0) lg = getenv("RUGRATS_POSLOG") != NULL;
        if (lg) {
            const uint32_t pl = cpu.r[5];
            pos_gtime += mem_r32(cpu.r[28] + GP_TICKS);
            if (pl >= 0x80000000u && pl < 0x80200000u)
                rt_logf("pos t%llu f%u pl %08x %d %d %d yaw %d st %u cam %d %d %d\n", (unsigned long long)pos_gtime, present_count, pl,
                        (int32_t)mem_r32(pl + 0x18), (int32_t)mem_r32(pl + 0x1c), (int32_t)mem_r32(pl + 0x20),
                        (int16_t)mem_r16(pl + 0x24), mem_r8(pl + 0x18d), (int32_t)mem_r32(cam + 0x14),
                        (int32_t)mem_r32(cam + 0x18), (int32_t)mem_r32(cam + 0x1c));
            static int dump = -1;   /* RUGRATS_POSDUMP=<words>: also the player's first words, hex */
            if (dump < 0) { const char *e = getenv("RUGRATS_POSDUMP"); dump = e ? atoi(e) : 0; if (dump > 512) dump = 512; }
            if (dump && pl >= 0x80000000u && pl < 0x80200000u) {
                static char b[512 * 9 + 16]; int m = 0;
                for (int i = 0; i < dump; i++) m += snprintf(b + m, sizeof b - m, " %08x", mem_r32(pl + i * 4));
                rt_logf("posdump t%llu:%s\n", (unsigned long long)pos_gtime, b);
            }
            static int nw = -1; static uint32_t wa[16];   /* RUGRATS_WATCH=<hex addr>,...: those words too, hex */
            if (nw < 0) {
                nw = 0; const char *e = getenv("RUGRATS_WATCH");
                while (e && *e && nw < 16) { char *q; wa[nw] = (uint32_t)strtoul(e, &q, 16); if (q == e) break; nw++; e = *q == ',' ? q + 1 : q; }
            }
            if (nw) {
                char b[16 * 9 + 8]; int m = 0;
                for (int i = 0; i < nw; i++) m += snprintf(b + m, sizeof b - m, " %08x", mem_r32(wa[i] & ~3u));
                rt_logf("watch t%llu:%s\n", (unsigned long long)pos_gtime, b);
            }
        }
    }
    if (rcam_cam && rcam_cam == cam) {
        int same = 1;
        for (int i = 0; i < 3; i++) same &= (int32_t)mem_r32(cam + 0x14 + i * 4) == rcam_ours[i];
        if (same) for (int i = 0; i < 3; i++) mem_w32(cam + 0x14 + i * 4, (uint32_t)rcam_game[i]);
    }
    rcam_cam = 0;
    fc_update(cam);
    fp_update(cam);
    rcam_update(cam);
    return 0;
}
void rcam_state(StateIO *s) {
    if (st_loading(s)) { rcam_have = rcam_h = rcam_rest_h = rcam_still = 0; rcam_recenter = rcam_miss = rcam_r1_prev = 0; }   /* states from before the full port have none of these */
    ST(s, rcam_cam); ST(s, rcam_game); ST(s, rcam_ours); ST(s, rcam_active); ST(s, rcam_az); ST(s, rcam_pitch); ST(s, rcam_idle); ST(s, rcam_w);
    ST(s, rcam_have); ST(s, rcam_eye); ST(s, rcam_h); ST(s, rcam_dy); ST(s, rcam_rest_h); ST(s, rcam_rest_dy); ST(s, rcam_pp);
    ST(s, rcam_still); ST(s, rcam_tprev); ST(s, rcam_r); ST(s, rcam_recenter); ST(s, rcam_miss); ST(s, rcam_r1_prev);
}

/* ---- renderer and GTE (depth classes: studio_render.c; no packet ring) ---- */
int hooks_pkt_room(void) { return 1; }
int hooks_pkt_full(void) { return 0; }
uint32_t hooks_pkt_ring_bytes(void) { return 0; }   /* no draw packet ring in the RAM extension */
uint32_t hooks_gap_fill(uint32_t col) { return col; }
void night_upload(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }

/* ---- F1 menu debug rows (Reptar's), profiling ----------------------------- */
int hooks_golf_holding(void) { return 0; }
int hooks_dbg_pieces(void) { return 0; }
int hooks_dbg_bars(void) { return 0; }
void hooks_dbg_set_pieces(int want) { (void)want; }
void hooks_dbg_set_bars(int want) { (void)want; }

/* ---- disc sectors made by Reptar's level code (never asked: cdrom.c skips them for this game) ---- */
int icm_sector(uint32_t lba, uint8_t *out) { (void)lba; (void)out; return 0; }
int hub_sector(uint32_t lba, uint8_t *out) { (void)lba; (void)out; return 0; }
int crbath_sector(uint32_t lba, uint8_t *out) { (void)lba; (void)out; return 0; }
int garage_sector(uint32_t lba, uint8_t *out) { (void)lba; (void)out; return 0; }
int hubrooms_on(void) { return 0; }

/* ---- mods (mods.c names Reptar's file / text tables; none for this game yet) ---- */
void tex_init(int dump);
void mods_init(const char *exe_dir, const char *ini) { (void)exe_dir; (void)ini; }
void mods_disc_init(void) {}
void mods_tex_init(int dump) { tex_init(dump); }   /* texture packs still start (texpack.c) */
void mods_boot(void) {}
int mods_sector(uint32_t lba, uint8_t *out) { (void)lba; (void)out; return 0; }
int mods_ram_live(void) { return 0; }
void mods_state(StateIO *s) { (void)s; }
int mods_count(void) { return 0; }
int mods_active(void) { return 0; }
int mods_enabled(int i) { (void)i; return 0; }
int mods_toggle(int i) { (void)i; return 0; }
void mods_save(void) {}
const char *mods_dir(void) { return ""; }
const char *mods_name(int i) { (void)i; return ""; }
const char *mods_author(int i) { (void)i; return ""; }
const char *mods_desc(int i) { (void)i; return ""; }
const char *mods_version(int i) { (void)i; return ""; }
const char *mods_error(int i) { (void)i; return NULL; }
void mods_summary(int i, char *out, int n) { (void)i; if (n > 0) out[0] = 0; }
