/* Hub World: an unused line of Tommy's gets a place in the house (part of Unused Hub Lines, opt.voice_hub, and
   Restored Lines); included by hooks.c. User, 2026-12-25.
   The game's own talking objects in the house (TV, doghouse, sandbox, ...) sit in the proximity list with enter
   callback 8004d0f0 and leave callback 8004d160: the checker 80072d38 measures the flat distance to the player against
   obj+160; within it, and in the player's room, 8004d0f0 sets the object's "inside" bit and asks the voice player
   8008da4c for id obj+0x94, once; beyond it 8004d160 clears the bit. The voice player drops the request while another
   line plays, and says a line without table flag 2 once per visit (played bit, gp+0x778).
   Line 200 ("... monster dog next door") has no such object, so the same check is made here, at the same place in the
   game's frame, against the backyard's back fence (z 46080, the whole width of the yard, rooms 37..41 and 24; Tommy gets
   to z 44624 at the hedges, 45725 in the gaps between them), with the level entrances' range. Its place in the timed hub
   chatter is given up (restore_allowed). RUGRATS_VOXLOG=1 logs it. */
static const struct { uint16_t line; int8_t room; int32_t x0, x1, z, range; } hub_line[] = {
    { 200, -1, -6144, 54272, 46080, 2500 },      /* along the back fence; only the yard is within range, so no room check */
    { 29, 16, 20519, 20519, -10013, 2500 },    /* the front door (object 121); table flag 2 = every time he comes near */
};
#define HUB_LINES ((int)(sizeof hub_line / sizeof hub_line[0]))
#define HUB_CLIMB 196u                      /* said now and then when he climbs / jumps (hub_moves_frame) */
#define HUB_JUMP 225u
static int hub_line_placed(unsigned id) {
    if (id == HUB_CLIMB || id == HUB_JUMP) return 1;
    for (int i = 0; i < HUB_LINES; i++) if (hub_line[i].line == id) return 1;
    return 0;
}
/* Walking up to Spike in the backyard: Tommy says 159 or 193 (user, 2026-12-25; the game itself only uses them in his
   action 800601e4). Spike = the hub object with enter callback 80083f24. He notices Tommy from far off, follows him and
   makes his own sounds (1109..1122) on the same voice player every few seconds, so other than at the fence: the line
   waits for a gap while Tommy stays near, and the next one needs them apart (SPIKE_FAR) and 20 s of game time. First pick
   random, then in turn; golf_say clears the played bit, so both can repeat. */
#define SPIKE_NEAR 2000.0
#define SPIKE_FAR 4000.0
static int golf_say(unsigned id);
static void hub_spike_frame(int on, int log) {
    static int said, turn = -1;
    static int32_t gap;
    if (!on) { said = 0; gap = 0; return; }
    const int32_t dt = (int32_t)mem_r32(0x800C3F1Cu);          /* 1/300 s */
    if (gap > 0 && dt > 0 && dt < 3000) gap -= dt;
    const uint32_t P = 0x800E2B48u;
    if ((int32_t)mem_r32(P + 32) < 23552) { said = 0; return; }   /* not in the yard */
    uint32_t o = 0;
    int g = 0;
    for (uint32_t n = mem_r32(0x800C4C24u); n && g < 512; n = mem_r32(n + 4), g++) {
        const uint32_t q = mem_r32(n + 8);
        if (q && mem_r32(q + 72) == 0x80083f24u) { o = q; break; }
    }
    if (!o) return;
    const double dx = (double)(int32_t)mem_r32(P + 24) - (int32_t)mem_r32(o + 24);
    const double dz = (double)(int32_t)mem_r32(P + 32) - (int32_t)mem_r32(o + 32), d2 = dx * dx + dz * dz;
    if (d2 > SPIKE_FAR * SPIKE_FAR) said = 0;
    if (said || gap > 0 || d2 > SPIKE_NEAR * SPIKE_NEAR) return;
    const int16_t st = (int16_t)mem_r16(cpu.r[28] + 0x758);
    if (st != 0 && st != 9) return;                             /* a line or one of his sounds is playing: wait */
    if (turn < 0) turn = (int)(time(NULL) & 1);
    const unsigned id = turn ? 193 : 159;
    if (log) rt_logf("vox hub: near Spike, line %u\n", id);
    if (!golf_say(id)) return;
    turn ^= 1; said = 1; gap = 20 * 300;
}
/* Climbing something: 5% for line 196; jumping: 5% for 225 (user, 2026-12-25). Player state obj+0x18d: 5 = jump (standing
   and running; 4 = fall, 10 = landing), 6 = climb. Every stair is a climb of its own (12 per flight, idle / walk between
   them), so a climb within 1.5 s of the last one belongs to it and gets no new chance. Nothing if a line is playing; both
   can repeat (golf_say). RUGRATS_HUBCHANCE=<percent> (tests). */
static void hub_moves_frame(int on, int log) {
    static uint8_t last;
    static int32_t since = 1 << 20;                            /* game time since the last climb, 1/300 s */
    static uint32_t rng;
    static int pct = -1;
    if (pct < 0) { const char *e = getenv("RUGRATS_HUBCHANCE"); pct = e ? atoi(e) : 5; rng = (uint32_t)time(NULL) * 2654435761u | 1u; }
    const uint8_t st = mem_r8(0x800E2B48u + 0x18d), was = last;
    const int32_t dt = (int32_t)mem_r32(0x800C3F1Cu);
    last = st;
    if (dt > 0 && dt < 3000 && since < (1 << 20)) since += dt;
    const int32_t gap = since;
    if (st == 6) since = 0;
    if (!on || st == was || (st != 5 && st != 6) || (st == 6 && gap < 450)) return;
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    const int hit = (int)((rng >> 8) % 100u) < pct;
    if (log) rt_logf("vox hub: %s, %s\n", st == 5 ? "jump" : "climb", hit ? "line" : "no line");
    if (hit) golf_say(st == 5 ? HUB_JUMP : HUB_CLIMB);
}
static void hub_lines_frame(void) {
    static uint8_t in[HUB_LINES];
    static int log = -1;
    if (log < 0) log = getenv("RUGRATS_VOXLOG") != NULL;
    const int on = opt.voice_restore && opt.voice_hub && mem_r32(0x800C5678u) == 1 && mem_r8(0x800C5699u) != 1;
    hub_spike_frame(on, log);
    hub_moves_frame(on, log);
    const uint32_t P = 0x800E2B48u;
    for (int i = 0; i < HUB_LINES; i++) {
        if (!on) { in[i] = 0; continue; }
        const double x = (int32_t)mem_r32(P + 24), dz = (double)(int32_t)mem_r32(P + 32) - hub_line[i].z;
        const double dx = x < hub_line[i].x0 ? x - hub_line[i].x0 : x > hub_line[i].x1 ? x - hub_line[i].x1 : 0;
        const double r = hub_line[i].range;
        if (dx * dx + dz * dz > r * r) { in[i] = 0; continue; }
        if (in[i] || (hub_line[i].room >= 0 && mem_r8(P + 59) != hub_line[i].room)) continue;
        in[i] = 1;
        if (log) rt_logf("vox hub: near the place of line %u\n", hub_line[i].line);
        uint32_t save[32], hi = cpu.hi, lo = cpu.lo;
        memcpy(save, cpu.r, sizeof save);
        cpu.r[4] = hub_line[i].line;
        f_8008da4c();
        memcpy(cpu.r, save, sizeof save);
        cpu.hi = hi; cpu.lo = lo;
    }
}
