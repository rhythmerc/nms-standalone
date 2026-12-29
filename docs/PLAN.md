# Plan

Runs the player's own installed copy of No Man's Sky natively on a Meta Quest 3, in VR, as open-isolation does Alien:
Isolation: the game's code recompiled to ARM64 on the player's machine from their copy, the renderer ours, on revisited-engine.
The repository holds our runtime, renderer and tools only.

**Targets**, as open-isolation's: 36 fps drawn, 72 shown (Application SpaceWarp); shown at 120%, drawn smaller by dynamic
resolution and enlarged over time by its temporal upscaler.

## The binary (measured 2026-12-29)

| | NMS.exe, build 27085133 | A:I (Feral, Linux) |
|---|---|---|
| Format | PE32+, MSVC, Win64 convention | ELF, GCC, System V |
| Code | 55 MB, 13.5M instructions | 32 MB, 8.1M |
| Functions with unwind entries | 83,868 | 134,979 |
| Calls through pointers | 81,201 | 81,753 |
| `lock` / x87 / AVX and BMI | 5,052 / 439 / about 7,500 | 14,199 / 543 / 1,065 |
| Graphics | Vulkan (54 imports) | OpenGL |
| VR | OpenVR (5 imports) | none |

The code sections are plain on disk, so they are read without touching Steam's wrapper (`.bind`).

## Phase 0 so far: the lifter carries over (2026-12-29)

`tools/recomp/lift_test.py` runs originals and lifted C from the same random states, on the PC (up to 20 a function).

| | tested | same | differ | never ran from a random state |
|---|---|---|---|---|
| Calling nothing (seed 11) | 486 | 397 | 0 | 89 |
| Calling others (seed 11) | 446 | 322 | 1 | 123 |
| With SSE3 to SSE4.1 instructions | 107 | 73 | 0 | 34 |

- Differences seen over all runs: 0x140EEC5B0, 0x140FCAF20, 0x140641320 and 0x1405DEA10 come from the test: on random input they read registers saved on their own
  stack, which the fast form stores as 0; with the real values stored they agree (for the last, shown with and without, in both forms). 0x143453830 was put down to
  the same at first and was a real fault, the next point's.
- **Microsoft's compiler does not keep to the calling convention inside the program**: it knows what each function changes, and lets callers count on the rest. 3,461 functions read
  an argument again after a call. The register form took every call to destroy them, as is right for A:I, and passed too little. `NmsLifter.after`, `summary`,
  `signatures` and `registers` have the rule. `__chkstk` (881 calls) is left out: it keeps everything, and our stacks need no check.
- **Time against the original on the PC**, middle function of those of 5 ns or more: 1.10x calling nothing, 1.21x calling others.
  Not yet run on the Quest, where memory order costs more (6 to 9% in open-isolation). Earlier figures of 1.6x to 2.0x were made with
  gcc, which keeps the vector registers in memory, and with arguments passed through memory. Time with clang only.
- The lifter is our own copy (`tools/recomp/lifter`, since 2026-12-29): open-isolation's with the register form of its branch `register-calls`, and pcrecomp's under it.

**All of it** (`lift_all.py`): 121,744 functions, of which 37,876 have no unwind entry (found by calls, jumps, `lea` and relocations; the first
search missed 8,329, those only named by `lea` or longer than 2 KB). Every function called straight is known. One reached only by an address that is computed could still be missing: the runtime stops and names it. 1,565 files, 887 MB of C.

