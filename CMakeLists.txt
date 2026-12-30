# Our renderer, as a library the runtime loads (tools/recomp/runtime/vulkan.c, NMS_RENDER): cmake -S . -B out/render -G Ninja -DGT3R_XR=ON
cmake_minimum_required(VERSION 3.24)
project(nms-standalone LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(GT3R_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(engine/revisited-engine)

add_library(nms_render SHARED src/render/device.cpp src/render/render.cpp src/render/live.cpp src/render/glow.cpp src/render/scene_renderer.cpp src/scene/items.cpp src/scene/lamps.cpp src/scene/sky.cpp src/scene/film.cpp)
target_include_directories(nms_render PRIVATE src)
target_include_directories(nms_render SYSTEM PRIVATE third_party/vulkan)
target_link_libraries(nms_render PRIVATE revisited::engine)
target_compile_options(nms_render PRIVATE -Wall -Wextra)
set_target_properties(nms_render PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
target_link_options(nms_render PRIVATE -Wl,--exclude-libs,ALL -Wl,-Bsymbolic -Wl,--no-undefined)

# Draws a frame written down by the runtime, without the game (src/tools/scene_view.cpp).
add_executable(scene_view src/tools/scene_view.cpp src/scene/items.cpp src/scene/lamps.cpp src/scene/sky.cpp src/scene/film.cpp src/scene/capture.cpp src/render/glow.cpp src/render/scene_renderer.cpp)
target_include_directories(scene_view PRIVATE src)
target_link_libraries(scene_view PRIVATE revisited::engine)
target_compile_options(scene_view PRIVATE -Wall -Wextra)
