#pragma once

// Cuts by name, as the tools take them and the running game's NMS_CUTS.

#include "render/scene_renderer.h"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace nms {

// The parts of a frame that can be left out to measure them.
inline constexpr struct { const char* name; std::uint32_t part; } kParts[] = {{"shadows", SceneRenderer::Shadows}, {"sky-maps", SceneRenderer::SkyMaps}, {"near", SceneRenderer::Near}, {"meshes", SceneRenderer::Meshes}, {"plants", SceneRenderer::Plants}, {"cards", SceneRenderer::Cards},
    {"ground", SceneRenderer::Pieces}, {"heaven", SceneRenderer::Heaven}, {"over", SceneRenderer::Over}, {"particles", SceneRenderer::Particles}, {"glow", SceneRenderer::Glows}, {"lamps", SceneRenderer::Lamps}, {"player", SceneRenderer::Player},
    {"grass", SceneRenderer::Grass}, {"plants-lit", SceneRenderer::PlantsLit}, {"plants-0", SceneRenderer::PlantsOf}, {"plants-1", SceneRenderer::PlantsOf << 1}, {"plants-2", SceneRenderer::PlantsOf << 2}, {"plants-3", SceneRenderer::PlantsOf << 3}, {"plants-4", SceneRenderer::PlantsOf << 4},
    {"smoke", SceneRenderer::Smoke}, {"specks", SceneRenderer::Specks}, {"shadow-0", SceneRenderer::ShadowOf}, {"shadow-1", SceneRenderer::ShadowOf << 1}, {"shadow-2", SceneRenderer::ShadowOf << 2}, {"shadow-plants", SceneRenderer::ShadowPlants}, {"shadow-ground", SceneRenderer::ShadowGround}, {"shadow-skinned", SceneRenderer::ShadowSkinned}}; // (without "plants-lit": only their depth)

