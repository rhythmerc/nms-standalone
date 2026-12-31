# Third-party notices

Copied into this repository, on 2026-12-29; changes to them are made here. The licence texts are in `LICENSES/`.

- **pcrecomp** (https://github.com/sp00nznet/pcrecomp, commit 0498c7fa), MIT, Copyright (c) 2026 sp00nz: `tools/recomp/lifter/lift64_cpu.py` and
  `lift32_cpu.py`, `tools/recomp/runtime/cpu64.h`, `eh64.h` and `eh64.c`.
- **open-isolation**, MIT, Copyright (c) 2026 rhythmerc (commit d5f24a9b with the register form of its branch `register-calls`):
  `tools/recomp/lifter/base.py` (its `tools/recomp/lift.py`), `tools/recomp/runtime/guest.h`, `memory.h`, `vectors.h`, `x87.h`, `mmx.h`, `unaligned.h`; `tools/recomp/harness.c`,
  `lift_test.py` and `lift_all.py` began as its files.
  `android/` (its build files, manifest, `fetch-sdl.sh` and activity) and `tools/quest/quest.sh` began as its files too.
- **Gradle's wrapper** (`android/gradlew`, `android/gradle/wrapper`), Apache 2.0, Copyright the original authors.

Not copied: Microsoft's C++ library source (https://github.com/microsoft/STL, Apache 2.0 with LLVM exception) was the reference for the layouts in
`tools/recomp/runtime/cpplib.c`.
- **Vulkan-Headers** (https://github.com/KhronosGroup/Vulkan-Headers, v1.4.312), Apache 2.0 or MIT, Copyright 2015-2023 The Khronos Group Inc.: `third_party/vulkan`, unmodified.
- **OpenVR SDK** (https://github.com/ValveSoftware/openvr, 2.15.6), BSD 3-clause, Copyright (c) 2015 Valve Corporation: `third_party/openvr/openvr_capi.h`, unmodified; only its types are used.
- **Dear ImGui** (https://github.com/ocornut/imgui, v1.93.1, commit 1ddd7ee1), MIT, Copyright (c) 2014-2026 Omar Cornut: `third_party/imgui` (its core and the SDL_Renderer backend), unmodified.
