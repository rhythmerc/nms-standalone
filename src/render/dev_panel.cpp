#include "render/dev_panel.h"

#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_impl_sdlrenderer3.h"

#include <algorithm>

namespace nms {

void dev_panel(SDL_Renderer* renderer, SDL_Texture* canvas, int width, int height, const DevPointer& pointer, const std::function<void()>& inside) {
    static bool made = false;
    static Uint64 last = 0;
    if (!made) {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr, io.LogFilename = nullptr;
        io.MouseDrawCursor = true;
        ImGui::StyleColorsDark();
        ImGui::GetStyle().ScaleAllSizes(1.8f);
        ImGui::GetStyle().FontScaleMain = 1.8f;
        ImGui_ImplSDLRenderer3_Init(renderer);
        made = true;
    }
    ImGuiIO& io = ImGui::GetIO();
    const Uint64 now = SDL_GetTicksNS();
    io.DisplaySize = {float(width), float(height)};
    io.DeltaTime = last ? std::clamp(float(now - last) / 1e9f, 1e-4f, 0.25f) : 1.f / 36;
    last = now;
    if (pointer.on) io.AddMousePosEvent(pointer.u * float(width), pointer.v * float(height));
    else io.AddMousePosEvent(-3.4e38f, -3.4e38f); // (ImGui's "nowhere")
    io.AddMouseButtonEvent(0, pointer.on && pointer.down);
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (ImGui::Begin("nms-standalone", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) inside();
    ImGui::End();
    ImGui::Render();
    SDL_SetRenderTarget(renderer, canvas);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
}

} // namespace nms