Compiled for the PC by clang 23 at -O2 in about 10 minutes (8 jobs), 193 MB of objects. One file kills the compiler at -O2 (a fault of its register
coalescer's) and is built at -O1.

781 functions with an unwind entry have a switch's table inside them. Read in a straight line, tables came out as instructions, and could take real ones after them along; such
functions are now read by following their jumps. The 99 jumps through a register that have no table are calls at a function's end.

**AVX**: 61 functions use it (about 7,300 instructions), and it is not translated: `cpuid` is to say there is none. The functions with only a few such
instructions were read: they ask first, by the C runtime's `__isa_available` (0x14515F4F8, set from `cpuid`), a feature bit, or, in two (0x141948FF0, 0x1419E3FC0), a byte
of the engine's at +0x392 whose origin is not traced. How the libraries' larger groups (0x1431Cxxxx, 0x1433xxxxx) are chosen is not traced either. What is reached all the same traps with its address.

**Linked** (`runtime/pc.c`, 162 MB, no name undefined): the image is loaded at its own address as data, and calls to any address reach the lifted
function. The program's own detection of the processor (0x1434995E0), lifted, says `__isa_available` 2 (SSE4.2); AVX2's code asks for 5. 905 imports, each a stub that says its name
and stops. The game's own start (0x14349919C, the C
runtime's) runs into the program's static constructors and through them, starts threads, and gets as far as asking for Steam (SteamAPI_Init). `main` is 0x14063D6C0.

**Start and ownership** (decided 2026-12-29): the file's entry point is Steam's wrapper, which checks ownership and goes to the game's own start. A headset cannot
run it, so our runtime begins at that start, and `tools/setup/owned.py` checks ownership instead, as in open-isolation: every file against Steam's manifest of
this build, by hash. No whole copy, no record; no record, no start.

**The runtime** (`tools/recomp/runtime`, built by `tools/recomp/pc.sh`): `pc.c` loads and calls, `kernel.c` is Windows' core, `runtime.c` the C runtime, `cpplib.c` Microsoft's C++ library (laid out as in its published source), `more.c` the rest, `files.c` files:
`C:\nms` is the copy of the game, only read, and `C:\user` a folder of ours for what it saves; nothing else is reached. `NMS_LOOSE=1` answers 0 for imports that are not there, to see what else is asked for; `NMS_TRACE=1` names every import called, `NMS_FILES=1` every file.

**How far it runs** (2026-12-29, PC): into a new Creative game, on a planet, drawn by the game's own renderer on the RTX 3060 Ti: 16.7 ms a frame (its own limit) once loaded, 25-80 ms while the world is made.
100 s without a stop, one such run so far. `NMS_LOOSE=1` is still set. No save was seen to be written yet.
`vulkan.c` hands its calls to the system's driver, with a surface and swapchain of ours (nothing is shown; `NMS_SHOT` and `NMS_SHOTS` write frames) and without software renderers if there is a card.
`window.c` is one window with a mouse from a script (`NMS_MOUSE`), `offline.c` what is not there (network, voice, controllers, DLSS, XeSS, OpenVR), `steam.c` Steam. What the game writes into its own folder goes to `nms` in the folder for saves.

**Trial or full game**: the game asks Steam whether the account has app 2790030 (2789850 if it was not started as 275850; 0x142C92020): yes is the full game, no the free trial. The trial may have the same files, so
`tools/setup/steam_says.py` asks the player's Steam once at setup, by the user's decision, and `owned.py` puts the answers in the record. No answer from Steam: the trial.

Next: keyboard and longer play, saving, C++ exceptions, sound, OpenVR.

## The renderer (begun 2026-12-29)

**What the game draws** (one recorded planet frame, its own desktop pipeline, 1280x720, `NMS_FRAME`): 173 passes, 6,370 draws, 2.65 M triangles.
The main pass writes 7 color pictures and the depth (4,233 draws, 1.86 M triangles); shadows are 8640x2880 in 3 cascades (about 520,000 triangles); about 100 passes
cover the screen. On a tiled GPU nearly each of them is a load and a store of memory. That is what must go, more than the triangles.

**The cut** (the user, 2026-12-29): above Vulkan, as with Alien: Isolation. The engine keeps the scene, culling, animation, terrain and materials' data; our renderer takes the visible
objects from it and draws them itself. On the headset the game's Vulkan is a stand-in that keeps what is uploaded and drops the draws, so recording some 6,500 of them a frame in
lifted code is saved too, and the headset's driver never sees what the game asks for.

What that needs of the graphics card, counted from the start through one planet's load (`NMS_FRAME`, `frame.py --used`; on foot only, not space, flight or building):
- 7 compute jobs a frame, all for drawing (culling, light bins, one post effect). No terrain is made there, so it seems to be made by the processor. No picture is copied back to memory.
- Uploads: 43,553 to images, 47,911 between buffers.
- Pictures it makes for later use: procedural textures (`TEXTURE_FRAG_COMBINE_*`, about 8,600 draws), their smaller sizes and compression (`GENMIPMAP_*`). Our renderer has to do these.
- The menus are NanoVG's draws, to be taken above Vulkan as well. A 256x256 depth picture of the terrain from above is drawn all the time; what reads it is not known.

**The frame's description** (kept for reference): the engine reads each frame from XML (`PIPELINES/*.BIN`: targets, stages, which materials' draws go where, by class and context) and accepts
ours in its place (`tools/assets/pipeline.py`). With 17 effect stages emptied, the same planet took 127 passes instead of 172; grass and stars came out brighter, not explained.

