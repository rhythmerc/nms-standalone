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

**Steam and GOG** (decided 2027-01-02): both versions are to be supported, multiplayer only through GOG's. Steam's signs in with a Steam ticket alone, which a headset cannot get without imitating Steam's client. For GOG's the way is
[comet](https://github.com/imLinguin/comet)'s: the player's own GOG login, and a token for the game from GOG itself, which refuses who does not own it. GOG's build 60265751958738515 is the same revision as Steam's 27085133 (187408): all 116 files of
GAMEDATA have the same size and the same first and last piece by GOG's manifest, and the other libraries the same size. Only `NMS.exe` differs, so it needs a lift of its own, the addresses we know by number found again, and an ownership check by GOG's manifest.
Read from that `NMS.exe` (not run): it has no wrapper section (`.bind`), signs in to PlayFab with `PFAuthenticationLoginWithOpenIdConnectAsync` under the name `GoGOpenId`, listens for an encrypted app ticket (`IEncryptedAppTicketListener`; for Hello Games' own servers, it seems), and
uses nine functions of `Galaxy64.dll`: Init, Shutdown, ProcessData, GetError, User, Friends, Stats, Apps, ListenerRegistrar. So a `galaxy.c` beside `steam.c` may do, and no Galaxy library need be lifted.

Next: longer play, saving, C++ exceptions, sound.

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
and the camera. `14190EF50` draws meshes, `1419E2C60` the ground, `141988F70` plants and rocks, `14195DAF0` stars, `14196F4B0` particles. The linker puts ours before each (`pc.sh`, `--wrap`), so nothing is lifted again for it.
Several threads draw lists at once.
- A list: order at +0, chunks of 128 entries at +0x48, count at +0x50. An entry, 256 bytes: matrix, +0x60 material, +0xc0 geometry, +0xd0 index count. The ground's has its vertex buffer's number at +0x74.
- A texture's image is at +0x268 of its resource. (+0x260 is something else that at times equals another image's handle.)
- What moves by bones has rows of matrices at +0xc8, their number at +0xdc, and the last frame's after them; joints and weights are in the vertices, by the layout at +0x488 of the geometry.
- Plants and rocks: an entry is all of a kind near by. A compute job of the game writes which are seen and how many into buffers that the draw reads (`NmsMany` in `render.h`); each has a record of 176 bytes. So the culling still is the game's, on the card.
- Grass is tinted by the ground's palette, mixed by a noise.
- The ground is colored by the planet: hue, saturation and value moved from each tile's average to the palette, both in the constants given to its draws.

**The light** (`src/scene/sky.cpp`, `src/render/shaders/light.glsl`): the engine keeps a planet's sky, fog, sun and ground colors on a material per planet, `PLANET<n>ATMOS`, and the last pass's color tables on `POSTPROCESS`; both are found
by name among its resources. The light that casts shadows, a moon's at night, is in the state of the `LIT_DEFER` draws. The colors are worked with in ACEScg, as the game does. The sky is worked out on the processor into a 64x64 picture (1.3 ms on this PC,
every eighth frame), which also gives the light from all round and the haze's color.
The headset's shaders have the color tables and the film in one (`bake.frag`), for four distances: the game mixes its near and far table before the film, and a mix of only the two finished ones turned sand at some tens of meters pink.

**The ground** (`ground.frag`): a triangle has two tiles and a share of the second at each corner. A tile is four pictures: slope, slope's second kind, flat, flat's second kind (numbers +0, +2, +1, +3), the kinds spread by noise with the planet's scales;
within 64 m there are finer ones (+8). Where any two meet, the higher shows, by the heights in the normal maps. Two sizes by distance are mixed. That can be up to 32 lookups where two tiles meet, so the Quest may need less.

**The ground is drawn twice by the game**: with one tile at each place (`STC_T_SPLIT`), then near by with the mix of two, moved along the normal by the mix's height (`LIT_DEFER_TESS`; the height is read at one tile in 32 m). Where that height is below a half, and farther off, the first one is what is seen. `ground.frag` picks between the two in
one pass (`both`, `Mixed.top`), the first one being the nearer of a triangle's two tiles. From how far on there is only the first is a guess, 20 m (`kTwice`). Tiles from 20 on are what can be mined, and metal (`kOre`).

