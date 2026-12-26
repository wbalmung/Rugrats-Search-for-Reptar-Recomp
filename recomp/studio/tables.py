"""Rugrats: Studio Tour (USA, SLUS-00880): the recompiler's tables for its program (tools/recomp.py use_game).

Same names and meaning as the tables at the top of tools/recomp.py, which are Search for Reptar's and never apply
here. Every address is Studio Tour's own. Hooks so far (the game boots, plays and saves to the card without
any): high frame rate (pacing, time step, flips, timers, proximity, frame-counter clocks, collision probe, turn step, turn rate; kart steering,
ramp jumps, start boost and step, wall slide, golf meter),
widescreen, right-stick camera, movies, the level loop for Level Select, the F1 options (studio_opts.c) and depth
classes for the renderer (studio_render.c).
Function matches against Reptar's hooks (for porting them): recomp/TECHNICAL.md "Studio Tour".
"""

# address -> purpose: the function starts with `if (rt_hook_XXXXXXXX()) return;` (studio/studio_hooks.c)
HOOKS = {
    0x8001d4bc: "frame pacing (Reptar 8001ceb4, exact match): one game frame per present in gameplay, save state safe "
                "point, RUGRATS_CHAINLOG",
    0x8001d450: "set game time step (Reptar 8001ce48): virtual time that really passed (high fps)",
    0x8001dba4: "poll: buffer flip done? (Reptar 8001d3c4): flips at once above 60 fps",
    0x8001d888: "vblank frame callback (Reptar 8001d0d8): run by the pacing hook above 60 fps",
    0x8009cbdc: "libetc v_wait (Reptar 8009b0c0): native wait for the vblank outside gameplay",
    0x800a2224: "ReadGeomScreen (Reptar 8009fd08): widescreen squeezes the portal corners before the CPU projection",
    0x80031bf8: "object visibility test (Reptar 80031834): native, widescreen squeezes the CPU-projected centre/radius",
    0x80022210: "LookAt(eye*, target*, matrix*) (Reptar 800211e8): right-stick camera orbits the gameplay camera's eye",
    0x8002b3b0: "gameplay camera update(cam, player) (role of Reptar 8002953c): right-stick camera puts the game's eye back",
    0x800722ec: "movie player entry (Reptar 8008b448): marks a movie playing (4:3 picture, hooks_max_aspect)",
    0x80066550: "timer list (1/30 s callbacks) (Reptar 80072bf0): native pass, callbacks see the time since they fired",
    0x80066698: "proximity checker (Reptar 80072d38): incremental pass at the PS1's 30 Hz game rate",
    0x80030174: "uses the frame counter's bit 4 as a clock: 30 Hz count at high fps",
    0x80098548: "uses the frame counter's bit 3 as a clock: 30 Hz count at high fps",
    0x80073f94: "eye blink (Reptar 80075698): steps at the PS1's 30 Hz game rate",
    0x80017f40: "level loop: runs one level, returns the next (Level Select)",
    0x80019894: "disc file reader (id in a0): RUGRATS_FILELOG / RUGRATS_FILESLOT (debug)",
    0x80019b3c: "disc file reader (id in a0): RUGRATS_FILELOG / RUGRATS_FILESLOT (debug)",
    0x80019e8c: "disc file reader (id in a0): RUGRATS_FILELOG / RUGRATS_FILESLOT (debug)",
    0x8001a150: "disc file reader (id in a0): RUGRATS_FILELOG / RUGRATS_FILESLOT (debug)",
    0x80088790: "kart steering (heading += f(stick, rate) / 45 or / 768): remainder carried at high fps",
    0x80085c94: "kart takeoff check (ramp jump): PS1 look-ahead and launch angle at high fps",
    0x800862ac: "kart flight step: the first-frame ground snap lasts the PS1's first 10 ticks",
    0x80088ef0: "kart acceleration: the start boost counter (gp+0xcd0, 128 frames) counts PS1 frames",
    0x8008489c: "kart step: worked out for the PS1's 10 ticks, handed out by ticks at high fps",
    0x8005e394: "wall slide probe (from 80054900): remembers a kart's working slide (slide finish)",
    0x80083aa8: "kart update (obj+0x40, with its collision obj+0x270): PS1 steps of 10 ticks at high fps, drawn eased",
    0x80091b50: "boat update (obj+0x40, race db 36): PS1 steps of 10 ticks at high fps, drawn eased",
    0x80091fd4: "boat update (obj+0x40, race db 37): PS1 steps of 10 ticks at high fps, drawn eased",
    0x800936b8: "shooter update (obj+0x40, stages 38 / 40 / 41 / 53): PS1 steps of 10 ticks, crosshair drawn eased",
    0x8008d804: "body list (gp+0x808; the golf ball): PS1 steps of 10 ticks at high fps, positions drawn eased",
    0x8008d374: "one body's step (from 8008d804): notes its position before and after, for the easing",
    0x8005d74c: "player collision probe (Reptar 80064a34): looks at least the PS1's 10 ticks ahead",
    # studio_opts.c
    0x8001f428: "depth of a model / part: First Person Camera (player's own draw 80032554)",
    0x8004be40: "skeleton update: First Person Camera (player's own draw)",
    0x80010084: "model renderer: First Person Camera leaves out the head and near parts",
    0x8009120c: "boot still (picture, seconds) (Reptar 80030010): Skip intro",
    0x80071fc4: "boot logo movie wrapper (Reptar 8008b230): Skip intro",
    0x8002515c: "GTE point projector (Reptar 8002407c): HUD quads drawn without the widescreen squeeze",
    0x8002ff2c: "queue a text entry: controller screen arrows follow the 3D controller in widescreen",
    0x8001af5c: "pad decoder (Reptar 8001acc0): Analog Movement, Skip scenes with",
    0x80067254: "vector length (Reptar 80076784): near-full stick counts as full (walk animation)",
    0x800529d4: "player movement (Reptar 8005be24): Golf aim speed, aim lock, camera-cut latch",
    0x8002d3a0: "room holding a point (Reptar 8002b660): no eye clamp for the freecam",
    0x80019d70: "scene stream CD callback (Reptar 80019c88): packet arrival times",
    0x80075ff8: "scene packet fetch (Reptar 8007412c): Smooth Cutscenes, padding sectors",
    # studio_render.c
    0x800112a8: "room geometry renderer (Reptar 80010e14): GTE depth kind DCLS_ROOM",
    0x80032184: "world object draw (Reptar 80031b84): GTE depth kind DCLS_OBJ",
    0x80032554: "world object draw, multi-part (Reptar 8003205c): GTE depth kind DCLS_OBJ",
    0x800127ac: "room triangle 2D split (Reptar 800120fc): midpoints get their ends' depth",
    0x80011e24: "room quad 2D split (Reptar 80011854): midpoints get their ends' depth",
    0x80011ff8: "room quad split texture coordinates (Reptar 80011a28): exact fractions",
    0x8001174c: "room tri face setup (Reptar 800112dc): faces reaching behind the camera, whole faces with perspective",
    0x80011838: "room quad face setup (Reptar 800113c8): same as 8001174c",
    0x800101f8: "mesh tri face setup (Reptar 80010174): faces reaching behind the camera",
    0x80010360: "mesh quad face setup (Reptar 800102dc): same as 800101f8",
}
STEP_HOOKS = {      # addiu address -> purpose: rt = rs + rt_step_XXXXXXXX(imm)
    0x8007d020: "golf power meter going back (8007cf0c): PS1 speed at any frame rate",
    0x8007d024: "golf power meter filling (8007cf0c): PS1 speed at any frame rate",
}
LOAD_HOOKS = {      # load address -> purpose: the loaded value goes through rt_load_XXXXXXXX(v)
    0x80090254: "stage countdown 8009022c: the frame's ticks (Disable Stage Timers)",
    0x800532a8: "player movement (Reptar 8005c798): stop-and-turn rule while circling the stick",
    0x800532fc: "player movement 800529d4 (Reptar 8005be24): ticks for the turn step, at least the PS1's 10",
    0x80051698: "facing ease 8005165c: the most it turns a call (gp+0x3b8, 114) scaled by ticks, remainder carried",
    0x800516d8: "facing ease 8005165c: the same limit, read again for left turns",
    0x80084ce4: "turn rate table[ticks] (kart 80084cac): remainder carried at high fps",
    0x80084ed0: "kart wall-hit flag before the bounce (80084cac): a slide is finished past a small wall step at high fps",
    0x8008512c: "turn rate table[ticks] (kart 800850f4): remainder carried at high fps",
    0x800859ec: "turn rate table[ticks] (kart 800859b0): remainder carried at high fps",
    0x80052a5c: "turn rate table[ticks] (on foot 800529d4): remainder carried at high fps",
    0x8006ba2c: "turn rate table[ticks] (8006b968): remainder carried at high fps",
    0x8006bd7c: "turn rate table[ticks] (8006bd34): remainder carried at high fps",
    0x800949f0: "turn rate table[ticks] (80094984): remainder carried at high fps",
}
RESUME_POINTS = []  # (Reptar's fixed chain; not used here)
# Save states resume any call chain: the game waits for its frames from many nested places (cutscene scripts, menus,
# gameplay), so every call's return point is a resume point (tools/recomp.py RESUME_ANY, runtime/savestate.c).
RESUME_ANY = True
# gpu.c sub-pixel tags: the lw / sw that copy projected points (studio/tagsites.txt, made like tools/tagsites.txt)
TAG_SITES = {int(l.split("#")[0], 16) for l in open(__file__.replace("tables.py", "tagsites.txt")) if l.split("#")[0].strip()}
TAG_RANGE = (0x800112a8, 0x80012f10)   # the room renderer and its split routines (Reptar 80010e14..80012820)