**Shared code** (the user, 2026-12-29): revisited-engine is to own what open-ac, standalone-isolation and this have in common: shaders, temporal upscaling, dynamic resolution, space
warp, XR. The base for the upscaler is standalone-isolation's. Those two repositories are left alone for now. Here: `engine/revisited-engine`, branch `shared-rendering`.
`render/temporal.*` and `render/lenses.*` are there, without the ties to that game's level renderer. Its shaders compile to the same bytes as standalone-isolation's (two unused
uniform members aside). Still there only: smoke and fog drawn small, whose shaders have that game's grading curve in them.

**One device, on the PC** (`src/render/device.cpp`, `NMS_RENDER=1`): a tool for development, so that our renderer can read the game's own meshes and textures and show its picture beside
the game's. SDL makes the device, without a patch: our library is what SDL takes for Vulkan's loader, and it puts the game's requests into SDL's. The game's calls get the same handles, and
the one queue has one lock. The game's finished picture is an SDL texture, read where it was drawn. At the main menu our enlarged copy was the game's picture to 0.0007%, at 16.7 ms a frame.

**The visible objects** (build 27085133; read by `src/scene/items.cpp`): the engine draws a list per stage through a function of the kind of object, with the stage's name (`LIT_DEFER_ZE`, `SHADOW_FADE`, ...)
and the camera. `14190EF50` draws meshes, `1419E2C60` the ground, `14196F4B0` particles (not read yet). The linker puts ours before the first two (`pc.sh`, `--wrap`), so nothing is lifted again for it.
- A list: order at +0, chunks of 128 entries at +0x48, count at +0x50. An entry, 256 bytes: matrix, +0x60 material, +0xc0 geometry, +0xd0 index count. The ground's has its vertex buffer's number at +0x74.
- A texture's image is at +0x268 of its resource. (+0x260 is something else that at times equals another image's handle.)
- The ground is colored by the planet: hue, saturation and value moved from each tile's average to the palette, both in the constants given to its draws.

`NMS_SCENE=<n>:<file>` writes down one frame's lists with their meshes and textures; `scene_view` draws that file with our shaders and the shared upscaler, without the game. First picture, 2026-12-29:
1,991 meshes and 337 pieces of ground at 1280x720 shown at 120%, 0.8 ms a frame on the RTX 3060 Ti; ship, suit, tower and hills stand where the game's picture has them. Against that picture it lacks:
- the small plants (not in either function's lists; the frame has 88 indirect draws, which are probably they),
- skinning (the figure stands with its arms out), transparent and glowing things, shadows, sky, clouds, particles,
- the game's light: sun and sky colors, haze and tone are placeholders. Ground tiles have hard edges, without the game's mixing, normal maps or its choice for slopes (ours is a guess).

**Next**: the plants; skinning; the game's sun, sky and fog values; then the lists live instead of from a file.

## Phases

| Phase | Work | Done when |
|---|---|---|
| 0. Feasibility | Lifter (above); the PC game measured in VR: memory, CPU a frame, draws, terrain's compute; the cut between engine and renderer | Lifted code matches on the Quest; the numbers fit 8 GB and 27.8 ms, or it is known what must give |
| 1. Scene viewer | The game's models, materials and one captured patch of planet in our renderer; motion pass with the TAA | Walked in the headset at 36/72, 120% |
| 2. Headless | All of it lifted; on the PC, then on ARM64; renderer, network and audio stubbed | A save loads and ticks on the Quest |
| 3. Joined | Live scene, terrain, UI; OpenVR answered from OpenXR | On foot on one planet in VR |
| 4. The game | Ships, space, stations, bases, weather; saves | An evening's play without a crash |

Offline only: PlayFab, Party and matchmaking are stubbed.

**The cut**: earlier work on version 4.13 found that the engine writes each frame as a list of named commands,
and queues a view with this frame's and the last frame's cameras for both eyes. The scene manager above that is where to take
objects from; the previous matrices are what the motion pass needs. All to be found again in this build.

## Open

- **The Mac version.** If its ARM64 code can be used, most lifting falls away. Not looked at: whether it has the VR code, what
  it needs of macOS, and that its renderer is Metal. Worth a day before phase 2.
- What on Android answers the Win32 calls: a thin layer of ours, or parts of Wine.