**Shadows**: the engine makes lists of casters for three squares around the player (17, 55 and 254 m to each side) with the sun's or moon's camera, contexts `SHADOW_FADE` and `SHADOW_INSTANCE_FADE`. We draw them into one 6144x2048 depth picture in a pass.

**Clouds** (`clouds.frag`): their numbers are on `MATERIALS/NEWCLOUD.MATERIAL.MBIN`, their pictures among the engine's textures by name. We march through them into a round map of the sky (1024x1024), one of 32 strips a frame; a map is shown only when it is whole, by turning from the last one into it while the next is drawn, all strips of one as the clouds were when it began, and smoothed (`clouds_even.frag`). The low ones go 35 m/s (`gWindOffset`, 25 along each axis) and the high ones stand still: so while a map is shown it is looked up where the wind has taken it since (`clouds_moved.glsl`), and the high ones are drawn by the sky itself (`heaven.glsl`). So both eyes share it and the sky costs four lookups.
The game's own draws them for each picture. Their shadow on what is lit is one lookup in the cover picture where the way to the sun meets the middle of their layer; at its darkest it leaves 45% of the sun, as in the game. The map is only for the sky: clouds do not pass before mountains, and from above them there are none yet.

**What moved by itself**: an entry has its last matrix at +0x70 and its last bones after the present ones. Those that changed are drawn again for the upscaler (`Temporal::movers`).
**What sways**: a plant among many leans by two numbers that the engine's compute job writes each frame (`x.w`, `y.w` of the 176 bytes), and the last frame's are beside them (`z.w`, `at.w`).
Those no farther than the cut `sway` (12 m) are drawn for the upscaler, too (`mover.vert`, `MANY`); without that they count as standing still and smear.

**Live** (`src/render/live.cpp`, `NMS_RENDER=1`): each list is read on the thread that draws it, and the frame is drawn when the game shows its own. The game's buffers and images are used where they are: SDL is given the game's
handles for ones it makes (`borrow()` in `device.cpp`). This is for the PC; on the headset the stand-in has the data instead. 2026-12-29, standing on the planet, 1280x720 shown at 120%: 2,373 items, 1.2 ms a frame to read the lists, 2.0 ms to draw on the processor's side.
The game still draws its own frame as well, so its frame time (23 ms) says nothing about ours. One start of four failed with a lost device before anything was drawn (the kernel's log: Xid 32); not explained.

`NMS_SCENE=<n>:<file>` writes one frame down; `scene_view` draws that file without the game. `NMS_CLOCK=<seconds since 1970>` sets the game's clock at its start, so that a planet is seen at the same hour each time.

**Colors, gloss, glow.** The engine keeps its sky, haze and clouds in Rec. 709 and turns them to ACEScg as it puts them into the picture; so does ours. Surfaces mirror
the sky and ground from a small picture made with the sky's (five roughnesses), and the sun by GGX. What is bright, or a light itself, is written beside the color, blurred
(`render/glow.h`, 11 small passes) and added to the next frame's light before the color tables. Lamps, signs and screens (`LIT_FORWARD`: added, or solid lights; `MBOIT_LIT_FWD`:
let through, sorted by distance) are drawn after what is solid. Grass glows at night in waves, by the engine's clock (`0x14724a004`).

