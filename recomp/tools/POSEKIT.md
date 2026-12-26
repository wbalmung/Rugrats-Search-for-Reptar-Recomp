# Viewer and Pose Kit (`posekit.html`)

Look at every level, model and animation in the game, and pose and animate the characters. It is one HTML file: open
it in Chrome or Edge (double-click). It needs the internet to load three.js; nothing else is installed.

## 1. Open your disc

**Open disc…** and pick your own disc image, the `.bin` file (or drop it on the view). Any region works; a `.chd`
must be turned into `.bin` first. The page reads the levels straight from it. It never changes it, copies it or sends
it anywhere. Next time, one click on **Reopen** is enough (Chrome and Edge).

Pick a level at the top left, or step with ◀ ▶. The cut levels and the test level are in the list too.

## 2. Level tab

The level opens in an **aerial view**: all of it, seen from straight above. **Start point** goes to where the player
starts.

- Left-drag turns, right-drag pans, the wheel zooms. **W A S D** fly, **Q** / **E** go down / up, **Shift** is faster.
  Double-click a spot to turn around it.
- **Click** anything to see what it is: object number, script id, model, room, position, and where a level entrance
  leads. **Show the model** opens it in the Models tab.
- *Rooms* and *Objects* list everything in the level. The filter takes a name, a number or `room 12`.
- **Cut above** hides everything higher than the height you set. The house has two floors: drag it until the upstairs
  disappears to see into the ground floor.
- **Paths** shows the routes characters walk. **Unused** shows objects the level file lists but the game never shows;
  a red box marks an object with no model in this level.
- **Back faces** also draws walls and ceilings from behind. The game never does, which is why walls you look at from
  outside the room are see-through.

You see the level as its files describe it. What the game or the port adds, moves or hides while playing (the hub's
added rooms, for example) is not there. To see a level as it was at one moment, see *Exports* at the end.

Ice Cream Mountain is stored in an older format: its rooms and models show, its objects don't, and grey checks stand
for textures that are not on the disc (the test level's walls have none either). Be Bad has no models of its own and borrows the Training Level's, as in the port.

## 3. Models tab

**This level** or **Entire game**: every character and model as a picture. Click one to look at it. **Find it in the
level** goes to it (press again for the next one); **Which levels have it?** lists them.

Characters play their animations: pick one on the right, change the speed, or drag *Frame*. The numbers are the game's
own action numbers. Dimmed animations belong to other characters with the same bones, or are started some other way.

The disc has no names for models or characters. The character names here were given by hand from what they look like.

The rest of this page is the **Pose** tab.

## 4. Add actors

Pick a character in *Actors in this scene* and press **Add**. A character without a place in the level (in the hub:
everyone but Tommy) is put on the floor in the middle of the view, so point the view at the spot first. Each character exists once in the level, so each can be
added once (Tommy is the player and does nothing in the game). **Remove** takes the selected actor out.

*Selected actor* sets its name, spot (x, y, z) and turn (yaw, degrees). The numbers are the game's world coordinates:
y points **down**, so a smaller y is higher, and a character's position is its hip, not its feet. Or press **Move actor** (G) and drag the arrows.

**Shift+click** the level to put the selected actor on that spot (floor, lawn, table top). With Auto key on, it
becomes a key, so you can move a character across the yard by Shift+clicking at different times.

## 5. Pose

- **Start from a game pose:** *Poses from the game's cutscenes* lists poses of that character from the intro and the
  other cutscenes (press **Read the cutscenes** once). Pick one or step with ◀ ▶. The actor keeps its facing unless *also the facing direction* is
  ticked.
- **Start from an animation:** *Poses from the level's animations*: pick one and drag *Frame*. **Use whole animation**
  turns all of it into keys, with the game's timing.
- **Pick a bone:** click a body part in the view, or a name in *Bones*. Grey rows are parts the game gives no bone
  number (they follow their parent and cannot be posed).
- **Turn it:** drag the rings (**Rotate bone**, R), or use the x / y / z sliders. Numbers can be typed. **Local axes**
  (L) switches the rings between the bone's own axes and the world's.
- **Pose tools:** *Reset bone* / *Reset pose* go back to the pose the actor was added with, *Build pose* is the model with
  no rotations (arms out), *Copy pose* / *Paste pose* work between actors with the same skeleton.

Bone names: 0 pelvis, 1-3 left thigh / shin / foot, 5-7 right, 9 chest, 10-12 left upper arm / forearm / hand, 13-15
right, 16 head, 20 / 21 Angelica's pigtails. Spike has his own names (hind and front legs, tail, neck).

## 6. Animate

The bar at the bottom is the clip. Diamonds are keys of the selected actor; each actor has its own keys.

- With **Auto key** on, every change is stored as a key at the current time. Turn it off to try things without
  storing them (they are lost when the time changes).
- Click the bar to move the time, then pose: the editor blends from key to key.
- Click a key to jump to it, drag it to retime it, **Delete key** (Del) removes it. **Set key** (K) stores the pose
  as it is now.
- **Key ease** applies to the selected key (how it moves to the next): Smooth, Linear, or Hold (no blending).
- **Length** is the clip length in seconds. **Playback**: Loop, Back and forth (forwards then backwards, no jump at
  the end), Once (stops on the last pose). The game plays it the same way. Moving an actor (position / yaw) can
  be keyed too.
- **Play** (Space) and **Speed** only affect the preview.

## 7. Save, and see it in the game

**Save as…** and save `posekit.pose.json` in the game's folder, next to `Rugrats.exe`. Tick **Live**: from then on
every change is written to that file and the running game picks it up within a second. **Save project** (Ctrl+S)
writes to the same file again; **Open project…** loads one back.

If the browser can't write files directly, the project goes to your downloads folder; copy it next to
`Rugrats.exe` yourself.

In the game, the scene plays in its level (in gameplay, not in cutscenes). Added characters have no collision.
Debug: `RUGRATS_POSEFILE=<path>` uses another file, `RUGRATS_POSELOG=1` logs what it loads and where it puts
everyone.

A `.pose.json` holds only our own numbers (rotations, positions, times), so it can be shared. Hand it over when a
scene is done and it gets built into the game.

## Exports: a level at one moment

The disc has the level at its start. To pose against the level as it was in a save (with the hub's added rooms, moved
furniture, and everyone's current spot), make an export and open it with **Load export…**:

```bat
python -I recomp\tools\posekit.py "Rugrats - Test Build\saves\rugrats_slot1.state"
```

It writes `build\posekit\rugrats_slot1.json`. That file holds models and textures from your disc: keep it on your PC,
never share or commit it. Projects work the same with both.

## Keys

| Key | Does |
| --- | --- |
| Left-drag / right-drag / wheel | orbit / pan / zoom |
| 1 / 2 / 3 | Level / Models / Pose tab |
| W A S D, Q / E, Shift | fly, down / up, faster |
| R / G | rotate bone / move actor |
| L | local or world axes |
| F | look at the selection |
| Shift+click | put the selected actor on the clicked spot |
| Space | play / pause |
| K | set key |
| , and . | previous / next key |
| Del | delete the selected key |
| Ctrl+Z / Ctrl+Y | undo / redo |
| Ctrl+S | save project |
