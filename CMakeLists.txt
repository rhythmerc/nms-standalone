# Our renderer, as a library the runtime loads (tools/recomp/runtime/vulkan.c, NMS_RENDER): cmake -S . -B out/render -G Ninja -DGT3R_XR=ON
cmake_minimum_required(VERSION 3.22)
project(nms-standalone LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(GT3R_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(engine/revisited-engine)

# The developer's panel (src/render/dev_panel.cpp).
add_library(imgui STATIC third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp third_party/imgui/imgui_tables.cpp third_party/imgui/imgui_widgets.cpp third_party/imgui/imgui_impl_sdlrenderer3.cpp)
target_include_directories(imgui SYSTEM PUBLIC third_party/imgui)
target_link_libraries(imgui PUBLIC revisited::engine)
set_target_properties(imgui PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

set(DRAWS src/scene/items.cpp src/scene/lamps.cpp src/scene/sky.cpp src/scene/film.cpp src/scene/capture.cpp src/scene/holes.cpp src/scene/shapes.cpp src/render/glow.cpp src/render/behind.cpp src/render/nook.cpp src/render/scene_renderer.cpp)
if(NOT ANDROID)
add_library(nms_render SHARED src/render/device.cpp src/render/render.cpp src/render/headset.cpp src/render/dev_panel.cpp src/render/live.cpp src/render/tags.cpp src/render/galaxy.cpp src/render/panels.cpp src/render/sound.cpp src/render/learned.cpp src/render/glow.cpp src/render/behind.cpp src/render/nook.cpp src/render/scene_renderer.cpp src/scene/items.cpp src/scene/lamps.cpp src/scene/sky.cpp src/scene/film.cpp src/scene/holes.cpp src/scene/shapes.cpp)
target_include_directories(nms_render PRIVATE src)
target_include_directories(nms_render SYSTEM PRIVATE third_party/vulkan)
target_link_libraries(nms_render PRIVATE revisited::engine imgui)
target_compile_options(nms_render PRIVATE -Wall -Wextra)
set_target_properties(nms_render PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
target_link_options(nms_render PRIVATE -Wl,--exclude-libs,ALL -Wl,-Bsymbolic -Wl,--no-undefined)

# Draws a frame written down by the runtime, without the game (src/tools/scene_view.cpp).
add_executable(scene_view src/tools/scene_view.cpp ${DRAWS})
target_include_directories(scene_view PRIVATE src)
target_link_libraries(scene_view PRIVATE revisited::engine)
target_compile_options(scene_view PRIVATE -Wall -Wextra)
endif()

# The same in a headset, timed (src/tools/headset_view.cpp): the Quest app's libmain.so (android/), or a program for one on a PC.
if(ANDROID)
  # With what the recompiled game needs of ours when the app hosts it (src/tools/game_host.cpp).
  add_library(main SHARED src/tools/headset_view.cpp src/tools/game_host.cpp src/render/device.cpp src/render/render.cpp src/render/headset.cpp src/render/dev_panel.cpp src/render/live.cpp src/render/tags.cpp src/render/galaxy.cpp src/render/panels.cpp src/render/sound.cpp src/render/learned.cpp ${DRAWS})
  target_include_directories(main SYSTEM PRIVATE third_party/vulkan)
  target_link_libraries(main PRIVATE imgui)
  set(HEADSET_VIEW main)
else()
  add_executable(headset_view src/tools/headset_view.cpp ${DRAWS})
  set(HEADSET_VIEW headset_view)
endif()
target_include_directories(${HEADSET_VIEW} PRIVATE src)
target_link_libraries(${HEADSET_VIEW} PRIVATE revisited::engine)
target_compile_options(${HEADSET_VIEW} PRIVATE -Wall -Wextra)
