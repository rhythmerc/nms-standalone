# On the headset

`src/tools/headset_view.cpp` draws one captured frame of the game in a headset, over and over, both eyes in one pass, and says what it costs. It is there to choose
what to cut for the Quest. The same app hosts the game itself: see the end.

## What it needs

- A scene: `NMS_SCENE=<frame>:out/scene.bin` writes one from the running game. For a headset it must see at least as wide as the eyes do (a Quest 3's: about 54 degrees
  outward, 40 inward, 55 down, 44 up), or their edges stay empty and the time comes out too low. `NMS_SCREEN=1600x1600` gives the runtime a square screen, and the settings' `FoVOnFoot`
  times 0.4667 is the angle up and down in degrees: 236 gives 110.
- Another view of it: `NMS_AT=right,up,back,down` moves the eyes (meters, and degrees down), `NMS_SUNAT=right,up,ahead` turns the sun and its shadows.
- Packed: `NMS_USED=out/used.txt out/render/scene_view out/scene.bin out/a.ppm 1680 1760 4 2`, then `python3 tools/quest/pack.py out/scene.bin out/used.txt out/scene.packed` (830 MB become 234).
  It is the game's data: it goes to your own headset, never into the repository or the app.
- To build the app: JDK 17, Android SDK 35, NDK 27.0.12077973. `tools/quest/quest.sh build`, `install`, `push out/scene.packed [name]`, `run [options]` (`SCENE=<name>` before it picks a scene), `log`, `stop`.

## What it measures

