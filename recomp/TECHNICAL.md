# Technical notes

How the port works inside, what is known about the two games, and which mistakes are easy to repeat. For people who want
to change the port, write a mod that needs more than [MODDING.md](MODDING.md) covers, or do the same for another PS1 game.

Building, options and debug switches are in [README.md](README.md). This file holds only our own findings: descriptions,
addresses and layouts, never the game's code or data. You need your own disc for everything here.

- [Conventions](#conventions)
- [How the recompiler works](#how-the-recompiler-works)
- [How the runtime works](#how-the-runtime-works)
- [High frame rate: the patterns that break](#high-frame-rate-the-patterns-that-break)
- [Widescreen and culling](#widescreen-and-culling)
- [Rendering notes](#rendering-notes)
- [Search for Reptar: game facts](#search-for-reptar-game-facts)
- [File formats](#file-formats)
- [Cut levels](#cut-levels)
- [Bugs in the original game](#bugs-in-the-original-game)
- [Studio Tour](#studio-tour)
- [Finding out more](#finding-out-more)
- [Open items](#open-items)

## Conventions

- Addresses are guest (PS1) addresses of the **USA** disc, in hex. `8001ceb4` is a function, `0x800C4918` a variable.
  Other discs of Reptar shift them: see "The European discs" in README.md.
- `gp+N` is an offset (decimal unless it has `0x`) from the game's global pointer: `0x800C3E80` in Search for Reptar,
  `0x800C7138` in Studio Tour. `obj+N` is an offset into an object. `ra` is the return address, so "hook X, ra Y" means
  "X, only when called from Y".
- **db** = database = level number.
- **tick** = 1/300 s of game time. One PS1 frame of gameplay at 30 fps is 10 ticks.
- **4.12** = fixed point, 4096 = 1.0.
- What was seen in tests is stated plainly; guesses say so. Notes age: check an address against the code before you
  build on it.

## How the recompiler works

`tools/recomp.py` translates the boot program's MIPS code to C ahead of time. `tools/recomp.c` is the same thing in C for
machines without Python; both must give the same output.

**It works well for these games because all code is in the one boot program.** Neither game loads code overlays. For a
game with overlays each overlay would have to be found and translated too.

- Every discovered entry becomes one C function without arguments. Registers live in a global CPU struct.
- `jal` is a C call, `jr ra` is `return`, `jalr` and any other `jr` go through `rt_dispatch(address)`, a binary search in
  the function table. BIOS stubs become `bios_call(table, function)`.
- Delay slots: the branch condition is worked out first, then the slot runs, then the branch is taken. Load delays are
  ignored.
- A backward branch emits `RT_POLL`, which advances virtual time and lets events and interrupts run. A function starts with
  `RT_ENTER` for the same reason.

### Finding the functions

Recursive descent from: the entry point and `jal` targets, BIOS stubs, the return points after `setjmp` calls (the BIOS
exception exit comes back there), code pointers built with `lui` / `addiu`, and words in the data that look like the start of
a function.

Lessons:

- Take **every** `lui` / `addiu` code pointer as an entry, even one inside another function. Splitting a function at an
  extra entry is safe: it becomes a tail call.
- An entry in the middle of a loop gets a body that also contains code *below* the entry. The emitter writes code in address
  order, so such a function must begin with a jump to its real entry.
- Jump tables: constants are tracked over the 64 instructions before the `jr`. The table's base can sit in a saved register
  that was loaded long before.
- A branch into a delay slot must also explore the code after the slot.
- `dispatch to unknown code address X` means discovery missed a path. Find out how X is reached and fix discovery; don't
  special-case X.

### Hooks

Tables near the top of `recomp.py` (for Studio Tour: `studio/tables.py`):

| Table | What it does |
|---|---|
| `HOOKS` | the function first calls `rt_hook_<address>()`; if that returns 1, the original body is skipped |
| `STEP_HOOKS` | an `addiu rt, rs, imm` adds what `rt_step_<address>(imm)` returns instead of `imm` |
| `LOAD_HOOKS` | the value of one load instruction goes through `rt_load_<address>` |
| `RESUME_POINTS` | extra entries where a save state continues. Never remove one: old states need them |
| `TAG_SITES` | places where the renderer needs to know what kind of thing is being drawn |

When they change, `recomp.c` needs the same tables (README.md, "Pipeline"); `release_check.py` refuses a commit while they
differ.

## How the runtime works

**Virtual time.** `cpu.cycles` is the only clock the game sees. The CPU overclock setting scales every device's timing, so
the game gets more CPU per real second while video, audio and CD stay in real time.

One-shot events use `sched()`, which counts from now. **Periodic events (vblank, present) must use `sched_periodic()`**,
which counts from when the last one was due. Otherwise each one slips by the lateness of the poll that ran it, by a
different amount per frame rate, and the game clock drifts from the audio.

**Interrupts** are delivered only at `RT_POLL` / `RT_ENTER`. The order is: the handler chains the game installed, the BIOS's own
acknowledgements, then the game's custom exit through a C `setjmp` / `longjmp`.

**Presenting is separate from the vblank.** The game's vblank stays at 60 Hz; the present event runs at the chosen frame
rate. If the PC can't keep up, the present rate drops, never the game speed or the audio.

**Windows presentation:** `Present` with an interval of 2 or more does not hold back a windowed flip-model swap chain: the
game ran 22% fast at 72 fps on a 144 Hz screen. Use interval 1 or pace by the clock.

**Save states** (Reptar) are taken only at the start of the frame pacing function `8001ceb4`, and only when the guest call
chain is the known one from the gameplay loop. Loading puts everything back and carries on from there. Every field is stored by
name, so new fields are safe and old states keep loading; never reuse a name. Studio Tour needs a different way, see below.

### Hardware details that mattered

- **Byte and halfword writes to DMA registers must merge into the 32-bit register.** Sony's CD library switches the CD
  DMA interrupt on for a movie frame's last sector with a single byte write. Dropping it ended every movie after 4 frames.
- The CD interrupt is level-triggered: raise it again when the enable register is written. The BIOS leaves the enable at
  0x1F.
- The pad's ACK comes **delayed** and can be read **once**.
- A digital pad must **not** ACK the DualShock probe commands (0x43 / 0x45), or the game says "No Controller".
- GTE screen coordinates (RTPS / RTPT) come from the full-precision sum, then saturate to -0x400..0x3FF. Only the MAC0
  register sees the 32-bit value. Wrapping first puts points behind the camera on the wrong side of the screen.
- Sony's `VSync` wait gives up after a fixed number of loop passes. A fast virtual CPU reaches that before the vblank,
  so the wait (`8009b0c0`) is native and advances virtual time instead.
- Search for Reptar never uses the SPU's reverb. The library code is linked but nothing calls it.

## High frame rate: the patterns that break

The game multiplies most movement by the ticks of the last frame, so it was built for a varying frame rate. Everything
that doesn't is a bug at high frame rates. These are all the kinds found so far; look for them first when something is too
fast, too slow or flickers.

1. **A fixed step every game frame.** Runs N times too fast at N times the frame rate (golf aim, power meter). Fix:
   `STEP_HOOKS`, or run the code on a 30 Hz clock and carry the fraction.
2. **Drawing from a timer callback.** The timer list (`80072bf0`) fires every 1/30 s, so what a callback draws is missing from the
   frames in between and flickers (level name labels, door texts in Studio Tour). Fix: repeat it until the timer fires again.
3. **Moving by ticks in a timer callback.** The callback reads *this frame's* ticks but runs only every 1/30 s: a quarter of
   the speed at 120 fps. Fix: give each callback the time since that timer last fired.
4. **Blinking by the frame counter** (`0x800C3F24`). Give it a 30 Hz count. Careful: most readers of the counter only use
   it as a "drawn this frame" stamp, and faking it there hides things.
5. **A sound started from a per-frame state.** The sound starts again every frame and piles up. Fix: a minimum gap in game
   time.
6. **Movement in a timer callback looks jerky** even when its speed is right, because it changes on one frame in four.
   Elevators and characters are drawn eased between two fires; the game's own state must stay untouched.
7. **A random or counting animation per frame** (eye blinks). Run it on a 30 Hz clock.
8. **Looking ahead by speed x ticks.** Collision probes reach `speed x ticks` ahead, so at high frame rates they look less
   far: characters stop dead where they used to climb, a ramp jump turns into a hop. Fix: give the probe at least 10 ticks.
9. **Rounding toward zero every step.** With 2 or 3 ticks a small sideways part of the movement is cut to nothing. Fix:
   work it out for 10 ticks and hand it out in parts.
10. **Friction or collision once per call** while the distance is scaled by ticks. A golf ball rolled four times as far at
    120 fps.

When several of these meet in one system, patching each formula is a losing game. For Studio Tour's karts, boats, golf
ball and crosshair the whole update runs in **steps of 10 ticks, as on the PS1, and only the drawn position is eased**
between steps. That fixed at once what separate patches had only made better.

Ways to check: run the same input at 30, 60, 120 and 144 fps from one save state and compare positions at equal game time.
Expect small differences: 30 fps rounds each button press to 10 ticks, so a turn can start one step later and a wall may then
send the two runs apart. That is input timing, not speed.

## Widescreen and culling

Widescreen squeezes X by 3/4 in the GTE and shows the picture wider. The trouble is that **the game also projects points on
the CPU**, without that squeeze, and decides from those what is visible. Things vanish at the sides of the picture.

How the game draws a room: `80033ac4` walks from the camera's room through portals (doorways), breadth first.
`80033278` tests one portal and gives the room behind it that portal's screen rectangle. Room pieces and objects are then
culled against their room's rectangle (`80032cf4`, `80031834`).

| Problem | What the port does |
|---|---|
| Portal corners and object spheres are projected without the squeeze | the same 3/4 is applied (hooks on `8009fd08` and `80031834`) |
| Objects beside the camera are skipped by a depth test | objects past the side of the 4:3 view get the sphere test instead |
| A big object near the camera is dropped with one end on screen | the sphere is measured against the real edge of the view |
| Geometry in front of its own doorway pops in | the first portal test is widened a little |
| The camera hangs outside its room, or looks over a wall | rooms on screen are passed even when their doorway isn't |
| Far scenery warps at the sides | X is projected from the value before the GTE saturates it |

**Be careful with passing extra rooms.** The room queue holds about 65 entries and the primitive buffer is limited. Letting
every portal through overflowed them: garbage or a black picture, for good. Each rule above has a limit for that reason.

Cutscenes were framed for 4:3, so some props just outside the frame were never put in place. Those keep the original cull
(`cutscene_prop` in `hooks.c`).

Room table: pointer at `0x800C4A8C`, 0x70 bytes a room: origin +0, box min +0x10, box max +0x20, portal count +0x30, portal array
+0x34 (48 bytes each: four corners relative to the room, flags +6, neighbour room +14).

## Rendering notes

- The native 1024x512 VRAM is what the game can read back; a second, larger copy is what you see. The CPU draws into the
  native one only where the game reads it.
- Any write to native VRAM must first flush batched drawing that still reads that area, textures and palettes included.
- Blend modes 0, 1 and 3 use dual-source blending. Mode 2 (subtract) needs two draws.
- Not emulated: the mask *check* bit (logged when a game uses it; not seen so far).
- Every pass must set its own GPU state. Studio Tour's sky went missing because one pass relied on what the previous one had
  bound, and a present between two batches changed the order.
- **Sub-pixel positions:** the GTE keeps the fraction it would drop, in a table keyed by the packed screen position. The renderer
  looks each vertex up again. Corners shared by two polygons find the same entry, so no cracks open between them.
- With MSAA, screen-aligned rectangles must not be shifted by half a pixel, or their border covers only half of the samples.
- Keep the single-sample shaders separate from the MSAA ones. Even a branch that is never taken changed about 100 pixels a
  frame, because the compiler reordered the arithmetic.

## Search for Reptar: game facts

Boot program `SLUS_006.50`, loaded at `0x80010000`, entry `0x800977E8`. Sony PsyQ libraries of 1997-98. About 2,500
functions. It uses 40 BIOS functions and reads the pad itself over the serial port, not through the BIOS.

### Main loop and time

| Address | What |
|---|---|
| `80017c0c` | main loop: runs one level after the other |
| `80018c38` | level loop: returns the next db, or -1 |
| `0x800C5678` | current db, +4 the previous one; start of the progress block |
| `0x800C4918` | the level loop ends when a db is written here |
| `800781f8(obj, db)` | leave the level for db (what doors call) |
| `8001ceb4(last, min, max)` | frame pacing |
| `8001ce48(delta)` | time step: `gp+156` ticks, `gp+160` seconds (4.12), a ring of recent ticks at `0x800CE0B8` |
| `8001d0d8`, `8001d3c4`, `8001d440` | vblank callback with the buffer flip, "flip done?", wait for the flip |
| `80072bf0`, `80072b48(obj, period)` | run the timer list (head `0x800C43B8`), add a timer |
| `80077864(msg)` | damage event: object +4, other object +0x10, amount +0x14 |

Movement code reads the ticks far more often than the seconds. Menus and the in-engine cutscenes come through other
callers of the pacing function; only gameplay may run faster. Cutscenes are paced by the CD at 18.75 packets a second.

### Player and objects

Player object: `0x800E2B48`.

| Offset | What |
|---|---|
| `+0x18` / `+0x1c` / `+0x20` | position x / y / z |
| `+0x24` | facing (4096 = full turn) |
| `+0x44` | timer callback |
| `+0x54` | Triangle handler |
| `+0x178`, `+0x184` | move direction (4.12), speed |
| `+0x18c`, `+0x18d` | requested and current state |
| `+0x1a4` | health, 0..255 |

Player states: 0 idle, 1 slow walk, 2 walk, 4 fall, 6 ledge hop, 9 bumped into something, 10 land, 12 use. Golf: 14 aim and
meter, 15 swing.

- Collision probe: `80064a34(obj, mode)`, three rays along the move direction, at the centre and two corners.
- Entrances in the house are ordinary objects with the db at obj+108. A list of things near the player (`80072d38`) shows
  and removes their labels.
- **Analog movement is in the game already.** It supports a DualShock in analog mode, but takes the larger of d-pad and
  stick per axis, so even a real one snaps toward 8 directions.
- Animations: an id goes through static tables to slots in the level's ANM file, those point into FRM. **An animation the level
  doesn't define makes the player `80056834` loop forever**, which looks like a crash.

### Levels

| db | Level |
|---|---|
| 0 | logos and title |
| 1 | Pickles' Home (the hub) |
| 2 | Grandpa's Teeth |
| 3 | Incident on Aisle 7 |
| 4 | 7 Voyages of Cynthia |
| 5 | Visitors from Outer Space |
| 6 | Toy Palace |
| 7 | Reptar 2010, the final level |
| 8 | Ice Cream Mountain's own slot: a leftover, see Cut levels. Its voice bank is used by the golf holes |
| 9 / 14 | The Mysterious Mr. Friend / The Return of Mr. Friend |
| 10 | Chuckie's Glasses |
| 11 | Circus Angelicus |
| 12 | Let There Be Light |
| 13 | Cookie Race |
| 15 / 17 / 20 / 21 | bonus stages: Mirrorland, Gold Rush, No More Cookies, Touchdown Tommy |
| 16 | Training Level |
| 18 | Egg Hunt |
| 19 / 22 | cut levels |
| 23-31 | mini golf |

Clearing a level the first time sets its bit in `0x800C56B0`. The 2nd, 3rd, 5th and 7th of the levels 2-6 and 8-12 lead to a
bonus stage instead of the hub, once each.

Mini golf course order, hole 1 to 9: db 25, 28, 24, 29, 23, 30, 26, 31, 27. The golf character (player+0x15c) is 1 Tommy, 2 Chuckie,
3 Angelica, 4 Lil, 5 Phil, which is not the numbering other levels use.

### Sound

- Voices are asked for by id. `8008ddfc` looks the id up in the **current level's** table only, and an id under 2040 is noted as
  played.
- Every stretch of audio in the voice files belongs to a table entry: nothing is hidden outside the tables.
- Ids can be computed, listed in tables or set by level data. A search for literals near the call misses many: a first survey
  counted 160 unused ids, 44 of which the game does ask for. 116 are left (list in `hooks.c`, Restored Lines).
- In the circus, line 762 has no call, list or trigger at all. Our reading is that it belonged to hitting the trike target; the port plays
  it there.

## File formats

All numbers are little-endian. `u16` is an unsigned 16-bit number, `s16` a signed one.

**Level folder** `DATA/DBnn/`: textures (`A.RAW`), animations (`ANM`, `FRM`, `ROT`), skeletons (`HIE`), object placement
(`LP`), models (`MOD`), the map (`LEVELnn.BIN`), collision (`LEVELnn.COL`), `TEXPOS`, `SPEECHTB`. The game finds files by number in
one table at `0x800B2C40` ({sector, size} per file), and movies by sector in a table at `0x800BAE4C`. File number = base + db:
MOD 242, ANM 274, FRM 306, ROT 338, HIE 370, LP 402, LEVEL 434, COL 466.

**`SPEECHTB.DAT`** (voice table):

- `u16` count, `u16` 0
- count x `u16`: id in the low 12 bits, starting flags in the high 4, then padding to 4 bytes
- count x {`u16` offset, `u8` length, `u8` channel - 1}

The clip is in `DATA/SOUND/XA/DBnn.ISF`, 8 interleaved XA channels: it starts at the file's sector + offset - 8, is length x 8 sectors
long and plays for length x 8 / 150 seconds.

**`LEVELnn.BIN`**, in order: count + 56-byte records (0 of them), count + 48-byte portals, count + 24-byte records (0 of
them), count + 112-byte rooms, a byte count and list per room, padding to 4, the size of each room's mesh, the meshes, then
count + 12-byte texture entries. Polygons name their texture by its number in that last table.

**Room mesh section:** a 28-byte header (vertex count at +20, face list offset at +24), 12-byte vertices (`s16` x, y, z, then
colour), face groups {`u16` type, `u16` count}: 97 = quads, 96 = triangles.

**`LEVELnn.COL`:** a grid of columns, each a list of 8-byte cells: floor, floor slope, ceiling, ceiling slope, 0, shade, flags (1 =
last cell, 4 = no ceiling), room.

**`LP`:** `u32` count, then 96 bytes per object: type, id, position, rotation. Tommy is type 1, id 11.

**Animations** (`ANM`, `FRM`, `ROT`; read by `tools/posekit.html`):

- `ANM`: 1280 slots x {`u16` first frame (0xFFFF = none), `u16` frames}.
- `FRM`: {`u16` event, `u16` time, `u16` first ROT entry, `u16` entries}. The time is how long the blend *into* that frame takes, in
  1/60 s; the loader multiplies it by 5 and the game counts at 300 per second.
- `ROT`: 8 bytes, a bone number and a rotation (4096 = 1), or a movement of the whole body (first word, bit 29).
- An action number picks a row of **four slots that play together**: legs, right arm, left arm, body and head. -1 = that part is
  left alone. The tables are in the exe, per skeleton; a table of flags per action comes right before Tommy's (1 = ends, 2 = loop,
  4 = back and forth, 8 = stop on the last frame, 0x20 = the movement entries move the character).
- A character's position is its first joint (the hip). The game does not add the root offset stored in the skeleton.

The older format on the disc for Ice Cream Mountain is described at the top of `runtime/icecream.c`.

## Cut levels

Three levels are partly on the disc but can't be reached in the released game. Level Select restores them from the player's own
disc.

**Be Bad (db 19).** Map, collision, textures and object placement are there; models, animations, sound and voice are not, and all
its file numbers are empty.

- It borrows models and animations from the Training Level (db 16). Others load as well but lack the stair animations, and
  Tommy then freezes on the first step (see Animations above).
- The game set it up like the multiplayer levels, with a camera that single player never fills in. The port gives it the
  single-player one.
- It is an unfinished greybox: textured floors, flat green walls. The rooms follow the Pickles' house, plus a **basement** the
  released house doesn't have.
- It is silent because the game's music table has no entry for it. Its garbled kitchen floor is in the data: the map expects a texture
  sheet its own file only partly matches.

**Ice Cream Mountain's own slot (db 8).** The map is in an older export format: castle-like halls, a library, green
sewers. 44 rooms. The port converts it when the level is loaded. About half of its polygons use texture pages that are not on
the disc; those get a brick tile. Its 24 objects are not placed.

**Unused House (db 22).** A living room, front room and closet. Its own animation files hang the loader, so it gets Touchdown
Tommy's.

## Bugs in the original game

Found while checking whether something was the port's fault. Most have an option that keeps the original behaviour.

- **Doubled music in cutscenes.** When one cutscene pauses the level music and the next follows at once, the second one's "stop"
  is skipped: the library marks the music as playing only one tick after it resumes. The level music then plays under
  the whole cutscene.
- **A patch of the hall's ceiling in the bathroom**, in four house levels: two polygons have the wrong texture number.
- **The Cookie Race toilet has no texture.** That level's model file still has placeholder texture values, and the texture
  itself isn't in the level's sheet. The port takes both from the house's files (`runtime/crbath.c`).
- **Hedges without a top** in Grandpa's Teeth: not a real bug, the original camera never sees them. The free camera does.

If something looks like the original game's fault, check it in an emulator before you decide (`tools/emuref/`). The first guess has
been wrong before.

## Studio Tour

The second game runs on a later version of the same engine and is built from the same sources: `tools/games.py` tells the two
apart by the disc's boot program. Its own code is in `studio/`; values that differ in shared files are in
`runtime/game.h` and `studio/studio_game.h`.

Boot program `SLUS_008.80`, entry `0x80098C5C`, 2,347 functions, the same libraries and the same 40 BIOS functions, no overlays. It
reached the title, its movies and a level without a single hook.

### How much of the engine is the same

Comparing the instructions with addresses masked out, 30% of Reptar's code is in Studio Tour unchanged and another 9% nearly so.
The libraries match almost completely, the renderer, camera and timers about half. Player movement, sound and menus were
mostly rewritten.

| What | Reptar | Studio Tour |
|---|---|---|
| frame pacing | `8001ceb4` | `8001d4bc` |
| time step | `8001ce48` | `8001d450` |
| flip poll | `8001d3c4` | `8001dba4` |
| vblank callback | `8001d0d8` | `8001d888` |
| timer list | `80072bf0` | `80066550` |
| things near the player | `80072d38` | `80066698` |
| object visibility | `80031834` | `80031bf8` |
| level loop | `80018c38` | `80017f40` |
| "leave the level" variable | `gp+0xa98` | `gp+0x8ec` |
| collision probe | `80064a34` | `8005d74c` |
| collision grid | `8002b240` | `8002d11c` |
| ticks / seconds | `gp+156` / `gp+160` | `gp+164` / `gp+168` |

Object layouts moved a little: speed is at +0x178 (Reptar +0x184), a timer's callback at +0x40 (+0x44).

### Save states

This game waits for its next frame from many nested places (scripts, menus, play), so no single call chain can be resumed.
Instead **every call's return point is a resume point** (`RESUME_ANY`): the recompiler records each function's stack frame size
and where it keeps its return address. Saving walks the stack; loading enters each function again in turn.

### Levels

| db | What |
|---|---|
| 0 | the Dressing Room (stage menu) |
| 1-9, 10-18 | mini golf: pirate and western course |
| 19-21, 61 | kart races |
| 22-32 | adventure areas |
| 33-35 | mine carts |
| 36-37 | boat races |
| 38, 40, 41, 53 | target shooting |
| 39, 54 | memory games |
| 42-45, 51, 52, 55-57 | space areas |
| 46, 59 | torch path, jungle temple |
| 47-50 | the walks backstage |
| 60, 63 | scenes |

58, 62, 64 and 65 have places in the file table but nothing on the disc: what is left there points at an older disc layout.

### Other findings

- **Unused music:** the files PIRATES1, PIRATES2, RACING3, WEST01 and WEST02 are on the disc but not in the file table. The first three
  play with sound banks from the disc; the bank WEST01 needs is missing, and WEST02 stayed nearly silent.
- **CD audio:** `SPEECH.ISF` holds 892 voice clips. The `CINEPAK` files hold the scenes' soundtracks with music and voices already
  mixed, so those two can't have separate volumes.
- **Players:** the program reads two pads only. More than two players exist only in turn-based games, where the pad is passed
  around. There is no multitap code.
- The German, Italian and Spanish text files on this disc are not translated: they equal the French one, which is all
  placeholders.
- **Walls in the kart races:** a kart moves 85 units a step on the PS1 and jumps over small steps in a wall. With finer
  steps it hits them and bounces. This is why the karts run in PS1-sized steps.

## Finding out more

All switches are environment variables; README.md, "Debug", explains them. The most useful to begin with:

| Switch | For |
|---|---|
| `RUGRATS_TEST=<frames>,<every>` | unpaced run that writes screenshots and ends |
| `RUGRATS_HIDDEN=1` | no window and no sound, for scripted runs. Not for timing measurements |
| `RUGRATS_INPUT` | scripted input |
| `RUGRATS_STATE=load1@300` | load a save state in a test run |
| `RUGRATS_LEVEL=<db>` | go straight to a level (Reptar) |
| `RUGRATS_PEEK`, `RUGRATS_POKE` | watch or write guest memory |
| `RUGRATS_TIMERLOG=1` | every timer callback: the first thing to look at for high frame rate bugs |
| `RUGRATS_GP0LOG=<vblank>` | every polygon of a frame |
| `RUGRATS_CHAINLOG`, `RUGRATS_POSLOG`, `RUGRATS_WATCH` | call chains, positions, chosen words (Studio Tour) |

Habits that saved time:

- Change one thing and compare screenshots with the build from before. With a new option off, the picture should be
  **byte-identical**.
- Check that the screenshots show the game and not a loading screen. Two loading screens always match.
- After loading a state, script time continues from the state's own clock, not from 0.
- Windowed test runs are limited to the display's refresh rate. Use `RUGRATS_NOPRESENT=1` to measure speed.

## Open items

Known, and nobody is working on them as far as this file knows:

- **macOS.** The generated code, the SDL host and the POSIX layer should carry over. Missing: Metal versions of the shaders, a build
  target and an app bundle.
- **Extended View Distance can be expensive at Full.** At one spot in Reptar 2010 it doubled the CPU time for about 1% of the
  picture (measured November 2026). Some of the extra rooms already get a GPU occlusion test (`occl_*` in `hooks.c`); the
  idea is to do that for all of them, with a cheap test now and then so a room can come back.
- **2D at 4:3 with the CPU renderer.** "Stretch 2D" off works with the GPU renderer only.
- **SPU:** volume sweeps are treated as full volume, and noise voices are not emulated.
- **Vertices the game changes after the GTE** keep whole-pixel positions.
- **RetroAchievements:** options that change the game may touch memory the achievement set reads. Needs checking area by area.
- **Studio Tour:** RecompLauncher support, Linux and Android builds, Discord status, mods. Two-player golf and races with real
  controllers need more testing.
