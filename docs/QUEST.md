# On the headset

`src/tools/headset_view.cpp` draws one captured frame of the game in a headset, over and over, both eyes in one pass, and says what it costs. It is there to choose
what to cut for the Quest: the game itself does not run in it.

## What it needs

- A scene: `NMS_SCENE=<frame>:out/scene.bin` writes one from the running game. For a headset it must see at least as wide as the eyes do (a Quest 3's: about 54 degrees
  outward, 40 inward, 55 down, 44 up), or their edges stay empty and the time comes out too low. `NMS_SCREEN=1600x1600` gives the runtime a square screen, and the settings' `FoVOnFoot`
  times 0.4667 is the angle up and down in degrees: 236 gives 110.
- Packed: `NMS_USED=out/used.txt out/render/scene_view out/scene.bin out/a.ppm 1680 1760 4 2`, then `python3 tools/quest/pack.py out/scene.bin out/used.txt out/scene.packed` (830 MB become 234).
  It is the game's data: it goes to your own headset, never into the repository or the app.
- To build the app: JDK 17, Android SDK 35, NDK 27.0.12077973. `tools/quest/quest.sh build`, `install`, `push out/scene.packed [name]`, `run [options]` (`SCENE=<name>` before it picks a scene), `log`, `stop`.

## What it measures

The eyes are shown at 1.2 times the headset's own size (2016 x 2112 on a Quest 3) and drawn at its own (1680 x 1760), the upscaler between; 72 Hz, with a frame drawn for every other refresh
and space warp between: 27.8 ms for a frame. Options (the file's head has them all): `--sweep` measures the frame whole, by its parts, without each part, with only one of the scene's
layers, and at smaller sizes, about 10 seconds each (4.5 minutes); `--still` keeps the picture the same whatever the head does; `--shown`, `--drawn`, `--without`, `--parts`, `--once`.

How to read it:

- Compare at the same clock. A line has the GPU's clock and the frame's cycles (time x clock); the sweep ends with the whole frame again, to show whether the headset grew warm.
- `by its parts` puts each part in a command buffer of its own. They cannot overlap then, so their sum is more than the whole frame's time.
- Without one layer, what is behind it is drawn instead: the savings of single layers do not add up to the scene's. `only ...` and `an empty scene` give the other side.
- On a PC with a simulated headset the times say nothing: at its 20 frames a second a desktop card lowers its clock (540 to 1980 MHz seen within one run).

## On a PC

`out/render/headset_view <scene> [options]` with any OpenXR runtime that can draw both eyes in a pass (tried with Monado's simulated headset). `scene_view ... <frames> 2` draws a Quest 3's two eyes
side by side into a picture, without a runtime.

## First times (2026-12-29)

Quest 3, the PC's look with nothing cut: the usual spot on a planet by day, 110 degrees, both eyes 1680 x 1760 shown at 2016 x 2112, no foveation. The GPU stayed at 599 MHz and 43 C for the whole sweep; the
whole frame took 238.2 ms at its start and 238.5 at its end. The target is 27.8.

| By its parts | ms | | Left out | ms | | Only this of the scene | ms |
|---|---|---|---|---|---|---|---|
| shadows | 31.6 | | nothing | 238.2 | | nothing | 53.6 |
| sky's maps | 1.2 | | plants | 152.0 | | plants | 152.6 |
| what is near (occlusion) | 29.1 | | what is near | 196.9 | | ground | 124.4 |
| the scene | 163.0 | | shadows | 197.3 | | meshes | 101.7 |
| particles | 6.9 | | ground | 214.2 | | heaven | 62.1 |
| glow | 0.8 | | meshes | 222.0 | | over | 58.4 |
| motion for the warp | 0.8 | | lamps | 223.4 | | | |
| the upscaler | 5.4 | | particles | 231.0 | | | |

- **Pixels**: 203.2 ms drawn at 0.85 of the size, 175.6 at 0.70, 140.1 at 0.50. A line through them: about 131 ms go with the number of pixels drawn, 107 do not.
- **Triangles**: the scene has 1.9 million an eye (meshes 0.88, plants 0.60, ground 0.32, over 0.10). The shadows have 14.2 million, 12.0 of them plants: 1.4, 4.5 and 6.1 in the three squares, the largest square's
  with 1,700 triangles a plant.
- The processor needs 14 ms a frame to record it, without the game.

## Cut (2026-12-29)

`--cut quest` turns all of the headset's cuts on (`src/tools/on_card.h` lists them). The same spot, whole frame:

| | ms |
|---|---|
| nothing cut | 238 |
| all cuts, drawn at 1.0 of the headset's own size | 98 |
| the same, drawn at 0.6 | 72 |
| and objects under 8 / 16 pixels across left out | 70 / 64 to 69 |
| and captured with the game's own settings at Low | 43.8 |

- **The game's settings**: captures are at High unless said. At Low the view has 0.25 million plant triangles for 0.60, ground 0.10 for 0.32, and a packed scene of 40 MB for 234; it looks much the
  same but for softer ground. Medium has High's triangles. In the captures at Low and Medium our renderer finds no particles, though the game shows its haze: their times are a few ms too low.
- **Pixels, at Low**: 43.8 ms at 0.6, 52.3 at 0.8, 62 at 1.0: about 29 go with the pixels at full size, 33 do not. Below 0.6 there is little left to win; the fixed part has to shrink.
- **Where it goes** (High, 0.6, the headset's own `ovrgpuprofiler -t -v`): of the scene pass's 52 ms, 12 are sorting triangles into tiles; the tiles along the horizon take up to 6.4 ms each, those with
  the large plants close by about 1. Small, far triangles are the cost, not the grass at one's feet.
- **What did not help**: lighting plants at their corners instead of in each pixel (98 ms for 98), in one pass or with their depth first. Depth first for everything pays at 0.6 too (scene 49 ms, 60 without).
- **Upscaler** 5.4 ms and **shadows** 3.8 (Low) to 5.7 (High) are the largest fixed parts besides the scene's triangles.

**Planets differ**: triangles of plants in view, at High, where each new game begins (millions): usual spot 0.60, planet 2 0.34, 3 3.25, 4 5.00, 5 0.94, 6 1.41. The usual spot is one of the lighter ones.
Only the usual spot has been timed on the headset.