The eyes are shown at 1.2 times the headset's own size (2016 x 2112 on a Quest 3) and drawn at its own (1680 x 1760), the upscaler between; 72 Hz, with a frame drawn for every other refresh
and space warp between: 27.8 ms for a frame. Options (the file's head has them all): `--sweep` measures the frame whole, by its parts, without each part, with only one of the scene's
layers, and at smaller sizes, about 10 seconds each (4.5 minutes); `--still` keeps the picture the same whatever the head does; `--shown`, `--drawn`, `--without`, `--parts`, `--once`.

How to read it:

- A tune file that begins with `mixed=<rounds>` takes its lines in turns of eight frames each, so that what goes on in the scene is the same for all: the same settings one after another differed by up to 5 ms. (Not for lines of different sizes.)
- What each pass takes, by the GPU itself: `adb shell ovrgpuprofiler -e` before the game starts, then `ovrgpuprofiler -v -t0.15`, and `-d` at the end.
- Compare at the same clock: `tools/quest/pin.sh on` holds it and says whether it holds, `check` looks again, `off` lets go. On the charger a pinned level alone does not (the charging boost: 599 to 640 MHz at level 5), and times come out up to 7% better there than on the battery. A line has the GPU's clock and the frame's cycles (time x clock); the sweep ends with the whole frame again, to show whether the headset grew warm.
- **Clocks** a player gets, on the battery (`tools/quest/pin.sh free`; on the charger the headset may go higher), by the manifest's `com.oculus.trade_cpu_for_gpu_amount`, with the size drawn told each frame: `1` 1.65 GHz and 640 MHz, `0` 1.92 and 599, `-1` 1.92 and 545.
  It is `0`, which is also what `pin.sh on` holds. It was `1` until 2027-01-02, so what had been measured with the clocks held had a faster processor than players had. From the wreck, the same walk of 75 s, one run of each: median 30.6 ms and 32.3 frames a second on the average with `1`, 28.9 and 33.0 with `0`.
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

`--cut quest` turns the headset's cuts on (`src/tools/on_card.h` lists them; `--cut quest,<name>=0` without one). Whole frame, both eyes, GPU at 599 MHz, shown at 2016 x 2112; `--without player`, as one is in the
player's body in a headset (it costs about 1.3 ms). Target: 27.8.

| Scene | the game's settings | drawn at 0.6 | at 0.5 |
|---|---|---|---|
| the usual spot | Low | 30.7 | 26.7, 36.0 frames/s |
| the usual spot | High | 39.4 | 35.0 |
| planet 4 (the most plants) | Low | 26.3, 36.0 frames/s | 23.4, 36.0 frames/s |

What brought it there from 238 (each measured when it was made, at 0.6 of the size from the third line on):

- 238 to 98: simpler shaders with fewer lookups, nothing of what is near, depth before light, smaller shadows drawn in turns.
- 98 to 72: 0.6 of the size.
- 70 to 40.8 (High), 43.2 to 31.9 (Low): **each batch of plants is drawn once**. The engine's list has an entry for every patch of ground a batch stands on, and the engine draws it once; we drew it for each, 5 to 50
  times over. All times above this section, and what they say of plants and their shadows, were taken with that mistake.
- 72 to 44: the game's settings at Low (with the repeats; without them 40.8 to 31.9). Medium has High's triangles.
- 1 to 3 ms: meshes without details finer than a pixel (`detail`; the engine's `render/simplify.h`). Of the objects' triangles three quarters were smaller than a quarter of a pixel. At Low 0.82 million become 0.20.
- 0.5 ms: nothing is worked out where no lens shows it (`lens`), 11% of the view.

What did not help, so that it is not tried again without a reason: plants lit at their corners, half precision in the lighting (31.6 for 31.7), leaving out parts under 32 pixels (about 1 to 2 ms for a visible loss).
Depth first was tested again without the repeats: 30.4 with, 36.6 without. The far plants' shadows cost 0.3 ms, so they are back.

Where the rest is, at Low and 0.6: scene 20 (sorting into tiles about 4), upscaler 5.1, shadows 2.1, particles 1.4, sky's maps 0.9, glow 0.6, motion 0.3. About 23 ms go with the pixels at full size.
The processor takes 8 to 10 ms a frame to record it (4 on planet 4), without the game.

**Fewer pixels at the edges (foveation) do not pay.** `fovea=1..3` shades the scene by a density map that follows the part that is drawn (`fovea-shown=1..3` the upscaler), the usual spot at Low:

| drawn at 0.6 | the scene's fragments shaded | GPU ms | CPU ms |
|---|---|---|---|
| without | 100% | 30.8, 30.9 | 8.4 |
| `fovea=1` | 56% | 34.4 | 15.7 |
| `fovea=2` | 40% | 32.8 | 15.1 |
| `fovea=3` | 27% | 32.4 | 14.7 |
| `fovea-shown=1..3` | | 31.8, 31.8, 31.2 (without: 30.4, 31.3) | 9 |

The GPU has one density for each of its tiles, 288 x 320 pixels here, and the part drawn is 3.5 tiles across. Six tiles along the horizon, straight ahead, take 10 of the tiles' 13.5 ms, and those hardly get faster
with half the fragments for one of their eyes: their time is triangles. What the edges save (1.6 ms) is less than what the map costs in sorting, storing the depth and recording.

**Fewer triangles** (2026-12-30; counted on the PC at 1200 x 1260 an eye, not yet timed on the headset). Part of `quest`:
- `shadow-seen`: nothing casts in a square of the shadows if its shadow is wholly in the next smaller one, or where no eye looks (20 degrees to spare). The picture stays the same, but for a few pixels in one scene.
- `shadow-detail=2`, `shadow-small=3` (by now 4 and 6 in the larger squares, see below): details of things fall together at 2 texels, and what is under 3 texels across casts nothing.
- Details can now fall together at up to 512 across, before 128: a piece of 100,962 triangles was always drawn whole.

| Scene | Shadows before, M | Now | The view before | Now |
|---|---|---|---|---|
| low | 0.280 | 0.214 | 0.466 | 0.453 |
| demo | 1.194 | 0.972 | 0.590 | 0.577 |
| p4 | 0.520 | 0.454 | 0.889 | 0.877 |
| p1 | 0.915 | 0.685 | 0.968 | 0.870 |

`detail=1.5` would take another 4 to 14% from the view (42 to 55 dB from the picture without it). Not in `quest` until it is seen in motion on the headset.

**Not worth it: detail by each single plant.** At Low, plants are 0.06 to 0.2 M triangles in the view, and the engine has already chosen a detail for each. Choosing again by size on the screen would save under 0.02 M.

## Dynamic resolution, and looking around

`--drawn auto` draws as large as keeps up, from `--shown` down to `--least` (0.5), by each frame's own time (the engine's `render/dynamic_resolution.h`). With `--cut quest`:

| Scene | drawn at | after the first round | before both | GPU ms | CPU ms | frames/s |
|---|---|---|---|---|---|---|
| the usual spot, Low, `--still --without player` | 0.625 | 0.575 | 0.50 (the least) | 26.0 | 8.9 | 36.0 |
| the same place 150 degrees wide, over the plants, `--without player` | 0.595 | 0.525 | 0.50, with `small=16` | 25.4 | 9.9 | 36.0 |
| planet 4, Low, `--still --without player` | 0.675 | 0.650 | | 25.6 | 4.9 | 36.0 |

The first round, the usual spot at 0.5 (all in `quest`):

- 2.0 ms at the wreck (33.6 to 31.6): **large things near by before the ground** (`walls=0.3`): the depth of what has no holes and is that large for its distance is drawn first of all. Indoors the ground and much else is behind it. The picture is the same to the bit.
- 1.8 ms there (30.3 to 28.5): **one color for several pixels** (`coarse=211`, VK_KHR_fragment_shading_rate): plants 2 x 2, ground and objects 2 x 1. Edges stay as fine as they were. Plants alone: 0.7 ms, so most of their 4 ms is the depth pass that cuts out their shapes. 2 x 2 for all saves 2.3 and makes the ground blocky. Off since: in motion the blocks are seen (docs/PLAN.md).
- 1.7 ms there: **smoke at half the size** (`smoke=0.1`, by now 0.01): large particles that only cover what is behind them are drawn into a picture of their own, half as large a side, and laid over the scene by its depth (`smoke.frag`). Sparks, weather and what shines by itself stay as they are. Our own times had particles at 3 ms; the headset's profiler says 5.5.
- 0.7 ms there (28.3 to 27.6): **lists of our own for the plants** (`lists=5`, `plants.comp`): of what the game's job lets through, each goes into one of five lists by how large it looks, each with its own number of triangles; grass that is left out goes into none, and only what
  is near enough to sway is drawn again for its motion. The number says how many of the five have their depth drawn first. All of them should: with the far ones drawn once (`lists=3`, `lists=2`) it took 2.4 and 4.4 ms more than without lists, as 19.6 million fragments were shaded in place of 14.9.
- 9.2 ms in the worst view there (36.2 to 27.0): **the scene's pass drawn directly, not in tiles** (`empty=-1000`). The driver chooses for each pass (`ovrgpuprofiler -t` names the mode), and for us tiles are much the slower way: two million triangles are gone through once more for the bins. The same view at 599 MHz,
  size 0.5: the pass in tiles 24 to 27 ms, directly 13. In most views it chose directly by itself, but under the wreck's hull, turned around, it did not. Its rules are not public. Its library has "High Indirect Draws" among its reasons, and a thousand draws of nothing by way of a buffer, all in one call, do make it
  choose directly (300 in one call, or 200 to 2000 calls, as well). Density maps (`fovea=`) and more samples force tiles: 22 to 24 ms and 28 to 29 at the tagged spot, where it is 14.5 directly. Coarse shading by `coarse=` does not.
- 1.0 ms at the tagged spot (28.1 to 27.0): **the same for smoke, particles and the display** (`empty_over=1000`): the particles' pass 3.2 to 0.9 ms, the display's 2.7 to 1.5. With more samples the scene stays in tiles for all that (`msaa=2`: 33 ms in the worst view).
  With both, the walk at the wreck (`home-wreck`, 62 s, turning around, profiler off): 32.1 frames a second in place of 29.2, and no stretch over 34 ms, where 42 was the worst.
- **Much of the scene's pass does not go with the pixels**: at size 0.2, a sixth of the pixels, it still took 7.5 of 13.1 ms; without plants 3.6. That is their triangles (0.9 of 2.0 million, as they are drawn twice), not the work for each corner: a depth pass with a vertex shader
  that leaves out all the colors need took exactly as long.
- 1.6 to 2 ms: **the nearest first** (`nearest-first`): the ground before all else, then the objects whose textures have no holes, each once; only what has holes has its depth drawn first. More than 9 in 10 of the objects'
  textures have none (`scene/holes.h`). Either half alone gains nothing, or loses.
- 0.4 to 0.5 ms: the ground with an index buffer (the engine's `render/weld.h`); the game's has none.
- The scene's part 0.6 ms, the frame hardly: no stars where the air hides them on all sides.
- What is drawn over the solid things (`over`) is left out by `small`, as the objects are.
- What no eye sees is left out: 179 of the wide scene's items, 683 draws and 0.4 ms of the processor's time; no gain on the GPU that can be measured. The pictures are the same to the bit with and without in six scenes.

What did not help: the part drawn at the picture's corner instead of its middle, a framebuffer of just the part's size (all 49 tiles are visited still; an empty one costs about 0.04 ms), the far ground without its
colors, plants drawn once without their depth first, `detail=2`.

At 0.5 the scene takes 14.5 ms, the upscaler 5.2, shadows 1.8, particles 1.0, glow 0.8, the sky's maps 0.7, motion 0.3. Three tiles along the horizon take 6.3 of the scene's 9.7 ms of drawing, and sorting into tiles 2.6 to 2.9.

The second round, from 24.1 to 22.3 ms at 0.5, by leaving out parts of the shaders (the scene's 13.9 ms: without any lighting 8.3, without the ground's pictures 12, without the lamps' loop 11):

- About 1 ms: **lamps only where one reaches.** The suit's lamps, which light the player alone, were in every tile, and the ship's in all the tiles behind it: each pixel there went through them to find that none reached it. Now each draw has a mask
  of the lamps that reach it, a pixel looks only at those at its own distance (`LampDepths`), and what no lamp reaches has shaders without them (`dark`; that last part alone, now, 0.1 to 0.3 ms). The picture is the same, to a level of 255.
- 0.8 ms: **the upscaler without what is for moving things**, when nothing moves (`STILL` in the engine's temporal.frag): that code cost as much where it was skipped.
  With something moving it is only where that is (`moving-parts`, the engine's `render/moving_parts.h`). The head's
  turning and walking are not moving: that way back is by the depth. To try it: `--sway 5` in the viewer; `NMS_SWAY`, `NMS_TURN` (degrees a frame) on the PC, where the pictures are the same both ways.

What did not help: plants' lamps at their corners, the lamps by the draw's mask alone (slower), the lamps' sum first or in half precision, a history of 10 bits a color with its depth apart. What helps and was not taken: 0.6 ms without anisotropic
filtering (the ground blurs far off), 0.2 with the plain history filter where the picture is even (thin things there would blur). Gloss, clouds, shadows' lookup and haze take 0.3 to 0.6 ms each.

What is left of the scene is mostly not light: 8.3 of about 12.8 ms go with no lighting at all (sorting into tiles 2.2, the tiles' loading and storing 1, the ground's pictures 1.5). The upscaler takes 4.5 ms, of which reading one sample and writing the results are 2.3.

**Fewer draws** (`combine`, on for every renderer): the usual spot at 0.5 from about 1900 draws a frame to 940, the processor's time from 8.05 to 6.0 ms (15.4 to 10.5 million cycles), the GPU's from 22.3 to 21.95, all of it in the shadows. The picture is the same, but for
a level of 255 where two things touch.

- Copies of a mesh with the same material, lamps and detail are one draw; for shadows the material does not count where its texture has no holes. A buffer written each frame (`rows_`) has where each is, read as a vertex attribute by instance: read as a storage buffer
  by the instance's number it cost the ground's draws 0.6 ms of the GPU.
- The ground's pieces are in two shared buffers and drawn by one indirect call for each material (284 pieces, and 350 more in the shadows' squares).
- What casts a shadow, or has its depth drawn first, reads the places' buffer alone.
- Sorting the triangles into tiles did not get cheaper: that goes with the triangles and their corners, not with the draws.
- `combine=0` is not how it was before (each thing goes the new way alone, and that is slower than either).

What is left of the processor's time is mostly the driver's: about 450 different objects, each with twelve textures to be told of.

**The running game has these cuts, too** (`src/render/learned.*`): each mesh, picture and piece of ground is read back from the card once, when it is first seen, at most 4 MB a frame, and looked at on a thread of its own: how large it is, whether it has
holes, its shapes with fewer triangles, the ground with its corners shared. Until then it is drawn whole. The game's `NMS_CUTS=quest,lens=0` and `NMS_EYES=2` draw it as for a headset, the left eye shown. On the PC at the usual spot (RTX 3060 Ti, 1536 x 864, two eyes):
the card's time from 5.0 to 2.7 ms, 1800 things drawn of 2800, 1270 draws of 1710. Read again every 150 frames, meshes and ground were always the same, but 13 small pictures were not filled yet the first time: a picture counts as solid only after a second look.
Not known there: how large plants are and how many are seen (a compute job of the game's writes that each frame), so they are drawn whole and lit by any lamp.

The lean ground now heeds how high each tile's pictures are on the whole, as the full shader does by the pictures themselves: tiles set high (the red ones on the usual spot's hills) were lost. 0.27 ms. They still lie more evenly than in the full shader.

With all of this and dynamic resolution, 36 frames a second: `low` 0.62 (26.0 ms of the GPU, 6.6 of the processor), `p4` 0.70 (26.2, 3.4), `demo` 0.60 (25.8, 7.3).

The first setting of a run is always a little faster than the later ones, so repeat it at the end.

To look around in a scene: `SCENE=<name> tools/quest/quest.sh run --drawn auto --without player --cut quest`, and the app starts the same way from the headset afterwards. The view is centred when it is put on and with a trigger. The scene
has only what the game's camera saw, so write one down with a wide camera (`FoVOnFoot` 321 is 150 degrees); beyond that the ground ends. Everything stands still: it is one frame. "Up" is away from the planet's middle, not the world's y.

**Planets differ**: scenes of six more were written down, each where a new game begins; of these only planet 4 has been timed.

## The game itself

**It runs on a Quest 3** (first on 2026-12-30; it stays on the planet since 2026-12-31): logos, notice, menu at 27.8 ms (36 a second) with the real controllers and head tracking, sound, the flight through the galaxy while it loads at 28-38 ms, and the planet at 27.7 to 28.0 ms, standing (2026-12-31; the target is 27.8). There the GPU has 23.3 ms of ours at half size and 2.2 of the game's.
Android allows an app 6.58 GB, processor and graphics together. On the planet it was ended above that; now it has 5.3 there, 1.5 of it swapped out.

- **Textures only once they are used** (`runtime/textures.c`): the game loads 1.4 GB of them for a planet, of which what is drawn there used 124 MB. Until its first use a texture is in a file; then it gets memory. In the galaxy some 100 MB are on the card, on the planet 530 (most by the game's own copies between
  sizes, from pictures it paints itself). `NMS_ALL_TEXTURES=1` switches it off.
- **The game's blocks** (`card_pool` in `runtime/pools.c`): its allocator for the card began with blocks of 80 to 256 MB, some 450 MB of them never used. Now they grow by 32: 2.0 GB became 0.5 on the PC's planet, with the textures above. `NMS_ALL_BLOCKS=1`: as the game has it.
- **Sound** (`runtime/sound.c`, `src/render/sound.cpp`): the game's Wwise finds one Windows audio device of ours, and what it mixes goes to SDL. `NMS_SOUND=0`: none; `NMS_SOUND=<file>`: also into that file.
- **Two frames at once** (`Drawing` in `src/render/render.cpp`): the game's thread takes a frame's lists and all that is read from its memory (`Live::take`), and a thread of ours draws it and has the headset's frames, while the game makes its next one. The game is told where the head will be
  when that one is due (the engine's `Session::look_ahead`), and it is drawn from there. For the card the order stays: the game's own submissions wait until our picture is submitted. `NMS_ONE_FRAME=1` does all in turn. What the game destroys meanwhile must not wait for the picture unless it is
  used in it: its loading frees buffers by the hundred, and was several times slower when each did.
- **The queue**: the headset's runtime may use the device's queue in some of its calls (`xrBeginFrame`, `xrEndFrame`, a swapchain image's acquire and release). Those are made with the lock that the game's submissions take (the engine's `Session::guard_queue`); without it the driver crashed.
- **The GPU's clock**: the headset gives its highest ones only to an app that says how large it draws (`Headset::sizes`).
- **Where a frame's time goes**: `NMS_TIMES=1` says the card's and the processor's, and the moments in a frame (shown, asks for the head's place, has it); `2` the card's time by size of pass, too. `NMS_ALIKE=1` checks that the plants' entries left out as alike are. `NMS_MOVERS=1` checks what the engine says of where moving things were in the last frame, and names what moves.
- **Dynamic resolution** in the game itself: from the headset's own size (`NMS_MOST`) down to half (`NMS_LEAST`), shown at 120%. It counts what the card does for the game itself, too, which the runtime measures (`NmsRender::beside`). The log says where it is every 100 frames. Where half is still too much, objects up to 2.5 times as large as `small` are left out, too, step by step (`SceneRenderer::less`), and
  come back once there is room.
- **Two pictures under way** (`Live::take`): the processor waits for the picture before the last, not the last, so the card always has the next one there. On the planet 38.4 ms a frame became 36.6.
- **Only the threads a signal is for are woken** (`runtime/waits.h`): the game's workers all woke for each job. 81 ms of the processor's time a frame, over all threads, became 71.
- **Memory filled by itself** until `buffers_kinds` in `runtime/vulkan.c`: the game copies its textures by way of the first kind of memory the processor can write, and on this headset no buffer may be in that one. Each such copy failed, left its buffer behind, and was tried again: some 5 a frame.
- **The game's own pipelines** (`runtime/pipelines.c`) are made at the first draw that is seen, and the driver's work is kept in `home/pipelines.cache`: 116 of them took 15.3 s the first time, 1.4 s the second.
- **Our own pipelines** are made when the renderer is (`SceneRenderer::make_needed`): a list in the code, and what this player ever needed besides (`home/drawn.txt`; the driver's work is in `home/drawn.cache`). 74 of them take 1.5 s without the cache. Made when first seen, each held a frame for 90 to 150 ms. One that still is made late is in the log.
- **Priorities**: an app gets three of the headset's six cores, and the game keeps 2.4 of them busy when it only walks. `SetThreadPriority` is carried out, so the threads that make the ground (below normal) run at nice 19. In one walk, alternating every 8 frames, frames with ground being made took 35.6 ms at nice 6, 33.9 at 19 and 31.1 with `SCHED_IDLE`, which is not used because a thread holding a lock could then wait without end.
- **`NMS_JUMPS=<ms>`** logs each frame that took longer, with the processor's time, page faults, reads and pipelines, and every 100 frames the mean of the others. Walking and turning for 7000 frames: median 28.1 ms, 99 in 100 under 43.3, worst 75 (there were single frames of 145 to 290 before).
- **What a figure drawn alone costs**: one that the game draws in each frame among its world's passes (its camera looks straight ahead) has all of those carried out, 10 ms and more of the card's time a frame. Only wide
  cameras count: square ones are drawn once (what the visor found), before the world. The log says `a thing alone among the world's passes` where one begins; `NMS_ALONE=1` lists all such cameras.
- **Waiting for a lock**: Havok's queue of tasks has a lock its threads only ever try for. Whoever has it can lose its core for a millisecond and more, and the others then burned 13.7 ms of the processors' time a frame. After 20 us
  they now sleep between tries (`guest_pause_lock()`; the lifter marks such loops, `lift_all.py`): 82 ms of the processors' time a frame became 69, a frame 30.5 ms became 29 (`home-cpu`). `NMS_PAUSES=1` says how long each of the game's
  loops waits; `NMS_LOCKS=0,20` takes turns, 500 frames each, between never sleeping and after 20 us.
- **The game's own loops, too**: its drawing thread waits for its simulation, and that for its jobs, by looking again and again whether they are done, some with `Sleep(0)`, some without even a pause. A third of the first's
  time and 40% of the second's went there, on cores the jobs could have used. They now sleep between looks after 20 us (`guest_idle()`; `WAITS` in `lift_all.py`), and a look at one event does without the lock all waits share.
  `home-cpu`, in turns within one run, this and the locks above against neither: 27.8 ms a frame against 29.4 to 33.2, 58 to 60 ms of the processors' time against 79 to 91; walking 29.0 to 30.0 against 33.5 to 37.2.
  Then the GPU has as little to spare: walking there 21 to 24 ms and 2.7 of the game's, at half size and shown at 1680 x 1760.
- **Far depth**: this GPU makes half floats below 6.1e-5 zero. With the near plane at 0.1 m that is all beyond 1.6 km, so the scene's alpha holds the square root of the depth.
- **Judging the upscaler on the PC**: `scene_view` with `NMS_WIND=1` leans the plants, `NMS_HELD=1` holds the view and takes the mean of all frames (the true picture), `NMS_HELD=2` holds it with the usual blending.
- **Steering a running game**: `NMS_HANDS=@<file>` reads the script from a file again whenever it changes, its frames counted from then; `head.left` and `head.up` turn the head. With `live` in the file, whoever wears the headset has head and controllers from there on. `NMS_SLOW=<frames a second>@<frame>` has the PC's
  made-up headset run at a Quest's speed from that frame on: things then move as far from frame to frame as they do there. `NMS_WHERE=1` with `NMS_MOVERS=1` logs where in the left eye what moves is.
- **By itself, without anyone wearing it**: `NMS_HANDS` scripts the controllers as on the PC, and then the game is told of a head that stays where the PC's made-up one is. `adb shell am broadcast -a com.oculus.vrpowermanager.prox_close` keeps the headset awake on a table.
- **From a copy of a save**: `NMS_BENCH=home-bench` has the app play in a new copy (`home-test`) of that folder beside the player's own, so that a run by itself never writes to their saves.
- **Shaders changed while the game runs**: `tools/quest/shaders.sh keep` after an install, then `tools/quest/shaders.sh` after each change; about a second, in place of minutes of loading. Only in a session with `NMS_TUNE`, and only what a shader does: what it is bound to, and the sizes of its blocks, need a new install.
- **What each thing costs, in the running game**: `NMS_TUNE=<file>` waits for that file and then draws by each of its lines in turn, 40 frames to settle and 110 measured: `size=0.5 cuts=quest,small=16 dots=3 without=lamps,plants lens=0 effects=0 body=0 panels=0 parts`. The log has a `tune:` line for each. Repeat the first line at
  the end: the same line differs by up to 1.5 ms between a run's start and its end.
- **The upscaler, step by step** (2026-12-31, `home-bench` by day, half size shown at 2016 x 2112, both eyes, 640 MHz). `tools/render/upscaler_steps.py out/steps` makes cut-down versions of its shader; put them into `up` beside the `NMS_TUNE` file, and
  `up=<name>` in a line uses one. `ovrgpuprofiler -e` before the app starts, then `-t0.12 -s <counters>` (`-m -t` lists them) has the GPU's own counters for each pass; the upscaler's is 2016 x 2112, 64 bits, no depth.
  Built up, the whole pass in ms: one color written 1.4, one sample read 2.4, five 2.8, with their mean, spread and weights 2.9, the way back and one look at the history 3.7, five looks 4.1, the depths' test and the clamp 4.2, `thin` 6.1, what is for moving things 8.5.
  All of it without one thing: `thin` 7.1, the movers' lookup 7.4, the last frame's movers 7.5, the history's color 7.6, its four depths 7.7, one look at the history for five 7.75. The full one, six times in turn: 8.4 to 8.6.
  - It does not wait for memory: with all reads from 16 x 16 texels (`hot-all`; 2 MB read, not 51) it takes 8.4. Shaders are busy 97% of the time and stalled 1%, texture fetches stall 0.0%. It is what the shader has to work out: 624 instructions a pixel.
  - `thin` is dear for its registers. It adds 13% of instructions and 37% of time: the registers go from 8 to 14 (Qualcomm's compiler, by `VK_KHR_pipeline_executable_properties`), the share of waves that fit from 73 to 37%, and the ALUs' use from 82 to 68%.
    `thin=0` hides this, as the code is still there: only a shader without it tells.
  - So that test takes what it needs of the frame before the history is looked at, as four numbers in half precision, and the samples' depths and the history filter's weights are in half precision too: 8 registers again, the picture the same
    (`scene_view` with `NMS_UPSCALER=<name>`, four scenes still, turning and swaying: 0.001% of the pixels differ by more than 8 of 255). Where nothing moves 6.1 to 4.2 ms, as without `thin`; with what is for moving things in all of the view 8.5 to 6.65
    (16 registers to 11; 0.2 of it a look that the four depths before it answer). The steps above are from before that.
  - Tried for the rest and not worth it: the history's depths and the last frame's movers as ratios in half precision, less kept over the movers' lookup (10 registers, the same time), one look at the movers for two (0.1 more), leaving out the look at the last
    frame's movers where the four before it answer it (0.05). Of the 6.9 then the movers' lookup was 1.0, the last frame's movers 0.85, the sharp history 0.55.
  - Then less of what it does (2026-12-31). The dearer shader is only in those of 24 x 24 cells that have something that moves, which the card itself finds from the picture of what moves: before, all of the view had it as soon as
    plants swayed, since of those only the card knows where they are. In four scenes 9 to 48% of the view. And where a mover was in the last frame stands in the history, in place of the picture of the last frame's movers (17 MB less, two looks less).
    On the planet in turns within one run: 5.3 ms with the cells, 6.3 with that shader everywhere (6.7 before both changes), and 0.1 more for finding them. In space, in the cockpit: 5.9 and 6.4, mostly at 599 MHz (6.8 before, at 640). The picture is the same with cells and without, and as far from the true one (`NMS_HELD=1`) as before, within 0.01 of 255.
  - Not worth it: motion worked out once for each pixel drawn, in a pass of its own before. With one look at the movers' picture in place of the search, about the least it could then cost, the upscaler takes 5.17 ms for 5.24 (6.03 for 6.25 with the
    dearer shader everywhere; three pairs in turn), and the pass would come on top.
- **What could still be left out** (2026-12-31, on foot by day, 734 things drawn, 0.5 of the headset's size, the clock held; 20.7 ms of the card). Each left out by itself, with the whole frame four times in between (20.6 to 20.7):

  | Left out | Less, ms |
  |---|---|
  | the display, 1.05; the game's effects over the picture, 1.05; both and the body, and so their pass | 3.0 |
  | particles | 1.5 to 1.85 |
  | how the wind moves plants (`sway=0`): their motion 0.9, the upscaler 0.45; `sway=12` | 1.3 to 1.5; 0.5 |
  | shadows; of 512 texels; without plants | 1.2; 0.1; 0.2 |
  | objects; those under 24 pixels (`small=24`, 205 draws); under 40 | 1.1; 0.5; 0.7 |
  | the sky; its maps | 1.0; 0.7 |
  | glow; lamps; cards | 0.7; 0.3; 0.1 |
  | `detail=2`, `detail=4` | 0 |

  Without the ground or plants the scene takes longer (9.1 ms for 7.7). `fovea=1` and `2` cost 6 ms here.
  - **The clouds' map in 32 strips instead of 16**: 0.3 ms less. What it costs is working the clouds out, not loading and storing the map (by the profiler's trace: none of that, it is drawn straight to memory); they follow the wind in 0.9 s instead of 0.4.
  - The particles' pass (1.6 ms; some 190 of them over 0.6 to 0.9 of each eye's view) is 0.4 ms of loading and storing, and 1.1 ms with next to no shading. Not worth it: no second look at their picture when they are not between two, and those
    too faint left before their depth is read (0). In one pass with the scene it might save that 0.4 to 0.6, but the scene is drawn straight to memory now, and a pass that reads its depth may not be.
  - The results' writing takes 1.4 to 2.4 ms only if the shader is short; under a long one it goes on beside it. Pictures that do not compress cost more: noise 5.3.
- **What brought the planet from 38 to 28 ms** (2026-12-31, one place, at half size; the card's time for ours):

  | | ms |
  |---|---|
  | `small=12` in place of 8: objects under 12 pixels across | 4.7 |
  | `lamp-small=0.05`: lamps that reach less than a twentieth of how far away they are; 28 of the 32 were on buildings 150 to 800 m off | 1.9 |
  | the effects over the eye in tiles | 1.0 |
  | two pictures under way | 1.8 of the frame |

  Then the display once instead of once for each eye: 1.7 ms (22.6 to 20.9). What is left of it costs 1.1.
- **No saving waits for load** (the user's decision, 2027-01-01): what used to give way only at the smallest size is now always so, and the time goes into more pixels. Things up to 20 pixels across are left out, details up to two pixels wide fall together, lamps go that reach less than 15% of how far
  away they are, plants' own motion is followed for 7.5 m (beyond it they are softer), and past that up to 70% of the grass is left out (`grass=<share>`), each tuft by a number of its own and shrinking away. What is shown stays at 120% of the headset's size. Things up to 30 pixels took away small flowers one could see;
  with `detail=4` thin slats fell together.
- **A menu with a thing in it** (the inventory; `runtime/vulkan.c`, WORLD): for that figure the game's own view is drawn again, but only up to the world's first pass. With the world, which nobody sees, the game's part of the card's time was 18.8 ms; now 7.0,
  3.6 of it the menu itself. Frames there still take 30 to 38 ms: the thread that presents needs 29.6 of them. `NMS_TIMES=3` lists every pass of each 500th frame.
- **A cockpit in space** (2026-12-31, sitting still): 36 a second at 0.825 of the headset's size.
  What the menu itself is (`NMS_MENU=<frame>:<count>`, `runtime/menu.c`; the inventory, held still on the PC): 1105 draws with 20,192 corners and 1074 changes of pipeline, all with one pair of shaders, covering the picture 4.2 times, 2.5 of it by three
  draws as large as the picture. From one frame to the next at most 9 of the draws differ, but no frame was quite the same as the one before. On the headset the presenting thread needs 29 ms with it, 23 without: the menu's page is 6 of them, mostly the game's own layout.
- **Antialiasing with several samples a pixel** (`msaa=2` or `4` in `NMS_CUTS`, or the developer's panel) in place of the upscaler: what is drawn is shown at that size and the headset enlarges it, the display with it. At 0.55, in one night scene:
  the upscaler 24.1 ms of the card, 2 samples 23.9, 4 samples 30.7. At 0.8, by day and before leaves had samples of their own: 29.0, 30.9 and 42.5. Leaves take their samples by their picture's alpha (`cover.glsl`), and the ground's pictures meet in hard
  edges, since what mixes them is the upscaler (`ground_lean.glsl`). The motion of plants (`sway=12`) costs 1.1 to 1.4 ms of the card with the upscaler.
- **The developer's panel** (Dear ImGui, `src/render/dev_panel.cpp`, its widgets in `Live::controls()`): both sticks pressed at once open and close it in the headset, the right hand points and its trigger clicks. The size shown (120%, or 100% to compare with),
  the size drawn, times, and what is drawn at all. `NMS_DEV=1` opens it from the start; `120` or `100` also with that size.
- **Tags** (`src/render/tags.h`): both sticks held down, or the panel's button, write down where the player stands and looks, with the picture of it, the time and a copy of the saves. `tools/quest/tags.sh list`, `pull`, and `go <name>`, after which
  `dev.go=1` in a hand script (`NMS_HANDS`) puts the player there and turns them; only on the same planet. `home <name> <home>` makes a folder to play from that place's saves on the PC, and says the clock that gives the planet its hour.
- **The game's own renderer** (`NMS_SWITCH=1`; in the panel, or `dev.game=1` in a hand script) in place of ours, at any time. Without NMS_SWITCH its larger pictures have no memory and the box is gray.
- **How mixes are dealt out to the pixels** (`src/render/shaders/dither.glsl`, `SceneRenderer::dots`; in the panel "dither: even over time" and "dither: blue noise", both on; `dots=0..3` in a tune file, `NMS_DOTS` for `scene_view`).
  The ground's tiles, a plant's pictures, what comes and goes, and the clouds take one of several things in each pixel by a number, and the upscaler makes the mix. By a slope (interleaved gradient noise) moved on by the same step
  in each frame, every fifth frame had about the same numbers again, so a grid was left at half size. Even over time: the golden ratio's steps; blue noise: a 64 x 64 picture (`tools/render/even_noise.py`).
  At half size against the mean of 400 frames (`scene-bench`), what is left in one direction and period: 0.126 levels before, 0.088 even over time, 0.068 blue noise, 0.060 both. With the head turning 0.3 degrees a frame only blue noise helps (0.223, 0.224, 0.156, 0.156).
  On a Quest 3 neither costs anything that can be measured (23.9 ms before, 23.7 with both, in turns; the same one differs by more).

  Not worth it: the display within the upscaler's pass (0.65 ms more, measured three times in turn), shadows without plants or with fewer details (0.5 to 0.8, about as much as the measuring varies), `detail=2` (0.2), `moving-parts=0` (0).
- **Grass, and the game's maps of the sky** (2027-01-01, at the wreck by day, looking down a slope of grass, 0.5 of the headset's size, 599 MHz, in turns within one run):
  - Plants cost 6.7 ms of 26.5 there, grass 5.2 of it: its light 4.8, its depth with the holes 1.9. At a quarter of the size plants still cost 4. Without any light in its shader 2.4 ms less; haze and the color tables in it are not to be measured.
    The GPU's counters for the scene's pass: 4.9 million pixels shaded with grass, 1.7 without, but 0.82 million corners and 0.63.
  - **1.2 ms: grass is lit at its corners** (`meadow=0`: in each pixel, as before; `mesh.vert` LIT, `mesh.frag` MEADOW): sun, shadow, clouds, and what comes from all round and is mirrored. Its color, what goes through it, lamps and haze stay with the pixels. 26.05 to 24.86, 26.44 to 25.22 and
    26.80 to 25.58 in three runs. In six scenes the picture is at most 3% darker. One color for 2 x 2 pixels then saves only 0.2 ms, so grass has each pixel lit again.
  - **0.9 ms of the game's 2.1: its maps of the sky** (512x256 with its levels, and two made of it) in four frames of 256 (`NMS_MIRRORS`, `runtime/vulkan.c`, SELDOM). Only what the game lights itself has them, the figures in its menus. It has two sets, in turn, and draws one half of the sky in a frame, so four frames
    belong together; in the others the passes keep what is there.
  - Not worth it: plants of all kinds in order of how large they look (0), grass without its normals and masks (0.6, and that is within the above).
  - To measure plants: `without=grass`, `plants-lit` (only their depth), `plants-0` to `plants-4` (one of the five lists).
- **Smoke, glow, shadows** (2027-01-02, the same view and clock): 25.15 to 23.42 and 25.53 to 23.58 ms in two runs of 54 frames each, in turns.
  - **1.35 ms: smoke** (`puffs`, `smoke=0.01`). Nearly all particles there are puffs of far columns of smoke, some 750 of them 200 to 500 m off. Sorted by distance all together, two columns took turns and made 250 draws; emitter by emitter it is 13. Then nearly all of
    them are at half the size (before, only what was large was). One without the other brings 1.0 and 0.2. Which lamps reach a puff is now settled before the draw and not in each corner: 0.15 ms.
    In the two wrecks' scenes the picture is the same to 6 of 255. `NMS_SPECKS=1` tells what particles there are, and in how many draws.
  - **0.5 to 0.7 ms: glow** (`glow=0`: as before) begins with an eighth of the size a side in place of a fourth: 9 passes, not 11, and the largest four are gone. About half of what the glow takes is between its passes. The fourth's share is the eighth's now. At most 39 of 255 apart, in the middle
    of small lights; on average under 0.2.
  - **0.2 to 0.35 ms: shadows**: simpler shapes in the two larger squares (`shadow-detail=4`, `shadow-small=6`), and the largest, from 80 m on, in every eighth frame (`shadow-rest=4`). The middle one stays at every second: it begins at 22 m, and a walking animal's shadow would be seen to go in steps.
    The nearest, and the only one there is in space, keep what they had: with `shadow-detail=4` a belt's buckle in the cockpit stood in the shade. Squares that are not drawn anew now follow when the game moves the world's origin.
  - The final build, a third run: 25.62 to 23.67 ms. **A whole frame takes 33 ms there all the same** (34 to 36 before), and as long at size 0.4 with the card at 21.7: the processor is what it waits for at this spot now. Our part of it is 8 ms reading lists, on the game's own main thread, and 13 drawing, on ours beside it.
- **The processor at the wreck** (2027-01-02; the same spot, 599 MHz; the version before measured again the same night, so that both are of one session):
  - Whole frames: at 0.5 of the size 31.5 to 30.6 ms, at 0.4 30.0 to 27.9, which is the cap of 36 a second (27.8). The game's main thread 24.9 to 22.2 ms of work a frame, lists read in 5.5 ms instead of 7.5, ours drawn in about 11.5 instead of 12.5.
  - The app has three cores. Its threads use 2.3 of them and wait for one almost as long again: work saved on any thread counts. At 0.5 the card is busy 87% of the time, so at most 4 ms a frame are left for the processor to give there.
  - What was done: a material is read once a frame, not once for each list it is in; the game's memory is read in place; the sky's picture is made again only when what it comes from has changed, or after 16 frames (`sky-rest=`; 2 ms of our
    thread each time); a jump into the game's functions looks in one place, not three; passes that nobody sees, about 75 of 130 a frame, are not begun unless something in them counts pixels (`NMS_EMPTY_PASSES=1`: as before; `NMS_TIMES=1` says how many).
  - Alone, neither the passes nor the sky change a whole frame by what can be measured. Asking for the lists' memory ahead of time did nothing and is not in.
  - Code that a profile shows without a name (`unknown`) is the game's: pages of it that `unaligned.h` has replaced by copies.
  - The profiler counts what the headset's own compositor does in the middle of a pass ("Preempt"): 0.6 ms of a pass that took 0.5.
  - To measure: `without=smoke`, `specks` (the other particles), `shadow-0` to `shadow-2`, `shadow-plants`, `shadow-ground`, `shadow-skinned`.
- **Registers, and work in the wrong place** (2027-01-02, by a lake at night, `dev.clock=0` in a hand script holding the hour, 0.5 of the headset's size, 599 MHz): 28.35 to 25.66 ms, with the same picture (fifteen recorded scenes: half a gray level
  apart on the average).
  - 92 % of the GPU's time there is pixels' shaders, and the ground's held 19 registers of numbers, so that only part of a full load of pixels fits. `tools/quest/shader_registers.sh ground.vert ground.frag:DRY ...` says what the headset's own compiler makes of a
    shader in some 4 s, without the game; `NMS_REGISTERS=1` and `tools/quest/registers.py` the same of all that a session makes (not together with changed shaders: the driver keeps the memory, and after about four changes the app is ended).
  - **Code that is only jumped over costs nearly as much as if it ran.** Parts switched off by a number saved 0.1 to 1 ms, the same parts not compiled in 2 to 4. So what a surface cannot need gets a shader of its own: no lamp (`DARK`), not in the sea and nothing of it before
    (`DRY`; the ground's pieces by their lowest corner, for a ball round them reaches under the water on any shore).
  - **Work at the corners is no way out.** The air, the sea and the clouds' shade moved from the ground's pixels to its corners saved 4 ms and cost 3.7: with 90,000 to 330,000 small triangles in view few corners are worked on at once, and each costs about ten times
    what its instructions say. Corners' shaders are to stay nearly empty.
  - **The air in a small picture in space** (`shaders/air.comp`; 32 x 64 places by 32 distances, closer together near by; for each eye the air, and what the sea adds and lets through by the way through it): made once a frame, looked up once or three times by each pixel.
  - **The ground's choice between two tiles is made before all else**, so that the rest is in the shader once: 0.5 ms.
  - Numbers of half the size (`H1` to `H4`) where they do: fewer registers, no time by itself. Texture levels worked out by hand in place of the directions' differences: 0.3 ms, for a blurrier ground; not done.
- **The stars are one draw** (`stars.vert`, all 20 sides): drawn apart, or in joined runs, the right eye lost some of them in some frames (up to 77 % in a shot), and they flickered. Which sides are seen no longer counts; 0.1 ms.
- **The profiler's trap**: `ovrgpuprofiler -t` counts the compositor's pixels into a pass that it interrupts, 2.5 to 5 million each time. Only passes in one piece are to be believed.
- **Profiling**: `adb shell setprop security.perf_harden 0`, `simpleperf record --app org.nmsstandalone.app -e cpu-cycles:u ...`, then back to 1.

What there is:

- `tools/recomp/arm.sh out/all` compiles the lifted code (188 MB of objects), `tools/recomp/quest.sh out/all` links it with the runtime: `out/all/quest/libnms.so`, 157 MB. It is made from the game: it goes to your own headset beside the game's files, never into the app or the repository.
- What a PC and the headset do differently is in `runtime/machine.c`: the processor's identity (SSE4.2, no more), rounding, the way up the stack, fibers. Reads and writes across 16 bytes: `unaligned.h`.
- `src/tools/game_host.cpp`: the app copies `libnms.so` to its own storage (code does not run from anywhere else), and runs it on a thread of its own. The renderer is in the app's library, where the runtime finds it.
- What the card lacks of the features and extensions the game asks for is named in the log and left out (`keep_what_is_there` and `Kept` in `device.cpp`).
- `runtime/watch.c`: with no new frame for 30 seconds the log says where every thread is, and every 30 seconds how much memory the process has (`NMS_WATCH=<seconds>`, 0: off). `tools/recomp/names.sh out/all/quest/libnms.so < viewer.log` puts the game's addresses to such places, and to those of a crash.
  `tools/quest/quest.sh why` asks Android what the app ended by: too much memory is said there and nowhere else.
- **Order of memory**: the game's 38,000 locked instructions are ordered ones here, and so are its plain reads and writes of whole numbers (`memory.h`); it has none of 128 bits. Reads and writes of vectors are not ordered by themselves, only by those around them: data that is read as vectors between two
  looks at a counter (a sequence lock) could be old. None is known.

To put it there (`game` sends only what is missing, so it can be run again after a lost connection):

    tools/quest/quest.sh game out/slim out/record out/all/quest/libnms.so <a settings folder, as NMS_HOME>
    tools/quest/quest.sh play [NMS_FILES=1 ...]
    tools/quest/quest.sh log

**On a PC**: `qemu-aarch64-static out/all/quest/nms_static out/slim/Binaries/NMS.exe --start out/record` runs the same ARM64 code. It has no Vulkan, so the game ends with its own message that it wants Vulkan 1.1; what it says up to there is what the PC build says.

**The Quest's graphics card, on a PC**: the game is told that the PC's card is the headset's: its name, limits, features, formats and extensions, as far as the PC's has them, too. What it asks for beyond them is said (`card: ...`), and what its shaders need.

    adb shell cmd gpu vkjson > out/quest-vk.json
    python tools/quest/card.py out/quest-vk.json out/quest-card.txt
    NMS_CARD_LIKE=out/quest-card.txt out/all/nms_pc ...

The game goes to a planet with it and asks for nothing that is not there. It does without five extensions that it uses on the PC: `VK_EXT_memory_budget`, `VK_EXT_memory_priority`, `VK_AMD_buffer_marker`, `VK_KHR_compute_shader_derivatives`, `VK_KHR_cooperative_matrix`.
What this cannot show: the driver itself, its kinds of memory, and speed.
