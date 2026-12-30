# On the headset

`src/tools/headset_view.cpp` draws one captured frame of the game in a headset, over and over, both eyes in one pass, and says what it costs. It is there to choose
what to cut for the Quest: the game itself does not run in it.

## What it needs

- A scene: `NMS_SCENE=<frame>:out/scene.bin` writes one from the running game. For a headset it must see at least as wide as the eyes do (a Quest 3's: about 54 degrees
  outward, 40 inward, 55 down, 44 up), or their edges stay empty and the time comes out too low. `NMS_SCREEN=1600x1600` gives the runtime a square screen, and the settings' `FoVOnFoot`
  times 0.4667 is the angle up and down in degrees: 236 gives 110.
- Packed: `NMS_USED=out/used.txt out/render/scene_view out/scene.bin out/a.ppm 1680 1760 4 2`, then `python3 tools/quest/pack.py out/scene.bin out/used.txt out/scene.packed` (830 MB become 234).
  It is the game's data: it goes to your own headset, never into the repository or the app.
- To build the app: JDK 17, Android SDK 35, NDK 27.0.12077973. `tools/quest/quest.sh build`, `install`, `push out/scene.packed`, `run [options]`, `log`, `stop`.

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