// Cuts by their names: shadow-plants, shadow-turns, shadow-size=<n>, shadow-seen, shadow-small=<texels>, shadow-detail=<texels>, lean, depth-first, nearest-first, dark, small=<pixels>, detail=<pixels>, lamp-small=<share>, sway=<meters>, thin=<trust>, msaa=<2|4>, lens; quest: all but shadow-plants, and after it <name>=0 takes one back (not lean).
inline Cuts cuts_of(std::string names) {
    Cuts c;
    names += ",";
    for (std::size_t at; (at = names.find(',')) != std::string::npos; names.erase(0, at + 1)) {
        const std::string n = names.substr(0, at);
        const bool all = n == "quest";
        if (n == "shadow-plants") c.shadow_plants = true;
        if (all || n == "shadow-turns") c.shadow_turns = true;
        if (n == "lens=0") { c.lens = false; continue; }
        if (n == "depth-first=0") { c.depth_first = false; continue; }
        if (all || n == "nearest-first") c.lean = c.depth_first = c.nearest_first = true;
        if (all || n == "dark") c.lean = c.dark = true;
        if (n.starts_with("behind")) { c.behind = n != "behind=0"; continue; }
        if (n.starts_with("dry=")) { c.dry = n != "dry=0"; continue; }
        if (n == "dark=0") { c.dark = false; continue; }
        if (n == "combine=0") { c.combine = false; continue; }
        if (n == "moving-parts=0") { c.moving_parts = false; continue; }
        if (n == "nearest-first=0") { c.nearest_first = false; continue; }
        if (n == "shadow-turns=0") { c.shadow_turns = false; continue; }
        if (all) c.lens = true;
        if (all || n == "lean" || n == "depth-first") c.lean = true;
        if (all || n == "depth-first") c.depth_first = true;
        if (all) c.shadow_size = 1024;
        if (n == "shadow-seen=0") { c.shadow_seen = false; continue; }
        if (all) c.shadow_seen = true, c.shadow_small = 6, c.shadow_detail = 4, c.shadow_rest = 4, c.sky_rest = 16;
        if (n == "shadow-seen") { c.shadow_seen = true; continue; }
        if (n.starts_with("shadow-detail=")) { c.shadow_detail = std::stof(n.substr(14)); continue; }
        if (n.starts_with("shadow-small=")) { c.shadow_small = std::stof(n.substr(13)); continue; }
        if (all) c.behind = c.meadow = c.glow = c.puffs = true, c.empty = -1000, c.empty_over = 1000, c.lists = 5, c.walls = 0.3f, c.smoke = 0.01f, c.small = 20, c.detail = 2, c.lamp_small = 0.15f, c.sway = 7.5f, c.grass = 0.35f, c.nook = 1;
        if (n.starts_with("fovea-shown=")) { c.fovea_shown = std::clamp(std::stoi(n.substr(12)), 0, 3); continue; }
        if (n.starts_with("fovea=")) { c.fovea = std::clamp(std::stoi(n.substr(6)), 0, 3); continue; }
        if (n.starts_with("msaa=")) { c.msaa = std::clamp(std::stoi(n.substr(5)), 1, 4); c.lean |= c.msaa > 1; continue; }
        if (n.starts_with("sway=")) { c.sway = std::stof(n.substr(5)); continue; }
        if (n.starts_with("thin=")) { c.thin = std::stof(n.substr(5)); continue; }
        if (n == "lists=0") { c.lists = 0; continue; }
        if (n.starts_with("empty_over=")) { c.empty_over = std::stoi(n.substr(11)); continue; }
        if (n.starts_with("empty=")) { c.empty = std::stoi(n.substr(6)); continue; }
        if (n.starts_with("lists=")) { c.lists = std::stoi(n.substr(6)); continue; }
        if (n.starts_with("coarse=")) { const int v = std::stoi(n.substr(7)); c.coarse = {v / 100 % 10, v / 10 % 10, v % 10}; continue; }
        if (n.starts_with("smoke=")) { c.smoke = std::stof(n.substr(6)); continue; }
        if (n.starts_with("walls=")) { c.walls = std::stof(n.substr(6)); continue; }
        if (n.starts_with("shadow-rest=")) { c.shadow_rest = std::clamp(std::stoi(n.substr(12)), 1, 8); continue; }
        if (n.starts_with("sky-rest=")) { c.sky_rest = std::clamp(std::stoi(n.substr(9)), 1, 64); continue; }
        if (n.starts_with("puffs=")) { c.puffs = n != "puffs=0"; continue; }
        if (n.starts_with("glow=")) { c.glow = n != "glow=0"; continue; }
        if (n.starts_with("meadow=")) { c.meadow = n != "meadow=0"; continue; }
        if (n.starts_with("grass-from=")) { c.grass_from = std::stof(n.substr(11)); continue; }
        if (n.starts_with("blocks=")) { c.blocks = std::stoi(n.substr(7)) != 0; continue; }
        if (n.starts_with("edges=")) { c.edges = std::stoi(n.substr(6)) != 0; continue; }
        if (n.starts_with("nook=")) { c.nook = std::stof(n.substr(5)); continue; }
        if (n.starts_with("nook-around=")) { c.nook_around = std::stof(n.substr(12)); continue; }
        if (n.starts_with("nook-ground=")) { c.nook_ground = std::stoi(n.substr(12)) != 0; continue; }
        if (n.starts_with("grass=")) { c.grass = std::stof(n.substr(6)); continue; }
        if (n.starts_with("lamp-small=")) { c.lamp_small = std::stof(n.substr(11)); continue; }
        if (n.starts_with("detail=")) { c.detail = std::stof(n.substr(7)); continue; }
        if (n.starts_with("small=")) c.small = std::stof(n.substr(6));
        else if (n.starts_with("shadow-size=")) c.shadow_size = std::clamp(std::stoi(n.substr(12)), 256, 4096);
        else if (!n.empty() && !all && n != "shadow-plants" && n != "shadow-turns" && n != "lean" && n != "depth-first" && n != "nearest-first" && n != "dark") throw std::runtime_error("no such cut: " + n);
    }
    return c;
}

} // namespace nms