**Lamps** (`src/scene/lamps.cpp`; at most 32, by tiles of the screen): the engine packs those near the player for its own light pass (a call's +0x110, then +0x13d0, then +0x310): 32 bytes of place, reach, direction, cone, way of
falling off and layers, 16 of color. A material's `gLightLayers`, among its whole numbers at +0x230, says which light it; one without it, as the ground's, takes layers 1 and 2 (the player's own fill light, layer 4, must not reach the ground). Their light has no shadows, as in the game's pass. 167 were packed at night in the place measured.

**What is all round** (`sky_picture()`, `draw_around()`): the light from everywhere and what surfaces mirror come from a picture of the sky and of the ground round the eye. The ground is the engine's own list for its reflections
(context `REFL_DUALP_GGX`, 273 pieces, no plants or buildings), drawn 64x64 as seen upwards; again after 25 m, when the sun has turned, and every 300 frames. The engine puts its sky into that picture without turning it from Rec. 709 to ACEScg, and so do we. Its light on
rough surfaces is made from small copies of the picture: against an exact sum it has the same average, 80% of what changes from one side to the other and 47% of the next order, by day and night (measured from its own passes). What a rough surface
mirrors is a formula fitted by `tools/render/fit_gloss.py`.
Under a roof the engine lays one more light over that whole picture (`IMAGEBASEDLIGHTING_FRAG_BLEND_INDOORS`, no depth test): `mix(0.15, 0.4, 0.5 y + 0.5)` times a color, by a share. Both are `gGenericParam1Vec4` of the shader `IMAGEBASEDLIGHTING`; the caves' own
light is `gAuxLightColourVec4` and `gAuxLightDirectionVec4` of `TERRAIN`. The engine sets these for a whole shader, not a material (`0x141883da0`; `cave_light()`). In one cave the share is 0.35 and the picture's mean 0.118 0.122 0.110; without this light ours was 0.059 0.055 0.030.
The torch is not what lights a cave: on the PC the game's rock outside the beam is the same within 5% with the torch off (`dev.torch=0`).
**The game's own renderer shows wrong colors on the headset** (orange grass where the PC has yellow-green; why is not known): colors are compared with it on the PC only.

**The sea**: what is seen through it takes the color tables by the distance to its surface. It mirrors what is all round it, blurred by how rough the waves are, as the game does (the bare sky in that direction is the horizon's color, and made the sea lilac), its waves are the sum of the game's own spectrum (`waves.frag`), and the light on its bed fades with the depth. Its surface stays even: the waves only turn
the light.

At night most of the color of the game's deep water is the sky it mirrors; ours mirrors less of the glow, and so the bed, and gaps in it, show more.
The sun on its bed is multiplied by `caustics.frag`'s picture, made of the game's two in each frame. The game loads those only once it has drawn its own sea: we ask for them (`Live::find_passes`).
To compare light with the game's passes: `NMS_RAW` shows ours after the first film curve, the game's is before it, so the same curve has to go over theirs (and a build with `RAW` defined for the headset's shaders).

**The ground's pictures** (`ground_lean.glsl`): one surface, and where two meet the color of the other one on top. At one place on the headset (599 MHz, half size) a frame takes 22.1 ms with this, 22.0 with dots instead, and 27.1 with all of both mixed.

**Ground in the shadows** casts from one side only: the rims that hang down between its pieces threw stripes on the slopes beside them, which came and went with the pieces in the squares.

**A square's far side**: what lies deeper than the square reaches is lit unless something in it casts (`sunlit()` cuts the depth off at 1). Without that it was dark: large patches that moved with the head, as the squares do.

**What casts now and then**: the game's list for a square has things in single frames (in a cockpit in space the seat, in some 3% of them). Its own picture hardly shows that; ours flickered. A thing casts from the third frame in a row on (`Live::steady`). In space the square of far things, in the list once in some 40 frames, is left out.
The blue light that comes and goes in that cockpit is the game's own lamp.

**What is near** (the engine submodule's `render/occlusion.h`, 3 passes at half size): how much round a place is free, in which direction that is, and contact shadows, from the last frame's depth and a 16-bit picture of each surface's direction and translucency. The game's rules: what lets
light through hides up to 75% less; the light from all round is looked up towards what is free; a contact shadow's ray goes evenly in distance over the screen, not as a straight line would, which is what brings it to the foot of the grass. It is blurred before use, as `Temporal` keeps
the bright among noise and would lose the shadows.
The headset's shaders have none of it: at a quarter of the size and without contact shadows it still took 2.0 ms of 29 (599 MHz).
They have one small pass for grass instead (`render/nook.h`, `nook.frag`): at a sixth of the size a side, eight looks at the last frame's depth within 0.6 m say how far what is round a place stands above it, along the planet's up; each picture is mixed
into the one before. The grass's corners look it up, and so does the ground within 40 m. In the panel: how strong, how far it reaches, whether the ground has it, and how much grass is kept far off and from where (`nook=`, `nook-around=`, `nook-ground=`, `grass=`, `grass-from=`).

**One color for several pixels** (shading rates; `coarse=211`) is off: it saved 1.8 ms on the headset, but the blocks lie on the same pixels in each frame, so that edges within a surface stayed in steps. With the jitter moving by whole pixels too (the engine's `TemporalOptions::blocks`) a still picture has none; as soon as the head moves fewer
frames are blended and they are seen again. `edges=1` has the ground take a color for each pixel in triangles of two tiles (`ground.vert`, `RATED`).

**Another planet's air, from the ground**: the color before its edge is in a list of the game's shaders, `gaPlanetColoursVec4` beside `gaPlanetPositionsVec4` (`rims_of`), lit by the sun also when it is night here. From the ground it counts for at most about a fifth, and the planet is under as much haze as all that is far off (`globe.frag`).

**Leaves and skin** let light through by the material's masks (`gBuffer` alpha of the game); plants have normals turned upwards, more so far away.

**How much grows where** is the engine's: each kind of plant has an entry (`GcObjectSpawnData`) with coverage, densities, the distances at which its details change and at which it fades, and others for other quality settings. They count when a piece of ground is made, so they are not for changing from frame to frame.
Grass has flat pictures for far off as trees do, but its tufts are 16 to 33 triangles there already: its cost is the pixels it covers.

**Which kind of ground** a place has comes from the engine's `TEXTURES/SHADER/NOISEHALF.DDS` (its green channel), in the planet's own coordinates.

**Decals, painted things, the ground's kinds** (compared with the game's own picture at a wreck): decals are laid on the ground by the depth behind them and leave out what stands up in them (`decal.frag`). A material with flag 512 is painted: four colors
of the piece's own, by a mask (`Item::paint`), and pictures of several layers have the piece's layer. Where two kinds of ground meet, the higher one by their height pictures shows (`heights.frag`, `ground_lean.glsl`). Light added at night over what is dark
counts for less (`laid_over()` in `light.glsl`), else the soft round pictures round lamps stood there as orbs. Clouds are drawn once more over the planets in the sky (`sky.frag`, OVER).

**Space** (`space.frag`): nebulae by the numbers on the planet's sky material, into a map kept between frames.
**From outside a planet's air** the air is a shell (`through_air()` in `src/scene/sky.cpp`): how much it covers goes by the way through it, so it no longer fills the sky from 1,000 km off, and haze and clouds end above it. Compared with the game's own picture from a cockpit in space; landing and taking off were not looked at.

**Stars** (`stars.vert`, context `PSTREAM_SYSTEM`): one buffer of 32,760, in twenty parts by direction, of which those out of view are left out. In space the same context has entries of single points: the neighboring star systems (`Scene::neighbors`), colored by their star and sized by their distance.

**Particles** (`particles.vert`; `MBOIT_*` but not `MBOIT_ACM_*`, which are the same ones again): an emitter's record has their number at +0x50 and their places, sizes and colors at +0x60, +0x70 and +0x80, two of each, +0x94 saying which. Those in view
are sorted by distance and drawn in a pass after what is solid, whose depth they need for their soft edges; on the Quest that pass would better be part of the first. They are lit at their corners, by the sun as Rec. 709 gives it and, with bit 25 of the material's variant, by what is all round times `gMaterialParams.y`. Those of emitters (`1419C05D0`: the dust near the ground) have
places, sizes, colors and data at +0x350 to +0x368, their number at +0x1a0 and settings at +0x178. Materials with bit 29 bend what is behind them; `gRefractionParams.w` is the share of their own color, 0 for `IRRADIATEDDUST/FLAT`: nothing of those is seen, as the bending is not drawn yet.

**What it costs** (`NMS_TIMES=1`; RTX 3060 Ti; one place on foot; both in the same run, so at the same clocks; the game 1280x720, ours 1280x720 made into 1536x864):

| a frame | the game | ours |
|---|---|---|
| passes | 172 | 15, and the upscaler's |
| draws; indirect | 6,497; 84 | 3,239; 124 |
| triangles, without the indirect | 2.70 M | 1.69 M |
| the card, day; night | 6.1 ms; 6.0 ms | 2.7 ms; 2.9 ms |
| the processor | 63 ms on all threads, 15 on the one that presents (game and drawing) | 5.3 ms day, 6.1 ms night (reading the lists, and drawing) |

The game's draws more than ours does (below). Nothing of this is measured on a Quest.

Since then: the card takes 3.3 ms by day and 3.2 at night for a scene from a file, alone (average of frames 33 to 432), with the ground all round, what is near and the emitters' dust.
In the running game with all of it, in one run: ours 4.0 ms by day (the game's own 5.8), 3.6 by night (5.3); 20 passes, about 3,300 to 3,400 draws; about 2,840 items, none left out; the processor 6.7 ms (2.5 reading the lists, 4.2 drawing).

**Compared with the game**, `tools/recomp/runtime/passes.c`: `NMS_PASSES=<folder>` writes down what each of the game's passes made in one frame, `NMS_SAMPLED` what they read. The same place by day and at night, before the haze: by day grass near by is within 16% of the game's (far away up to 22% darker), hills 8 to 20% darker,
the path 9 to 16% brighter; at night the path is 1.5 to 2 times too bright. The game's screenshots have its display over them, so averages are taken from the passes.

Against the game's picture ours lacks:
- light shafts; lamps' light in the air; clouds before mountains; bending of what is behind some dust; shadows of plants far away; red light on some hills; water; wind and fading of plants,
- contact shadows as wide as the game's: at the foot of the grass ours keep away about half as much,
- the visor's effect; without a headset also the menus and the display,
- seen on a second planet (Robitisla, bare and hot, by night): other planets in the sky (one with a ring), a brown haze near the ground, and sunlight that reaches ground behind a mountain, past where the shadows end.

**Both eyes** are drawn in one pass (`SceneRenderer(..., eyes = 2)`; shadows, the sky's maps and the surroundings' picture once for both). `headset_view` draws a captured frame in a headset and
times it, whole and by parts: `docs/QUEST.md`. The first times on the headset are there too: 238 ms a frame, uncut, against a target of 27.8. Khronos' validation has nothing to say with one eye or two.

**Next**: what to cut by those times; the path at night; then what else is missing above.

## VR (2026-12-30)

The game's own VR mode runs, with `NMS_VR=sim` (a made-up headset, for tests) or `NMS_VR=xr` (OpenXR; tried with Monado on the PC, not yet on the Quest).

**OpenXR directly, not through xrizer.** The game speaks OpenVR; `runtime/vr.c` answers the five interfaces it asks for, and `src/render/headset.cpp` gets poses, input and vibration from the engine submodule's OpenXR session. xrizer
would translate the calls but present the game's own picture, which we replace; it is GPLv3 and has no Quest build. With a recompiled program there is nothing to hook: the imports are already ours.

- Our renderer draws both eyes into one image of two layers, from the runtime's newest poses. The engine's cameras have the head pose it was given for the same frame (measured with a head that moves), so the world is found by taking that pose back out.
- Most of the engine's lists are for both eyes at once; the others have one eye's camera squeezed into its half of a side-by-side picture (`live.cpp`).
- **Display and menus** (`src/render/panels.cpp`): the game draws them with NanoVG into pictures of their own, whose size does not follow the eye's, and hangs those in the world as meshes. We take its pictures and draw the meshes over the
  finished image, after the upscaler, with four samples a pixel, so the text is as sharp as the headset's image allows. The player's body is drawn into their depth, to hide what is behind it. Seen right in both eyes, with the made-up headset and with Monado: main
  menu, compass, planet's name and weather, messages, markers, pause menu (log, options).
- **The galaxy** (`src/render/galaxy.cpp`), as it is flown through while loading: its haze into a small picture that is softened, then background, dark clouds, stars and their tails, all added up as a display shows them, without tone mapping, as
  the game does. The map draws from the same lists, but was not looked at yet.
- **Beams and sparks** of the multi-tool: the beam is drawn as in flat mode. In VR the game's own is some eight times fainter here; why is not known. Added light is laid over the finished ground, and the upscaler is told where, or sparks leave
  long trails.
- **The game's own view is not drawn in VR**: its large lists are read and then dropped (`unseen()` in `scene.c`). Its pictures for the eyes, shadows and fog share one piece of memory, and passes into them alone are empty (`vulkan.c`): only draws are left out, as the game's pixel queries are begun and ended in the same command buffers, and reading one that never began hangs the card. It still draws the
  display, the ground's cache, reflections of the sky, procedural textures. `NMS_GAME_DRAWS=1`: everything, for comparing. On the PC, on the planet with the multi-tool firing: 29.7 ms a frame against 32.1, the game's card time 3.9 ms against 5.5, processor 84 ms on all threads against 95.
- **Things alone in the display** (the figure behind the inventory, what is made or found) are drawn by the game itself, through a camera that looks straight ahead (`preview()` in `scene.c`), into its main view, from there with its glow into a picture of 1920x1080, and that goes into the menu's. So those pictures have
  memory of their own, and passes into them are carried out while there is such a thing (`SOMETIMES` in `vulkan.c`). Without that the inventory's background was black. The same is expected to have made what is shown of a scanned creature black: not looked at yet.
- **Textures are asked for by us.** The game loads a texture's larger sizes once pixels were drawn with it, which it counts on the card (a query for each texture). Without its drawing we ask for those of the materials in our lists, with its own
  function, each frame. For some seconds after landing a few are still small. Those no longer used are not given back (below, Memory).
- **Effects over the whole eye** (`effects.frag`): the hazard overlay, dark edges, low health, hits, scan line, camouflage, fades to a color. Their values are read from the game's one material for them (`UI.MATERIAL.MBIN`). Those that only cover or darken are
  blended; the others read the finished picture, for which a copy is kept while they last. `NMS_EFFECTS=<name>=<x>,<y>,<z>,<w>;@<frame>` sets a value in the game's material, so its picture and ours show the same: compared that way, not yet in play. Only in VR so far. On the headset, over a whole eye: 2.1 ms; now they are drawn in tiles, and only those that show something (`shown_tiles()`): 1.1.
- **By the hand**: the player's body hides the display behind it, as in the game. With the back of the left hand towards the face (`NMS_HANDS`: `left.px=.2 left.py=.25 left.pz=-.05 left.left=-80 left.roll=210`) a card shows beside it: quick menu, inventory, build menu. The other hand points at it and pulls the trigger (`right.pz=.05 right.up=101 right.left=71`: inventory; `99`, `52`: build menu).
- **What shines** (context `LIT_FORWARD`): a call's kind is at `+0xf0`: 6 draws into the light, 5 the same pieces again for motion and normals only, which is left out. A material's class is at `+0x1cf`: 0x13 is laid over what is behind it, 0x02 and 0x16 are added (matched with the
  blending of the game's pipelines; 0x10, seen once, is taken for added). Vertex colors and moving pictures go by the material's flags (1024; 32768 steps through parts, 65536 slides), as the shader's number is a hash for some.
- **Glass in VR** comes in a list of its own (`LIT_FRWD_REFR`), drawn like that of flat mode, without bending what is behind it. Not yet seen from near.
- **What a mesh shows of itself** is in the second word of its flags (`Material::panel`): only with 1 and 4 does its picture's alpha make holes, else it means something else (animals lacked heads and backs until that was told apart). With 1 and 32 `gDissolveDataVec4`
  counts: what lies past that plane is not there, its edge glows; (0, 0, 0, -1) hides all of it, as the player's own backpack in VR. An entry's `+0xde` is how much of it is there while it fades (3 x / 255 - 2).
- **Not there yet** (`LIT_FORWARD_WITH_MASK`, `ghost.frag`): the ship before it is called. `gMaterialSFXVec4`, `gMaterialSFX2Vec4` and `gMaterialSFXColVec4` say how it looks. The mask keeps it out of the glow. It is drawn once a pixel, its depth first, so that the upscaler can be told (the stored depth below 0) and no trail stays.
- The quick menu is on the left hand's card (`right.up=103 right.left=90`, grips to scroll). In VR on the PC the scripted trigger selects nothing in it, for a reason not found; in the flat mode it works (`NMS_KEYS`: x, q or e, f).
- Not seen yet: the galaxy map. From a ship's cockpit in space one small yellow glow is missing. Asteroids near by are drawn (`rock.vert`, `rock.frag`), so far only seen from afar, 300 times as large (`NMS_ROCKS=300`).
- **Flat pictures of what is far** (`Scene::cards`, `impostor.vert`, `impostor.frag`): asteroids, trees and rocks. At run time the game makes 8 x 8 pictures of each kind from all round, in one texture each for color (linear), normals (octahedral) and masks; asteroids also from below.
  An entry of the plants' lists is one if its group has 0xff at `+0xcc`; it has no mesh, only the same lists of places. The game mixes the three pictures nearest to the eye's direction in each pixel; ours takes one of them by noise, and the upscaler mixes. Not found yet: the mesh's
  `gImposterBounds` (how much of the pictures is used: ours draws cards of the whole size) and `gBboxDepthAndClips` (whether they are also from below: ours goes by the material's name, `/SPACE/`). While one fades in or out only its mesh is drawn. They cast no shadows.
  Both eyes get the same card, lit as from between them (`FAR_OFF` in `light.glsl`): lit by each eye's own place, a Quest's right eye had them without the light that goes through leaves (its compiler: the same shader with unrelated lines added was right).
- **The game moves its world's origin** in fast flight (the pulse engine: every few frames, up to 2 km), and gives each mesh's place in the last frame by the new one. `origin_shift()` in `live.cpp` finds by how much from what stands still, and the upscaler's last views are moved along.
- **Thin things** (grass, a far station's beams) keep their history where the upscaler's depth test would drop it (`Cuts::thin`, `cuts=thin=0` without; "thin things steadied" in the panel): a little softer in motion, instead of crawling.
- **Hands** turn about the controller's grip, not its aim: SteamVR's own offset between the two for a Touch controller (`kPalm` in `headset.cpp`).
- When the display first comes up, a few of its pieces (13 of 204) are missing for one frame, until they are read.
- On Monado: menu, loading and planet with 1680 wide eyes, 50 ms a frame, which is its null compositor's 20 Hz. An eye image larger than the runtime's most stopped the compositor at the first frame; it is held to that now.

Input for tests: `NMS_HANDS` (controllers; `px`, `py`, `pz` move one), `NMS_KEYS=<frame>:<key>,<frames>;...` (keyboard, flat mode), `NMS_MOUSE`. Walking and the jetpack work with the keyboard, walking also with the left stick in VR.

## Memory (2026-12-30)

(On the headset itself, 31 December: `docs/QUEST.md`, "The game itself". Since then textures are on the card only once they are used, and the game's blocks there are smaller: the figures below are from before.)

An app on the Quest 3 gets 5.75 GB, for processor and graphics together. **The game does not adapt to the memory there is**: it asks for the amount three times, twice for its log and once for a warning. Its pools are a fixed table in the program
(TkGeneral 1100 MB, Graphics 2240, Voxels 420, Global 400, SingleBuffer 256, Audio 210, small blocks 1004), 7.4 GB in all, of which only what is touched takes memory. Reporting a 2 GB card saved some 70 MB of textures.
`TargetTextureMemUsageMB` (1280) is in its globals, but no code that uses it was found. The console and phone presets in the same file have no memory settings either: they are quality levels.

Standing on the planet in VR, all settings Low, MB (`NMS_MEMORY=<file>` lists them every 500 frames):

| | As it is | Now | How |
|---|---|---|---|
| What the game draws into | 1772 | 476-517 | It is told of eyes of 420x440, and what only its own view needs shares one piece of 64 MB (counted here). 702 with `NMS_GAME_DRAWS=1` |
| Its small blocks | 876 | 570 | `runtime/pools.c`: the game links every free block at its start, which touches them all; now shortly before they are used |
| Its other pools | 1100 | 1100 | |
| Textures | 1306 | 1327 | Medium: 1745. 28 pictures of 4096x4096 are 315 of it |
| Meshes and other buffers | 446 | 446 | |

Without the driver, our renderer and the runtime, that is some 3.4 GB for the game on the PC with what it draws dropped (1.7 GB of pools, 1.3 of textures, 0.45 of meshes and buffers). It is an estimate for the Quest, not a measurement there.

**What the textures are** (planet, turning round once, with the settings of `out/home-vr`; `NMS_MEMORY` names them): 1740 MB, of which our lists held 240. Icons of the interface 345 (5544, all loaded from the start, none in a smaller size); effects 329, of which fourteen sheets of
4096x4096 for water, goo and the like 224, also in one size only; the space station 195, all but some 20 of it in larger sizes although it is not in sight; planets 316; player, tools and ships 177.
Giving back what is out of view was tried: at most 170 MB of what our lists held could be freed. The game's request function with the smallest size (its third argument) spoiled other pictures for textures the game paints itself (`.PROC.`, with a loader at `+0x240`), and did nothing for those from files. Not in use.
More is to be had from the icons and the sheets at half size, made when they are loaded, and from the station's.

**Files** (2026-12-30; the copy is 33.4 GB): textures 25.1 GB, sounds 2.8, the same sounds again as one package (`PC_STREAMING.PCK`) 2.8, geometry 2.4, all else 0.35. Copies within an archive are already kept once.
- The package is not needed: each of its 28,550 sounds is there as a file too, and neither a start to the menu nor one to a planet reads any of it (`NMS_READS=<file>` writes down what is read: 1.09 GB to the menu, 2.03 GB with the planet).
- With no texture level above 2048: 21.8 GB in all; above 1024: 13.6 (13.8 with the sheets below kept whole); above 512: 8.3 (all without the package). In captured daylight scenes at the headset's size 1024 cannot be told from the full ones; 512 blurs the ground (`NMS_TEXELS=<n>` for `scene_view`).
- **How** (`tools/setup/slim.py <game folder> <record> <out folder>`, 40 s): 33.5 GB become 14.1. The levels are filled with zeros, and the files keep their size and header: textures made smaller outright were loaded, but the ground came out wrong and they stayed at their smallest.
  Sheets of one size (interface, effects) stay whole. The package of sounds goes, and so do the libraries, which the runtime does not load.
- **Checked**: all 197,028 files against the full copy (the same but for the 5,818 with levels left out); three planets in VR from the small copy alone, where no texture was loaded in a size that is left out. Not tried: a station, space, a freighter.
- **The cap**: TextureQuality is a number of levels to leave out (Low 2, Medium 1, High 0, Ultra -10), asked for in one place, `142C58D30`. `slim.py` leaves a note in the copy (`slim`: `most 1024`), and `runtime/quality.c` never lets that number fall below what the note needs. With the settings at Ultra
  nothing was loaded that is not there. Which copy to offer as the usual one, 1024, 2048 (about 22 GB) or whole, is to be decided by memory and looks on the headset.
- **By size** (`NMS_TEXELS=<n>`, for tests; off unless it is set): what High would load, but none larger than n. The setting leaves out as many levels of every texture, and a texture's file may add to it (dwCaps3 in the header: 1 to 3 more for 9,463 of 32,586), so with Low one of 2048
  comes out at 512 or 256, though the small copy has 1024. The game keeps that number with each texture (`+0x3e8`) and adds it wherever it asks for the setting: `runtime/quality.c` puts one by size there and says 0 for the setting. It may not be negative: parts of the game read it without its sign.
  On the planet in VR, textures in all: Low 1360 MB, 512: 1491, 1024: 1833. Low blurs the glove and the ground; 512 has nearly all of what 1024 has. Nothing was loaded at a size the small copy leaves out.
- Archives: a chunk that does not get smaller has to be stored as it is; a larger one runs over the game's buffer. Stronger zstd saves 3 to 7% more.
- The game fills a texture's small levels first and the larger ones once it is asked for; until then they hold what was in that memory. So we show an image from the largest level on that was copied into (`Live::filled`), and ask for the pictures of a full-eye effect while it shows (`Live::asks`).
  Before, a hazard's haze was noise with TextureQuality Low.

**Over time**: within 15 MB for two minutes on the planet, over a short walk. Not tried: long travel, space, stations, another system, large bases.

If more must go: the 4096 pictures at half size (some 240 MB), and other sizes in the pool table, which our runtime could change in memory.

The small eyes are the default with our renderer. With all of the game's drawing on, what is drawn into takes 645-740 MB with them, against 1878 with eyes of the headset's size (`NMS_GAME_EYE=0x0`, or `<width>x<height>` for another).

## Phases

| Phase | Work | Done when |
|---|---|---|
| 0. Feasibility | Lifter (above); the PC game measured in VR: memory, CPU a frame, draws, terrain's compute; the cut between engine and renderer | Lifted code matches on the Quest; the numbers fit 8 GB and 27.8 ms, or it is known what must give |
| 1. Scene viewer | The game's models, materials and one captured patch of planet in our renderer; motion pass with the TAA | Walked in the headset at 36/72, 120% |
| 2. Headless | All of it lifted; on the PC, then on ARM64; renderer, network and audio stubbed | A save loads and ticks on the Quest. **ARM64 so far**: linked, and starts in an emulator up to Vulkan (docs/QUEST.md, "The game itself") |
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
