#include "asset/animation_group.h"
#include "asset/font.h"
#include "asset/graphics_mesh.h"
#include "asset/image_buffer.h"
#include "asset/localization.h"
#include "asset/material_instance.h"
#include "asset/sound_buffer.h"
#include "asset/sprite_sheet.h"
#include "asset/string_table.h"
#include "audio/audio_engine.h"
#include "game/simulation.h"
#include "io/banished_save.h"
#include "io/mod_manager.h"
#include "io/virtual_fs.h"
#include "math/math3d.h"
#include "video/d3d11_renderer.h"
#include "video/ui_chrome.h"
#include "video/win_cursor.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct RenderModel {
    bani::asset::GraphicsMesh raw_mesh;
    bani::video::GpuMesh mesh;
    std::array<bani::video::GpuMesh, 3> lod_meshes{};
    size_t lod_count = 0;
    bani::video::GpuTexture diffuse;
    bani::video::GpuTexture ao;
    bool has_billboards = false;
    bool is_skinned = false;
    bool has_roof_snow = false;
    bool loaded = false;

    const bani::video::GpuMesh& select_lod(float dist_sq) const {
        if (lod_count >= 3 && dist_sq > 54.0f * 54.0f && lod_meshes[2].valid()) return lod_meshes[2];
        if (lod_count >= 2 && dist_sq > 28.0f * 28.0f && lod_meshes[1].valid()) return lod_meshes[1];
        return mesh;
    }
};

bool load_render_model(const bani::io::VirtualFS& vfs,
                       bani::video::D3D11Renderer& renderer,
                       const std::string& mesh_path,
                       RenderModel& out) {
    if (mesh_path.empty()) return false;
    if (!out.raw_mesh.load(vfs, mesh_path)) return false;
    if (!renderer.create_mesh(out.raw_mesh, out.mesh, 0)) return false;
    out.lod_count = std::min<size_t>(3, out.raw_mesh.lods().size());
    for (size_t li = 1; li < out.lod_count; ++li) {
        renderer.create_mesh(out.raw_mesh, out.lod_meshes[li], li);
    }

    if (!out.raw_mesh.lods().empty()) {
        out.has_billboards = out.raw_mesh.lods()[0].has_billboards;
        out.is_skinned = out.raw_mesh.lods()[0].is_skinned;
    }

    bool got_diff = false;
    const std::string mat_path = out.raw_mesh.material_crs_path(0);
    if (!mat_path.empty()) {
        bani::asset::MaterialInstance mat;
        if (mat.load(vfs, mat_path)) {
            out.has_roof_snow = !mat.find_texture_crs("snow").empty();
            const std::string diff_path = mat.find_texture_crs("diffuse");
            if (!diff_path.empty()) {
                bani::asset::ImageBuffer img;
                if (img.load(vfs, diff_path) && renderer.create_texture(img, out.diffuse)) {
                    got_diff = true;
                }
            }
        }
    }
    if (!got_diff) {
        renderer.create_solid_texture(165, 150, 130, 255, out.diffuse);
    }

    const std::string ao_path = out.raw_mesh.ao_texture_crs_path(0);
    if (!ao_path.empty()) {
        bani::asset::ImageBuffer ao_img;
        if (ao_img.load(vfs, ao_path)) {
            renderer.create_texture(ao_img, out.ao);
        }
    }

    out.loaded = true;
    return true;
}

struct CameraBookmark {
    bool saved = false;
    float x = 48.0f;
    float y = 48.0f;
    float yaw = 0.78f;
    float pitch = 0.62f;
    float dist = 24.0f;
};

enum class ToolbarAction : uint8_t {
    Build = 0,
    HarvestTool = 1,
    DemolishTool = 2,
    OpenCategory = 3,
    TogglePause = 4,
    SpeedNormal = 5,
    SpeedFast = 6,
    CamBookmark = 7,
    ToggleProfessions = 8,
    ToggleMinimap = 9,
    ToggleEventLog = 10,
    TogglePaths = 11,
    ToggleLimits = 12,
    ToggleMenu = 13,
};

struct SaveListItem {
    std::filesystem::path path;
    bani::io::BanishedSaveMeta meta;
    bani::video::GpuTexture thumb;
    bool loadable_by_sim = false;
};

struct ToolbarButton {
    float x = 0.0f, y = 0.0f, w = 44.0f, h = 44.0f;
    const char* sprite_name = "";
    const char* tooltip = "";
    ToolbarAction action = ToolbarAction::Build;
    int param = 0;
};

void append_terrain_decal_grid(std::vector<bani::video::D3D11Renderer::WorldVertex>& out,
                               const bani::game::Terrain& terrain,
                               int x0, int y0, int w, int h,
                               float z_bias, float uv_tile,
                               const bani::video::Color4& col) {
    const int x1 = std::min(terrain.width() - 1, x0 + w);
    const int y1 = std::min(terrain.height() - 1, y0 + h);
    const int sx = std::max(0, x0);
    const int sy = std::max(0, y0);
    for (int ty = sy; ty < y1; ++ty) {
        for (int tx = sx; tx < x1; ++tx) {
            const float fx0 = static_cast<float>(tx);
            const float fy0 = static_cast<float>(ty);
            const float fx1 = fx0 + 1.0f;
            const float fy1 = fy0 + 1.0f;
            const float z00 = terrain.height_at_world(fx0, fy0) + z_bias;
            const float z10 = terrain.height_at_world(fx1, fy0) + z_bias;
            const float z11 = terrain.height_at_world(fx1, fy1) + z_bias;
            const float z01 = terrain.height_at_world(fx0, fy1) + z_bias;
            const float u0 = static_cast<float>(tx - x0) * uv_tile;
            const float v0 = static_cast<float>(ty - y0) * uv_tile;
            const float u1 = u0 + uv_tile;
            const float v1 = v0 + uv_tile;
            out.push_back({{fx0, fy0, z00}, u0, v0, col});
            out.push_back({{fx1, fy0, z10}, u1, v0, col});
            out.push_back({{fx1, fy1, z11}, u1, v1, col});
            out.push_back({{fx0, fy0, z00}, u0, v0, col});
            out.push_back({{fx1, fy1, z11}, u1, v1, col});
            out.push_back({{fx0, fy1, z01}, u0, v1, col});
        }
    }
}

void append_ground_ring(std::vector<bani::video::D3D11Renderer::WorldVertex>& out,
                        const bani::game::Terrain& terrain,
                        float cx, float cy, float radius, float thickness,
                        const bani::video::Color4& col) {
    if (radius <= 0.5f) return;
    constexpr int SEGS = 64;
    const float r_in = std::max(0.2f, radius - thickness * 0.5f);
    const float r_out = radius + thickness * 0.5f;
    for (int i = 0; i < SEGS; ++i) {
        const float a0 = (static_cast<float>(i) / static_cast<float>(SEGS)) * 6.2831853f;
        const float a1 = (static_cast<float>(i + 1) / static_cast<float>(SEGS)) * 6.2831853f;
        const float c0 = std::cos(a0), s0 = std::sin(a0);
        const float c1 = std::cos(a1), s1 = std::sin(a1);
        const float ix0 = cx + c0 * r_in,  iy0 = cy + s0 * r_in;
        const float ox0 = cx + c0 * r_out, oy0 = cy + s0 * r_out;
        const float ix1 = cx + c1 * r_in,  iy1 = cy + s1 * r_in;
        const float ox1 = cx + c1 * r_out, oy1 = cy + s1 * r_out;
        const float zi0 = std::max(0.05f, terrain.height_at_world(ix0, iy0)) + 0.14f;
        const float zo0 = std::max(0.05f, terrain.height_at_world(ox0, oy0)) + 0.14f;
        const float zi1 = std::max(0.05f, terrain.height_at_world(ix1, iy1)) + 0.14f;
        const float zo1 = std::max(0.05f, terrain.height_at_world(ox1, oy1)) + 0.14f;
        out.push_back({{ix0, iy0, zi0}, 0.0f, 0.0f, col});
        out.push_back({{ox0, oy0, zo0}, 1.0f, 0.0f, col});
        out.push_back({{ox1, oy1, zo1}, 1.0f, 1.0f, col});
        out.push_back({{ix0, iy0, zi0}, 0.0f, 0.0f, col});
        out.push_back({{ox1, oy1, zo1}, 1.0f, 1.0f, col});
        out.push_back({{ix1, iy1, zi1}, 0.0f, 1.0f, col});
    }
}

void append_ground_segment(std::vector<bani::video::D3D11Renderer::WorldVertex>& out,
                           const bani::game::Terrain& terrain,
                           float x0, float y0, float x1, float y1,
                           float half_width, float z_bias,
                           const bani::video::Color4& col) {
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.05f) return;
    const float nx = (-dy / len) * half_width;
    const float ny = (dx / len) * half_width;
    const float z0 = std::max(0.05f, terrain.height_at_world(x0, y0)) + z_bias;
    const float z1 = std::max(0.05f, terrain.height_at_world(x1, y1)) + z_bias;
    out.push_back({{x0 - nx, y0 - ny, z0}, 0.0f, 0.0f, col});
    out.push_back({{x0 + nx, y0 + ny, z0}, 1.0f, 0.0f, col});
    out.push_back({{x1 + nx, y1 + ny, z1}, 1.0f, 1.0f, col});
    out.push_back({{x0 - nx, y0 - ny, z0}, 0.0f, 0.0f, col});
    out.push_back({{x1 + nx, y1 + ny, z1}, 1.0f, 1.0f, col});
    out.push_back({{x1 - nx, y1 - ny, z1}, 0.0f, 1.0f, col});
}

struct GameUIState {
    bani::game::VillageSimulation* sim = nullptr;
    bani::audio::AudioEngine* audio = nullptr;
    bani::io::VirtualFS* vfs = nullptr;
    bani::io::ModManager* mod_mgr = nullptr;
    std::vector<bani::io::ModEntry>* enabled_mods = nullptr;
    std::filesystem::path windata_path;
    const bani::asset::SoundBuffer* sfx_place = nullptr;
    const bani::asset::SoundBuffer* sfx_error = nullptr;
    const bani::asset::SoundBuffer* sfx_click = nullptr;
    const bani::asset::SoundBuffer* sfx_btn_down = nullptr;
    const bani::asset::SoundBuffer* sfx_move = nullptr;
    const bani::asset::SoundBuffer* sfx_drag_begin = nullptr;
    const bani::asset::SoundBuffer* sfx_drag_end = nullptr;
    const bani::asset::SoundBuffer* sfx_alert = nullptr;
    const bani::asset::SoundBuffer* sfx_warning = nullptr;
    const bani::asset::SoundBuffer* sfx_fire = nullptr;
    const bani::asset::SoundBuffer* sfx_tornado = nullptr;
    const bani::asset::SoundBuffer* sfx_treefall = nullptr;
    const bani::asset::SoundBuffer* sfx_rain = nullptr;
    const bani::asset::SoundBuffer* music = nullptr;

    bani::video::WinCursor cur_arrow;
    bani::video::WinCursor cur_place;
    bani::video::WinCursor cur_move;
    bani::video::WinCursor cur_query;
    bani::video::WinCursor cur_hand;

    float cam_x = 48.0f;
    float cam_y = 48.0f;
    float cam_yaw = 0.78f;
    float cam_pitch = 0.62f;
    float cam_dist = 24.0f;
    std::array<CameraBookmark, 5> cam_bookmarks{};

    bool cam_orbit_drag = false;
    bool rmb_pending = false;
    int drag_origin_mx = 0;
    int drag_origin_my = 0;
    int last_mx = 0;
    int last_my = 0;
    int mouse_x = 640;
    int mouse_y = 360;
    int last_hover_tx = -1;
    int last_hover_ty = -1;

    bool build_mode = false;
    bool harvest_mode = false;
    bool demolish_mode = false;
    bani::game::BuildingType selected_build = bani::game::BuildingType::WoodHouse;
    int build_rot = 0;
    uint8_t build_variant = 0; // Cycles WoodHouse1/2/3, StoneHouse1/2/3, Wheat/Corn, Cow/Sheep/Chicken via 'F'

    bool lmb_area_drag = false;
    int drag_start_mx = 0;
    int drag_start_my = 0;
    int drag_start_tx = 0;
    int drag_start_ty = 0;

    bool paused = false;
    float sim_speed = 1.0f;
    bool music_on = true;
    std::string current_music_track;

    // Interactive Banished in-game dialogs (MainMenu + F2 Professions + K Trade + Esc Menu + New Game + Inspector + Minimap + Event Log + Path Overlay)
    bool on_title_screen = true;
    bool show_professions = false;
    bool show_trade = false;
    bool show_menu = false;
    bool show_new_game = false;
    bool show_minimap = true;
    bool show_event_log = false;
    bool show_paths = false;
    bool show_townhall = false;
    int townhall_tab = 0; // 0=Overview, 1=Inventory, 2=Production, 3=Graphs, 4=Buildings/Nomads
    bool show_limits = false;
    bool show_options = false;
    bool show_achievements = false;
    bool show_help = false;
    bool use_fahrenheit = false;
    bool shadows_enabled = true;
    bool edge_scroll = false;
    bool request_reload_loc = false;
    bool request_quit = false;
    int autosave_interval_min = 5; // 0=Off, 5, 10, 15
    float autosave_timer = 0.0f;
    uint16_t selected_custom_idx = 0;
    bool request_reload_custom_models = false;
    std::vector<std::string> help_topics;
    bani::game::HarvestFilter harvest_filter = bani::game::HarvestFilter::All;
    uint32_t inspected_building_id = 0;
    uint32_t inspected_citizen_id = 0;
    uint32_t follow_citizen_id = 0;
    int open_category = -1;
    bani::game::NewGameSettings new_game_cfg{};
    int selected_save_idx = 0;
    int pending_resize_w = 0;
    int pending_resize_h = 0;
    bool request_rescan_saves = false;
    bool request_rebuild_terrain = false;
    std::vector<SaveListItem> save_items;

    std::vector<ToolbarButton> toolbar;
    std::vector<std::vector<ToolbarButton>> category_menus;
    int hovered_toolbar_idx = -1;
    int hovered_sub_idx = -1;

    bani::game::RayHit hover_hit{};
    std::string status_banner = "Banished Reconstructed | [F2] Profissoes | [U] Rotas | [G] Mapa | [L] Eventos | [Esc] Menu";
    float banner_timer = 12.0f;
    std::filesystem::path save_path = R"(D:\projects\bani\04_dumps\reconstructed_village.sav)";
};

void set_banner(GameUIState& st, const std::string& msg) {
    st.status_banner = msg;
    st.banner_timer = 5.5f;
}

void save_bookmark(GameUIState& st, int slot) {
    if (slot < 0 || slot >= 5) return;
    st.cam_bookmarks[static_cast<size_t>(slot)] = {true, st.cam_x, st.cam_y, st.cam_yaw, st.cam_pitch, st.cam_dist};
    set_banner(st, "Camera " + std::to_string(slot + 1) + " salva! (Shift+" + std::to_string(slot + 1) + " para voltar)");
}

void recall_bookmark(GameUIState& st, int slot) {
    if (slot < 0 || slot >= 5) return;
    const auto& bm = st.cam_bookmarks[static_cast<size_t>(slot)];
    if (!bm.saved) {
        set_banner(st, "Camera " + std::to_string(slot + 1) + " vazia (use Ctrl+" + std::to_string(slot + 1) + " para salvar)");
        return;
    }
    st.cam_x = bm.x;
    st.cam_y = bm.y;
    st.cam_yaw = bm.yaw;
    st.cam_pitch = bm.pitch;
    st.cam_dist = bm.dist;
    set_banner(st, "Camera " + std::to_string(slot + 1) + " restaurada.");
}

void select_building_tool(GameUIState& st, bani::game::BuildingType bt) {
    st.build_mode = true;
    st.harvest_mode = false;
    st.demolish_mode = false;
    st.selected_build = bt;
    st.open_category = -1;
    if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
    if (st.sim) {
        const auto& sp = st.sim->spec(bt);
        std::string msg = std::string("Construir: ") + sp.name +
                          " (Logs:" + std::to_string(sp.cost_logs) +
                          " Stone:" + std::to_string(sp.cost_stone) +
                          " Iron:" + std::to_string(sp.cost_iron) + ")";
        if (bt == bani::game::BuildingType::WoodHouse || bt == bani::game::BuildingType::StoneHouse) {
            msg += " | [R/T] Girar  [F] Modelo " + std::to_string(static_cast<int>(st.build_variant) + 1) + "/3";
        } else if (bt == bani::game::BuildingType::DirtRoad || bt == bani::game::BuildingType::StoneRoad) {
            msg += " | Arraste com Botao Esquerdo para tracar estrada";
        } else if (bt == bani::game::BuildingType::WoodBridge) {
            msg += " | Arraste sobre o rio para construir ponte";
        } else {
            msg += " | [R/T] Girar";
        }
        set_banner(st, msg);
    }
}

void trigger_toolbar_button(GameUIState& st, const ToolbarButton& btn, bool right_click) {
    if (st.audio && st.sfx_btn_down) st.audio->play_ui(*st.sfx_btn_down, 0.55f);
    else if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.55f);
    switch (btn.action) {
        case ToolbarAction::Build:
            select_building_tool(st, static_cast<bani::game::BuildingType>(btn.param));
            break;
        case ToolbarAction::OpenCategory:
            st.open_category = (st.open_category == btn.param) ? -1 : btn.param;
            break;
        case ToolbarAction::HarvestTool:
            st.build_mode = false;
            st.demolish_mode = false;
            st.open_category = -1;
            st.harvest_filter = static_cast<bani::game::HarvestFilter>(btn.param);
            st.harvest_mode = true;
            set_banner(st, std::string(btn.tooltip) + " | Arraste area com Botao Esquerdo");
            break;
        case ToolbarAction::DemolishTool:
            st.build_mode = false;
            st.harvest_mode = false;
            st.open_category = -1;
            st.demolish_mode = !st.demolish_mode;
            set_banner(st, st.demolish_mode
                ? "Demolir: Clique sobre qualquer edificio para demolir (recupera 50% materiais)."
                : "Ferramenta de demolicao cancelada.");
            break;
        case ToolbarAction::TogglePause:
            st.paused = !st.paused;
            set_banner(st, st.paused ? "Simulacao PAUSADA" : "Simulacao ATIVA");
            break;
        case ToolbarAction::SpeedNormal:
            st.paused = false;
            st.sim_speed = 1.0f;
            set_banner(st, "Velocidade: 1x");
            break;
        case ToolbarAction::SpeedFast:
            st.paused = false;
            if (st.sim_speed < 2.0f) st.sim_speed = 2.0f;
            else if (st.sim_speed < 5.0f) st.sim_speed = 5.0f;
            else if (st.sim_speed < 10.0f) st.sim_speed = 10.0f;
            else st.sim_speed = 2.0f;
            set_banner(st, "Velocidade: " + std::to_string(static_cast<int>(st.sim_speed)) + "x");
            break;
        case ToolbarAction::CamBookmark:
            if (right_click) save_bookmark(st, btn.param);
            else recall_bookmark(st, btn.param);
            break;
        case ToolbarAction::ToggleProfessions:
            st.show_professions = !st.show_professions;
            break;
        case ToolbarAction::ToggleMinimap:
            st.show_minimap = !st.show_minimap;
            break;
        case ToolbarAction::ToggleEventLog:
            st.show_event_log = !st.show_event_log;
            break;
        case ToolbarAction::TogglePaths:
            st.show_paths = !st.show_paths;
            set_banner(st, st.show_paths ? "Visualizador de Rotas (U) ATIVADO" : "Visualizador de Rotas (U) desativado");
            break;
        case ToolbarAction::ToggleLimits:
            st.show_limits = !st.show_limits;
            break;
        case ToolbarAction::ToggleMenu:
            st.show_menu = !st.show_menu;
            if (st.show_menu) st.request_rescan_saves = true;
            break;
    }
}

bool handle_overlay_click(GameUIState& st, int mx, int my) {
    // 0. New Game Setup Dialog (x=340..940, y=140..520)
    if (st.show_new_game) {
        if (mx < 340 || mx > 940 || my < 140 || my > 520 || (mx >= 902 && mx <= 932 && my >= 148 && my <= 176)) {
            st.show_new_game = false;
            return true;
        }
        if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
        if (my >= 200 && my <= 236 && mx >= 540 && mx <= 880) {
            st.new_game_cfg.terrain_style = (st.new_game_cfg.terrain_style == bani::game::TerrainStyle::Valleys)
                ? bani::game::TerrainStyle::Mountains : bani::game::TerrainStyle::Valleys;
            return true;
        }
        if (my >= 246 && my <= 282 && mx >= 540 && mx <= 880) {
            static constexpr int SIZES[4] = {96, 256, 384, 512};
            int next_sz = 96;
            for (int i = 0; i < 4; ++i) if (st.new_game_cfg.map_size == SIZES[i]) { next_sz = SIZES[(i + 1) % 4]; break; }
            st.new_game_cfg.map_size = next_sz;
            return true;
        }
        if (my >= 292 && my <= 328 && mx >= 540 && mx <= 880) {
            st.new_game_cfg.climate = (st.new_game_cfg.climate + 1) % 3;
            return true;
        }
        if (my >= 338 && my <= 374 && mx >= 540 && mx <= 880) {
            st.new_game_cfg.difficulty = (st.new_game_cfg.difficulty + 1) % 3;
            return true;
        }
        if (my >= 384 && my <= 420 && mx >= 540 && mx <= 880) {
            st.new_game_cfg.seed = (st.new_game_cfg.seed * 1664525u + 1013904223u) % 9999999u + 1u;
            return true;
        }
        if (my >= 452 && my <= 496 && mx >= 500 && mx <= 780 && st.sim) {
            st.sim->new_world_ex(st.new_game_cfg);
            st.cam_x = static_cast<float>(st.sim->terrain().width()) * 0.5f;
            st.cam_y = static_cast<float>(st.sim->terrain().height()) * 0.5f;
            st.inspected_building_id = 0;
            st.request_rebuild_terrain = true;
            st.show_new_game = false;
            st.show_menu = false;
            st.on_title_screen = false;
            set_banner(st, "Nova vila criada! Seed=" + std::to_string(st.new_game_cfg.seed));
            return true;
        }
        return true;
    }

    // 0a2. Authentic Banished Startup Main Menu (Dialog\MainMenu vertical buttons!)
    if (st.on_title_screen && !st.show_menu && !st.show_new_game && !st.show_options && !st.show_achievements) {
        if (mx >= 516 && mx <= 764 && my >= 268 && my <= 590) {
            const int idx = (my - 268) / 46;
            const int rel = (my - 268) % 46;
            if (idx >= 0 && idx < 7 && rel <= 38) {
                if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.60f);
                if (idx == 0) st.show_new_game = true;
                else if (idx == 1) st.on_title_screen = false;
                else if (idx == 2) { st.show_menu = true; st.request_rescan_saves = true; }
                else if (idx == 3) { if (st.sim) st.sim->start_tutorial(0); st.on_title_screen = false; }
                else if (idx == 4) st.show_achievements = true;
                else if (idx == 5) st.show_menu = true;
                else if (idx == 6) st.show_options = true;
                return true;
            }
        }
        if (mx >= 516 && mx <= 764 && my >= 596 && my <= 634) {
            st.request_quit = true;
            return true;
        }
        return true;
    }

    // 0b. Clickable Top-Right Minimap (x=1118..1262, y=40..184 matching 9-slice Map window)
    if (st.show_minimap && !st.show_menu && !st.on_title_screen && st.sim && mx >= 1118 && mx <= 1262 && my >= 40 && my <= 184) {
        const float u = static_cast<float>(mx - 1118) / 144.0f;
        const float v = 1.0f - static_cast<float>(my - 40) / 144.0f;
        st.cam_x = std::clamp(u * static_cast<float>(st.sim->terrain().width()), 6.0f, static_cast<float>(st.sim->terrain().width() - 6));
        st.cam_y = std::clamp(v * static_cast<float>(st.sim->terrain().height()), 6.0f, static_cast<float>(st.sim->terrain().height() - 6));
        return true;
    }

    // 0c. Submenu popup above bottom toolbar
    if (st.open_category >= 0 && static_cast<size_t>(st.open_category) < st.category_menus.size()) {
        for (const auto& sb : st.category_menus[static_cast<size_t>(st.open_category)]) {
            if (mx >= sb.x && mx <= sb.x + sb.w && my >= sb.y && my <= sb.y + sb.h) {
                trigger_toolbar_button(st, sb, false);
                return true;
            }
        }
    }

    // 0d. Phase 6 Dialogs: TownHall 5-Tabs (B), Resource Limits (I), Options (O), Achievements (V), Help (F1)
    if (st.show_townhall && mx >= 200 && mx <= 1080 && my >= 86 && my <= 566) {
        if (mx >= 1044 && mx <= 1072 && my >= 94 && my <= 122) { st.show_townhall = false; return true; }
        if (my >= 130 && my <= 162 && mx >= 216 && mx <= 1064) {
            st.townhall_tab = std::clamp((mx - 216) / 168, 0, 4);
            if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.55f);
            return true;
        }
        if (st.townhall_tab == 4 && st.sim && my >= 506 && my <= 544) {
            if (mx >= 220 && mx <= 400) { st.sim->accept_nomads(); return true; }
            if (mx >= 420 && mx <= 600) { st.sim->deny_nomads(); return true; }
        }
        return true;
    }
    if (st.show_limits && st.sim && mx >= 360 && mx <= 920 && my >= 100 && my <= 510) {
        if (mx >= 884 && mx <= 912 && my >= 108 && my <= 136) { st.show_limits = false; return true; }
        if (my >= 152 && my < 472) {
            const int row = (my - 152) / 32;
            auto& L = st.sim->limits();
            int* ptrs[10] = {&L.food, &L.logs, &L.stone, &L.iron, &L.coal, &L.firewood, &L.tools, &L.coats, &L.herbs, &L.ale};
            const int step = (row <= 5) ? 50 : 10;
            if (row >= 0 && row < 10) {
                if (mx >= 770 && mx <= 812) { *ptrs[row] = std::max(0, *ptrs[row] - step); if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.5f); return true; }
                if (mx >= 824 && mx <= 866) { *ptrs[row] += step; if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.5f); return true; }
            }
        }
        return true;
    }
    if (st.show_options && mx >= 320 && mx <= 960 && my >= 100 && my <= 530) {
        if (mx >= 924 && mx <= 952 && my >= 108 && my <= 136) { st.show_options = false; return true; }
        if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.55f);
        auto cycle_vol = [&](bani::audio::AudioChannel ch) {
            if (!st.audio) return;
            float v = st.audio->channel_volume(ch) + 0.25f;
            if (v > 1.05f) v = 0.0f;
            st.audio->set_channel_volume(ch, v);
        };
        if (mx >= 560 && mx <= 920) {
            if (my >= 156 && my <= 188) { cycle_vol(bani::audio::AudioChannel::Master); return true; }
            if (my >= 198 && my <= 230) { cycle_vol(bani::audio::AudioChannel::Music); return true; }
            if (my >= 240 && my <= 272) { cycle_vol(bani::audio::AudioChannel::Sfx); return true; }
            if (my >= 282 && my <= 314) { cycle_vol(bani::audio::AudioChannel::Ambient); return true; }
            if (my >= 324 && my <= 356) { st.use_fahrenheit = !st.use_fahrenheit; return true; }
            if (my >= 366 && my <= 398) { st.shadows_enabled = !st.shadows_enabled; return true; }
            if (my >= 408 && my <= 440) { st.autosave_interval_min = (st.autosave_interval_min + 5) % 20; return true; }
        }
        if (my >= 464 && my <= 502 && st.sim) {
            const int sc = std::clamp((mx - 340) / 150, 0, 3);
            st.sim->start_tutorial(sc);
            st.show_options = false;
            return true;
        }
        return true;
    }
    if (st.show_achievements && mx >= 200 && mx <= 1080 && my >= 86 && my <= 580) {
        if (mx >= 1044 && mx <= 1072 && my >= 94 && my <= 122) st.show_achievements = false;
        return true;
    }
    if (st.show_help && mx >= 220 && mx <= 1060 && my >= 86 && my <= 560) {
        if (mx >= 1024 && mx <= 1052 && my >= 94 && my <= 122) st.show_help = false;
        return true;
    }

    // 1. Pause / Mods & Savegames Menu (x=130..1150, y=88..616)
    if (st.show_menu) {
        if (mx < 130 || mx > 1150 || my < 88 || my > 616) {
            st.show_menu = false;
            return true;
        }
        if (mx >= 1112 && mx <= 1142 && my >= 96 && my <= 126) {
            st.show_menu = false;
            if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
            return true;
        }
        // [Novo Jogo] button in header bar (x=940..1098, y=96..124)
        if (mx >= 940 && mx <= 1098 && my >= 96 && my <= 124) {
            st.show_menu = false;
            st.show_new_game = true;
            if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
            return true;
        }
        if (st.mod_mgr && mx >= 152 && mx <= 620 && my >= 160 && my <= 520) {
            const int row = (my - 160) / 30;
            if (row >= 0 && static_cast<size_t>(row) < st.mod_mgr->mods().size()) {
                if (mx >= 554 && mx <= 584) {
                    st.mod_mgr->move_up(static_cast<size_t>(row));
                } else if (mx >= 588 && mx <= 618) {
                    st.mod_mgr->move_down(static_cast<size_t>(row));
                } else {
                    const auto& m = st.mod_mgr->mods()[static_cast<size_t>(row)];
                    st.mod_mgr->set_enabled(m.filename, !m.enabled);
                }
                st.mod_mgr->detect_conflicts();
                if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
                return true;
            }
        }
        if (mx >= 152 && mx <= 340 && my >= 552 && my <= 594 && st.vfs && st.mod_mgr && st.sim) {
            st.mod_mgr->detect_conflicts();
            st.mod_mgr->save_config(st.windata_path / "mods.cfg");
            st.vfs->mount_windata_base(st.windata_path);
            st.mod_mgr->mount_enabled(*st.vfs);
            if (st.enabled_mods) *st.enabled_mods = st.mod_mgr->enabled_mods();
            bool has_unlim = false;
            if (st.enabled_mods) {
                for (const auto& em : *st.enabled_mods) {
                    if (em.filename.find("unlimited") != std::string::npos || em.filename.find("Unlimited") != std::string::npos) {
                        has_unlim = true;
                    }
                }
            }
            st.sim->set_unlimited_mines(has_unlim);
            const int applied = st.sim->apply_templates(*st.vfs);
            st.request_reload_custom_models = true;
            st.request_reload_loc = true;
            if (st.audio && st.sfx_place) st.audio->play_sound(*st.sfx_place, false, 0.65f);
            set_banner(st, "Mods aplicados ao VirtualFS! (" + std::to_string(st.enabled_mods ? st.enabled_mods->size() : 0) +
                           " ativos, " + std::to_string(applied) + " templates recarregados)");
            return true;
        }
        if (st.sim && mx >= 352 && mx <= 436 && my >= 552 && my <= 594) {
            st.sim->trigger_fire();
            if (st.audio && st.sfx_fire) st.audio->play_sound(*st.sfx_fire, false, 0.7f);
            set_banner(st, "Desastre: Incendio iniciado em um edificio (Pocos apagam automaticamente)!");
            st.show_menu = false;
            return true;
        }
        if (st.sim && mx >= 444 && mx <= 532 && my >= 552 && my <= 594) {
            st.sim->trigger_tornado();
            if (st.audio && st.sfx_tornado) st.audio->play_sound(*st.sfx_tornado, false, 0.75f);
            set_banner(st, "Desastre: Tornado 3D atravessando o vale!");
            st.show_menu = false;
            return true;
        }
        if (st.sim && mx >= 540 && mx <= 620 && my >= 552 && my <= 594) {
            st.sim->summon_trader_boat();
            set_banner(st, "Barco Mercador navegando pelo rio! Pressione [K] para abrir Comercio.");
            st.show_menu = false;
            return true;
        }
        // Right Panel: Save list (x=650..1128, rows starting y=160, rowH=32)
        if (mx >= 650 && mx <= 1128 && my >= 160 && my <= 384) {
            const int row = (my - 160) / 32;
            if (row >= 0 && static_cast<size_t>(row) < st.save_items.size()) {
                st.selected_save_idx = row;
                if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
                return true;
            }
        }
        // [Salvar .sav] button (x=650..802, y=552..594)
        if (mx >= 650 && mx <= 802 && my >= 552 && my <= 594 && st.sim) {
            const std::vector<bani::io::ModEntry> empty_mods;
            if (st.sim->save_banished_sav(st.save_path, st.enabled_mods ? *st.enabled_mods : empty_mods)) {
                if (st.audio && st.sfx_place) st.audio->play_sound(*st.sfx_place, false, 0.7f);
                st.request_rescan_saves = true;
                set_banner(st, "Aldeia salva em reconstructed_village.sav (Banished v2 .sav)!");
            }
            return true;
        }
        // [Carregar .sav] button (x=814..966, y=552..594) — loads BOTH reconstructed AND original Banished .sav!
        if (mx >= 814 && mx <= 966 && my >= 552 && my <= 594 && st.sim) {
            if (st.selected_save_idx >= 0 && static_cast<size_t>(st.selected_save_idx) < st.save_items.size()) {
                const auto& item = st.save_items[static_cast<size_t>(st.selected_save_idx)];
                bani::io::BanishedSaveMeta meta;
                if (st.sim->load_banished_sav(item.path, &meta)) {
                    if (st.audio && st.sfx_place) st.audio->play_sound(*st.sfx_place, false, 0.7f);
                    st.on_title_screen = false;
                    // Center camera on loaded town's actual buildings!
                    double cx_sum = 0.0, cy_sum = 0.0;
                    int bcnt_c = 0;
                    for (const auto& lb : st.sim->buildings()) {
                        cx_sum += static_cast<double>(lb.tx);
                        cy_sum += static_cast<double>(lb.ty);
                        ++bcnt_c;
                    }
                    if (bcnt_c > 0) {
                        st.cam_x = static_cast<float>(cx_sum / bcnt_c);
                        st.cam_y = static_cast<float>(cy_sum / bcnt_c);
                    } else {
                        st.cam_x = static_cast<float>(st.sim->terrain().width()) * 0.5f;
                        st.cam_y = static_cast<float>(st.sim->terrain().height()) * 0.5f;
                    }
                    st.request_rebuild_terrain = true;
                    set_banner(st, "Savegame carregado: " + meta.town_name +
                                   " (" + std::to_string(st.sim->buildings().size()) + " edificios, " +
                                   std::to_string(st.sim->citizens().size()) + " cidadaos)");
                    st.show_menu = false;
                } else {
                    if (st.audio && st.sfx_error) st.audio->play_sound(*st.sfx_error, false, 0.65f);
                    set_banner(st, "Falha ao carregar savegame: " + item.path.filename().string());
                }
            }
            return true;
        }
        // [Sair] button (x=978..1128, y=552..594)
        if (mx >= 978 && mx <= 1128 && my >= 552 && my <= 594) {
            PostQuitMessage(0);
            return true;
        }
        return true;
    }

    // 2. Trade Window (K) — 5 Merchant Profiles + Seed/Livestock Unlocks + Custom Orders + Auto-Purchase (x=820..1256, y=86..518)
    if (st.show_trade && mx >= 820 && mx <= 1256 && my >= 86 && my <= 518) {
        if (mx >= 1220 && mx <= 1248 && my >= 94 && my <= 122) {
            st.show_trade = false;
            return true;
        }
        if (st.sim) {
            // [Chamar / Dispensar Barco] (x=838..1030, y=378..410)
            if (mx >= 838 && mx <= 1030 && my >= 378 && my <= 410) {
                if (st.sim->trader_boat().docked) {
                    st.sim->dismiss_trader_boat();
                    set_banner(st, "Barco mercador dispensado!");
                } else {
                    st.sim->summon_trader_boat();
                    set_banner(st, "Barco Mercador chamado no rio!");
                }
                if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.55f);
                return true;
            }
            // [Auto-Compra ON/OFF] (x=1042..1240, y=378..410)
            if (mx >= 1042 && mx <= 1240 && my >= 378 && my <= 410) {
                st.sim->set_auto_purchase(!st.sim->auto_purchase());
                if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.55f);
                return true;
            }
            // [Pedido / Order] cycle (x=838..1240, y=420..452)
            if (mx >= 838 && mx <= 1240 && my >= 420 && my <= 452) {
                st.sim->set_trade_order((st.sim->trade_order() + 1) % 9);
                if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.55f);
                return true;
            }
            // [Semente Lavoura] [Muda Pomar] [Gado] unlock buttons (y=464..498)
            if (my >= 464 && my <= 498) {
                int kind = -1;
                if (mx >= 838 && mx <= 964) kind = 0;
                else if (mx >= 974 && mx <= 1102) kind = 1;
                else if (mx >= 1112 && mx <= 1240) kind = 2;
                if (kind >= 0) {
                    if (st.sim->buy_seed_or_livestock(kind)) {
                        if (st.audio && st.sfx_place) st.audio->play_ui(*st.sfx_place, 0.75f);
                        set_banner(st, "Nova semente/rebanho desbloqueado no Trading Post!");
                    } else if (st.audio && st.sfx_error) {
                        st.audio->play_ui(*st.sfx_error, 0.65f);
                        set_banner(st, "Precisa de barco atracado, 15-20 Lenha e itens bloqueados!");
                    }
                    return true;
                }
            }
            // Barter rows (y=172 + row*32, button x=1136..1240)
            if (mx >= 1136 && mx <= 1240 && my >= 172 && my < 364) {
                const int row = (my - 172) / 32;
                bool ok = false;
                if (row == 0) ok = st.sim->execute_trade(0, 10, 40, 0, 0, 0, 0, 0);
                else if (row == 1) ok = st.sim->execute_trade(0, 10, 0, 5, 0, 0, 0, 0);
                else if (row == 2) ok = st.sim->execute_trade(0, 10, 0, 0, 8, 0, 0, 0);
                else if (row == 3) ok = st.sim->execute_trade(0, 10, 0, 0, 0, 5, 0, 0);
                else if (row == 4) ok = st.sim->execute_trade(0, 10, 0, 0, 0, 0, 2, 0);
                else if (row == 5) ok = st.sim->execute_trade(0, 10, 0, 0, 0, 0, 0, 10);
                if (ok) {
                    if (st.audio && st.sfx_place) st.audio->play_sound(*st.sfx_place, false, 0.7f);
                    set_banner(st, "Troca comercial concluida com o barco mercador!");
                } else if (st.audio && st.sfx_error) {
                    st.audio->play_sound(*st.sfx_error, false, 0.65f);
                    set_banner(st, "Barco precisa estar atracado e vila precisa de 10 Lenha!");
                }
                return true;
            }
        }
        return true;
    }

    // 3. Professions Window (2 columns x 10 rows = all 20 professions! x=22..646, y=86..450)
    if (st.show_professions && mx >= 22 && mx <= 646 && my >= 86 && my <= 450) {
        if (mx >= 610 && mx <= 638 && my >= 94 && my <= 122) {
            st.show_professions = false;
            if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
            return true;
        }
        if (st.sim && my >= 132) {
            const int col = (mx >= 336) ? 1 : 0;
            const int row = (my - 132) / 31;
            const int job_idx = col * 10 + row;
            if (row >= 0 && row < 10 && job_idx >= 1 && job_idx < static_cast<int>(bani::game::CitizenJob::Count)) {
                const auto job = static_cast<bani::game::CitizenJob>(job_idx);
                const int bx_minus = col == 0 ? 250 : 562;
                const int bx_plus  = col == 0 ? 286 : 598;
                if (mx >= bx_minus && mx <= bx_minus + 28) {
                    if (st.sim->adjust_profession(job, -1) && st.audio && st.sfx_click) {
                        st.audio->play_sound(*st.sfx_click, false, 0.55f);
                    }
                    return true;
                }
                if (mx >= bx_plus && mx <= bx_plus + 28) {
                    if (st.sim->adjust_profession(job, +1)) {
                        if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
                    } else if (st.audio && st.sfx_error) {
                        st.audio->play_sound(*st.sfx_error, false, 0.55f);
                        set_banner(st, "Sem Laborers disponiveis para " + std::string(bani::game::VillageSimulation::job_name(job)) + "!");
                    }
                    return true;
                }
            }
        }
        return true;
    }

    // 4. Floating Building Inspector Window (x=668..1084, y=86..288)
    if (st.inspected_building_id != 0 && st.sim && mx >= 668 && mx <= 1084 && my >= 86 && my <= 288) {
        if (mx >= 1048 && mx <= 1076 && my >= 94 && my <= 122) {
            st.inspected_building_id = 0;
            return true;
        }
        const auto* b = st.sim->find_building_by_id(st.inspected_building_id);
        if (!b) { st.inspected_building_id = 0; return true; }
        // [Pausar/Retomar] (x=682..804, y=236..272)
        if (mx >= 682 && mx <= 804 && my >= 236 && my <= 272) {
            st.sim->toggle_building_pause(st.inspected_building_id);
            if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
            return true;
        }
        // [Variante / Nomades / Comercio / Limpar Praga / Upgrade] (x=814..944, y=236..272)
        if (mx >= 814 && mx <= 944 && my >= 236 && my <= 272) {
            if (b->infested) {
                st.sim->clear_infestation(st.inspected_building_id);
                if (st.audio && st.sfx_place) st.audio->play_ui(*st.sfx_place, 0.7f);
                return true;
            }
            if (b->type == bani::game::BuildingType::TownHall) {
                if (st.sim->pending_nomads() > 0) st.sim->accept_nomads();
                else st.sim->trigger_nomads(5);
            } else if (b->type == bani::game::BuildingType::TradingPost) {
                st.show_trade = true;
            } else if (b->type == bani::game::BuildingType::WoodHouse && b->complete) {
                if (st.sim->upgrade_building(st.inspected_building_id)) {
                    if (st.audio && st.sfx_place) st.audio->play_ui(*st.sfx_place, 0.75f);
                    set_banner(st, "Upgrade iniciado: Wood House -> Stone House!");
                } else {
                    if (st.audio && st.sfx_error) st.audio->play_ui(*st.sfx_error, 0.65f);
                    set_banner(st, "Recursos insuficientes para Upgrade para Stone House!");
                }
                return true;
            } else {
                st.sim->cycle_building_variant(st.inspected_building_id);
            }
            if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
            return true;
        }
        // [Demolir] (x=954..1070, y=236..272)
        if (mx >= 954 && mx <= 1070 && my >= 236 && my <= 272) {
            if (st.sim->mark_building_demolish(st.inspected_building_id)) {
                if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.65f);
            }
            return true;
        }
        return true;
    }

    // 5. Floating Citizen Inspector Window (x=668..1084, y=86..288)
    if (st.inspected_citizen_id != 0 && st.sim && mx >= 668 && mx <= 1084 && my >= 86 && my <= 288) {
        if (mx >= 1048 && mx <= 1076 && my >= 94 && my <= 122) {
            st.inspected_citizen_id = 0;
            st.follow_citizen_id = 0;
            return true;
        }
        // [Seguir Camera] toggle (x=682..868, y=236..272)
        if (mx >= 682 && mx <= 868 && my >= 236 && my <= 272) {
            st.follow_citizen_id = (st.follow_citizen_id == st.inspected_citizen_id) ? 0 : st.inspected_citizen_id;
            if (st.audio && st.sfx_click) st.audio->play_ui(*st.sfx_click, 0.55f);
            set_banner(st, st.follow_citizen_id ? "Camera seguindo cidadao! (WASD cancela)" : "Camera livre.");
            return true;
        }
        // [Ir p/ Casa] button (x=880..1070, y=236..272)
        if (mx >= 880 && mx <= 1070 && my >= 236 && my <= 272) {
            if (const auto* ci = st.sim->find_citizen_by_id(st.inspected_citizen_id)) {
                if (ci->home_id != 0) {
                    if (const auto* hb = st.sim->find_building_by_id(ci->home_id)) {
                        st.follow_citizen_id = 0;
                        st.cam_x = static_cast<float>(hb->tx) + 2.0f;
                        st.cam_y = static_cast<float>(hb->ty) + 2.0f;
                        st.inspected_citizen_id = 0;
                        st.inspected_building_id = hb->id;
                    }
                }
            }
            return true;
        }
        return true;
    }
    return false;
}

int hit_test_toolbar(const GameUIState& st, int mx, int my) {
    for (size_t i = 0; i < st.toolbar.size(); ++i) {
        const auto& b = st.toolbar[i];
        if (mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void update_win_cursor(const GameUIState& st) {
    HCURSOR hc = nullptr;
    if (st.cam_orbit_drag && st.cur_move.valid()) {
        hc = st.cur_move.handle();
    } else if ((st.hovered_toolbar_idx >= 0 || st.hovered_sub_idx >= 0) && st.cur_hand.valid()) {
        hc = st.cur_hand.handle();
    } else if ((st.build_mode || st.harvest_mode || st.demolish_mode) && st.cur_place.valid()) {
        hc = st.cur_place.handle();
    } else if (st.cur_arrow.valid()) {
        hc = st.cur_arrow.handle();
    }
    if (hc) SetCursor(hc);
}

LRESULT CALLBACK GameWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<GameUIState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_SETCURSOR:
            if (st && LOWORD(lp) == HTCLIENT) {
                update_win_cursor(*st);
                return TRUE;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_MOUSEMOVE:
            if (st) {
                st->mouse_x = static_cast<int>(static_cast<short>(LOWORD(lp)));
                st->mouse_y = static_cast<int>(static_cast<short>(HIWORD(lp)));
                st->hovered_toolbar_idx = hit_test_toolbar(*st, st->mouse_x, st->mouse_y);
                st->hovered_sub_idx = -1;
                if (st->open_category >= 0 && static_cast<size_t>(st->open_category) < st->category_menus.size()) {
                    const auto& subs = st->category_menus[static_cast<size_t>(st->open_category)];
                    for (size_t i = 0; i < subs.size(); ++i) {
                        if (st->mouse_x >= subs[i].x && st->mouse_x <= subs[i].x + subs[i].w &&
                            st->mouse_y >= subs[i].y && st->mouse_y <= subs[i].y + subs[i].h) {
                            st->hovered_sub_idx = static_cast<int>(i);
                            break;
                        }
                    }
                }

                if (st->rmb_pending && !st->cam_orbit_drag) {
                    const int dx = st->mouse_x - st->drag_origin_mx;
                    const int dy = st->mouse_y - st->drag_origin_my;
                    if (dx * dx + dy * dy >= 16) {
                        st->cam_orbit_drag = true;
                        st->last_mx = st->mouse_x;
                        st->last_my = st->mouse_y;
                    }
                }
                if (st->cam_orbit_drag) {
                    st->cam_yaw += static_cast<float>(st->mouse_x - st->last_mx) * 0.008f;
                    st->cam_pitch = std::clamp(st->cam_pitch + static_cast<float>(st->mouse_y - st->last_my) * 0.008f, 0.22f, 1.38f);
                    st->last_mx = st->mouse_x;
                    st->last_my = st->mouse_y;
                }
                update_win_cursor(*st);
            }
            return 0;
        // Exact original Banished: Middle Mouse Button rotates camera (StringTable_gameKeys: Mouse_Middle)
        case WM_SIZE:
            if (st && wp != SIZE_MINIMIZED) {
                st->pending_resize_w = static_cast<int>(LOWORD(lp));
                st->pending_resize_h = static_cast<int>(HIWORD(lp));
            }
            return 0;
        case WM_MBUTTONDOWN:
            if (st) {
                st->cam_orbit_drag = true;
                st->last_mx = static_cast<int>(static_cast<short>(LOWORD(lp)));
                st->last_my = static_cast<int>(static_cast<short>(HIWORD(lp)));
                SetCapture(hwnd);
                update_win_cursor(*st);
            }
            return 0;
        case WM_MBUTTONUP:
            if (st && st->cam_orbit_drag) {
                st->cam_orbit_drag = false;
                ReleaseCapture();
                update_win_cursor(*st);
            }
            return 0;
        // Exact original Banished: Right Mouse Button cancels active tool (and saves bookmark if right-clicking cam icon)
        case WM_RBUTTONDOWN:
            if (st) {
                const int mx = static_cast<int>(static_cast<short>(LOWORD(lp)));
                const int my = static_cast<int>(static_cast<short>(HIWORD(lp)));
                const int hit_tb = hit_test_toolbar(*st, mx, my);
                if (hit_tb >= 0) {
                    trigger_toolbar_button(*st, st->toolbar[static_cast<size_t>(hit_tb)], true);
                    return 0;
                }
                if (st->build_mode || st->harvest_mode || st->demolish_mode || st->lmb_area_drag || st->open_category >= 0) {
                    st->build_mode = false;
                    st->harvest_mode = false;
                    st->demolish_mode = false;
                    st->lmb_area_drag = false;
                    st->open_category = -1;
                    set_banner(*st, "Acao cancelada.");
                    update_win_cursor(*st);
                } else {
                    st->rmb_pending = true;
                    st->drag_origin_mx = mx;
                    st->drag_origin_my = my;
                    st->last_mx = mx;
                    st->last_my = my;
                    SetCapture(hwnd);
                }
            }
            return 0;
        case WM_RBUTTONUP:
            if (st && (st->rmb_pending || st->cam_orbit_drag)) {
                st->rmb_pending = false;
                st->cam_orbit_drag = false;
                ReleaseCapture();
                update_win_cursor(*st);
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (st) {
                const int mx = static_cast<int>(static_cast<short>(LOWORD(lp)));
                const int my = static_cast<int>(static_cast<short>(HIWORD(lp)));
                if (handle_overlay_click(*st, mx, my)) return 0;
                const int hit_tb = hit_test_toolbar(*st, mx, my);
                if (hit_tb >= 0) {
                    trigger_toolbar_button(*st, st->toolbar[static_cast<size_t>(hit_tb)], false);
                    return 0;
                }
                if (my < 68 || my > 642) return 0; // Click inside HUD chrome

                if (st->sim && st->hover_hit.hit) {
                    const bool is_line_tool = st->build_mode &&
                        (st->selected_build == bani::game::BuildingType::DirtRoad ||
                         st->selected_build == bani::game::BuildingType::StoneRoad ||
                         st->selected_build == bani::game::BuildingType::WoodBridge ||
                         st->selected_build == bani::game::BuildingType::Tunnel);
                    const bool is_rect_tool = st->build_mode &&
                        bani::game::VillageSimulation::is_resizable(st->selected_build);
                    if (st->harvest_mode || is_line_tool || is_rect_tool) {
                        st->lmb_area_drag = true;
                        st->drag_start_mx = mx;
                        st->drag_start_my = my;
                        st->drag_start_tx = st->hover_hit.tx;
                        st->drag_start_ty = st->hover_hit.ty;
                        if (st->audio && st->sfx_drag_begin) st->audio->play_ui(*st->sfx_drag_begin, 0.55f);
                        SetCapture(hwnd);
                    } else if (st->demolish_mode) {
                        const uint32_t bid = st->sim->find_building_at(st->hover_hit.world_pos.x, st->hover_hit.world_pos.y);
                        if (bid != 0 && st->sim->mark_building_demolish(bid)) {
                            if (st->audio && st->sfx_click) st->audio->play_ui(*st->sfx_click, 0.7f);
                            set_banner(*st, "Edificio marcado para demolicao por construtores (50% materiais)!");
                        } else if (st->audio && st->sfx_error) {
                            st->audio->play_sound(*st->sfx_error, false, 0.6f);
                        }
                    } else if (st->build_mode && st->selected_build == bani::game::BuildingType::CustomMod) {
                        if (st->sim->place_custom_building(st->selected_custom_idx, st->hover_hit.tx, st->hover_hit.ty, st->build_rot) != 0) {
                            if (st->audio && st->sfx_place) st->audio->play_ui(*st->sfx_place, 0.8f);
                            set_banner(*st, "Edificio customizado de Mod (.pkm) colocado!");
                        } else if (st->audio && st->sfx_error) {
                            st->audio->play_ui(*st->sfx_error, 0.7f);
                        }
                    } else if (st->build_mode) {
                        const auto& sp = st->sim->spec(st->selected_build);
                        const int fw = (st->build_rot % 2 == 0) ? sp.footprint_w : sp.footprint_h;
                        const int fh = (st->build_rot % 2 == 0) ? sp.footprint_h : sp.footprint_w;
                        const int bx = st->hover_hit.tx - fw / 2;
                        const int by = st->hover_hit.ty - fh / 2;
                        if (st->sim->place_building(st->selected_build, bx, by, st->build_rot, st->build_variant) != 0) {
                            if (st->audio && st->sfx_place) st->audio->play_sound(*st->sfx_place, false, 0.8f);
                            set_banner(*st, std::string("Colocado: ") + sp.name);
                        } else {
                            if (st->audio && st->sfx_error) st->audio->play_sound(*st->sfx_error, false, 0.8f);
                            set_banner(*st, "Local bloqueado ou recursos insuficientes!");
                        }
                    } else {
                        const uint32_t cid = st->sim->find_citizen_at(st->hover_hit.world_pos.x, st->hover_hit.world_pos.y);
                        if (cid != 0) {
                            st->inspected_citizen_id = cid;
                            st->inspected_building_id = 0;
                        } else {
                            const uint32_t bid = st->sim->find_building_at(st->hover_hit.world_pos.x, st->hover_hit.world_pos.y);
                            st->inspected_building_id = bid;
                            st->inspected_citizen_id = 0;
                            st->follow_citizen_id = 0;
                        }
                        const std::string info = st->sim->inspect_at(st->hover_hit.world_pos.x, st->hover_hit.world_pos.y);
                        if (!info.empty()) {
                            if (st->audio && st->sfx_click) st->audio->play_sound(*st->sfx_click, false, 0.5f);
                            if (st->cur_query.valid()) SetCursor(st->cur_query.handle());
                            set_banner(*st, info);
                        }
                    }
                }
            }
            return 0;
        case WM_LBUTTONUP:
            if (st && st->lmb_area_drag) {
                st->lmb_area_drag = false;
                ReleaseCapture();
                if (st->audio && st->sfx_drag_end) st->audio->play_ui(*st->sfx_drag_end, 0.55f);
                if (st->sim && st->hover_hit.hit) {
                    if (st->harvest_mode) {
                        const int n = st->sim->mark_area_filtered(
                            st->drag_start_tx, st->drag_start_ty, st->hover_hit.tx, st->hover_hit.ty, st->harvest_filter);
                        if (n > 0 && st->audio && st->sfx_treefall) st->audio->play_sound(*st->sfx_treefall, false, 0.55f);
                        set_banner(*st, "Acao aplicada em " + std::to_string(n) + " alvos na area selecionada!");
                    } else if (st->build_mode && (st->selected_build == bani::game::BuildingType::DirtRoad ||
                                                  st->selected_build == bani::game::BuildingType::StoneRoad)) {
                        const bool is_stone = (st->selected_build == bani::game::BuildingType::StoneRoad);
                        const int laid = st->sim->place_road_line(
                            st->drag_start_tx, st->drag_start_ty, st->hover_hit.tx, st->hover_hit.ty, is_stone);
                        if (laid > 0) {
                            if (st->audio && st->sfx_place) st->audio->play_sound(*st->sfx_place, false, 0.75f);
                            set_banner(*st, std::string(is_stone ? "Estrada de pedra" : "Estrada de terra") +
                                            " tracada (" + std::to_string(laid) + " blocos).");
                        } else if (st->audio && st->sfx_error) {
                            st->audio->play_sound(*st->sfx_error, false, 0.6f);
                        }
                    } else if (st->build_mode && st->selected_build == bani::game::BuildingType::WoodBridge) {
                        const int laid = st->sim->place_bridge_line(
                            st->drag_start_tx, st->drag_start_ty, st->hover_hit.tx, st->hover_hit.ty);
                        if (laid > 0) {
                            if (st->audio && st->sfx_place) st->audio->play_sound(*st->sfx_place, false, 0.8f);
                            set_banner(*st, "Ponte de madeira construida (" + std::to_string(laid) + " blocos)!");
                        } else if (st->audio && st->sfx_error) {
                            st->audio->play_sound(*st->sfx_error, false, 0.65f);
                            set_banner(*st, "Ponte requer 4 Madeira por bloco sobre agua/margem!");
                        }
                    } else if (st->build_mode && st->selected_build == bani::game::BuildingType::Tunnel) {
                        const int laid = st->sim->place_tunnel_line(
                            st->drag_start_tx, st->drag_start_ty, st->hover_hit.tx, st->hover_hit.ty);
                        if (laid > 0) {
                            if (st->audio && st->sfx_place) st->audio->play_ui(*st->sfx_place, 0.85f);
                            set_banner(*st, "Tunel escavado atraves da montanha (" + std::to_string(laid) + " blocos)!");
                        } else if (st->audio && st->sfx_error) {
                            st->audio->play_ui(*st->sfx_error, 0.65f);
                            set_banner(*st, "Tunel requer 4 Pedra por bloco (arraste >= 2 blocos)!");
                        }
                    } else if (st->build_mode && bani::game::VillageSimulation::is_resizable(st->selected_build)) {
                        const int x0 = std::min(st->drag_start_tx, st->hover_hit.tx);
                        const int y0 = std::min(st->drag_start_ty, st->hover_hit.ty);
                        const int rw = std::abs(st->hover_hit.tx - st->drag_start_tx) + 1;
                        const int rh = std::abs(st->hover_hit.ty - st->drag_start_ty) + 1;
                        if (st->sim->place_rect_building(st->selected_build, x0, y0, rw, rh, st->build_variant) != 0) {
                            if (st->audio && st->sfx_place) st->audio->play_ui(*st->sfx_place, 0.8f);
                            set_banner(*st, std::string(st->sim->spec(st->selected_build).name) + " " +
                                            std::to_string(rw) + "x" + std::to_string(rh) + " colocado!");
                        } else {
                            if (st->audio && st->sfx_error) st->audio->play_ui(*st->sfx_error, 0.7f);
                            set_banner(*st, "Dimensao invalida ou terreno bloqueado (arraste min 4x4, Stockpile 2x2)!");
                        }
                    }
                }
            }
            return 0;
        case WM_MOUSEWHEEL:
            if (st) {
                const int d = GET_WHEEL_DELTA_WPARAM(wp);
                st->cam_dist = std::clamp(st->cam_dist * (d > 0 ? 0.88f : 1.12f), 8.0f, 58.0f);
            }
            return 0;
        case WM_KEYDOWN:
            if (!st) return 0;
            if (wp == VK_ESCAPE) {
                if (st->build_mode || st->harvest_mode || st->lmb_area_drag) {
                    st->build_mode = false;
                    st->harvest_mode = false;
                    st->lmb_area_drag = false;
                    update_win_cursor(*st);
                } else {
                    st->show_menu = !st->show_menu;
                    if (st->show_menu) st->request_rescan_saves = true;
                }
                return 0;
            }
            if (wp == VK_F2) {
                st->show_professions = !st->show_professions;
                if (st->audio && st->sfx_click) st->audio->play_sound(*st->sfx_click, false, 0.55f);
                return 0;
            }
            if (wp == 'K') {
                st->show_trade = !st->show_trade;
                if (st->audio && st->sfx_click) st->audio->play_sound(*st->sfx_click, false, 0.55f);
                return 0;
            }
            if (wp == 'G') {
                st->show_minimap = !st->show_minimap;
                return 0;
            }
            if (wp == 'L') {
                st->show_event_log = !st->show_event_log;
                return 0;
            }
            if (wp == 'N') {
                st->show_new_game = !st->show_new_game;
                return 0;
            }
            if (wp == 'U') {
                st->show_paths = !st->show_paths;
                if (st->audio && st->sfx_click) st->audio->play_ui(*st->sfx_click, 0.55f);
                set_banner(*st, st->show_paths ? "Visualizador de Rotas (U) ATIVADO" : "Visualizador de Rotas (U) desativado");
                return 0;
            }
            if (wp == 'B') { st->show_townhall = !st->show_townhall; return 0; }
            if (wp == 'I') { st->show_limits = !st->show_limits; return 0; }
            if (wp == 'O') { st->show_options = !st->show_options; return 0; }
            if (wp == 'V') { st->show_achievements = !st->show_achievements; return 0; }
            if (wp == VK_F1) { st->show_help = !st->show_help; return 0; }
            if (wp == 'Y' && st->sim && !st->sim->custom_buildings().empty()) {
                st->build_mode = true;
                st->harvest_mode = false;
                st->demolish_mode = false;
                st->selected_build = bani::game::BuildingType::CustomMod;
                st->selected_custom_idx = static_cast<uint16_t>((st->selected_custom_idx + 1) % st->sim->custom_buildings().size());
                set_banner(*st, "Mod Building (" + std::to_string(st->selected_custom_idx + 1) + "/" +
                                std::to_string(st->sim->custom_buildings().size()) + "): " +
                                st->sim->custom_buildings()[st->selected_custom_idx].display_name);
                return 0;
            }
            if (wp == VK_F12 && st->sim) {
                const std::vector<bani::io::ModEntry> empty_mods;
                const std::filesystem::path orig_sav = R"(D:\projects\bani\04_dumps\exported_original_block1.sav)";
                if (st->sim->export_original_banished_sav(orig_sav, st->enabled_mods ? *st->enabled_mods : empty_mods)) {
                    set_banner(*st, "Exportado .sav Bloco 1 (0xAAAAAAAA) em exported_original_block1.sav!");
                }
                return 0;
            }
            // Camera Bookmarks (Ctrl+1..5 save, Shift+1..5 recall) matching StringTable_gameKeys Camera0..4
            if (wp >= '1' && wp <= '5') {
                const int slot = static_cast<int>(wp - '1');
                if (GetKeyState(VK_CONTROL) & 0x8000) {
                    save_bookmark(*st, slot);
                    return 0;
                }
                if (GetKeyState(VK_SHIFT) & 0x8000) {
                    recall_bookmark(*st, slot);
                    return 0;
                }
            }
            if ((wp >= '1' && wp <= '9') || wp == '0') {
                const int idx = (wp == '0') ? 9 : static_cast<int>(wp - '1');
                select_building_tool(*st, static_cast<bani::game::BuildingType>(idx));
            } else if (wp == 'R') {
                // Exact Banished: R = Rotate Left (-90 deg)
                st->build_rot = (st->build_rot + 3) & 3;
                set_banner(*st, "Rotacao da estrutura: " + std::to_string(st->build_rot * 90) + " graus");
            } else if (wp == 'T') {
                // Exact Banished: T = Rotate Right (+90 deg)
                st->build_rot = (st->build_rot + 1) & 3;
                set_banner(*st, "Rotacao da estrutura: " + std::to_string(st->build_rot * 90) + " graus");
            } else if (wp == 'F') {
                // Exact Banished: F = Change Structure Model / Crop / Orchard Variant
                const int mod = (st->selected_build == bani::game::BuildingType::CropField ||
                                 st->selected_build == bani::game::BuildingType::Orchard) ? 8 : 3;
                st->build_variant = static_cast<uint8_t>((st->build_variant + 1) % mod);
                if (st->audio && st->sfx_click) st->audio->play_ui(*st->sfx_click, 0.5f);
                if (st->selected_build == bani::game::BuildingType::CropField) {
                    set_banner(*st, std::string("Cultura selecionada: ") + bani::game::VillageSimulation::crop_name(st->build_variant));
                } else if (st->selected_build == bani::game::BuildingType::Orchard) {
                    set_banner(*st, std::string("Pomar selecionado: ") + bani::game::VillageSimulation::orchard_name(st->build_variant));
                } else {
                    set_banner(*st, "Variante do modelo: " + std::to_string(static_cast<int>(st->build_variant) + 1) + "/3");
                }
            } else if (wp == 'H' || wp == VK_F8) {
                st->build_mode = false;
                st->harvest_mode = !st->harvest_mode;
                set_banner(*st, st->harvest_mode
                    ? "Colheita/Limpeza: Arraste com Botao Esquerdo sobre arvores/rochas."
                    : "Modo colheita cancelado.");
                update_win_cursor(*st);
            } else if (wp == VK_F1) {
                select_building_tool(*st, bani::game::BuildingType::WoodHouse);
            } else if (wp == VK_F3) {
                select_building_tool(*st, bani::game::BuildingType::DirtRoad);
            } else if (wp == VK_F4) {
                select_building_tool(*st, bani::game::BuildingType::StorageBarn);
            } else if (wp == VK_F6) {
                select_building_tool(*st, bani::game::BuildingType::GathererShelter);
            } else if (wp == VK_F7) {
                select_building_tool(*st, bani::game::BuildingType::CutterYard);
            } else if (wp == 'P' || wp == VK_SPACE) {
                st->paused = !st->paused;
                set_banner(*st, st->paused ? "Simulacao PAUSADA" : "Simulacao ATIVA");
            } else if (wp == VK_OEM_PLUS || wp == VK_ADD) {
                st->paused = false;
                if (st->sim_speed < 2.0f) st->sim_speed = 2.0f;
                else if (st->sim_speed < 5.0f) st->sim_speed = 5.0f;
                else st->sim_speed = 10.0f;
                set_banner(*st, "Velocidade: " + std::to_string(static_cast<int>(st->sim_speed)) + "x");
            } else if (wp == VK_OEM_MINUS || wp == VK_SUBTRACT) {
                if (st->sim_speed > 5.0f) st->sim_speed = 5.0f;
                else if (st->sim_speed > 2.0f) st->sim_speed = 2.0f;
                else st->sim_speed = 1.0f;
                set_banner(*st, "Velocidade: " + std::to_string(static_cast<int>(st->sim_speed)) + "x");
            } else if ((wp == VK_F5 || wp == VK_F10) && st->sim) {
                const std::vector<bani::io::ModEntry> empty_mods;
                if (st->sim->save_banished_sav(st->save_path, st->enabled_mods ? *st->enabled_mods : empty_mods)) {
                    set_banner(*st, "Savegame Banished (.sav v2) salvo em reconstructed_village.sav!");
                }
            } else if ((wp == VK_F9 || wp == VK_F11) && st->sim) {
                bani::io::BanishedSaveMeta meta;
                if (st->sim->load_banished_sav(st->save_path, &meta)) {
                    set_banner(*st, "Savegame carregado: " + meta.town_name + " (mods=" + std::to_string(meta.mods.size()) + ")");
                }
            } else if (wp == 'M' && st->audio) {
                if (st->music_on) {
                    st->audio->stop_tagged("music");
                    st->music_on = false;
                    set_banner(*st, "Musica silenciada [M]");
                } else {
                    st->music_on = true;
                    set_banner(*st, "Musica reativada [M]");
                }
            }
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

} // namespace

int main(int argc, char** argv) {
    std::filesystem::path windata = R"(D:\projects\bani\Banished\Win64\WinData)";
    bool smoke_test = false;
    bool start_in_game = false;
    std::vector<std::string> requested_mods;
    std::filesystem::path inspect_sav;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--smoke-test") {
            smoke_test = true;
        } else if (a == "--play") {
            start_in_game = true;
        } else if (a == "--mod" && i + 1 < argc) {
            requested_mods.push_back(argv[++i]);
        } else if (a == "--inspect-save" && i + 1 < argc) {
            inspect_sav = argv[++i];
        } else {
            windata = a;
        }
    }

    if (!inspect_sav.empty()) {
        bani::io::BanishedSaveMeta meta;
        if (!bani::io::BanishedSaveCodec::read_metadata(inspect_sav, meta)) {
            std::cerr << "Failed to read Banished .sav metadata: " << inspect_sav.string() << "\n";
            return 1;
        }
        std::cout << "=== Banished .sav Inspector ===\n"
                  << "File:    " << inspect_sav.filename().string() << "\n"
                  << "Town:    " << meta.town_name << "\n"
                  << "Version: v" << meta.file_version << " (gameVersion=" << meta.game_version << ")\n"
                  << "Thumb:   " << meta.thumb_width << "x" << meta.thumb_height << " RGBA\n"
                  << "Mods:    " << meta.mods.size() << "\n";
        for (const auto& m : meta.mods) {
            std::cout << "  - " << m.pkm_path << " (\"" << m.mod_name << "\", crc=0x" << std::hex << m.crc << std::dec << ")\n";
        }
        bani::io::OriginalSaveWorld orig;
        if (bani::io::BanishedSaveCodec::read_original_world(inspect_sav, meta, orig)) {
            std::cout << "Block 1: seed=" << orig.seed << ", grid=" << orig.grid_size << "x" << orig.grid_size
                      << ", heightmap=" << orig.heightmap_dim << "x" << orig.heightmap_dim
                      << ", refs=" << orig.external_ref_count
                      << ", buildings=" << orig.buildings.size()
                      << ", citizens=" << orig.citizen_count << "\n";
        }
        return 0;
    }

    bani::io::VirtualFS vfs;
    if (!vfs.mount_windata_base(windata)) {
        std::cerr << "Failed to mount WinData at: " << windata.string() << "\n";
        return 1;
    }

    // Scan and mount any saved/requested Banished .pkm mods (mirrors IO::Modification!)
    bani::io::ModManager mod_mgr;
    mod_mgr.scan_directory(windata);
    mod_mgr.load_config(windata / "mods.cfg");
    for (const auto& mname : requested_mods) {
        mod_mgr.set_enabled(mname, true);
    }
    mod_mgr.detect_conflicts();
    mod_mgr.mount_enabled(vfs);
    auto enabled_mods = mod_mgr.enabled_mods();

    // Load Banished UI, StatusIcons, TiledDecals, strings, animations, and full Phase 3 audio
    bani::asset::ImageBuffer ui_img, font_img, font_sm_img, font_md_img, font_lg_img, bicon_img, cicon_img;
    bani::asset::ImageBuffer grass_img, dirt_img, snow_img, rock_img, road_img, stone_road_img, water_img, reflect_img, smoke_img, iron_smoke_img, crop_dis_img;
    bani::asset::ImageBuffer rain3d_img, snow3d_img, lake_img, damage_img;
    bani::asset::ImageBuffer nomad_m_img, nomad_f_img;
    bani::asset::ImageBuffer dec_crop_img, dec_orch_img, dec_past_img, dec_yard_img, dec_fp1_img, dec_fp7_img, dec_sel_img, dec_clr_img;
    bani::asset::SpriteSheet ui_sheet, bicon_sheet, cicon_sheet;
    bani::asset::Font font, font_sm, font_md, font_lg;
    bani::asset::StringTable seasons;
    bani::asset::LocalizationManager loc;
    loc.load_all(vfs);
    bani::asset::SoundBuffer music;
    bani::asset::SoundBuffer sfx_place, sfx_error, sfx_click, sfx_btn_down, sfx_move, sfx_drag_begin, sfx_drag_end, sfx_alert, sfx_warning;
    bani::asset::SoundBuffer sfx_fire, sfx_tornado, sfx_treefall, sfx_rain, sfx_river, sfx_wind, sfx_crowd;
    std::array<std::vector<bani::asset::SoundBuffer>, 6> sfx_tools;   // 0=Axe,1=Hammer,2=PickAxe,3=Saw,4=Hoe,5=Anvil
    std::array<std::vector<bani::asset::SoundBuffer>, 3> sfx_animals; // 0=Cow,1=Sheep,2=Chicken
    bani::asset::AnimationGroup citizen_anims, chicken_anims, deer_anims, cow_anims, sheep_anims;

    ui_img.load(vfs, "Dialog\\SpriteSheetTexture_resource.crs");
    ui_sheet.load(vfs, "Dialog\\SpriteSheet_resource.crs");
    bicon_img.load(vfs, "StatusIcons\\BuildingIconSpriteSheetTexture_resource.crs");
    bicon_sheet.load(vfs, "StatusIcons\\BuildingIconSpriteSheet_resource.crs");
    cicon_img.load(vfs, "StatusIcons\\CitizenIconSpriteSheetTexture_resource.crs");
    cicon_sheet.load(vfs, "StatusIcons\\CitizenIconSpriteSheet_resource.crs");
    font_img.load(vfs, "Font\\FontTexture_resource.crs");
    font.load(vfs, "Font\\Font_resource.crs");
    font_sm_img.load(vfs, "Font\\FontSmallTexture_resource.crs");
    font_sm.load(vfs, "Font\\FontSmall_resource.crs");
    font_md_img.load(vfs, "Font\\FontMediumTexture_resource.crs");
    font_md.load(vfs, "Font\\FontMedium_resource.crs");
    font_lg_img.load(vfs, "Font\\FontLargeTexture_resource.crs");
    font_lg.load(vfs, "Font\\FontLarge_resource.crs");
    seasons.load(vfs, "Dialog\\StringTable_seasons.crs");
    citizen_anims.load(vfs, "Models\\Citizen\\CitizenAnims_resource.crs");
    chicken_anims.load(vfs, "Models\\Animals\\Chicken\\ChickenAnims_resource.crs");
    deer_anims.load(vfs, "Models\\Animals\\Deer\\DeerAnims_resource.crs");
    cow_anims.load(vfs, "Models\\Animals\\Cow\\CowAnims_resource.crs");
    sheep_anims.load(vfs, "Models\\Animals\\Sheep\\SheepAnims_resource.crs");

    grass_img.load(vfs, "Terrain\\TerrainGrassTexture_resource.crs");
    dirt_img.load(vfs, "Terrain\\TerrainDirtTexture_resource.crs");
    snow_img.load(vfs, "Terrain\\TerrainSnowTexture_resource.crs");
    rock_img.load(vfs, "Terrain\\TerrainRockTexture_resource.crs");
    road_img.load(vfs, "Terrain\\TiledDecals\\DirtRoadTexture_resource.crs");
    stone_road_img.load(vfs, "Terrain\\TiledDecals\\StoneRoadTexture_resource.crs");
    water_img.load(vfs, "Terrain\\RiverWaterTexture_resource.crs");
    reflect_img.load(vfs, "Terrain\\RiverReflectTexture_resource.crs");
    smoke_img.load(vfs, "ParticleSystems\\ChimneySmoke\\ChimneySmokeTexture_resource.crs");
    iron_smoke_img.load(vfs, "ParticleSystems\\IronSmoke\\IronSmokeTexture_resource.crs");
    rain3d_img.load(vfs, "Environment\\RainTexture_resource.crs");
    snow3d_img.load(vfs, "Environment\\SnowTexture_resource.crs");
    lake_img.load(vfs, "Terrain\\LakeWaterTexture_resource.crs");
    damage_img.load(vfs, "Models\\Buildings\\DamageTexture_resource.crs");
    crop_dis_img.load(vfs, "ParticleSystems\\CropDisease\\CropDiseaseTexture_resource.crs");
    nomad_m_img.load(vfs, "Models\\Citizen\\MaterialInstance\\MaleNomadTexture_resource.crs");
    nomad_f_img.load(vfs, "Models\\Citizen\\MaterialInstance\\FemaleNomadTexture_resource.crs");

    dec_crop_img.load(vfs, "Terrain\\TiledDecals\\CropFieldTexture_resource.crs");
    dec_orch_img.load(vfs, "Terrain\\TiledDecals\\OrchardTexture_resource.crs");
    dec_past_img.load(vfs, "Terrain\\TiledDecals\\PastureTexture_resource.crs");
    dec_yard_img.load(vfs, "Terrain\\TiledDecals\\StorageYardTexture_resource.crs");
    dec_fp1_img.load(vfs, "Terrain\\TiledDecals\\BuildingFootprint1Texture_resource.crs");
    dec_fp7_img.load(vfs, "Terrain\\TiledDecals\\BuildingFootprint7Texture_resource.crs");
    dec_sel_img.load(vfs, "Terrain\\TiledDecals\\SelectAreaTexture_resource.crs");
    dec_clr_img.load(vfs, "Terrain\\TiledDecals\\ClearAreaTexture_resource.crs");

    if (!music.load(vfs, "Audio\\Music\\Awesomer_music.crs", true)) {
        music.load(vfs, "Audio\\Music\\Menu_music.crs", true);
    }
    sfx_place.load(vfs, "Audio\\UI\\PlacementThunk_resource.crs");
    sfx_error.load(vfs, "Audio\\UI\\PlacementError_resource.crs");
    sfx_click.load(vfs, "Audio\\UI\\ButtonUp_resource.crs");
    sfx_btn_down.load(vfs, "Audio\\UI\\ButtonDown_resource.crs");
    sfx_move.load(vfs, "Audio\\UI\\PlacementMove_resource.crs");
    sfx_drag_begin.load(vfs, "Audio\\UI\\BeginDrag_resource.crs");
    sfx_drag_end.load(vfs, "Audio\\UI\\EndDrag_resource.crs");
    sfx_alert.load(vfs, "Audio\\UI\\Alert_resource.crs");
    sfx_warning.load(vfs, "Audio\\UI\\Warning_resource.crs");

    sfx_fire.load(vfs, "Audio\\Effects\\FireEffect_version0.crs");
    sfx_tornado.load(vfs, "Audio\\Effects\\TornadoEffect_version0.crs");
    sfx_treefall.load(vfs, "Audio\\Effects\\TreeFallEffect_version0.crs");
    sfx_rain.load(vfs, "Audio\\Effects\\RainEffect_version0.crs");
    sfx_river.load(vfs, "Audio\\Effects\\RiverEffect_version0.crs");
    sfx_wind.load(vfs, "Audio\\Effects\\WindEffect_version0.crs");
    sfx_crowd.load(vfs, "Audio\\Effects\\CrowdEffect_version0.crs");

    static const char* TOOL_BASES[6] = {
        "Audio\\Tool\\AxeChopEffect", "Audio\\Tool\\HammerEffect", "Audio\\Tool\\PickAxeEffect",
        "Audio\\Tool\\SawEffect", "Audio\\Tool\\HoeEffect", "Audio\\Tool\\AnvilEffect",
    };
    for (size_t t = 0; t < 6; ++t) {
        for (int v = 0; v < 4; ++v) {
            bani::asset::SoundBuffer sb;
            if (sb.load(vfs, std::string(TOOL_BASES[t]) + "_version" + std::to_string(v) + ".crs")) {
                sfx_tools[t].push_back(std::move(sb));
            }
        }
    }
    static const char* ANIMAL_BASES[3] = {
        "Audio\\Animal\\Cow", "Audio\\Animal\\Sheep", "Audio\\Animal\\Chicken",
    };
    for (size_t a = 0; a < 3; ++a) {
        for (int v = 0; v < 4; ++v) {
            bani::asset::SoundBuffer sb;
            if (sb.load(vfs, std::string(ANIMAL_BASES[a]) + "_version" + std::to_string(v) + ".crs")) {
                sfx_animals[a].push_back(std::move(sb));
            }
        }
    }

    bani::audio::AudioEngine audio;
    const bool audio_ok = audio.initialize();

    HWND hwnd = nullptr;
    if (!smoke_test) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = GameWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"BanishedReconstructedGameWnd";
        RegisterClassExW(&wc);

        RECT rc{0, 0, 1280, 720};
        AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
        hwnd = CreateWindowExW(
            0, wc.lpszClassName, L"Banished Reconstructed v5 (C++17 / D3D11 / XAudio2 / .pkm & .sav Compatible)",
            WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
            rc.right - rc.left, rc.bottom - rc.top,
            nullptr, nullptr, wc.hInstance, nullptr);
        if (!hwnd) return 2;
    }

    bani::video::D3D11Renderer renderer;
    if (!renderer.initialize(hwnd, 1280, 720)) {
        std::cerr << "Failed to initialize D3D11Renderer\n";
        return 3;
    }

    bani::video::GpuTexture tex_ui, tex_font, tex_font_sm, tex_font_md, tex_font_lg, tex_bicon, tex_cicon, tex_grass, tex_dirt, tex_snow, tex_rock, tex_road, tex_stone_road, tex_water, tex_reflect, tex_smoke, tex_iron_smoke, tex_rain3d, tex_snow3d, tex_crop_dis, tex_nomad_m, tex_nomad_f, tex_splat, tex_minimap;
    bani::video::GpuTexture tex_dec_crop, tex_dec_orch, tex_dec_past, tex_dec_yard, tex_dec_fp1, tex_dec_fp7, tex_dec_sel, tex_dec_clr;
    renderer.create_texture(ui_img, tex_ui);
    bani::video::UiChrome chrome;
    chrome.init(&ui_sheet, &tex_ui);
    renderer.create_texture(font_img, tex_font);
    renderer.create_texture(font_sm_img, tex_font_sm);
    renderer.create_texture(font_md_img, tex_font_md);
    renderer.create_texture(font_lg_img, tex_font_lg);
    renderer.create_texture(stone_road_img, tex_stone_road);
    renderer.create_texture(bicon_img, tex_bicon);
    renderer.create_texture(cicon_img, tex_cicon);
    if (!renderer.create_texture(iron_smoke_img, tex_iron_smoke)) renderer.create_solid_texture(60, 58, 56, 180, tex_iron_smoke);
    if (!renderer.create_texture(rain3d_img, tex_rain3d)) renderer.create_solid_texture(180, 210, 250, 140, tex_rain3d);
    if (!renderer.create_texture(snow3d_img, tex_snow3d)) renderer.create_solid_texture(245, 250, 255, 210, tex_snow3d);
    if (!renderer.create_texture(crop_dis_img, tex_crop_dis)) renderer.create_solid_texture(120, 175, 45, 200, tex_crop_dis);
    renderer.create_texture(nomad_m_img, tex_nomad_m);
    renderer.create_texture(nomad_f_img, tex_nomad_f);
    renderer.create_texture(dec_crop_img, tex_dec_crop);
    renderer.create_texture(dec_orch_img, tex_dec_orch);
    renderer.create_texture(dec_past_img, tex_dec_past);
    renderer.create_texture(dec_yard_img, tex_dec_yard);
    renderer.create_texture(dec_fp1_img, tex_dec_fp1);
    renderer.create_texture(dec_fp7_img, tex_dec_fp7);
    renderer.create_texture(dec_sel_img, tex_dec_sel);
    renderer.create_texture(dec_clr_img, tex_dec_clr);
    if (!renderer.create_texture(grass_img, tex_grass)) renderer.create_solid_texture(82, 118, 62, 255, tex_grass);
    if (!renderer.create_texture(dirt_img, tex_dirt)) renderer.create_solid_texture(118, 92, 68, 255, tex_dirt);
    if (!renderer.create_texture(snow_img, tex_snow)) renderer.create_solid_texture(225, 232, 240, 255, tex_snow);
    if (!renderer.create_texture(rock_img, tex_rock)) renderer.create_solid_texture(120, 118, 112, 255, tex_rock);
    if (!renderer.create_texture(road_img, tex_road)) renderer.create_solid_texture(155, 132, 102, 255, tex_road);
    if (!renderer.create_texture(water_img, tex_water)) renderer.create_solid_texture(45, 95, 130, 255, tex_water);
    if (!renderer.create_texture(reflect_img, tex_reflect)) renderer.create_solid_texture(140, 175, 210, 255, tex_reflect);
    if (!renderer.create_texture(smoke_img, tex_smoke)) renderer.create_solid_texture(220, 220, 225, 160, tex_smoke);
    renderer.set_snow_texture(&tex_snow);
    renderer.set_river_reflect_texture(&tex_reflect);

    bani::game::VillageSimulation sim;
    const int applied_templates = sim.apply_templates(vfs);
    const int loaded_achievements = sim.load_achievements(vfs);
    for (const auto& em : enabled_mods) {
        if (em.filename.find("unlimited") != std::string::npos || em.filename.find("Unlimited") != std::string::npos) {
            sim.set_unlimited_mines(true);
        }
    }
    sim.new_world(2026u, 96, "AldeiaNova");

    constexpr size_t BCOUNT = static_cast<size_t>(bani::game::BuildingType::Count);
    std::array<RenderModel, BCOUNT> bldg_complete{};
    std::array<RenderModel, BCOUNT> bldg_build{};
    std::array<RenderModel, BCOUNT> bldg_build2{};
    for (size_t i = 0; i < BCOUNT; ++i) {
        const auto& sp = sim.spec(static_cast<bani::game::BuildingType>(i));
        load_render_model(vfs, renderer, sp.mesh_complete, bldg_complete[i]);
        if (!load_render_model(vfs, renderer, sp.mesh_build, bldg_build[i])) {
            load_render_model(vfs, renderer, sp.mesh_complete, bldg_build[i]);
        }
        if (!load_render_model(vfs, renderer, sp.mesh_build2, bldg_build2[i])) {
            load_render_model(vfs, renderer, sp.mesh_build, bldg_build2[i]);
        }
    }

    // Load WoodHouse visual variants 1..3 + Build01 & Build02 stages (exact Banished 'F' key cycling!)
    std::array<RenderModel, 3> house_variants{};
    std::array<RenderModel, 3> house_build_variants{};
    std::array<RenderModel, 3> house_build2_variants{};
    const char* house_mesh_paths[3] = {
        "Models\\Buildings\\WoodHouse\\WoodHouse1Mesh_resource.crs",
        "Models\\Buildings\\WoodHouse\\WoodHouse2Mesh_resource.crs",
        "Models\\Buildings\\WoodHouse\\WoodHouse3Mesh_resource.crs",
    };
    const char* house_b01_paths[3] = {
        "Models\\Buildings\\WoodHouse\\WoodHouse1Build01Mesh_resource.crs",
        "Models\\Buildings\\WoodHouse\\WoodHouse2Build01Mesh_resource.crs",
        "Models\\Buildings\\WoodHouse\\WoodHouse3Build01Mesh_resource.crs",
    };
    const char* house_b02_paths[3] = {
        "Models\\Buildings\\WoodHouse\\WoodHouse1Build02Mesh_resource.crs",
        "Models\\Buildings\\WoodHouse\\WoodHouse2Build02Mesh_resource.crs",
        "Models\\Buildings\\WoodHouse\\WoodHouse3Build02Mesh_resource.crs",
    };
    for (size_t v = 0; v < 3; ++v) {
        load_render_model(vfs, renderer, house_mesh_paths[v], house_variants[v]);
        load_render_model(vfs, renderer, house_b01_paths[v], house_build_variants[v]);
        load_render_model(vfs, renderer, house_b02_paths[v], house_build2_variants[v]);
    }

    // Load StoneHouse visual variants 1..3 + AnimalShelter + 3D Stockpile Resource Piles
    std::array<RenderModel, 3> stone_house_variants{};
    const char* stone_house_paths[3] = {
        "Models\\Buildings\\StoneHouse\\StoneHouse1Mesh_resource.crs",
        "Models\\Buildings\\StoneHouse\\StoneHouse2Mesh_resource.crs",
        "Models\\Buildings\\StoneHouse\\StoneHouse3Mesh_resource.crs",
    };
    for (size_t v = 0; v < 3; ++v) {
        load_render_model(vfs, renderer, stone_house_paths[v], stone_house_variants[v]);
    }

    RenderModel m_oak, m_apple, m_stone, m_iron, m_male, m_female, m_deer, m_chicken, m_cow, m_sheep, m_boat;
    RenderModel m_animal_shelter, m_pile_stone, m_pile_iron, m_pile_coal, m_pile_firewood;
    std::array<RenderModel, 8> crop_models{};
    std::array<RenderModel, 8> orchard_models{};
    std::array<RenderModel, 5> gather_models{};
    std::array<RenderModel, 4> birch_models{};
    std::array<RenderModel, 4> pine_models{};
    RenderModel m_wood_fence_str, m_wood_fence_cor, m_wood_fence_gate;
    RenderModel m_stone_fence_str, m_stone_fence_cor, m_stone_fence_gate;
    std::array<RenderModel, 4> tombstone_models{};

    load_render_model(vfs, renderer, "Models\\NaturalResource\\Tree\\OakTreeMesh_resource.crs", m_oak);
    load_render_model(vfs, renderer, "Models\\NaturalResource\\FruitTrees\\AppleTreeMesh_resource.crs", m_apple);
    load_render_model(vfs, renderer, "Models\\NaturalResource\\Ore\\Ore01Mesh_resource.crs", m_stone);
    load_render_model(vfs, renderer, "Models\\NaturalResource\\Ore\\Ore02Mesh_resource.crs", m_iron);
    load_render_model(vfs, renderer, "Models\\Citizen\\CitizenMaleMesh_resource.crs", m_male);
    load_render_model(vfs, renderer, "Models\\Citizen\\CitizenFemaleMesh_resource.crs", m_female);
    load_render_model(vfs, renderer, "Models\\Animals\\Deer\\DeerMesh_resource.crs", m_deer);
    load_render_model(vfs, renderer, "Models\\Animals\\Chicken\\ChickenMesh_resource.crs", m_chicken);
    load_render_model(vfs, renderer, "Models\\Animals\\Cow\\CowMesh_resource.crs", m_cow);
    load_render_model(vfs, renderer, "Models\\Animals\\Sheep\\SheepMesh_resource.crs", m_sheep);
    load_render_model(vfs, renderer, "Models\\Buildings\\TradingPost\\BoatMesh_resource.crs", m_boat);
    load_render_model(vfs, renderer, "Models\\Buildings\\AnimalShelter\\AnimalShelterMesh_resource.crs", m_animal_shelter);
    load_render_model(vfs, renderer, "Models\\Resources\\StonePile2Mesh_resource.crs", m_pile_stone);
    load_render_model(vfs, renderer, "Models\\Resources\\IronPile2Mesh_resource.crs", m_pile_iron);
    load_render_model(vfs, renderer, "Models\\Resources\\CoalPile2Mesh_resource.crs", m_pile_coal);
    load_render_model(vfs, renderer, "Models\\Resources\\FirewoodPile2Mesh_resource.crs", m_pile_firewood);

    static const char* CROP_PATHS[8] = {
        "Models\\NaturalResource\\Crops\\WheatMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\CornMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\BeanMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\CabbageMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\PepperMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\PotatoMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\PumpkinMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\SquashMesh_resource.crs",
    };
    static const char* ORCHARD_PATHS[8] = {
        "Models\\NaturalResource\\FruitTrees\\AppleTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\CherryTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\ChestnutTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\PeachTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\PearTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\PecanTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\PlumTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\WalnutTreeMesh_resource.crs",
    };
    static const char* GATHER_PATHS[5] = {
        "Models\\NaturalResource\\Herbs\\BlueberryMesh_resource.crs",
        "Models\\NaturalResource\\Herbs\\HerbMesh_resource.crs",
        "Models\\NaturalResource\\Herbs\\MushroomMesh_resource.crs",
        "Models\\NaturalResource\\Herbs\\OnionMesh_resource.crs",
        "Models\\NaturalResource\\Herbs\\RootMesh_resource.crs",
    };
    for (size_t i = 0; i < 8; ++i) {
        load_render_model(vfs, renderer, CROP_PATHS[i], crop_models[i]);
        load_render_model(vfs, renderer, ORCHARD_PATHS[i], orchard_models[i]);
    }
    for (size_t i = 0; i < 5; ++i) {
        load_render_model(vfs, renderer, GATHER_PATHS[i], gather_models[i]);
    }
    for (size_t i = 0; i < 4; ++i) {
        load_render_model(vfs, renderer, "Models\\NaturalResource\\Tree\\BirchTreeMesh0" + std::to_string(i + 1) + "_resource.crs", birch_models[i]);
        load_render_model(vfs, renderer, "Models\\NaturalResource\\Tree\\PineTreeMesh0" + std::to_string(i + 1) + "_resource.crs", pine_models[i]);
        load_render_model(vfs, renderer, "Models\\Buildings\\Cemetery\\TombstoneMesh_grave0" + std::to_string(i + 1) + ".crs", tombstone_models[i]);
    }
    load_render_model(vfs, renderer, "Models\\Fences\\WoodFenceStraightMesh_resource.crs", m_wood_fence_str);
    load_render_model(vfs, renderer, "Models\\Fences\\WoodFenceCornerMesh_resource.crs", m_wood_fence_cor);
    load_render_model(vfs, renderer, "Models\\Fences\\WoodFenceGateMesh_resource.crs", m_wood_fence_gate);
    load_render_model(vfs, renderer, "Models\\Fences\\StoneFenceStraightMesh_resource.crs", m_stone_fence_str);
    load_render_model(vfs, renderer, "Models\\Fences\\StoneFenceCornerMesh_resource.crs", m_stone_fence_cor);
    load_render_model(vfs, renderer, "Models\\Fences\\StoneFenceGateMesh_resource.crs", m_stone_fence_gate);

    // Phase 5: 8 3D Citizen Hand Tools + 2 Barrows (attached to animated citizen hand bone!)
    std::array<RenderModel, 8> tool_models{};
    static const char* TOOL_MESH_PATHS[8] = {
        "Models\\Citizen\\ToolAxeMesh_resource.crs",
        "Models\\Citizen\\ToolHammerMesh_resource.crs",
        "Models\\Citizen\\ToolPickAxeMesh_resource.crs",
        "Models\\Citizen\\ToolHandSawMesh_resource.crs",
        "Models\\Citizen\\ToolHoeMesh_resource.crs",
        "Models\\Citizen\\ToolScytheMesh_resource.crs",
        "Models\\Citizen\\ToolFishingMesh_resource.crs",
        "Models\\Citizen\\ToolBucketMesh_resource.crs",
    };
    for (size_t i = 0; i < 8; ++i) load_render_model(vfs, renderer, TOOL_MESH_PATHS[i], tool_models[i]);
    RenderModel m_barrow_empty, m_barrow_full, m_sky;
    load_render_model(vfs, renderer, "Models\\Citizen\\BarrowEmptyMesh_resource.crs", m_barrow_empty);
    load_render_model(vfs, renderer, "Models\\Citizen\\BarrowFullMesh_resource.crs", m_barrow_full);
    load_render_model(vfs, renderer, "Models\\Sky\\SkyMesh_resource.crs", m_sky);

    // Phase 8: Data-driven 3D models for custom buildings discovered from enabled .pkm mods!
    std::vector<RenderModel> custom_mod_models;
    auto reload_custom_mod_models = [&]() {
        custom_mod_models.clear();
        custom_mod_models.resize(sim.custom_buildings().size());
        for (size_t i = 0; i < sim.custom_buildings().size(); ++i) {
            load_render_model(vfs, renderer, sim.custom_buildings()[i].mesh_crs_path, custom_mod_models[i]);
        }
    };
    reload_custom_mod_models();
    int32_t hand_bone_m = m_male.raw_mesh.find_node_index("tool");
    if (hand_bone_m < 0) hand_bone_m = m_male.raw_mesh.find_node_index("righthand");
    int32_t hand_bone_f = m_female.raw_mesh.find_node_index("tool");
    if (hand_bone_f < 0) hand_bone_f = m_female.raw_mesh.find_node_index("righthand");

    std::vector<bani::asset::Vertex3D> t_verts, w_verts;
    std::vector<uint32_t> t_idx, w_idx;
    sim.terrain().build_terrain_mesh(t_verts, t_idx);
    sim.terrain().build_water_mesh(w_verts, w_idx);

    bani::video::GpuMesh gpu_terrain, gpu_water;
    renderer.create_mesh_raw(t_verts, t_idx, gpu_terrain);
    renderer.create_mesh_raw(w_verts, w_idx, gpu_water);

    std::vector<uint8_t> splat_rgba, minimap_rgba;
    int splat_w = 0, splat_h = 0;
    uint32_t last_splat_rev = UINT32_MAX;
    auto sync_terrain_splat = [&]() {
        if (sim.terrain().revision() != last_splat_rev) {
            sim.terrain().build_splat_rgba(splat_rgba, splat_w, splat_h);
            renderer.update_dynamic_texture(tex_splat, splat_rgba.data(), splat_w, splat_h);
            sim.terrain().build_minimap_rgba(minimap_rgba);
            renderer.update_dynamic_texture(tex_minimap, minimap_rgba.data(), sim.terrain().width(), sim.terrain().height());
            last_splat_rev = sim.terrain().revision();
        }
    };
    sync_terrain_splat();

    const auto* logo = ui_sheet.find("Logo");
    const auto* walk_clip      = citizen_anims.find_clip("Walk");
    const auto* walk_tool_clip = citizen_anims.find_clip("WalkTool");
    const auto* walk_inv_clip  = citizen_anims.find_clip("WalkInventory");
    const auto* walk_bar_clip  = citizen_anims.find_clip("WalkBarrow");
    const auto* idle_clip      = citizen_anims.find_clip("Idle");
    const auto* axe_clip       = citizen_anims.find_clip("AxeWork");
    const auto* hammer_clip    = citizen_anims.find_clip("HammerWork");
    const auto* pickaxe_clip   = citizen_anims.find_clip("PickAxeWork");
    const auto* saw_clip       = citizen_anims.find_clip("SawWork");
    const auto* hoe_clip       = citizen_anims.find_clip("HoeWork");
    const auto* scythe_clip    = citizen_anims.find_clip("ScytheWork");
    const auto* fishing_clip   = citizen_anims.find_clip("FishingWork");
    const auto* anvil_clip     = citizen_anims.find_clip("AnvilWork");
    const auto* generic_clip   = citizen_anims.find_clip("GenericWork");
    auto pick_citizen_clip = [&](const bani::game::Citizen& c) -> const bani::asset::AnimationClip* {
        if (c.task == bani::game::CitizenTask::Idle) return idle_clip;
        if (c.task == bani::game::CitizenTask::Building) return hammer_clip ? hammer_clip : generic_clip;
        if (c.task == bani::game::CitizenTask::Harvesting) {
            if (c.job == bani::game::CitizenJob::Farmer) return scythe_clip ? scythe_clip : hoe_clip;
            if (c.job == bani::game::CitizenJob::Miner || c.job == bani::game::CitizenJob::Stonecutter) return pickaxe_clip ? pickaxe_clip : axe_clip;
            return axe_clip ? axe_clip : generic_clip;
        }
        if (c.task == bani::game::CitizenTask::Working) {
            if (c.job == bani::game::CitizenJob::Blacksmith) return anvil_clip ? anvil_clip : hammer_clip;
            if (c.job == bani::game::CitizenJob::Woodcutter || c.job == bani::game::CitizenJob::Forester) return saw_clip ? saw_clip : axe_clip;
            if (c.job == bani::game::CitizenJob::Farmer) return hoe_clip ? hoe_clip : generic_clip;
            if (c.job == bani::game::CitizenJob::Fisherman) return fishing_clip ? fishing_clip : generic_clip;
            if (c.job == bani::game::CitizenJob::Miner || c.job == bani::game::CitizenJob::Stonecutter) return pickaxe_clip ? pickaxe_clip : generic_clip;
            return generic_clip ? generic_clip : walk_clip;
        }
        if (c.carrying_barrow && walk_bar_clip) return walk_bar_clip;
        if ((c.task == bani::game::CitizenTask::WalkingToWork || c.task == bani::game::CitizenTask::WalkingToHarvest) && walk_tool_clip) return walk_tool_clip;
        if (c.task == bani::game::CitizenTask::WalkingToBuild && walk_inv_clip) return walk_inv_clip;
        return walk_clip;
    };
    const auto* chicken_walk_clip = chicken_anims.find_clip("Walk");
    const auto* deer_walk_clip = deer_anims.find_clip("Walk");
    const auto* cow_walk_clip = cow_anims.find_clip("Walk");
    const auto* sheep_walk_clip = sheep_anims.find_clip("Walk");
    const float fov = 0.785398f;
    bani::math::Mat4 proj = bani::math::Mat4::perspective_lh(
        fov, static_cast<float>(renderer.width()) / static_cast<float>(renderer.height()), 0.2f, 260.0f);

    GameUIState st;
    st.on_title_screen = !(smoke_test || start_in_game);
    st.sim = &sim;
    st.audio = &audio;
    st.vfs = &vfs;
    st.mod_mgr = &mod_mgr;
    st.enabled_mods = &enabled_mods;
    st.windata_path = windata;
    st.sfx_place = &sfx_place;
    st.sfx_error = &sfx_error;
    st.sfx_click = &sfx_click;
    st.sfx_btn_down = &sfx_btn_down;
    st.sfx_move = &sfx_move;
    st.sfx_drag_begin = &sfx_drag_begin;
    st.sfx_drag_end = &sfx_drag_end;
    st.sfx_alert = &sfx_alert;
    st.sfx_warning = &sfx_warning;
    st.sfx_fire = &sfx_fire;
    st.sfx_tornado = &sfx_tornado;
    st.sfx_treefall = &sfx_treefall;
    st.sfx_rain = &sfx_rain;
    st.music = &music;
    st.help_topics = {"Camera & Controls", "Buildings & Upgrades", "CropFields & Orchards (8+8)", "Pastures & Livestock",
                      "TownHall 5-Tab Stats & Graphs", "TradingPost, Seeds & Auto-Buy", "Tunnels & Bridges",
                      "Diseases, Hospitals & Herbs", "Disasters (Fire & Tornado)", "Mods (.pkm) & Saves (.sav)"};

    auto rescan_save_items = [&]() {
        st.save_items.clear();
        auto scan_dir = [&](const std::filesystem::path& dir, bool is_local) {
            if (!std::filesystem::exists(dir)) return;
            for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                if (!entry.is_regular_file() || entry.path().extension() != ".sav") continue;
                SaveListItem item;
                item.path = entry.path();
                item.loadable_by_sim = is_local;
                if (bani::io::BanishedSaveCodec::read_metadata(entry.path(), item.meta)) {
                    if (!item.meta.thumb_rgba.empty() && item.meta.thumb_width > 0 && item.meta.thumb_height > 0) {
                        renderer.create_rgba_texture(item.meta.thumb_width, item.meta.thumb_height,
                                                     item.meta.thumb_rgba.data(), item.thumb, false);
                    }
                    st.save_items.push_back(std::move(item));
                }
            }
        };
        scan_dir(R"(D:\projects\bani\04_dumps)", true);
        if (const char* up = std::getenv("USERPROFILE")) {
            scan_dir(std::filesystem::path(up) / "Documents" / "Banished" / "Save", false);
        }
        if (st.selected_save_idx >= static_cast<int>(st.save_items.size())) st.selected_save_idx = 0;
        st.request_rescan_saves = false;
    };
    rescan_save_items();

    // Load real native Banished hardware cursors from data0.pkg (Cursor\*.crs)
    auto load_cursor = [&](const char* path, int hx, int hy, bani::video::WinCursor& dst) {
        bani::asset::ImageBuffer cimg;
        if (cimg.load(vfs, path)) dst.create_from_image(cimg, hx, hy);
    };
    load_cursor("Cursor\\Arrow_resource.crs", 2, 2, st.cur_arrow);
    load_cursor("Cursor\\Place_resource.crs", 16, 16, st.cur_place);
    load_cursor("Cursor\\Move_resource.crs", 16, 16, st.cur_move);
    load_cursor("Cursor\\Query_resource.crs", 8, 8, st.cur_query);
    load_cursor("Cursor\\Hand_resource.crs", 8, 4, st.cur_hand);

    // Build authentic Banished expandable Category Dock (7 categories + 8 utilities)
    struct TbDef { const char* sp; const char* tip; ToolbarAction act; int param; };
    const TbDef tb_defs[] = {
        {"ToolbarHousing",   "Moradias (WoodHouse, StoneHouse, Hostel)",           ToolbarAction::OpenCategory, 0},
        {"ToolbarTransport", "Transporte (Estrada Terra, Pedra, Ponte de Madeira)", ToolbarAction::OpenCategory, 1},
        {"ToolbarStorage",   "Armazenamento & Comercio (Celeiro, Stockpile, Mercado, TradingPost)", ToolbarAction::OpenCategory, 2},
        {"ToolbarService",   "Servicos (Poco, Escola, Hospital, Prefeitura, Capela, Cemiterio)",    ToolbarAction::OpenCategory, 3},
        {"ToolbarFood",      "Alimentos (Plantacao, Pomar, Pasto, Coletor, Pesca, Cacador)",        ToolbarAction::OpenCategory, 4},
        {"ToolbarResource",  "Recursos (Lenhador, Silvicultor, Ervas, Ferreiro, Alfaiate, Taverna, Mina, Pedreira)", ToolbarAction::OpenCategory, 5},
        {"ToolbarRemove",    "Remocao & Colheita (Colher Area, Demolir Edificio)", ToolbarAction::OpenCategory, 6},
        {"ToolProfession",   "[F2] Janela de Profissoes (20)",                     ToolbarAction::ToggleProfessions, 0},
        {"ToolMap",          "[G] Minimapa Clicavel",                              ToolbarAction::ToggleMinimap, 0},
        {"ToolEventLog",     "[L] Log de Eventos da Vila",                         ToolbarAction::ToggleEventLog, 0},
        {"ToolPath",         "[U] Visualizar Rotas dos Cidadaos",                  ToolbarAction::TogglePaths, 0},
        {"ToolLimit",        "[I] Limites de Producao (Resource Limits)",          ToolbarAction::ToggleLimits, 0},
        {"ToolbarPause",     "[Espaco] Pausar / Retomar",                          ToolbarAction::TogglePause, 0},
        {"ToolbarPlay",      "Velocidade 1x",                                      ToolbarAction::SpeedNormal, 0},
        {"ToolbarFast",      "[+] Velocidade 2x / 5x / 10x",                       ToolbarAction::SpeedFast, 0},
        {"ToolCamera0",      "Camera 1 (Esq=Ir, Dir=Salvar)",                      ToolbarAction::CamBookmark, 0},
        {"ToolbarOptions",   "[Esc] Menu: Novo Jogo, Mods, Saves & Desastres",     ToolbarAction::ToggleMenu, 0},
    };
    const float btn_sz = 48.0f;
    const float btn_gap = 6.0f;
    const size_t tb_cnt = sizeof(tb_defs) / sizeof(tb_defs[0]);
    const float total_tb_w = static_cast<float>(tb_cnt) * btn_sz + static_cast<float>(tb_cnt - 1) * btn_gap;
    const float tb_x0 = (1280.0f - total_tb_w) * 0.5f;
    for (size_t i = 0; i < tb_cnt; ++i) {
        st.toolbar.push_back({
            tb_x0 + static_cast<float>(i) * (btn_sz + btn_gap),
            662.0f, btn_sz, btn_sz,
            tb_defs[i].sp, tb_defs[i].tip, tb_defs[i].act, tb_defs[i].param
        });
    }

    auto make_sub = [&](const std::vector<TbDef>& defs) {
        std::vector<ToolbarButton> out;
        const float sw = 44.0f, sg = 5.0f;
        const float tw = static_cast<float>(defs.size()) * sw + static_cast<float>(defs.size() - 1) * sg;
        const float sx0 = (1280.0f - tw) * 0.5f;
        for (size_t i = 0; i < defs.size(); ++i) {
            out.push_back({sx0 + static_cast<float>(i) * (sw + sg), 594.0f, sw, sw, defs[i].sp, defs[i].tip, defs[i].act, defs[i].param});
        }
        return out;
    };
    st.category_menus = {
        // 0: Housing
        make_sub({
            {"BuildHouse",      "[1] Wood House (16L 8S | F=Variante)",   ToolbarAction::Build, 0},
            {"BuildStoneHouse", "Stone House (24L 40S 10I | -50% Lenha)", ToolbarAction::Build, 17},
            {"BuildHostel",     "Boarding House (Abrigo 25 moradores)",   ToolbarAction::Build, 18},
        }),
        // 1: Transport
        make_sub({
            {"BuildRoad",      "[0] Dirt Road (Gratis | Arrastar)",             ToolbarAction::Build, 9},
            {"BuildStoneRoad", "Stone Road (1S/bloco | +60% velocidade)",       ToolbarAction::Build, 28},
            {"BuildBridge",    "Wooden Bridge (4L/bloco | Atravesse Rios)",     ToolbarAction::Build, 29},
            {"BuildTunnel",    "Mountain Tunnel (4S/bloco | Atravesse Montes)", ToolbarAction::Build, 31},
        }),
        // 2: Storage & Trade
        make_sub({
            {"BuildStorageBarn", "[2] Storage Barn (Celeiro)",              ToolbarAction::Build, 1},
            {"BuildStorageYard", "Stockpile (Pilhas 3D de Pedra/Ferro/Carvao)", ToolbarAction::Build, 27},
            {"BuildMarket",      "Market (Mercado Central | Vendor)",       ToolbarAction::Build, 19},
            {"BuildTradingPost", "Trading Post (Barco no Rio | K=Comercio)",ToolbarAction::Build, 16},
        }),
        // 3: Services
        make_sub({
            {"BuildWell",        "[6] Well (Poco - Apaga Incendios)",       ToolbarAction::Build, 5},
            {"BuildSchoolHouse", "School House (Educacao +50%)",            ToolbarAction::Build, 12},
            {"BuildDoctor",      "Hospital (Cura Doencas)",                 ToolbarAction::Build, 14},
            {"BuildTownHall",    "Town Hall (Prefeitura | Nomades & Stats)",ToolbarAction::Build, 20},
            {"BuildChapel",      "[7] Chapel (Capela - Felicidade)",        ToolbarAction::Build, 6},
            {"BuildCemetery",    "Cemetery (Cemiterio - Sepultamentos)",    ToolbarAction::Build, 25},
        }),
        // 4: Food
        make_sub({
            {"BuildField",           "Crop Field (Trigo/Milho | F=Tipo)",       ToolbarAction::Build, 11},
            {"BuildOrchard",         "Orchard (Pomar de Macieiras 3D)",         ToolbarAction::Build, 26},
            {"BuildPasture",         "Pasture (Vacas/Ovelhas/Galinhas | F)",    ToolbarAction::Build, 15},
            {"BuildGathererShelter", "[4] Gatherer Hut (Coletor)",              ToolbarAction::Build, 3},
            {"BuildFishermansDock",  "[9] Fishing Dock (Pesca)",                ToolbarAction::Build, 8},
            {"BuildHunterLodge",     "Hunting Cabin (Carne + Couro)",           ToolbarAction::Build, 21},
        }),
        // 5: Resources
        make_sub({
            {"BuildCutterYard",    "[3] Woodcutter (Lenha)",                    ToolbarAction::Build, 2},
            {"BuildForesterLodge", "[5] Forester Lodge (Madeira)",              ToolbarAction::Build, 4},
            {"BuildHerbalist",     "Herbalist (Ervas Medicinais)",              ToolbarAction::Build, 13},
            {"BuildToolMaker",     "[8] Blacksmith (Ferramentas/Aco)",          ToolbarAction::Build, 7},
            {"BuildTailor",        "Tailor (Casacos de La/Couro)",              ToolbarAction::Build, 10},
            {"BuildTavern",        "Tavern (Cerveja Ale + Felicidade)",         ToolbarAction::Build, 22},
            {"BuildIronMine",      "Mine (Ferro/Carvao | F=Alternar)",          ToolbarAction::Build, 23},
            {"BuildQuarry",        "Quarry (Pedreira - Extrai Pedra)",          ToolbarAction::Build, 24},
        }),
        // 6: Remove & Priority (all 8 granular Banished tools!)
        make_sub({
            {"ClearResources", "[H] Colher Tudo (Arvores/Pedra/Ferro)",          ToolbarAction::HarvestTool, 0},
            {"ClearTree",      "Colher Apenas Arvores (Arrastar)",               ToolbarAction::HarvestTool, 1},
            {"ClearStone",     "Colher Apenas Pedras (Arrastar)",                ToolbarAction::HarvestTool, 2},
            {"ClearIron",      "Colher Apenas Minerio de Ferro (Arrastar)",      ToolbarAction::HarvestTool, 3},
            {"ClearRoad",      "Remover Estradas na Area (Arrastar)",            ToolbarAction::HarvestTool, 4},
            {"ClearPriority",  "Aumentar Prioridade de Obras/Coleta (Arrastar)", ToolbarAction::HarvestTool, 6},
            {"ClearCancel",    "Cancelar Marcacoes / Demolicoes (Arrastar)",     ToolbarAction::HarvestTool, 5},
            {"ClearBuildings", "Marcar Edificio p/ Demolicao (+50% materiais)",  ToolbarAction::DemolishTool, 0},
        }),
    };

    float snow_clock = 0.0f;

    auto render_frame = [&](float dt) {
        snow_clock += dt;
        const float ground_z = sim.terrain().height_at_world(st.cam_x, st.cam_y);
        const bani::math::Vec3 target{st.cam_x, st.cam_y, ground_z};
        const bani::math::Vec3 eye{
            target.x + st.cam_dist * std::cos(st.cam_pitch) * std::cos(st.cam_yaw),
            target.y + st.cam_dist * std::cos(st.cam_pitch) * std::sin(st.cam_yaw),
            target.z + st.cam_dist * std::sin(st.cam_pitch),
        };
        const bani::math::Vec3 cam_fwd = (target - eye).normalized();
        const bani::math::Vec3 cam_right = bani::math::Vec3::cross({0.0f, 0.0f, 1.0f}, cam_fwd).normalized();
        const bani::math::Vec3 cam_up = bani::math::Vec3::cross(cam_fwd, cam_right).normalized();
        const bani::math::Mat4 view = bani::math::Mat4::look_at_lh(eye, target, {0.0f, 0.0f, 1.0f});
        const bani::math::Mat4 vp = bani::math::Mat4::multiply(view, proj);

        const auto ray_dir = bani::math::Mat4::screen_ray_dir(
            static_cast<float>(st.mouse_x), static_cast<float>(st.mouse_y),
            static_cast<float>(renderer.width()), static_cast<float>(renderer.height()),
            fov, eye, target, {0.0f, 0.0f, 1.0f});
        st.hover_hit = sim.terrain().raycast(eye, ray_dir);
        if (st.build_mode && st.hover_hit.hit &&
            (st.hover_hit.tx != st.last_hover_tx || st.hover_hit.ty != st.last_hover_ty)) {
            st.last_hover_tx = st.hover_hit.tx;
            st.last_hover_ty = st.hover_hit.ty;
            if (st.audio && st.sfx_move && st.mouse_y >= 68 && st.mouse_y <= 642) {
                st.audio->play_ui(*st.sfx_move, 0.28f);
            }
        }

        const float snow_amount = sim.is_winter() ? 1.0f : std::clamp((2.0f - sim.temperature_c()) / 6.0f, 0.0f, 0.7f);
        const bani::video::Color4 sky = sim.is_winter()
            ? bani::video::Color4{0.66f, 0.72f, 0.79f, 0.78f}
            : bani::video::Color4{0.52f, 0.65f, 0.78f, 0.65f};

        renderer.begin_frame({sky.r, sky.g, sky.b, 1.0f});

        // 1. Dynamic 1024x1024 Directional Shadow Map Pass (buildings + nearby trees)
        const bani::math::Vec3 sun_dir = sim.sun_direction();
        const bani::math::Frustum frustum = bani::math::Frustum::from_view_proj(vp);
        if (st.shadows_enabled) {
        renderer.begin_shadow_pass(target, sun_dir, 72.0f);
        for (const auto& b : sim.buildings()) {
            if (b.type == bani::game::BuildingType::CropField) continue;
            const size_t idx = static_cast<size_t>(b.type);
            const auto& sp = sim.spec(b.type);
            const RenderModel* rm_ptr = b.complete ? &bldg_complete[idx] : &bldg_build[idx];
            if (b.type == bani::game::BuildingType::WoodHouse && house_variants[b.variant % 3].loaded && b.complete) {
                rm_ptr = &house_variants[b.variant % 3];
            }
            if (!rm_ptr->loaded) continue;
            const int fw = (b.rotation % 2 == 0) ? sp.footprint_w : sp.footprint_h;
            const int fh = (b.rotation % 2 == 0) ? sp.footprint_h : sp.footprint_w;
            const float wx = static_cast<float>(b.tx) + static_cast<float>(fw) * 0.5f;
            const float wy = static_cast<float>(b.ty) + static_cast<float>(fh) * 0.5f;
            const float wz = sim.terrain().height_at_world(wx, wy);
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::rotation_z(static_cast<float>(b.rotation) * 1.5707963f),
                bani::math::Mat4::translation(wx, wy, wz));
            renderer.draw_shadow_mesh(rm_ptr->mesh, world);
        }
        const float shadow_cull_r2 = 38.0f * 38.0f;
        for (const auto& n : sim.naturals()) {
            if (!n.alive) continue;
            const float wx = static_cast<float>(n.tx) + 0.5f;
            const float wy = static_cast<float>(n.ty) + 0.5f;
            const float dx = wx - st.cam_x;
            const float dy = wy - st.cam_y;
            if (dx * dx + dy * dy > shadow_cull_r2) continue;
            const RenderModel* rm = &m_oak;
            if (n.kind == bani::game::NaturalKind::AppleTree) rm = &m_apple;
            else if (n.kind == bani::game::NaturalKind::StoneRock) rm = &m_stone;
            else if (n.kind == bani::game::NaturalKind::IronOre) rm = &m_iron;
            if (!rm->loaded) continue;
            const float wz = sim.terrain().height_at_world(wx, wy);
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::multiply(bani::math::Mat4::scale(n.scale), bani::math::Mat4::rotation_z(n.yaw)),
                bani::math::Mat4::translation(wx, wy, wz));
            bani::video::D3D11Renderer::Draw3DOptions sopts;
            sopts.billboard = rm->has_billboards;
            renderer.draw_shadow_mesh(rm->mesh, world, sopts);
        }
        // Phase 9: Cast real-time shadows from citizens, wildlife, livestock, and trader boat!
        {
            std::vector<bani::asset::BoneTransform> sh_pose;
            std::vector<bani::math::Mat4> sh_skin;
            for (const auto& c : sim.citizens()) {
                const RenderModel& rm = c.is_female ? m_female : m_male;
                if (!rm.loaded) continue;
                const auto* clip = pick_citizen_clip(c);
                bool has_skin = false;
                if (rm.is_skinned && clip && clip->sample_pose(c.anim_time, sh_pose)) {
                    rm.raw_mesh.compute_skin_matrices(sh_pose, sh_skin);
                    has_skin = !sh_skin.empty();
                }
                const float cscale = (c.age < 10.0f) ? 0.62f : 1.0f;
                const auto world = bani::math::Mat4::multiply(
                    bani::math::Mat4::multiply(bani::math::Mat4::scale(cscale),
                                               bani::math::Mat4::rotation_z(c.yaw - 1.5707963f)),
                    bani::math::Mat4::translation(c.pos.x, c.pos.y, c.pos.z));
                bani::video::D3D11Renderer::Draw3DOptions sopts;
                sopts.skin_mats = has_skin ? &sh_skin : nullptr;
                renderer.draw_shadow_mesh(rm.mesh, world, sopts);
            }
            for (const auto& a : sim.livestock()) {
                const RenderModel& rm = (a.species == 0) ? m_cow : ((a.species == 1) ? m_sheep : m_chicken);
                if (!rm.loaded) continue;
                const auto world = bani::math::Mat4::multiply(
                    bani::math::Mat4::rotation_z(a.yaw - 1.5707963f),
                    bani::math::Mat4::translation(a.pos.x, a.pos.y, a.pos.z));
                renderer.draw_shadow_mesh(rm.mesh, world);
            }
            if (sim.trader_boat().active && m_boat.loaded) {
                const auto& tb = sim.trader_boat();
                const auto world = bani::math::Mat4::multiply(
                    bani::math::Mat4::rotation_z(tb.yaw),
                    bani::math::Mat4::translation(tb.x, tb.y, -0.02f));
                renderer.draw_shadow_mesh(m_boat.mesh, world);
            }
        }
        renderer.end_shadow_pass();
        }

        // 2. Main 3D Lit Pass with PCF Shadows + Sky Dome + Terrain Splatting + Frustum Culling + LOD0-2
        renderer.begin_3d_env(vp, cam_right, cam_up, sun_dir,
                              snow_clock, snow_amount, sky, 38.0f, 115.0f);
        if (m_sky.loaded) {
            const auto sky_world = bani::math::Mat4::multiply(
                bani::math::Mat4::scale(1.6f),
                bani::math::Mat4::translation(st.cam_x, st.cam_y, -2.0f));
            renderer.draw_mesh(m_sky.mesh, sky_world, m_sky.diffuse, nullptr, {sky.r + 0.35f, sky.g + 0.35f, sky.b + 0.35f, 1.0f});
        }

        if (st.request_reload_loc) {
            loc.load_all(vfs);
            st.request_reload_loc = false;
        }
        if (st.request_reload_custom_models) {
            reload_custom_mod_models();
            st.request_reload_custom_models = false;
        }
        if (st.request_rebuild_terrain) {
            sim.terrain().build_terrain_mesh(t_verts, t_idx);
            sim.terrain().build_water_mesh(w_verts, w_idx);
            renderer.create_mesh_raw(t_verts, t_idx, gpu_terrain);
            renderer.create_mesh_raw(w_verts, w_idx, gpu_water);
            last_splat_rev = UINT32_MAX;
            st.request_rebuild_terrain = false;
        }
        sync_terrain_splat();
        bani::video::D3D11Renderer::TerrainTextures t_tex;
        t_tex.grass = &tex_grass;
        t_tex.dirt  = &tex_dirt;
        t_tex.snow  = &tex_snow;
        t_tex.rock  = &tex_rock;
        t_tex.road  = &tex_road;
        t_tex.splat = &tex_splat;
        renderer.draw_terrain(gpu_terrain, t_tex);

        // 2b. Tiled Terrain Decals (CropField, Orchard, Pasture, StorageYard, BuildingFootprint1/7, Select/Clear Area)
        std::vector<bani::video::D3D11Renderer::WorldVertex> dec_crop_v, dec_orch_v, dec_past_v, dec_yard_v, dec_fp1_v, dec_fp7_v, dec_sel_v, dec_clr_v, dec_sroad_v;
        for (const auto& b : sim.buildings()) {
            if (b.type == bani::game::BuildingType::StoneRoad) {
                append_terrain_decal_grid(dec_sroad_v, sim.terrain(), b.tx, b.ty, 1, 1, 0.035f, 1.0f, {0.95f, 0.94f, 0.92f, 0.92f});
                continue;
            }
            if (b.type == bani::game::BuildingType::DirtRoad ||
                b.type == bani::game::BuildingType::WoodBridge) continue;
            const int fw = sim.building_width(b);
            const int fh = sim.building_height(b);
            if (b.type == bani::game::BuildingType::CropField) {
                append_terrain_decal_grid(dec_crop_v, sim.terrain(), b.tx, b.ty, fw, fh, 0.05f, 0.5f, {0.95f, 0.92f, 0.85f, 0.85f});
            } else if (b.type == bani::game::BuildingType::Orchard) {
                append_terrain_decal_grid(dec_orch_v, sim.terrain(), b.tx, b.ty, fw, fh, 0.05f, 0.5f, {0.92f, 0.96f, 0.86f, 0.82f});
            } else if (b.type == bani::game::BuildingType::Pasture) {
                append_terrain_decal_grid(dec_past_v, sim.terrain(), b.tx, b.ty, fw, fh, 0.05f, 0.5f, {0.92f, 0.95f, 0.88f, 0.78f});
            } else if (b.type == bani::game::BuildingType::StorageYard) {
                append_terrain_decal_grid(dec_yard_v, sim.terrain(), b.tx, b.ty, fw, fh, 0.05f, 0.5f, {0.94f, 0.90f, 0.84f, 0.88f});
            } else if (b.type == bani::game::BuildingType::StoneHouse ||
                       b.type == bani::game::BuildingType::TownHall ||
                       b.type == bani::game::BuildingType::Market ||
                       b.type == bani::game::BuildingType::Quarry ||
                       b.type == bani::game::BuildingType::Cemetery) {
                append_terrain_decal_grid(dec_fp7_v, sim.terrain(), b.tx, b.ty, fw, fh, 0.04f, 0.5f, {0.95f, 0.95f, 0.95f, 0.76f});
            } else {
                append_terrain_decal_grid(dec_fp1_v, sim.terrain(), b.tx, b.ty, fw, fh, 0.04f, 0.5f, {0.95f, 0.92f, 0.86f, 0.72f});
            }
        }
        if (st.build_mode && st.hover_hit.hit) {
            const auto& sp = sim.spec(st.selected_build);
            const int fw = std::max(1, (st.build_rot % 2 == 0) ? sp.footprint_w : sp.footprint_h);
            const int fh = std::max(1, (st.build_rot % 2 == 0) ? sp.footprint_h : sp.footprint_w);
            const int bx = st.hover_hit.tx - fw / 2;
            const int by = st.hover_hit.ty - fh / 2;
            const bool allow_water = (st.selected_build == bani::game::BuildingType::FishermansDock ||
                                      st.selected_build == bani::game::BuildingType::TradingPost ||
                                      st.selected_build == bani::game::BuildingType::WoodBridge);
            const bool allow_steep = (st.selected_build == bani::game::BuildingType::IronMine ||
                                      st.selected_build == bani::game::BuildingType::Tunnel);
            const bool all_valid = (st.selected_build == bani::game::BuildingType::DirtRoad ||
                                    st.selected_build == bani::game::BuildingType::StoneRoad ||
                                    st.selected_build == bani::game::BuildingType::WoodBridge)
                ? true : sim.can_place_building(st.selected_build, bx, by, st.build_rot);
            // Authentic Banished per-tile preview: Green=free, Amber=clearable trees/rocks, Red=blocked!
            for (int dy = 0; dy < fh; ++dy) {
                for (int dx = 0; dx < fw; ++dx) {
                    const int tx = bx + dx;
                    const int ty = by + dy;
                    const auto ts = sim.terrain().tile(tx, ty);
                    bani::video::Color4 tcol{0.38f, 0.96f, 0.44f, 0.65f};
                    if (!sim.terrain().in_bounds(tx, ty)) {
                        tcol = {1.0f, 0.28f, 0.24f, 0.76f};
                    } else if (ts == bani::game::TileState::Tree || ts == bani::game::TileState::Stone || ts == bani::game::TileState::Iron) {
                        tcol = all_valid ? bani::video::Color4{0.98f, 0.80f, 0.22f, 0.72f}
                                         : bani::video::Color4{1.0f, 0.42f, 0.20f, 0.72f};
                    } else if (ts == bani::game::TileState::Water) {
                        tcol = (allow_water && all_valid) ? bani::video::Color4{0.35f, 0.88f, 0.98f, 0.70f}
                                                          : bani::video::Color4{1.0f, 0.28f, 0.24f, 0.76f};
                    } else if (ts == bani::game::TileState::Steep) {
                        tcol = (allow_steep && all_valid) ? bani::video::Color4{0.40f, 0.94f, 0.48f, 0.68f}
                                                          : bani::video::Color4{1.0f, 0.28f, 0.24f, 0.76f};
                    } else if (ts != bani::game::TileState::Free) {
                        tcol = {1.0f, 0.28f, 0.24f, 0.76f};
                    } else if (!all_valid) {
                        tcol = {1.0f, 0.34f, 0.28f, 0.70f};
                    }
                    append_terrain_decal_grid(dec_sel_v, sim.terrain(), tx, ty, 1, 1, 0.08f, 1.0f, tcol);
                }
            }
        }
        if (st.lmb_area_drag && st.hover_hit.hit) {
            const int x0 = std::min(st.drag_start_tx, st.hover_hit.tx);
            const int y0 = std::min(st.drag_start_ty, st.hover_hit.ty);
            const int dw = std::abs(st.hover_hit.tx - st.drag_start_tx) + 1;
            const int dh = std::abs(st.hover_hit.ty - st.drag_start_ty) + 1;
            if (st.harvest_mode) {
                append_terrain_decal_grid(dec_clr_v, sim.terrain(), x0, y0, dw, dh, 0.09f, 1.0f, {1.0f, 0.85f, 0.25f, 0.68f});
            } else if (st.build_mode && bani::game::VillageSimulation::is_resizable(st.selected_build)) {
                const bool ok = sim.can_place_rect_building(st.selected_build, x0, y0, dw, dh);
                append_terrain_decal_grid(dec_sel_v, sim.terrain(), x0, y0, dw, dh, 0.09f, 1.0f,
                                          ok ? bani::video::Color4{0.35f, 0.98f, 0.45f, 0.72f}
                                             : bani::video::Color4{1.0f, 0.30f, 0.25f, 0.74f});
            } else {
                append_terrain_decal_grid(dec_sel_v, sim.terrain(), x0, y0, dw, dh, 0.09f, 1.0f, {0.45f, 0.95f, 0.55f, 0.68f});
            }
        }
        if (!dec_fp1_v.empty())   renderer.draw_world_tris(dec_fp1_v,   &tex_dec_fp1);
        if (!dec_fp7_v.empty())   renderer.draw_world_tris(dec_fp7_v,   &tex_dec_fp7);
        if (!dec_sroad_v.empty()) renderer.draw_world_tris(dec_sroad_v, &tex_stone_road);
        if (!dec_crop_v.empty()) renderer.draw_world_tris(dec_crop_v, &tex_dec_crop);
        if (!dec_orch_v.empty()) renderer.draw_world_tris(dec_orch_v, &tex_dec_orch);
        if (!dec_past_v.empty()) renderer.draw_world_tris(dec_past_v, &tex_dec_past);
        if (!dec_yard_v.empty()) renderer.draw_world_tris(dec_yard_v, &tex_dec_yard);
        if (!dec_sel_v.empty())  renderer.draw_world_tris(dec_sel_v,  &tex_dec_sel);
        if (!dec_clr_v.empty())  renderer.draw_world_tris(dec_clr_v,  &tex_dec_clr);

        const float cull_r2 = 64.0f * 64.0f;
        for (const auto& n : sim.naturals()) {
            if (!n.alive) continue;
            const float wx = static_cast<float>(n.tx) + 0.5f;
            const float wy = static_cast<float>(n.ty) + 0.5f;
            const float dx = wx - st.cam_x;
            const float dy = wy - st.cam_y;
            const float d2 = dx * dx + dy * dy;
            if (d2 > cull_r2) continue;
            const float wz = sim.terrain().height_at_world(wx, wy);
            if (!frustum.intersects_sphere({wx, wy, wz + 1.5f}, 2.8f)) continue;

            const RenderModel* rm = &m_oak;
            if (n.kind == bani::game::NaturalKind::AppleTree) rm = &m_apple;
            else if (n.kind == bani::game::NaturalKind::BirchTree) rm = &birch_models[n.variant % 4];
            else if (n.kind == bani::game::NaturalKind::PineTree) rm = &pine_models[n.variant % 4];
            else if (n.kind == bani::game::NaturalKind::StoneRock) rm = &m_stone;
            else if (n.kind == bani::game::NaturalKind::IronOre) rm = &m_iron;
            else if (static_cast<int>(n.kind) >= static_cast<int>(bani::game::NaturalKind::Blueberry)) {
                const size_t gi = static_cast<size_t>(static_cast<int>(n.kind) - static_cast<int>(bani::game::NaturalKind::Blueberry));
                if (gi < 5) rm = &gather_models[gi];
            }
            if (!rm->loaded) continue;

            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::multiply(bani::math::Mat4::scale(n.scale), bani::math::Mat4::rotation_z(n.yaw)),
                bani::math::Mat4::translation(wx, wy, wz));
            bani::video::D3D11Renderer::Draw3DOptions opts;
            opts.ao_tex = rm->ao.valid() ? &rm->ao : nullptr;
            opts.billboard = rm->has_billboards;
            opts.roof_snow = rm->has_roof_snow;
            const bool is_deciduous = (n.kind == bani::game::NaturalKind::OakTree ||
                                       n.kind == bani::game::NaturalKind::AppleTree ||
                                       n.kind == bani::game::NaturalKind::BirchTree);
            if (n.marked_for_harvest) {
                opts.tint = {1.25f, 0.95f, 0.55f, 1.0f};
            } else if (is_deciduous && sim.is_autumn()) {
                opts.tint = {1.22f, 0.84f, 0.42f, 1.0f}; // Golden Banished Autumn foliage (Pines stay evergreen!)
            } else {
                opts.tint = {1.0f, 1.0f, 1.0f, 1.0f};
            }
            renderer.draw_mesh_ex(rm->select_lod(d2), world, rm->diffuse, opts);
        }

        auto draw_fence_perimeter = [&](int tx, int ty, int fw, int fh,
                                        const RenderModel& f_str, const RenderModel& f_cor, const RenderModel& f_gate) {
            if (!f_str.loaded) return;
            auto draw_f = [&](const RenderModel& rm, float fx, float fy, float yaw) {
                if (!rm.loaded) return;
                const float fz = sim.terrain().height_at_world(fx, fy);
                const auto world = bani::math::Mat4::multiply(bani::math::Mat4::rotation_z(yaw), bani::math::Mat4::translation(fx, fy, fz));
                bani::video::D3D11Renderer::Draw3DOptions fo;
                fo.ao_tex = rm.ao.valid() ? &rm.ao : nullptr;
                fo.roof_snow = rm.has_roof_snow;
                renderer.draw_mesh_ex(rm.mesh, world, rm.diffuse, fo);
            };
            const int mid_x = tx + fw / 2;
            for (int x = tx; x < tx + fw; ++x) {
                const bool is_gate = (x == mid_x && f_gate.loaded);
                draw_f(is_gate ? f_gate : f_str, static_cast<float>(x) + 0.5f, static_cast<float>(ty) + 0.12f, 0.0f);
                draw_f(f_str, static_cast<float>(x) + 0.5f, static_cast<float>(ty + fh) - 0.12f, 3.14159f);
            }
            for (int y = ty; y < ty + fh; ++y) {
                draw_f(f_str, static_cast<float>(tx) + 0.12f, static_cast<float>(y) + 0.5f, 1.5707963f);
                draw_f(f_str, static_cast<float>(tx + fw) - 0.12f, static_cast<float>(y) + 0.5f, -1.5707963f);
            }
            if (f_cor.loaded) {
                draw_f(f_cor, static_cast<float>(tx) + 0.12f, static_cast<float>(ty) + 0.12f, 0.0f);
                draw_f(f_cor, static_cast<float>(tx + fw) - 0.12f, static_cast<float>(ty) + 0.12f, 1.5707963f);
                draw_f(f_cor, static_cast<float>(tx + fw) - 0.12f, static_cast<float>(ty + fh) - 0.12f, 3.14159f);
                draw_f(f_cor, static_cast<float>(tx) + 0.12f, static_cast<float>(ty + fh) - 0.12f, -1.5707963f);
            }
        };

        for (const auto& b : sim.buildings()) {
            const size_t idx = static_cast<size_t>(b.type);
            const auto& sp = sim.spec(b.type);
            const int bfw = sim.building_width(b);
            const int bfh = sim.building_height(b);

            // Render all 8 real 3D Crops inside completed CropFields (supports drag-resized W x H)!
            if (b.type == bani::game::BuildingType::CropField) {
                if (!b.complete) continue;
                const RenderModel& crop_rm = crop_models[b.variant % 8];
                if (!crop_rm.loaded) continue;
                const float g_scale = 0.25f + 0.75f * b.crop_growth;
                for (int cy = 0; cy < bfh; ++cy) {
                    for (int cx = 0; cx < bfw; ++cx) {
                        const float wx = static_cast<float>(b.tx + cx) + 0.5f;
                        const float wy = static_cast<float>(b.ty + cy) + 0.5f;
                        const float wz = sim.terrain().height_at_world(wx, wy);
                        const auto world = bani::math::Mat4::multiply(
                            bani::math::Mat4::scale(g_scale),
                            bani::math::Mat4::translation(wx, wy, wz));
                        bani::video::D3D11Renderer::Draw3DOptions opts;
                        opts.ao_tex = crop_rm.ao.valid() ? &crop_rm.ao : nullptr;
                        renderer.draw_mesh_ex(crop_rm.mesh, world, crop_rm.diffuse, opts);
                    }
                }
                continue;
            }

            // Render all 8 real 3D Fruit Trees inside completed Orchards (supports drag-resized W x H)!
            if (b.type == bani::game::BuildingType::Orchard) {
                if (!b.complete) continue;
                const RenderModel& orm = orchard_models[b.variant % 8].loaded ? orchard_models[b.variant % 8] : m_apple;
                if (!orm.loaded) continue;
                const float o_scale = 0.45f + 0.55f * b.crop_growth;
                for (int cy = 1; cy < bfh; cy += 2) {
                    for (int cx = 1; cx < bfw; cx += 2) {
                        const float wx = static_cast<float>(b.tx + cx) + 0.5f;
                        const float wy = static_cast<float>(b.ty + cy) + 0.5f;
                        const float wz = sim.terrain().height_at_world(wx, wy);
                        const auto world = bani::math::Mat4::multiply(
                            bani::math::Mat4::scale(o_scale),
                            bani::math::Mat4::translation(wx, wy, wz));
                        bani::video::D3D11Renderer::Draw3DOptions opts;
                        opts.ao_tex = orm.ao.valid() ? &orm.ao : nullptr;
                        opts.billboard = orm.has_billboards;
                        if (sim.is_autumn()) opts.tint = {1.20f, 0.85f, 0.45f, 1.0f};
                        renderer.draw_mesh_ex(orm.mesh, world, orm.diffuse, opts);
                    }
                }
                continue;
            }

            // Render real 3D Resource Piles inside completed StorageYard (Stockpile)!
            if (b.type == bani::game::BuildingType::StorageYard) {
                if (!b.complete) continue;
                const RenderModel* piles[4] = {&m_pile_stone, &m_pile_iron, &m_pile_coal, &m_pile_firewood};
                const int amounts[4] = {sim.resources().stone, sim.resources().iron, sim.resources().coal, sim.resources().firewood};
                for (int p = 0; p < 4; ++p) {
                    if (amounts[p] <= 0 || !piles[p]->loaded) continue;
                    const float wx = static_cast<float>(b.tx) + std::min(static_cast<float>(bfw) - 0.5f, 0.8f + static_cast<float>(p % 2) * 2.0f);
                    const float wy = static_cast<float>(b.ty) + std::min(static_cast<float>(bfh) - 0.5f, 0.8f + static_cast<float>(p / 2) * 2.0f);
                    const float wz = sim.terrain().height_at_world(wx, wy);
                    const auto world = bani::math::Mat4::translation(wx, wy, wz);
                    renderer.draw_mesh(piles[p]->mesh, world, piles[p]->diffuse, piles[p]->ao.valid() ? &piles[p]->ao : nullptr);
                }
                continue;
            }

            // Render 3D Wood Fence Perimeter + AnimalShelter on completed Pasture!
            if (b.type == bani::game::BuildingType::Pasture) {
                if (b.complete) {
                    draw_fence_perimeter(b.tx, b.ty, bfw, bfh, m_wood_fence_str, m_wood_fence_cor, m_wood_fence_gate);
                    if (m_animal_shelter.loaded) {
                        const float wx = static_cast<float>(b.tx) + 1.5f;
                        const float wy = static_cast<float>(b.ty) + 1.5f;
                        const float wz = sim.terrain().height_at_world(wx, wy);
                        const auto world = bani::math::Mat4::translation(wx, wy, wz);
                        bani::video::D3D11Renderer::Draw3DOptions opts;
                        opts.ao_tex = m_animal_shelter.ao.valid() ? &m_animal_shelter.ao : nullptr;
                        opts.roof_snow = m_animal_shelter.has_roof_snow;
                        renderer.draw_mesh_ex(m_animal_shelter.mesh, world, m_animal_shelter.diffuse, opts);
                    }
                }
                continue;
            }

            // Render 3D Stone Fence Perimeter + Gate + Individual Tombstones on completed Cemetery!
            if (b.type == bani::game::BuildingType::Cemetery && b.complete) {
                draw_fence_perimeter(b.tx, b.ty, bfw, bfh, m_stone_fence_str, m_stone_fence_cor, m_stone_fence_gate);
                const int cols = std::max(1, bfw - 2);
                const int rows = std::max(1, bfh - 2);
                const int max_graves = std::min(b.graves_used, cols * rows);
                for (int g = 0; g < max_graves; ++g) {
                    const RenderModel& tm = tombstone_models[static_cast<size_t>(g) % 4];
                    if (!tm.loaded) continue;
                    const float gx = static_cast<float>(b.tx + 1 + (g % cols)) + 0.5f;
                    const float gy = static_cast<float>(b.ty + 1 + (g / cols)) + 0.5f;
                    const float gz = sim.terrain().height_at_world(gx, gy);
                    renderer.draw_mesh(tm.mesh, bani::math::Mat4::translation(gx, gy, gz), tm.diffuse, tm.ao.valid() ? &tm.ao : nullptr);
                }
                continue;
            }

            // Multi-stage construction: Build01 (<50%) -> Build02 (50..99%) -> Complete (100%)
            const bool stage2 = !b.complete && (b.build_progress >= sp.work_required * 0.5f);
            const RenderModel* rm_ptr = b.complete ? &bldg_complete[idx]
                                                   : (stage2 && bldg_build2[idx].loaded ? &bldg_build2[idx] : &bldg_build[idx]);
            if (b.type == bani::game::BuildingType::WoodHouse) {
                const size_t vi = static_cast<size_t>(b.variant % 3);
                const auto& cand = b.complete ? house_variants[vi]
                                              : (stage2 && house_build2_variants[vi].loaded ? house_build2_variants[vi] : house_build_variants[vi]);
                if (cand.loaded) rm_ptr = &cand;
            } else if (b.type == bani::game::BuildingType::StoneHouse && b.complete) {
                const size_t vi = static_cast<size_t>(b.variant % 3);
                if (stone_house_variants[vi].loaded) rm_ptr = &stone_house_variants[vi];
            } else if (b.type == bani::game::BuildingType::CustomMod && b.custom_template_idx < custom_mod_models.size()) {
                if (custom_mod_models[b.custom_template_idx].loaded) rm_ptr = &custom_mod_models[b.custom_template_idx];
            }
            const RenderModel& rm = *rm_ptr;
            if (!rm.loaded) continue;

            const int fw = (b.rotation % 2 == 0) ? sp.footprint_w : sp.footprint_h;
            const int fh = (b.rotation % 2 == 0) ? sp.footprint_h : sp.footprint_w;
            const float wx = static_cast<float>(b.tx) + static_cast<float>(fw) * 0.5f;
            const float wy = static_cast<float>(b.ty) + static_cast<float>(fh) * 0.5f;
            float wz = sim.terrain().height_at_world(wx, wy);
            if (b.type == bani::game::BuildingType::WoodBridge) wz = std::max(0.08f, wz);
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::rotation_z(static_cast<float>(b.rotation) * 1.5707963f),
                bani::math::Mat4::translation(wx, wy, wz));
            bani::video::D3D11Renderer::Draw3DOptions opts;
            opts.ao_tex = rm.ao.valid() ? &rm.ao : nullptr;
            opts.roof_snow = rm.has_roof_snow;
            if (b.on_fire || b.fire_damage > 1.0f) {
                const float ch = std::clamp(1.0f - (b.fire_damage / 130.0f), 0.35f, 0.92f);
                opts.tint = {ch, ch * 0.85f, ch * 0.78f, 1.0f}; // Damage charring!
            } else if (b.id == st.inspected_building_id) {
                opts.tint = {1.22f, 1.18f, 0.88f, 1.0f};
            }
            const float bd2 = (wx - st.cam_x) * (wx - st.cam_x) + (wy - st.cam_y) * (wy - st.cam_y);
            renderer.draw_mesh_ex(rm.select_lod(bd2), world, rm.diffuse, opts);
        }

        std::vector<bani::asset::BoneTransform> sampled_pose;
        std::vector<bani::math::Mat4> skin_mats, bone_worlds;
        // Authentic muted medieval villager clothing tints (OpaqueCharacterMaterial parity)
        static const bani::video::Color4 CLOTH_TINTS[8] = {
            {1.00f, 0.96f, 0.90f, 1.0f}, // natural linen
            {0.88f, 0.95f, 0.85f, 1.0f}, // forest green
            {0.86f, 0.90f, 1.00f, 1.0f}, // muted slate blue
            {1.02f, 0.90f, 0.84f, 1.0f}, // russet brown
            {1.02f, 0.96f, 0.82f, 1.0f}, // warm ochre
            {0.96f, 0.86f, 0.88f, 1.0f}, // muted burgundy
            {0.90f, 0.92f, 0.88f, 1.0f}, // sage wool
            {0.98f, 0.92f, 0.86f, 1.0f}, // tan homespun
        };
        for (const auto& c : sim.citizens()) {
            const RenderModel& rm = c.is_female ? m_female : m_male;
            if (!rm.loaded) continue;
            const bani::asset::AnimationClip* clip = pick_citizen_clip(c);
            bool has_skin = false;
            if (rm.is_skinned && clip && clip->sample_pose(c.anim_time, sampled_pose)) {
                rm.raw_mesh.compute_skin_matrices(sampled_pose, skin_mats);
                rm.raw_mesh.compute_bone_worlds(sampled_pose, bone_worlds);
                has_skin = !skin_mats.empty();
            }
            const float cscale = (c.age < 10.0f) ? 0.62f : 1.0f; // Children scale!
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::multiply(bani::math::Mat4::scale(cscale),
                                           bani::math::Mat4::rotation_z(c.yaw - 1.5707963f)),
                bani::math::Mat4::translation(c.pos.x, c.pos.y, c.pos.z));
            bani::video::D3D11Renderer::Draw3DOptions opts;
            opts.ao_tex = rm.ao.valid() ? &rm.ao : nullptr;
            opts.skin_mats = has_skin ? &skin_mats : nullptr;
            opts.tint = CLOTH_TINTS[c.id % 8u];
            if (c.id == st.inspected_citizen_id) opts.tint = {1.28f, 1.22f, 0.85f, 1.0f};
            const bani::video::GpuTexture& cdiff =
                (c.is_nomad && (c.is_female ? tex_nomad_f.valid() : tex_nomad_m.valid()))
                    ? (c.is_female ? tex_nomad_f : tex_nomad_m)
                    : rm.diffuse;
            renderer.draw_mesh_ex(rm.mesh, world, cdiff, opts);

            // Attach 3D Hand Tool OR Wheelbarrow (Barrow) directly to citizen hand bone!
            if (c.age >= 10.0f) {
                if (c.carrying_barrow && (m_barrow_full.loaded || m_barrow_empty.loaded)) {
                    const RenderModel& bm = m_barrow_full.loaded ? m_barrow_full : m_barrow_empty;
                    const auto b_world = bani::math::Mat4::multiply(
                        bani::math::Mat4::translation(0.0f, 0.72f, 0.02f), world);
                    renderer.draw_mesh(bm.mesh, b_world, bm.diffuse, bm.ao.valid() ? &bm.ao : nullptr);
                } else if (c.task == bani::game::CitizenTask::Building || c.task == bani::game::CitizenTask::Harvesting ||
                           c.task == bani::game::CitizenTask::Working) {
                    size_t ti = 0; // Axe
                    if (c.task == bani::game::CitizenTask::Building) ti = 1; // Hammer
                    else if (c.job == bani::game::CitizenJob::Miner || c.job == bani::game::CitizenJob::Stonecutter) ti = 2; // PickAxe
                    else if (c.job == bani::game::CitizenJob::Forester) ti = 3; // HandSaw
                    else if (c.job == bani::game::CitizenJob::Farmer) ti = 4; // Hoe
                    else if (c.job == bani::game::CitizenJob::Fisherman) ti = 6; // Fishing
                    const RenderModel& tm = tool_models[ti];
                    if (tm.loaded) {
                        const int32_t hb = c.is_female ? hand_bone_f : hand_bone_m;
                        const bani::math::Mat4 hand_local = (has_skin && hb >= 0 && static_cast<size_t>(hb) < bone_worlds.size())
                            ? bone_worlds[static_cast<size_t>(hb)]
                            : bani::math::Mat4::translation(0.24f, 0.30f, 0.92f);
                        const auto t_world = bani::math::Mat4::multiply(hand_local, world);
                        renderer.draw_mesh(tm.mesh, t_world, tm.diffuse, tm.ao.valid() ? &tm.ao : nullptr);
                    }
                }
            }
        }

        for (const auto& w : sim.wildlife()) {
            const RenderModel& rm = w.is_deer ? m_deer : m_chicken;
            if (!rm.loaded) continue;
            bool has_skin = false;
            const auto* wclip = w.is_deer ? deer_walk_clip : chicken_walk_clip;
            if (rm.is_skinned && wclip &&
                wclip->sample_pose(snow_clock * 0.8f + static_cast<float>(w.id), sampled_pose)) {
                rm.raw_mesh.compute_skin_matrices(sampled_pose, skin_mats);
                has_skin = !skin_mats.empty();
            }
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::rotation_z(w.yaw - 1.5707963f),
                bani::math::Mat4::translation(w.pos.x, w.pos.y, w.pos.z));
            bani::video::D3D11Renderer::Draw3DOptions opts;
            opts.ao_tex = rm.ao.valid() ? &rm.ao : nullptr;
            opts.skin_mats = has_skin ? &skin_mats : nullptr;
            renderer.draw_mesh_ex(rm.mesh, world, rm.diffuse, opts);
        }

        // Render animated Pasture Livestock (Cows, Sheep, Chickens with GPU skinning!)
        for (const auto& a : sim.livestock()) {
            const RenderModel& rm = (a.species == 0) ? m_cow : ((a.species == 1) ? m_sheep : m_chicken);
            if (!rm.loaded) continue;
            bool has_skin = false;
            const auto* aclip = (a.species == 0) ? cow_walk_clip : ((a.species == 1) ? sheep_walk_clip : chicken_walk_clip);
            if (rm.is_skinned && aclip && aclip->sample_pose(a.anim_time * 0.85f, sampled_pose)) {
                rm.raw_mesh.compute_skin_matrices(sampled_pose, skin_mats);
                has_skin = !skin_mats.empty();
            }
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::rotation_z(a.yaw - 1.5707963f),
                bani::math::Mat4::translation(a.pos.x, a.pos.y, a.pos.z));
            bani::video::D3D11Renderer::Draw3DOptions opts;
            opts.ao_tex = rm.ao.valid() ? &rm.ao : nullptr;
            opts.skin_mats = has_skin ? &skin_mats : nullptr;
            renderer.draw_mesh_ex(rm.mesh, world, rm.diffuse, opts);
        }

        // Render 3D Trader Boat sailing on the river!
        if (sim.trader_boat().active && m_boat.loaded) {
            const auto& tb = sim.trader_boat();
            const float bob = std::sin(snow_clock * 2.4f) * 0.06f;
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::rotation_z(tb.yaw),
                bani::math::Mat4::translation(tb.x, tb.y, -0.02f + bob));
            bani::video::D3D11Renderer::Draw3DOptions opts;
            opts.ao_tex = m_boat.ao.valid() ? &m_boat.ao : nullptr;
            renderer.draw_mesh_ex(m_boat.mesh, world, m_boat.diffuse, opts);
        }

        if (st.build_mode && st.hover_hit.hit && st.selected_build != bani::game::BuildingType::DirtRoad) {
            const size_t idx = static_cast<size_t>(st.selected_build);
            const auto& sp = sim.spec(st.selected_build);
            const RenderModel* rm_ptr = &bldg_complete[idx];
            if (st.selected_build == bani::game::BuildingType::WoodHouse && house_variants[st.build_variant % 3].loaded) {
                rm_ptr = &house_variants[st.build_variant % 3];
            }
            const RenderModel& rm = *rm_ptr;
            if (rm.loaded) {
                const int fw = (st.build_rot % 2 == 0) ? sp.footprint_w : sp.footprint_h;
                const int fh = (st.build_rot % 2 == 0) ? sp.footprint_h : sp.footprint_w;
                const int bx = st.hover_hit.tx - fw / 2;
                const int by = st.hover_hit.ty - fh / 2;
                const bool valid = sim.can_place_building(st.selected_build, bx, by, st.build_rot);
                const float wx = static_cast<float>(bx) + static_cast<float>(fw) * 0.5f;
                const float wy = static_cast<float>(by) + static_cast<float>(fh) * 0.5f;
                const float wz = sim.terrain().height_at_world(wx, wy) + 0.05f;
                const auto world = bani::math::Mat4::multiply(
                    bani::math::Mat4::rotation_z(static_cast<float>(st.build_rot) * 1.5707963f),
                    bani::math::Mat4::translation(wx, wy, wz));
                const bani::video::Color4 tint = valid
                    ? bani::video::Color4{0.45f, 1.35f, 0.55f, 1.0f}
                    : bani::video::Color4{1.45f, 0.35f, 0.35f, 1.0f};
                renderer.draw_mesh(rm.mesh, world, rm.diffuse, nullptr, tint);
            }
        }

        // Draw translucent animated river water after opaque geometry for proper shoreline blending
        renderer.draw_water(gpu_water, tex_water);

        // Emit rising 3D billboard chimney smoke + building fires + 3D Tornado funnel!
        std::vector<bani::video::D3D11Renderer::Particle3D> smoke_particles;
        std::vector<bani::video::D3D11Renderer::Particle3D> fire_particles;
        const float smoke_alpha = sim.is_winter() ? 0.58f : 0.36f;
        for (const auto& b : sim.buildings()) {
            if (!b.complete) continue;
            const auto& sp = sim.spec(b.type);
            const int fw = (b.rotation % 2 == 0) ? sp.footprint_w : sp.footprint_h;
            const int fh = (b.rotation % 2 == 0) ? sp.footprint_h : sp.footprint_w;
            const float bx = static_cast<float>(b.tx) + static_cast<float>(fw) * 0.5f;
            const float by = static_cast<float>(b.ty) + static_cast<float>(fh) * 0.5f;
            const float bz = sim.terrain().height_at_world(bx, by);

            if (b.on_fire) {
                for (int k = 0; k < 10; ++k) {
                    const float ph = std::fmod(snow_clock * 1.4f + static_cast<float>(k) * 0.1f, 1.0f);
                    const float ox = std::cos(static_cast<float>(k) * 1.7f + snow_clock * 3.0f) * 1.1f;
                    const float oy = std::sin(static_cast<float>(k) * 2.1f + snow_clock * 2.5f) * 1.1f;
                    fire_particles.push_back({
                        {bx + ox, by + oy, bz + 1.2f + ph * 3.5f},
                        1.4f + (1.0f - ph) * 1.2f,
                        {1.0f, 0.35f + (1.0f - ph) * 0.45f, 0.08f, (1.0f - ph) * 0.90f},
                        ph * 3.0f
                    });
                    smoke_particles.push_back({
                        {bx + ox * 0.7f, by + oy * 0.7f, bz + 3.0f + ph * 6.0f},
                        1.4f + ph * 2.2f,
                        {0.18f, 0.16f, 0.16f, (1.0f - ph) * 0.75f},
                        ph * 2.0f
                    });
                }
            }

            if (b.type != bani::game::BuildingType::WoodHouse &&
                b.type != bani::game::BuildingType::Blacksmith &&
                b.type != bani::game::BuildingType::Tailor) continue;
            for (int k = 0; k < 4; ++k) {
                const float phase = std::fmod(snow_clock * 0.32f + static_cast<float>(k) * 0.25f + static_cast<float>(b.id) * 0.17f, 1.0f);
                const float px = bx + std::sin(phase * 4.5f + static_cast<float>(b.id)) * 0.35f + phase * 0.75f;
                const float py = by + phase * 0.40f;
                const float pz = bz + 3.2f + phase * 3.8f;
                const float sz = 0.45f + phase * 1.15f;
                const float al = smoke_alpha * (1.0f - phase) * std::min(1.0f, phase * 4.5f);
                smoke_particles.push_back({{px, py, pz}, sz, {0.86f, 0.87f, 0.90f, al}, phase * 2.2f});
            }
        }
        if (sim.tornado().active) {
            const auto& tn = sim.tornado();
            const float gz = sim.terrain().height_at_world(tn.x, tn.y);
            for (int layer = 0; layer < 36; ++layer) {
                const float t = static_cast<float>(layer) / 35.0f;
                const float ang = tn.spin + t * 18.0f;
                const float rad = 0.4f + t * t * 3.8f;
                const float px = tn.x + std::cos(ang) * rad;
                const float py = tn.y + std::sin(ang) * rad;
                const float pz = gz + 0.5f + t * 15.5f;
                smoke_particles.push_back({{px, py, pz}, 1.4f + t * 3.6f, {0.36f, 0.38f, 0.42f, 0.62f * (1.0f - t * 0.35f)}, ang});
            }
        }
        renderer.draw_particles_3d(smoke_particles, tex_smoke, false);
        renderer.draw_particles_3d(fire_particles, tex_smoke, true);

        // Phase 7: Industrial IronSmoke (Blacksmith/IronMine/Tavern) + 3D World-Space Falling Rain & Snow!
        std::vector<bani::video::D3D11Renderer::Particle3D> iron_smoke_p;
        for (const auto& b : sim.buildings()) {
            if (!b.complete || b.work_paused) continue;
            if (b.type != bani::game::BuildingType::Blacksmith &&
                b.type != bani::game::BuildingType::IronMine &&
                b.type != bani::game::BuildingType::Tavern) continue;
            const float bx = static_cast<float>(b.tx) + static_cast<float>(sim.building_width(b)) * 0.5f;
            const float by = static_cast<float>(b.ty) + static_cast<float>(sim.building_height(b)) * 0.5f;
            const float bz = sim.terrain().height_at_world(bx, by);
            for (int k = 0; k < 4; ++k) {
                const float ph = std::fmod(snow_clock * 0.35f + static_cast<float>(k) * 0.25f, 1.0f);
                iron_smoke_p.push_back({{bx + ph * 0.8f, by + ph * 0.4f, bz + 3.4f + ph * 4.5f},
                                        0.65f + ph * 1.4f, {0.26f, 0.25f, 0.25f, (1.0f - ph) * 0.65f}, ph * 2.5f});
            }
        }
        if (!iron_smoke_p.empty()) renderer.draw_particles_3d(iron_smoke_p, tex_iron_smoke, false);

        if (sim.is_winter() || sim.is_raining()) {
            std::vector<bani::video::D3D11Renderer::Particle3D> weather_p;
            const bool snowing = sim.is_winter();
            const int cnt = snowing ? static_cast<int>(80.0f + 120.0f * sim.climate_snow_severity())
                                    : static_cast<int>(120.0f * sim.rain_intensity());
            for (int i = 0; i < cnt; ++i) {
                const float ox = std::fmod(static_cast<float>(i * 73) + snow_clock * (snowing ? 1.2f : 0.4f), 36.0f) - 18.0f;
                const float oy = std::fmod(static_cast<float>(i * 41) + snow_clock * (snowing ? 0.7f : 0.2f), 36.0f) - 18.0f;
                const float oz = 16.0f - std::fmod(static_cast<float>(i * 29) + snow_clock * (snowing ? 3.2f : 18.0f), 16.0f);
                weather_p.push_back({{st.cam_x + ox, st.cam_y + oy, ground_z + oz},
                                     snowing ? 0.26f : 0.32f,
                                     snowing ? bani::video::Color4{0.96f, 0.98f, 1.0f, 0.80f}
                                             : bani::video::Color4{0.72f, 0.84f, 0.98f, 0.55f},
                                     0.0f});
            }
            renderer.draw_particles_3d(weather_p, snowing ? tex_snow3d : tex_rain3d, false);
        }

        // Emit CropDisease particles over infested CropFields, Orchards, or Pastures!
        std::vector<bani::video::D3D11Renderer::Particle3D> disease_particles;
        for (const auto& b : sim.buildings()) {
            if (!b.infested) continue;
            const int bw = sim.building_width(b);
            const int bh = sim.building_height(b);
            for (int k = 0; k < 8; ++k) {
                const float ph = std::fmod(snow_clock * 0.65f + static_cast<float>(k) * 0.125f, 1.0f);
                const float px = static_cast<float>(b.tx) + 0.5f + std::fmod(static_cast<float>(k * 3 + b.id), static_cast<float>(std::max(1, bw - 1)));
                const float py = static_cast<float>(b.ty) + 0.5f + std::fmod(static_cast<float>(k * 5 + b.id), static_cast<float>(std::max(1, bh - 1)));
                const float pz = sim.terrain().height_at_world(px, py) + 0.5f + ph * 1.6f;
                disease_particles.push_back({{px, py, pz}, 0.65f, {0.72f, 0.92f, 0.28f, (1.0f - ph) * 0.85f}, ph * 4.0f});
            }
        }
        if (!disease_particles.empty()) {
            renderer.draw_particles_3d(disease_particles, tex_crop_dis, false);
        }

        // 2c. 3D Influence Radius Rings (*_radius.crs) & Citizen Path Visualizer (UtilityPath / 'U')
        std::vector<bani::video::D3D11Renderer::WorldVertex> overlay_3d_verts;
        if (st.build_mode && st.hover_hit.hit) {
            const float rad = bani::game::VillageSimulation::building_radius(st.selected_build);
            if (rad > 0.5f) {
                append_ground_ring(overlay_3d_verts, sim.terrain(),
                                   static_cast<float>(st.hover_hit.tx) + 0.5f,
                                   static_cast<float>(st.hover_hit.ty) + 0.5f,
                                   rad, 0.35f, {0.98f, 0.88f, 0.25f, 0.82f});
            }
        }
        if (st.inspected_building_id != 0) {
            if (const auto* ib = sim.find_building_by_id(st.inspected_building_id)) {
                const auto& isp = sim.spec(ib->type);
                const int fw = (ib->rotation % 2 == 0) ? isp.footprint_w : isp.footprint_h;
                const int fh = (ib->rotation % 2 == 0) ? isp.footprint_h : isp.footprint_w;
                const float cx = static_cast<float>(ib->tx) + static_cast<float>(fw) * 0.5f;
                const float cy = static_cast<float>(ib->ty) + static_cast<float>(fh) * 0.5f;
                const float rad = bani::game::VillageSimulation::building_radius(ib->type);
                if (rad > 0.5f) {
                    append_ground_ring(overlay_3d_verts, sim.terrain(), cx, cy, rad, 0.32f, {0.35f, 0.92f, 0.98f, 0.78f});
                }
                // Show citizen routes connected to the inspected building!
                for (const auto& c : sim.citizens()) {
                    if (c.home_id == ib->id || c.target_id == ib->id) {
                        append_ground_segment(overlay_3d_verts, sim.terrain(), cx, cy, c.pos.x, c.pos.y, 0.10f, 0.16f, {0.98f, 0.82f, 0.25f, 0.78f});
                        if (c.path.size() >= 2 && c.path_index < c.path.size()) {
                            for (size_t k = c.path_index; k + 1 < c.path.size(); ++k) {
                                append_ground_segment(overlay_3d_verts, sim.terrain(),
                                                      static_cast<float>(c.path[k].x) + 0.5f, static_cast<float>(c.path[k].y) + 0.5f,
                                                      static_cast<float>(c.path[k + 1].x) + 0.5f, static_cast<float>(c.path[k + 1].y) + 0.5f,
                                                      0.12f, 0.18f, {0.30f, 0.92f, 1.0f, 0.85f});
                            }
                        }
                    }
                }
            }
        }
        if (st.show_paths) {
            for (const auto& c : sim.citizens()) {
                if (c.path.size() >= 2 && c.path_index < c.path.size()) {
                    for (size_t k = c.path_index; k + 1 < c.path.size(); ++k) {
                        append_ground_segment(overlay_3d_verts, sim.terrain(),
                                              static_cast<float>(c.path[k].x) + 0.5f, static_cast<float>(c.path[k].y) + 0.5f,
                                              static_cast<float>(c.path[k + 1].x) + 0.5f, static_cast<float>(c.path[k + 1].y) + 0.5f,
                                              0.11f, 0.17f, {0.28f, 0.94f, 0.86f, 0.78f});
                    }
                }
                if (c.home_id != 0) {
                    if (const auto* hb = sim.find_building_by_id(c.home_id)) {
                        const auto& hsp = sim.spec(hb->type);
                        const float hx = static_cast<float>(hb->tx) + static_cast<float>(hsp.footprint_w) * 0.5f;
                        const float hy = static_cast<float>(hb->ty) + static_cast<float>(hsp.footprint_h) * 0.5f;
                        append_ground_segment(overlay_3d_verts, sim.terrain(), hx, hy, c.pos.x, c.pos.y, 0.06f, 0.15f, {0.96f, 0.76f, 0.28f, 0.42f});
                    }
                }
            }
        }
        // Phase 18: 3D Terrain-Anchored Perimeter Border + Directional Entrance Arrow (stays locked to 3D world when moving camera!)
        if (st.build_mode && st.hover_hit.hit && !st.lmb_area_drag) {
            const auto& sp = sim.spec(st.selected_build);
            const int fw = std::max(1, (st.build_rot % 2 == 0) ? sp.footprint_w : sp.footprint_h);
            const int fh = std::max(1, (st.build_rot % 2 == 0) ? sp.footprint_h : sp.footprint_w);
            const float x0 = static_cast<float>(st.hover_hit.tx - fw / 2);
            const float y0 = static_cast<float>(st.hover_hit.ty - fh / 2);
            const float x1 = x0 + static_cast<float>(fw);
            const float y1 = y0 + static_cast<float>(fh);
            const bani::video::Color4 bcol{0.96f, 0.94f, 0.45f, 0.92f};
            append_ground_segment(overlay_3d_verts, sim.terrain(), x0, y0, x1, y0, 0.14f, 0.14f, bcol);
            append_ground_segment(overlay_3d_verts, sim.terrain(), x1, y0, x1, y1, 0.14f, 0.14f, bcol);
            append_ground_segment(overlay_3d_verts, sim.terrain(), x1, y1, x0, y1, 0.14f, 0.14f, bcol);
            append_ground_segment(overlay_3d_verts, sim.terrain(), x0, y1, x0, y0, 0.14f, 0.14f, bcol);
            // 3D Directional Entrance Arrow (rotates with R, shows road-facing side!)
            const float cx = (x0 + x1) * 0.5f;
            const float cy = (y0 + y1) * 0.5f;
            const float ang = static_cast<float>(st.build_rot & 3) * 1.5707963f;
            const float fx = std::sin(ang);
            const float fy = -std::cos(ang);
            const float half_ext = (st.build_rot % 2 == 0) ? (fh * 0.5f) : (fw * 0.5f);
            const float ax0 = cx + fx * (half_ext + 0.15f);
            const float ay0 = cy + fy * (half_ext + 0.15f);
            const float ax1 = cx + fx * (half_ext + 1.35f);
            const float ay1 = cy + fy * (half_ext + 1.35f);
            const float rx = -fy * 0.45f, ry = fx * 0.45f;
            const bani::video::Color4 acol{1.0f, 0.88f, 0.20f, 0.96f};
            append_ground_segment(overlay_3d_verts, sim.terrain(), ax0, ay0, ax1, ay1, 0.18f, 0.16f, acol);
            append_ground_segment(overlay_3d_verts, sim.terrain(), ax1, ay1, ax1 - fx * 0.5f + rx, ay1 - fy * 0.5f + ry, 0.16f, 0.16f, acol);
            append_ground_segment(overlay_3d_verts, sim.terrain(), ax1, ay1, ax1 - fx * 0.5f - rx, ay1 - fy * 0.5f - ry, 0.16f, 0.16f, acol);
        }
        if (st.lmb_area_drag && st.hover_hit.hit) {
            const float x0 = static_cast<float>(std::min(st.drag_start_tx, st.hover_hit.tx));
            const float y0 = static_cast<float>(std::min(st.drag_start_ty, st.hover_hit.ty));
            const float x1 = static_cast<float>(std::max(st.drag_start_tx, st.hover_hit.tx) + 1);
            const float y1 = static_cast<float>(std::max(st.drag_start_ty, st.hover_hit.ty) + 1);
            const bani::video::Color4 ecol = st.harvest_mode
                ? bani::video::Color4{1.0f, 0.86f, 0.24f, 0.95f}
                : bani::video::Color4{0.48f, 0.98f, 0.52f, 0.95f};
            append_ground_segment(overlay_3d_verts, sim.terrain(), x0, y0, x1, y0, 0.16f, 0.16f, ecol);
            append_ground_segment(overlay_3d_verts, sim.terrain(), x1, y0, x1, y1, 0.16f, 0.16f, ecol);
            append_ground_segment(overlay_3d_verts, sim.terrain(), x1, y1, x0, y1, 0.16f, 0.16f, ecol);
            append_ground_segment(overlay_3d_verts, sim.terrain(), x0, y1, x0, y0, 0.16f, 0.16f, ecol);
        }
        if (!overlay_3d_verts.empty()) {
            renderer.draw_world_tris(overlay_3d_verts, nullptr, false, true);
        }

        renderer.begin_2d();

        // 2d. 3D-Projected Floating Status Icons (BuildingIconSpriteSheet + CitizenIconSpriteSheet)
        if (!st.show_menu) {
            const float icon_bob = std::sin(snow_clock * 3.5f) * 3.5f;
            const auto& lim = sim.limits();
            const auto& rcur = sim.resources();
            if (tex_bicon.valid()) {
                for (const auto& b : sim.buildings()) {
                    if (b.type == bani::game::BuildingType::DirtRoad ||
                        b.type == bani::game::BuildingType::StoneRoad ||
                        b.type == bani::game::BuildingType::WoodBridge) continue;
                    const char* icon_name = nullptr;
                    if (b.marked_for_demolish) {
                        icon_name = "BuildDestroy";
                    } else if (b.work_paused) {
                        icon_name = b.complete ? "WorkDisabled" : "BuildPaused";
                    } else if (b.complete) {
                        const auto job = bani::game::VillageSimulation::building_job(b.type);
                        if ((b.type == bani::game::BuildingType::IronMine || b.type == bani::game::BuildingType::Quarry) &&
                            !sim.unlimited_mines() && b.remaining_yield == 0) {
                            icon_name = "WorkUnavailable";
                        } else if (job != bani::game::CitizenJob::Laborer && sim.profession_count(job) == 0) {
                            icon_name = "WorkersUnavailable";
                        } else if ((b.type == bani::game::BuildingType::WoodHouse || b.type == bani::game::BuildingType::StoneHouse ||
                                    b.type == bani::game::BuildingType::Hostel) && sim.is_winter() && rcur.firewood <= 0) {
                            icon_name = "BuildingNoFuel";
                        } else if ((b.type == bani::game::BuildingType::WoodHouse || b.type == bani::game::BuildingType::StoneHouse) &&
                                   rcur.food < 15) {
                            icon_name = "BuildingNoFood";
                        } else if ((b.type == bani::game::BuildingType::CutterYard && rcur.firewood >= lim.firewood) ||
                                   (b.type == bani::game::BuildingType::Blacksmith && rcur.tools >= lim.tools) ||
                                   (b.type == bani::game::BuildingType::Tailor && rcur.coats >= lim.coats) ||
                                   (b.type == bani::game::BuildingType::Herbalist && rcur.herbs >= lim.herbs) ||
                                   (b.type == bani::game::BuildingType::Tavern && rcur.ale >= lim.ale)) {
                            icon_name = "LimitProduction";
                        }
                    }
                    if (!icon_name) continue;
                    const auto* isp_icon = bicon_sheet.find(icon_name);
                    if (!isp_icon) continue;
                    const int fw = sim.building_width(b);
                    const int fh = sim.building_height(b);
                    const float wx = static_cast<float>(b.tx) + static_cast<float>(fw) * 0.5f;
                    const float wy = static_cast<float>(b.ty) + static_cast<float>(fh) * 0.5f;
                    const float wz = sim.terrain().height_at_world(wx, wy) + 3.6f;
                    float sx = 0.0f, sy = 0.0f;
                    if (bani::math::Mat4::world_to_screen({wx, wy, wz}, vp, 1280.0f, 720.0f, sx, sy) &&
                        sx > 16.0f && sx < 1264.0f && sy > 76.0f && sy < 620.0f) {
                        renderer.draw_sprite_sized(tex_bicon, *isp_icon, sx - 14.0f, sy - 14.0f + icon_bob, 28.0f, 28.0f);
                    }
                }
            }
            if (tex_cicon.valid()) {
                for (const auto& c : sim.citizens()) {
                    const char* cicon = nullptr;
                    if (c.is_sick) cicon = "CitizenDiseaseSmall";
                    else if (sim.is_winter() && c.warmth < 0.45f) cicon = "CitizenColdSmall";
                    else if (c.food_meter < 0.40f) cicon = "CitizenFoodSmall";
                    else if (c.home_id == 0) cicon = "CitizenHomeSmall";
                    else if (rcur.tools <= 0) cicon = "CitizenToolSmall";
                    if (!cicon) continue;
                    const auto* csp = cicon_sheet.find(cicon);
                    if (!csp) continue;
                    float sx = 0.0f, sy = 0.0f;
                    if (bani::math::Mat4::world_to_screen({c.pos.x, c.pos.y, c.pos.z + 2.2f}, vp, 1280.0f, 720.0f, sx, sy) &&
                        sx > 16.0f && sx < 1264.0f && sy > 76.0f && sy < 620.0f) {
                        renderer.draw_sprite_sized(tex_cicon, *csp, sx - 10.0f, sy - 10.0f + icon_bob * 0.6f, 20.0f, 20.0f);
                    }
                }
            }
        }

        // Winter snowfall OR dynamic Spring/Autumn rainstorm overlay
        if (sim.is_winter()) {
            for (int i = 0; i < 64; ++i) {
                const float sx = std::fmod(static_cast<float>(i * 97) + snow_clock * (25.0f + (i % 7) * 6.0f), 1280.0f);
                const float sy = std::fmod(static_cast<float>(i * 53) + snow_clock * (70.0f + (i % 5) * 18.0f), 640.0f);
                renderer.draw_rect(sx, sy, 3.0f, 3.0f, {0.95f, 0.97f, 1.0f, 0.72f});
            }
        } else if (sim.is_raining()) {
            const int drops = static_cast<int>(90.0f * sim.rain_intensity());
            for (int i = 0; i < drops; ++i) {
                const float rx = std::fmod(static_cast<float>(i * 83) + snow_clock * 95.0f, 1280.0f);
                const float ry = std::fmod(static_cast<float>(i * 47) + snow_clock * 520.0f, 640.0f);
                renderer.draw_rect(rx, ry, 2.0f, 14.0f, {0.68f, 0.80f, 0.96f, 0.42f});
            }
        }

        if (st.pending_resize_w >= 320 && st.pending_resize_h >= 240) {
            if (renderer.resize(st.pending_resize_w, st.pending_resize_h)) {
                proj = bani::math::Mat4::perspective_lh(
                    fov, static_cast<float>(renderer.width()) / static_cast<float>(renderer.height()), 0.2f, 260.0f);
            }
            st.pending_resize_w = 0;
            st.pending_resize_h = 0;
        }
        // Top-Left Authentic Compact Banished StatusBar (hidden while on Main Menu title screen!)
        const auto& res = sim.resources();
        if (!st.on_title_screen) {
            const float sb_x = 10.0f, sb_y = 10.0f, sb_w = 356.0f, sb_h = 114.0f;
            chrome.draw_panel(renderer, sb_x, sb_y, sb_w, sb_h, bani::video::PanelStyle::Dialog);

            if (logo) renderer.draw_sprite_sized(tex_ui, *logo, sb_x + 8.0f, sb_y + 8.0f, 34.0f, 34.0f);

            const std::string season_key = "Month" + std::to_string(sim.month_index());
            const std::string* sname = seasons.find(season_key);
            const std::string temp_str = st.use_fahrenheit
                ? (std::to_string(static_cast<int>(sim.temperature_f())) + " F")
                : (std::to_string(static_cast<int>(sim.temperature_c())) + " C");
            const std::string speed_str = st.paused
                ? "[||]"
                : ("[" + std::to_string(static_cast<int>(st.sim_speed)) + "x]");

            // Row 1: Town Name + Season/Year + Temp + Speed (native FontMedium)
            const std::string hdr1 = sim.town_name() + "  " + (sname ? *sname : season_key) + " " + std::to_string(sim.year());
            renderer.draw_text(font_md, tex_font_md, hdr1, sb_x + 48.0f, sb_y + 7.0f, 1.0f, {0.98f, 0.91f, 0.68f, 1.0f});
            const std::string hdr_r = temp_str + " " + speed_str;
            const float rw = bani::video::D3D11Renderer::measure_text_width(font_sm, hdr_r, 1.0f);
            renderer.draw_text(font_sm, tex_font_sm, hdr_r, sb_x + sb_w - rw - 10.0f, sb_y + 10.0f, 1.0f, {0.86f, 0.92f, 0.96f, 1.0f});

            // Row 2: Population + 5-Heart Health + 5-Star Happiness (official SpriteSheet icons!)
            int adults = 0, students = 0, children = 0;
            float avg_h = 0.0f, avg_hap = 0.0f;
            for (const auto& c : sim.citizens()) {
                if (c.age < 10.0f) ++children;
                else if (c.is_student) ++students;
                else ++adults;
                avg_h += c.health;
                avg_hap += c.happiness;
            }
            const float inv_n = sim.citizens().empty() ? 1.0f : (1.0f / static_cast<float>(sim.citizens().size()));
            avg_h *= inv_n;
            avg_hap *= inv_n;
            const std::string pop_str = std::to_string(adults) + "/" + std::to_string(students) + "/" + std::to_string(children);
            renderer.draw_text(font_sm, tex_font_sm, pop_str, sb_x + 48.0f, sb_y + 28.0f, 1.0f, {0.92f, 0.95f, 0.90f, 1.0f});
            chrome.draw_five_meter(renderer, sb_x + 132.0f, sb_y + 27.0f, 15.0f, avg_h, true);
            chrome.draw_five_meter(renderer, sb_x + 236.0f, sb_y + 27.0f, 15.0f, avg_hap, false);

            // Row 3-4: Inset Sunken 2-Row Resource Grid (native FontSmall)
            chrome.draw_panel(renderer, sb_x + 8.0f, sb_y + 48.0f, sb_w - 16.0f, 58.0f, bani::video::PanelStyle::Sunken);
            struct ResCell { const char* lbl; int val; };
            const ResCell r1[5] = {
                {"Log", res.logs}, {"Stn", res.stone}, {"Irn", res.iron}, {"Fwl", res.firewood}, {"Fod", res.food}
            };
            const ResCell r2[5] = {
                {"Tls", res.tools}, {"Cts", res.coats}, {"Hrb", res.herbs}, {"Cl", res.coal}, {"Ale", res.ale}
            };
            for (int c = 0; c < 5; ++c) {
                const float cx = sb_x + 14.0f + static_cast<float>(c) * 67.0f;
                renderer.draw_text(font_sm, tex_font_sm, std::string(r1[c].lbl) + ":" + std::to_string(r1[c].val),
                                   cx, sb_y + 56.0f, 1.0f, {0.92f, 0.90f, 0.82f, 1.0f});
                renderer.draw_text(font_sm, tex_font_sm, std::string(r2[c].lbl) + ":" + std::to_string(r2[c].val),
                                   cx, sb_y + 80.0f, 1.0f, {0.84f, 0.90f, 0.86f, 1.0f});
            }

            // Alert pill beneath StatusBar when Merchant/Fire/Tornado/Disease is active
            std::string alert;
            if (sim.burning_building_count() > 0) alert += "FIRE! ";
            if (sim.tornado().active) alert += "TORNADO! ";
            if (sim.sick_count() > 0) alert += "SICK:" + std::to_string(sim.sick_count()) + " ";
            if (sim.trader_boat().docked) alert += "TRADER DOCKED [K] ";
            if (!alert.empty()) {
                chrome.draw_panel(renderer, sb_x, sb_y + sb_h + 4.0f, sb_w, 24.0f, bani::video::PanelStyle::ToolTip);
                renderer.draw_text(font_sm, tex_font_sm, alert, sb_x + 10.0f, sb_y + sb_h + 8.0f, 1.0f, {1.0f, 0.65f, 0.35f, 1.0f});
            }
        }

        // Phase 18: 3D World-Projected Dimension Label anchored to the 3D terrain selection (NO screen-space 2D drag box!)
        if (st.lmb_area_drag && st.hover_hit.hit) {
            const int x0 = std::min(st.drag_start_tx, st.hover_hit.tx);
            const int y0 = std::min(st.drag_start_ty, st.hover_hit.ty);
            const int dw = std::abs(st.hover_hit.tx - st.drag_start_tx) + 1;
            const int dh = std::abs(st.hover_hit.ty - st.drag_start_ty) + 1;
            const float cx = static_cast<float>(x0) + static_cast<float>(dw) * 0.5f;
            const float cy = static_cast<float>(y0) + static_cast<float>(dh) * 0.5f;
            const float cz = sim.terrain().height_at_world(cx, cy) + 0.8f;
            float sx = 0.0f, sy = 0.0f;
            if (bani::math::Mat4::world_to_screen({cx, cy, cz}, vp, static_cast<float>(renderer.width()), static_cast<float>(renderer.height()), sx, sy)) {
                const std::string dim = std::to_string(dw) + " x " + std::to_string(dh);
                const float tw = bani::video::D3D11Renderer::measure_text_width(font_md, dim, 1.0f);
                chrome.draw_panel(renderer, sx - tw * 0.5f - 10.0f, sy - 14.0f, tw + 20.0f, 26.0f, bani::video::PanelStyle::ToolTip);
                renderer.draw_text(font_md, tex_font_md, dim, sx - tw * 0.5f, sy - 10.0f, 1.0f, {0.99f, 0.93f, 0.52f, 1.0f});
            }
        }

        // Bottom Authentic Compact Floating 9-Slice Banished Toolbar Dock (hidden on Main Menu!)
        if (!st.on_title_screen) {
        if (!st.toolbar.empty()) {
            const float dk_x = st.toolbar.front().x - 10.0f;
            const float dk_y = st.toolbar.front().y - 8.0f;
            const float dk_w = (st.toolbar.back().x + st.toolbar.back().w) - dk_x + 10.0f;
            const float dk_h = st.toolbar.front().h + 16.0f;
            chrome.draw_panel(renderer, dk_x, dk_y, dk_w, dk_h, bani::video::PanelStyle::Dialog);
        }

        for (size_t i = 0; i < st.toolbar.size(); ++i) {
            const auto& btn = st.toolbar[i];
            const bool hovered = (static_cast<int>(i) == st.hovered_toolbar_idx);
            bool active = false;
            if (btn.action == ToolbarAction::OpenCategory && st.open_category == btn.param) active = true;
            else if (btn.action == ToolbarAction::ToggleProfessions && st.show_professions) active = true;
            else if (btn.action == ToolbarAction::ToggleMinimap && st.show_minimap) active = true;
            else if (btn.action == ToolbarAction::ToggleEventLog && st.show_event_log) active = true;
            else if (btn.action == ToolbarAction::TogglePaths && st.show_paths) active = true;
            else if (btn.action == ToolbarAction::ToggleLimits && st.show_limits) active = true;
            else if (btn.action == ToolbarAction::ToggleMenu && st.show_menu) active = true;
            else if (btn.action == ToolbarAction::TogglePause && st.paused) active = true;
            else if (btn.action == ToolbarAction::SpeedNormal && !st.paused && st.sim_speed <= 1.1f) active = true;
            else if (btn.action == ToolbarAction::SpeedFast && !st.paused && st.sim_speed >= 1.9f) active = true;

            const auto bst = active ? bani::video::ButtonState::Pressed
                           : (hovered ? bani::video::ButtonState::Hover : bani::video::ButtonState::Normal);
            chrome.draw_button(renderer, font_sm, tex_font_sm, btn.x, btn.y, btn.w, btn.h, "", bst);

            if (const auto* sp = ui_sheet.find(btn.sprite_name)) {
                const float sc = std::min((btn.w - 10.0f) / static_cast<float>(std::max(1, sp->width)),
                                          (btn.h - 10.0f) / static_cast<float>(std::max(1, sp->height)));
                const float dw = static_cast<float>(sp->width) * sc;
                const float dh = static_cast<float>(sp->height) * sc;
                renderer.draw_sprite(tex_ui, *sp, btn.x + (btn.w - dw) * 0.5f, btn.y + (btn.h - dh) * 0.5f, sc);
            }
        }

        // Expandable Category Submenu Bar above dock (9-slice Dialog + 4-state Buttons)
        if (st.open_category >= 0 && static_cast<size_t>(st.open_category) < st.category_menus.size()) {
            const auto& subs = st.category_menus[static_cast<size_t>(st.open_category)];
            if (!subs.empty()) {
                const float bx0 = subs.front().x - 8.0f;
                const float bw = (subs.back().x + subs.back().w) - bx0 + 8.0f;
                chrome.draw_panel(renderer, bx0, 586.0f, bw, 56.0f, bani::video::PanelStyle::Dialog);
                for (size_t i = 0; i < subs.size(); ++i) {
                    const auto& sb = subs[i];
                    const bool hov = (static_cast<int>(i) == st.hovered_sub_idx);
                    const bool act = (sb.action == ToolbarAction::Build && st.build_mode && static_cast<int>(st.selected_build) == sb.param) ||
                                     (sb.action == ToolbarAction::HarvestTool && st.harvest_mode) ||
                                     (sb.action == ToolbarAction::DemolishTool && st.demolish_mode);
                    const auto sbst = act ? bani::video::ButtonState::Pressed
                                    : (hov ? bani::video::ButtonState::Hover : bani::video::ButtonState::Normal);
                    chrome.draw_button(renderer, font_sm, tex_font_sm, sb.x, sb.y, sb.w, sb.h, "", sbst);
                    if (const auto* sp = ui_sheet.find(sb.sprite_name)) {
                        const float sc = std::min((sb.w - 8.0f) / static_cast<float>(std::max(1, sp->width)),
                                                  (sb.h - 8.0f) / static_cast<float>(std::max(1, sp->height)));
                        const float dw = static_cast<float>(sp->width) * sc;
                        const float dh = static_cast<float>(sp->height) * sc;
                        renderer.draw_sprite(tex_ui, *sp, sb.x + (sb.w - dw) * 0.5f, sb.y + (sb.h - dh) * 0.5f, sc);
                    }
                }
            }
        }

        // Authentic 9-Slice ToolTipToolBar Card above hovered toolbar/submenu button
        const ToolbarButton* tip_btn = nullptr;
        float tip_anchor_y = 650.0f;
        if (st.open_category >= 0 && st.hovered_sub_idx >= 0 &&
            static_cast<size_t>(st.hovered_sub_idx) < st.category_menus[static_cast<size_t>(st.open_category)].size()) {
            tip_btn = &st.category_menus[static_cast<size_t>(st.open_category)][static_cast<size_t>(st.hovered_sub_idx)];
            tip_anchor_y = 582.0f;
        } else if (st.hovered_toolbar_idx >= 0 && static_cast<size_t>(st.hovered_toolbar_idx) < st.toolbar.size()) {
            tip_btn = &st.toolbar[static_cast<size_t>(st.hovered_toolbar_idx)];
            tip_anchor_y = (st.open_category >= 0) ? 582.0f : 650.0f;
        }
        if (tip_btn) {
            std::string title = tip_btn->tooltip;
            std::string detail;
            if (tip_btn->action == ToolbarAction::Build) {
                const auto bt = static_cast<bani::game::BuildingType>(tip_btn->param);
                const auto& sp = sim.spec(bt);
                title = sp.name;
                detail = loc.get("rawMaterial", "Log", "Logs") + ": " + std::to_string(sp.cost_logs) + "  " +
                         loc.get("rawMaterial", "Stone", "Stone") + ": " + std::to_string(sp.cost_stone) + "  " +
                         loc.get("rawMaterial", "Iron", "Iron") + ": " + std::to_string(sp.cost_iron) +
                         "  (" + std::to_string(sp.footprint_w) + "x" + std::to_string(sp.footprint_h) + ")";
                const float r = bani::game::VillageSimulation::building_radius(bt);
                if (r > 0.5f) detail += "  R:" + std::to_string(static_cast<int>(r));
            }
            const float tw1 = bani::video::D3D11Renderer::measure_text_width(font_md, title, 1.0f);
            const float tw2 = detail.empty() ? 0.0f : bani::video::D3D11Renderer::measure_text_width(font_sm, detail, 1.0f);
            const float card_w = std::max(220.0f, std::max(tw1, tw2) + 28.0f);
            const float card_h = detail.empty() ? 34.0f : 54.0f;
            const float card_x = std::clamp(tip_btn->x + tip_btn->w * 0.5f - card_w * 0.5f, 12.0f, 1268.0f - card_w);
            const float card_y = tip_anchor_y - card_h;
            chrome.draw_panel(renderer, card_x, card_y, card_w, card_h, bani::video::PanelStyle::ToolTip);
            renderer.draw_text(font_md, tex_font_md, title, card_x + 12.0f, card_y + 7.0f, 1.0f, {0.99f, 0.92f, 0.62f, 1.0f});
            if (!detail.empty()) {
                renderer.draw_text(font_sm, tex_font_sm, detail, card_x + 12.0f, card_y + 30.0f, 1.0f, {0.86f, 0.93f, 0.88f, 1.0f});
            }
        } else if (st.banner_timer > 0.0f) {
            st.banner_timer = std::max(0.0f, st.banner_timer - dt);
            const float bw = bani::video::D3D11Renderer::measure_text_width(font_sm, st.status_banner, 1.0f) + 24.0f;
            chrome.draw_panel(renderer, 12.0f, 616.0f, std::min(bw, 640.0f), 26.0f, bani::video::PanelStyle::ToolTip);
            renderer.draw_text(font_sm, tex_font_sm, st.status_banner, 22.0f, 621.0f, 1.0f, {0.96f, 0.90f, 0.64f, 1.0f});
        }

        // Authentic Top-Right 9-Slice MiniMap Window (G)
        } // end !st.on_title_screen toolbar/tooltip block
        if (st.show_minimap && !st.show_menu && !st.on_title_screen && tex_minimap.valid()) {
            chrome.draw_window(renderer, font_sm, tex_font_sm, 1110.0f, 10.0f, 160.0f, 182.0f,
                               loc.get("gameDialogs", "Map", "Map"), true, true,
                               static_cast<float>(st.mouse_x), static_cast<float>(st.mouse_y));
            renderer.draw_quad(tex_minimap, 1118.0f, 40.0f, 144.0f, 144.0f);
            const float cx_px = 1118.0f + (st.cam_x / static_cast<float>(sim.terrain().width())) * 144.0f;
            const float cy_px = 40.0f + (1.0f - st.cam_y / static_cast<float>(sim.terrain().height())) * 144.0f;
            renderer.draw_rect(cx_px - 6.0f, cy_px - 6.0f, 12.0f, 2.0f, {1.0f, 0.92f, 0.30f, 0.95f});
            renderer.draw_rect(cx_px - 6.0f, cy_px + 4.0f, 12.0f, 2.0f, {1.0f, 0.92f, 0.30f, 0.95f});
            renderer.draw_rect(cx_px - 6.0f, cy_px - 6.0f, 2.0f, 12.0f, {1.0f, 0.92f, 0.30f, 0.95f});
            renderer.draw_rect(cx_px + 4.0f, cy_px - 6.0f, 2.0f, 12.0f, {1.0f, 0.92f, 0.30f, 0.95f});
        }

        // Authentic 9-Slice Event Log Window (L)
        if (st.show_event_log && !st.show_menu) {
            chrome.draw_window(renderer, font_sm, tex_font_sm, 10.0f, 466.0f, 420.0f, 138.0f,
                               loc.get("gameDialogs", "EventLog", "Event Log"), true, true,
                               static_cast<float>(st.mouse_x), static_cast<float>(st.mouse_y));
            const auto& evs = sim.event_log();
            const size_t start = evs.size() > 5 ? evs.size() - 5 : 0;
            for (size_t i = start; i < evs.size(); ++i) {
                renderer.draw_text(font_sm, tex_font_sm, evs[i], 20.0f, 498.0f + static_cast<float>(i - start) * 19.0f,
                                   1.0f, {0.90f, 0.92f, 0.90f, 1.0f});
            }
        }

        // Floating Building Inspector Window
        if (st.inspected_building_id != 0 && !st.show_menu) {
            if (const auto* ib = sim.find_building_by_id(st.inspected_building_id)) {
                const auto& isp = sim.spec(ib->type);
                chrome.draw_window(renderer, font_md, tex_font_md, 668.0f, 86.0f, 416.0f, 202.0f,
                                   std::string(isp.name) + " (#" + std::to_string(ib->id) + ")",
                                   false, true, static_cast<float>(st.mouse_x), static_cast<float>(st.mouse_y));

                const std::string st_line = ib->marked_for_demolish ? "Status: DEMOLINDO..."
                    : (ib->infested ? "Status: INFESTADO (PRAGA!)"
                    : (ib->complete
                        ? (ib->work_paused ? "Status: PAUSADO" : (ib->high_priority ? "Status: Ativo [PRIORIDADE]" : "Status: Ativo"))
                        : (ib->needs_resources()
                            ? ("Entregando: L " + std::to_string(ib->delivered_logs) + "/" + std::to_string(ib->cost_logs) +
                               " S " + std::to_string(ib->delivered_stone) + "/" + std::to_string(ib->cost_stone) +
                               " I " + std::to_string(ib->delivered_iron) + "/" + std::to_string(ib->cost_iron))
                            : ("Em obra: " + std::to_string(static_cast<int>(100.0f * ib->build_progress / std::max(0.1f, isp.work_required))) + "%"))));
                // Phase 19: Authentic Banished 9-Slice Building Inspector (Build / Residence / Work / Crop / Pasture / Storage)
                if (!ib->complete) {
                    // Progress bar (Dialog\Build_progress)
                    const float pct = std::clamp(ib->build_progress / std::max(0.1f, isp.work_required), 0.0f, 1.0f);
                    chrome.draw_panel(renderer, 682.0f, 120.0f, 388.0f, 16.0f, bani::video::PanelStyle::Sunken);
                    renderer.draw_rect(685.0f, 123.0f, 382.0f * pct, 10.0f, {0.72f, 0.58f, 0.22f, 0.95f});
                }
                renderer.draw_text(font_sm, tex_font_sm, st_line, 682.0f, 140.0f, 1.0f,
                                   ib->infested ? bani::video::Color4{1.0f, 0.45f, 0.35f, 1.0f}
                                                : bani::video::Color4{0.92f, 0.95f, 0.88f, 1.0f});

                std::string extra = "Pegada: " + std::to_string(sim.building_width(*ib)) + "x" + std::to_string(sim.building_height(*ib));
                if (isp.max_workers > 0 && ib->complete) {
                    extra = "Trabalhadores: " + std::to_string(ib->target_workers) + "/" + std::to_string(isp.max_workers) +
                            " | Safra: " + std::to_string(ib->season_produced) + " (Ant: " + std::to_string(ib->prev_year_produced) + ")";
                }
                if (ib->type == bani::game::BuildingType::WoodHouse || ib->type == bani::game::BuildingType::StoneHouse || ib->type == bani::game::BuildingType::Hostel) {
                    int occ = 0;
                    for (const auto& c : sim.citizens()) if (c.home_id == ib->id) ++occ;
                    extra = "Moradores: " + std::to_string(occ) + "/" + std::to_string(isp.housing_capacity) +
                            " | Comida: " + std::to_string(ib->local_food) + " | Lenha: " + std::to_string(ib->local_fuel);
                } else if (ib->type == bani::game::BuildingType::Cemetery) extra = "Sepulturas: " + std::to_string(ib->graves_used) + "/" + std::to_string(std::max(4, (sim.building_width(*ib) - 2) * (sim.building_height(*ib) - 2)));
                else if (ib->type == bani::game::BuildingType::TownHall) extra = "Nomades: " + std::to_string(sim.pending_nomads()) + " | Dieta: " + std::to_string(sim.diet_variety_count()) + "/4";
                else if (ib->type == bani::game::BuildingType::IronMine) extra = std::string("Extracao: ") + ((ib->variant % 2 == 0) ? "Ferro" : "Carvao") + " | Rest: " + (sim.unlimited_mines() || ib->remaining_yield < 0 ? std::string("Ilim.") : std::to_string(ib->remaining_yield));
                else if (ib->type == bani::game::BuildingType::Quarry) extra = "Pedreira | Restante: " + (sim.unlimited_mines() || ib->remaining_yield < 0 ? std::string("Ilimitado") : std::to_string(ib->remaining_yield));
                else if (ib->type == bani::game::BuildingType::CropField) extra = std::string("Cultura: ") + bani::game::VillageSimulation::crop_name(ib->variant) + " (" + std::to_string(static_cast<int>(ib->crop_growth * 100.0f)) + "%)";
                else if (ib->type == bani::game::BuildingType::Orchard) extra = std::string("Pomar: ") + bani::game::VillageSimulation::orchard_name(ib->variant) + " (" + std::to_string(static_cast<int>(ib->crop_growth * 100.0f)) + "%)";
                else if (ib->type == bani::game::BuildingType::Blacksmith) extra = std::string("Ferram.: ") + ((ib->variant % 2 == 0) ? "Ferro" : "Aco (2x)") + " (" + std::to_string(res.iron_tools) + "/" + std::to_string(res.steel_tools) + ")";
                else if (ib->type == bani::game::BuildingType::Tailor) {
                    static const char* CT[3] = {"Couro", "La", "Quente (2x)"};
                    extra = std::string("Casacos: ") + CT[ib->variant % 3] + " (Q:" + std::to_string(res.warm_coats) + ")";
                } else if (ib->type == bani::game::BuildingType::Pasture) {
                    static const char* SP[3] = {"Vacas", "Ovelhas", "Galinhas"};
                    extra = std::string("Rebanho: ") + SP[ib->variant % 3] + " " + std::to_string(sim.pasture_animal_count(ib->id)) + "/" + std::to_string(ib->pasture_max_animals);
                }
                renderer.draw_text(font_sm, tex_font_sm, extra, 682.0f, 168.0f, 1.0f, {0.90f, 0.91f, 0.88f, 1.0f});
                std::string inv_line = "Dieta:" + std::to_string(sim.diet_variety_count()) + "/4  Aco:" + std::to_string(res.steel_tools) + "  Warm:" + std::to_string(res.warm_coats);
                if (ib->local_food > 0 || ib->local_fuel > 0 || ib->local_goods > 0) {
                    inv_line = "Local -> Comida:" + std::to_string(ib->local_food) + " Lenha:" + std::to_string(ib->local_fuel) + " Bens:" + std::to_string(ib->local_goods);
                }
                renderer.draw_text(font_sm, tex_font_sm, inv_line, 682.0f, 196.0f, 1.0f, {0.82f, 0.88f, 0.90f, 1.0f});

                chrome.draw_button(renderer, font_sm, tex_font_sm, 682.0f, 236.0f, 122.0f, 34.0f,
                                   ib->work_paused ? "Retomar" : "Pausar",
                                   ib->work_paused ? bani::video::ButtonState::Pressed : bani::video::ButtonState::Normal, 1.0f);

                const char* mid_lbl = ib->infested ? "Limpar Praga"
                    : (ib->type == bani::game::BuildingType::TownHall
                        ? (sim.pending_nomads() > 0 ? "Aceitar Nom." : "Chamar Nom.")
                        : (ib->type == bani::game::BuildingType::TradingPost ? "Comercio"
                           : ((ib->type == bani::game::BuildingType::WoodHouse && ib->complete) ? "Upgr. Pedra" : "Variante")));
                chrome.draw_button(renderer, font_sm, tex_font_sm, 814.0f, 236.0f, 130.0f, 34.0f, mid_lbl, bani::video::ButtonState::Normal, 1.0f);
                chrome.draw_button(renderer, font_sm, tex_font_sm, 954.0f, 236.0f, 116.0f, 34.0f,
                                   ib->complete ? "Demolir" : "Cancelar", bani::video::ButtonState::Normal, 1.0f);
            } else {
                st.inspected_building_id = 0;
            }
        }

        // Floating Individual Citizen Inspector Window (Phase 5 + Follow Camera!)
        if (st.inspected_citizen_id != 0 && !st.show_menu) {
            if (const auto* ci = sim.find_citizen_by_id(st.inspected_citizen_id)) {
                const std::string ctitle = ci->name + " (" + (ci->is_female ? "F" : "M") + ", " +
                                           std::to_string(static_cast<int>(ci->age)) + ")" +
                                           (ci->is_nomad ? " [Nomad]" : "");
                chrome.draw_window(renderer, font_md, tex_font_md, 668.0f, 86.0f, 416.0f, 202.0f,
                                   ctitle, false, true, static_cast<float>(st.mouse_x), static_cast<float>(st.mouse_y));

                // Phase 19: Authentic Dialog\Citizen layout with official 5 Red Hearts & 5 Gold Stars + 9-slice Buttons!
                const std::string role = (ci->age < 10.0f) ? "Child"
                    : (ci->is_student ? "Student" : bani::game::VillageSimulation::job_name(ci->job));
                renderer.draw_text(font_sm, tex_font_sm, role + (ci->educated ? " [Educated]" : " [Uneducated]"),
                                   682.0f, 124.0f, 1.0f, {0.92f, 0.95f, 0.90f, 1.0f});
                chrome.draw_five_meter(renderer, 682.0f, 148.0f, 16.0f, ci->health, true);
                chrome.draw_five_meter(renderer, 810.0f, 148.0f, 16.0f, ci->happiness, false);
                const std::string status_ln = ci->is_sick
                    ? (std::string("SICK: ") + bani::game::VillageSimulation::disease_name(ci->disease_id))
                    : ("Warmth: " + std::to_string(static_cast<int>(ci->warmth * 100.0f)) + "%  |  Home #" +
                       std::to_string(ci->home_id) + (ci->carrying_barrow ? "  [Barrow]" : ""));
                renderer.draw_text(font_sm, tex_font_sm, status_ln, 682.0f, 178.0f, 1.0f,
                                   ci->is_sick ? bani::video::Color4{1.0f, 0.45f, 0.38f, 1.0f}
                                               : bani::video::Color4{0.84f, 0.90f, 0.88f, 1.0f});

                const bool following = (st.follow_citizen_id == ci->id);
                chrome.draw_button(renderer, font_sm, tex_font_sm, 682.0f, 236.0f, 186.0f, 34.0f,
                                   following ? "Following [ON]" : "Follow Citizen",
                                   following ? bani::video::ButtonState::Pressed : bani::video::ButtonState::Normal, 1.0f);
                chrome.draw_button(renderer, font_sm, tex_font_sm, 880.0f, 236.0f, 190.0f, 34.0f,
                                   "Go to Home", bani::video::ButtonState::Normal, 1.0f);
            } else {
                st.inspected_citizen_id = 0;
                st.follow_citizen_id = 0;
            }
        }

        // 1. Clickable Banished Professions Dialog (F2 - all 20 professions in 2 columns!)
        if (st.show_professions) {
            chrome.draw_window(renderer, font_md, tex_font_md, 22.0f, 86.0f, 624.0f, 364.0f,
                               loc.get("gameDialogs", "Professions", "Professions") + " (F2)",
                               false, true, static_cast<float>(st.mouse_x), static_cast<float>(st.mouse_y));

            static const char* PROF_SPRITES[static_cast<size_t>(bani::game::CitizenJob::Count)] = {
                "ProfessionLaborer", "ProfessionBuilder", "ProfessionCutter", "ProfessionGatherer",
                "ProfessionForester", "ProfessionToolMaker", "ProfessionFisherman", "ProfessionTailor",
                "ProfessionFarmer", "ProfessionPriest", "ProfessionTeacher", "ProfessionHerbalist",
                "ProfessionDoctor", "ProfessionHerdsman", "ProfessionTrader", "ProfessionHunter",
                "ProfessionBrewer", "ProfessionMiner", "ProfessionStoneCutter", "ProfessionVendor",
            };
            for (int r = 0; r < static_cast<int>(bani::game::CitizenJob::Count); ++r) {
                const int col = r / 10;
                const int row = r % 10;
                const float x0 = (col == 0) ? 28.0f : 340.0f;
                const float ry = 132.0f + static_cast<float>(row) * 31.0f;
                const auto job = static_cast<bani::game::CitizenJob>(r);
                if (row % 2 == 1) renderer.draw_rect(x0, ry, 296.0f, 28.0f, {0.11f, 0.12f, 0.15f, 0.7f});
                if (const auto* ps = ui_sheet.find(PROF_SPRITES[r])) {
                    renderer.draw_sprite(tex_ui, *ps, x0 + 4.0f, ry + 2.0f, 0.74f);
                }
                renderer.draw_text(font, tex_font, bani::game::VillageSimulation::job_name(job),
                                   x0 + 34.0f, ry + 3.0f, 0.78f, {0.90f, 0.93f, 0.95f, 1.0f});
                renderer.draw_text(font, tex_font, std::to_string(sim.profession_count(job)),
                                   x0 + 188.0f, ry + 3.0f, 0.84f, {0.98f, 0.91f, 0.62f, 1.0f});
                if (r > 0) {
                    const float bx_m = (col == 0) ? 250.0f : 562.0f;
                    const float bx_p = (col == 0) ? 286.0f : 598.0f;
                    renderer.draw_rect(bx_m, ry + 3.0f, 28.0f, 22.0f, {0.24f, 0.24f, 0.28f, 0.95f});
                    renderer.draw_text(font, tex_font, "-", bx_m + 10.0f, ry + 1.0f, 0.84f, {1.0f, 0.95f, 0.95f, 1.0f});
                    renderer.draw_rect(bx_p, ry + 3.0f, 28.0f, 22.0f, {0.22f, 0.34f, 0.24f, 0.95f});
                    renderer.draw_text(font, tex_font, "+", bx_p + 9.0f, ry + 1.0f, 0.84f, {0.95f, 1.0f, 0.95f, 1.0f});
                }
            }
        }

        // 1b. Interactive Trading Post Dialog (K) — 5 Merchant Profiles + Seed/Livestock Unlocks + Custom Orders + Auto-Purchase
        if (st.show_trade) {
            chrome.draw_window(renderer, font_md, tex_font_md, 820.0f, 86.0f, 436.0f, 432.0f,
                               loc.get("gameDialogs", "TradingPost", "Trading Post") + " (K)",
                               false, true, static_cast<float>(st.mouse_x), static_cast<float>(st.mouse_y));

            const auto& tb = sim.trader_boat();
            const std::string status = tb.docked ? ("Barco: " + tb.merchant_name)
                                                 : (tb.active ? "Barco navegando no rio..." : ("Sementes:" + std::to_string(sim.unlocked_crop_count()) + "/8 Pomar:" + std::to_string(sim.unlocked_orchard_count()) + "/8"));
            renderer.draw_text(font, tex_font, status, 836.0f, 134.0f, 0.78f, {0.82f, 0.94f, 0.86f, 1.0f});

            const std::pair<std::string, int> offers[6] = {
                {"10 Lenha -> 40 Comida", tb.stock_food},
                {"10 Lenha -> 5 Pedra",   tb.stock_stone},
                {"10 Lenha -> 8 Ferro",   tb.stock_iron},
                {"10 Lenha -> 5 Ferram.", tb.stock_tools},
                {"10 Lenha -> 2 Casacos", tb.stock_coats},
                {"10 Lenha -> 10 Ervas",  tb.stock_herbs},
            };
            for (int r = 0; r < 6; ++r) {
                const float ry = 172.0f + static_cast<float>(r) * 32.0f;
                renderer.draw_text(font, tex_font, offers[r].first + " (Est:" + std::to_string(offers[r].second) + ")",
                                   836.0f, ry + 3.0f, 0.78f, {0.92f, 0.93f, 0.95f, 1.0f});
                renderer.draw_rect(1136.0f, ry + 1.0f, 104.0f, 26.0f,
                                   tb.docked ? bani::video::Color4{0.22f, 0.38f, 0.24f, 0.95f}
                                             : bani::video::Color4{0.20f, 0.20f, 0.22f, 0.80f});
                renderer.draw_text(font, tex_font, "Trocar", 1160.0f, ry + 3.0f, 0.78f, {0.96f, 1.0f, 0.95f, 1.0f});
            }
            renderer.draw_rect(838.0f, 378.0f, 192.0f, 32.0f, {0.22f, 0.32f, 0.44f, 0.95f});
            renderer.draw_text(font, tex_font, "Chamar Barco", 872.0f, 384.0f, 0.78f, {0.95f, 0.98f, 1.0f, 1.0f});

            renderer.draw_rect(1042.0f, 378.0f, 198.0f, 32.0f,
                               sim.auto_purchase() ? bani::video::Color4{0.22f, 0.42f, 0.24f, 0.96f}
                                                   : bani::video::Color4{0.22f, 0.22f, 0.26f, 0.92f});
            renderer.draw_text(font, tex_font, sim.auto_purchase() ? "Auto-Compra: ON" : "Auto-Compra: OFF", 1064.0f, 384.0f, 0.76f, {0.95f, 0.98f, 1.0f, 1.0f});

            static const char* ORD_NAMES[9] = {"Nenhum", "Comida", "Pedra", "Ferro", "Ferramentas", "Casacos", "Ervas", "Sementes", "Gado"};
            renderer.draw_rect(838.0f, 420.0f, 402.0f, 32.0f, {0.16f, 0.18f, 0.24f, 0.95f});
            renderer.draw_text(font, tex_font, std::string("Pedido (Order): ") + ORD_NAMES[sim.trade_order() % 9] + " (clique p/ mudar)", 852.0f, 426.0f, 0.76f, {0.98f, 0.92f, 0.64f, 1.0f});

            renderer.draw_rect(838.0f, 464.0f, 126.0f, 34.0f, {0.26f, 0.36f, 0.20f, 0.95f});
            renderer.draw_text(font, tex_font, "Sem. Lavoura", 846.0f, 471.0f, 0.72f, {0.95f, 1.0f, 0.92f, 1.0f});
            renderer.draw_rect(974.0f, 464.0f, 128.0f, 34.0f, {0.26f, 0.36f, 0.20f, 0.95f});
            renderer.draw_text(font, tex_font, "Muda Pomar", 986.0f, 471.0f, 0.72f, {0.95f, 1.0f, 0.92f, 1.0f});
            renderer.draw_rect(1112.0f, 464.0f, 128.0f, 34.0f, {0.36f, 0.28f, 0.18f, 0.95f});
            renderer.draw_text(font, tex_font, "Comprar Gado", 1120.0f, 471.0f, 0.72f, {1.0f, 0.96f, 0.90f, 1.0f});
        }

        // 2. Interactive Pause / Mods (.pkm) & Savegames (.sav) Dialog (Esc)
        if (st.show_menu) {
            if (st.request_rescan_saves) rescan_save_items();
            renderer.draw_rect(0.0f, 0.0f, 1280.0f, 720.0f, {0.0f, 0.0f, 0.0f, 0.48f});
            chrome.draw_window(renderer, font_md, tex_font_md, 130.0f, 88.0f, 1020.0f, 528.0f,
                               loc.get("mainMenu", "Title", "Banished") + " - " +
                               loc.get("mainMenu", "Mod", "Mods") + " & " + loc.get("mainMenu", "SaveGame", "Save"),
                               false, false, static_cast<float>(st.mouse_x), static_cast<float>(st.mouse_y));
            chrome.draw_button(renderer, font_sm, tex_font_sm, 940.0f, 92.0f, 158.0f, 24.0f,
                               loc.get("mainMenu", "NewGame", "New") + " (N)",
                               bani::video::ButtonState::Normal, 1.0f);

            // Left panel: .pkm Mods (with Load Order Up/Dn + Red Conflict Detection!)
            renderer.draw_text(font_sm, tex_font_sm, "Mods (.pkm) em WinData (clique p/ ativar, Up/Dn = prioridade):", 152.0f, 138.0f, 1.0f, {0.86f, 0.92f, 0.96f, 1.0f});
            const auto& all_mods = mod_mgr.mods();
            for (size_t i = 0; i < all_mods.size() && i < 12; ++i) {
                const float ry = 160.0f + static_cast<float>(i) * 30.0f;
                const auto& m = all_mods[i];
                const bani::video::Color4 row_bg = m.has_conflict
                    ? bani::video::Color4{0.46f, 0.14f, 0.14f, 0.94f}
                    : (m.enabled ? bani::video::Color4{0.18f, 0.34f, 0.22f, 0.92f}
                                 : bani::video::Color4{0.12f, 0.13f, 0.16f, 0.88f});
                renderer.draw_rect(152.0f, ry, 398.0f, 26.0f, row_bg);
                const std::string line = std::string(m.enabled ? "[ON]  " : "[OFF] ") +
                                         (m.name.empty() ? m.filename : m.name) +
                                         " (" + std::to_string(m.file_count) + "f)" +
                                         (m.has_conflict ? " [CONFLITO]" : "");
                renderer.draw_text(font_sm, tex_font_sm, line, 158.0f, ry + 5.0f, 1.0f,
                                   m.has_conflict ? bani::video::Color4{1.0f, 0.72f, 0.72f, 1.0f}
                                                  : (m.enabled ? bani::video::Color4{0.85f, 1.0f, 0.86f, 1.0f}
                                                               : bani::video::Color4{0.86f, 0.88f, 0.90f, 1.0f}));
                chrome.draw_button(renderer, font_sm, tex_font_sm, 554.0f, ry + 1.0f, 30.0f, 24.0f, "^", bani::video::ButtonState::Normal, 1.0f);
                chrome.draw_button(renderer, font_sm, tex_font_sm, 588.0f, ry + 1.0f, 30.0f, 24.0f, "v", bani::video::ButtonState::Normal, 1.0f);
            }
            renderer.draw_rect(152.0f, 552.0f, 188.0f, 42.0f, {0.24f, 0.38f, 0.22f, 0.96f});
            renderer.draw_text(font, tex_font, "Aplicar Mods", 184.0f, 562.0f, 0.90f, {0.96f, 1.0f, 0.94f, 1.0f});
            renderer.draw_rect(352.0f, 552.0f, 84.0f, 42.0f, {0.48f, 0.24f, 0.14f, 0.96f});
            renderer.draw_text(font, tex_font, "Fogo", 374.0f, 563.0f, 0.80f, {1.0f, 0.92f, 0.84f, 1.0f});
            renderer.draw_rect(444.0f, 552.0f, 88.0f, 42.0f, {0.30f, 0.30f, 0.38f, 0.96f});
            renderer.draw_text(font, tex_font, "Tornado", 454.0f, 563.0f, 0.78f, {0.92f, 0.94f, 1.0f, 1.0f});
            renderer.draw_rect(540.0f, 552.0f, 80.0f, 42.0f, {0.18f, 0.34f, 0.44f, 0.96f});
            renderer.draw_text(font, tex_font, "Barco", 556.0f, 563.0f, 0.80f, {0.92f, 0.98f, 1.0f, 1.0f});

            // Right panel: .sav Savegames + Real 172x128 Thumbnail Preview
            renderer.draw_text(font, tex_font, "Savegames (.sav v2 - Local & Banished):", 650.0f, 136.0f, 0.80f, {0.82f, 0.90f, 0.96f, 1.0f});
            for (size_t i = 0; i < st.save_items.size() && i < 7; ++i) {
                const float ry = 160.0f + static_cast<float>(i) * 32.0f;
                const bool sel = (static_cast<int>(i) == st.selected_save_idx);
                renderer.draw_rect(650.0f, ry, 478.0f, 28.0f,
                                   sel ? bani::video::Color4{0.34f, 0.30f, 0.16f, 0.95f}
                                       : bani::video::Color4{0.12f, 0.13f, 0.16f, 0.88f});
                const auto& si = st.save_items[i];
                const std::string sline = si.path.filename().string() + " - " + si.meta.town_name +
                                          " (" + std::to_string(si.meta.mods.size()) + " mods)";
                renderer.draw_text(font, tex_font, sline, 660.0f, ry + 4.0f, 0.78f, {0.95f, 0.93f, 0.85f, 1.0f});
            }

            if (st.selected_save_idx >= 0 && static_cast<size_t>(st.selected_save_idx) < st.save_items.size()) {
                const auto& sel_sv = st.save_items[static_cast<size_t>(st.selected_save_idx)];
                renderer.draw_rect(650.0f, 396.0f, 478.0f, 144.0f, {0.10f, 0.11f, 0.14f, 0.95f});
                if (sel_sv.thumb.valid()) {
                    renderer.draw_quad(sel_sv.thumb, 662.0f, 404.0f, 172.0f, 128.0f);
                }
                renderer.draw_text(font, tex_font, "Vila: " + sel_sv.meta.town_name, 848.0f, 412.0f, 0.88f, {0.98f, 0.90f, 0.65f, 1.0f});
                renderer.draw_text(font, tex_font, "Versao: .sav v" + std::to_string(sel_sv.meta.file_version), 848.0f, 442.0f, 0.80f, {0.86f, 0.90f, 0.94f, 1.0f});
                renderer.draw_text(font, tex_font, "Mods: " + std::to_string(sel_sv.meta.mods.size()), 848.0f, 468.0f, 0.80f, {0.86f, 0.90f, 0.94f, 1.0f});
                renderer.draw_text(font, tex_font, sel_sv.loadable_by_sim ? "Tipo: Reconstruido (Carregavel)" : "Tipo: Original Banished (Bloco 1 Carregavel!)",
                                   848.0f, 496.0f, 0.74f, {0.74f, 0.92f, 0.80f, 1.0f});
            }

            renderer.draw_rect(650.0f, 552.0f, 152.0f, 42.0f, {0.22f, 0.34f, 0.44f, 0.96f});
            renderer.draw_text(font, tex_font, "Salvar .sav", 674.0f, 562.0f, 0.88f, {0.95f, 0.98f, 1.0f, 1.0f});
            renderer.draw_rect(814.0f, 552.0f, 152.0f, 42.0f, {0.24f, 0.36f, 0.24f, 0.96f});
            renderer.draw_text(font, tex_font, "Carregar", 848.0f, 562.0f, 0.88f, {0.95f, 1.0f, 0.95f, 1.0f});
            renderer.draw_rect(978.0f, 552.0f, 150.0f, 42.0f, {0.46f, 0.18f, 0.18f, 0.96f});
            renderer.draw_text(font, tex_font, "Sair", 1032.0f, 562.0f, 0.88f, {1.0f, 0.94f, 0.94f, 1.0f});
        }

        // 3. New Game Configuration Dialog (N)
        if (st.show_new_game) {
            renderer.draw_rect(0.0f, 0.0f, 1280.0f, 720.0f, {0.0f, 0.0f, 0.0f, 0.50f});
            renderer.draw_rect(340.0f, 140.0f, 600.0f, 380.0f, {0.07f, 0.08f, 0.10f, 0.97f});
            renderer.draw_rect(340.0f, 140.0f, 600.0f, 44.0f, {0.16f, 0.14f, 0.11f, 0.98f});
            renderer.draw_text(font, tex_font, "Novo Jogo - Configuracao do Mapa (N)", 360.0f, 150.0f, 0.98f, {0.98f, 0.90f, 0.64f, 1.0f});
            renderer.draw_rect(902.0f, 148.0f, 30.0f, 28.0f, {0.46f, 0.16f, 0.16f, 0.95f});
            renderer.draw_text(font, tex_font, "X", 911.0f, 150.0f, 0.90f, {1.0f, 0.95f, 0.95f, 1.0f});

            static const char* CLIM[3] = {"Mild (Ameno)", "Fair (Equilibrado)", "Harsh (Rigoroso)"};
            static const char* DIFF[3] = {"Easy (Muitos Recursos)", "Medium (Padrao)", "Hard (Desafio)"};
            auto draw_opt = [&](float y, const char* lbl, const std::string& val) {
                renderer.draw_text(font, tex_font, lbl, 368.0f, y + 6.0f, 0.86f, {0.88f, 0.92f, 0.96f, 1.0f});
                renderer.draw_rect(540.0f, y, 340.0f, 36.0f, {0.16f, 0.19f, 0.24f, 0.95f});
                renderer.draw_text(font, tex_font, val, 560.0f, y + 6.0f, 0.86f, {0.98f, 0.92f, 0.68f, 1.0f});
            };
            draw_opt(200.0f, "Terreno:", st.new_game_cfg.terrain_style == bani::game::TerrainStyle::Valleys ? "Valleys (Vales)" : "Mountains (Montanhas)");
            const char* sz_lbl = (st.new_game_cfg.map_size == 256) ? "Small (256x256)"
                               : (st.new_game_cfg.map_size == 384) ? "Medium (384x384)"
                               : (st.new_game_cfg.map_size == 512) ? "Large (512x512)" : "Quick (96x96)";
            draw_opt(246.0f, "Tamanho:", sz_lbl);
            draw_opt(292.0f, "Clima:", CLIM[st.new_game_cfg.climate % 3]);
            draw_opt(338.0f, "Dificuldade:", DIFF[st.new_game_cfg.difficulty % 3]);
            draw_opt(384.0f, "Seed:", std::to_string(st.new_game_cfg.seed) + "  (clique para sortear)");

            renderer.draw_rect(500.0f, 452.0f, 280.0f, 44.0f, {0.22f, 0.40f, 0.24f, 0.96f});
            renderer.draw_text(font, tex_font, "Iniciar Nova Vila", 554.0f, 462.0f, 0.95f, {0.96f, 1.0f, 0.94f, 1.0f});
        }

        // 4. Phase 6: TownHall 5-Tab Statistics & Historical Graphs (B)
        if (st.show_townhall && !st.show_menu) {
            renderer.draw_rect(200.0f, 86.0f, 880.0f, 480.0f, {0.07f, 0.08f, 0.10f, 0.96f});
            renderer.draw_rect(200.0f, 86.0f, 880.0f, 38.0f, {0.16f, 0.14f, 0.11f, 0.98f});
            renderer.draw_text(font, tex_font, "Prefeitura (Town Hall) - Estatisticas & Graficos (B)", 218.0f, 94.0f, 0.92f, {0.98f, 0.90f, 0.64f, 1.0f});
            renderer.draw_rect(1044.0f, 94.0f, 28.0f, 24.0f, {0.42f, 0.16f, 0.16f, 0.95f});
            renderer.draw_text(font, tex_font, "X", 1052.0f, 95.0f, 0.85f, {1.0f, 0.92f, 0.92f, 1.0f});

            static const char* TH_TABS[5] = {"Overview", "Inventory", "Production", "Graphs", "Buildings/Nom."};
            for (int t = 0; t < 5; ++t) {
                const float tx = 216.0f + static_cast<float>(t) * 168.0f;
                renderer.draw_rect(tx, 130.0f, 162.0f, 32.0f,
                                   (st.townhall_tab == t) ? bani::video::Color4{0.42f, 0.34f, 0.16f, 0.96f}
                                                          : bani::video::Color4{0.14f, 0.15f, 0.19f, 0.92f});
                renderer.draw_text(font, tex_font, TH_TABS[t], tx + 14.0f, 136.0f, 0.78f, {0.96f, 0.94f, 0.84f, 1.0f});
            }
            if (st.townhall_tab == 0) {
                int kids = 0;
                for (const auto& c : sim.citizens()) if (c.age < 10.0f) ++kids;
                renderer.draw_text(font, tex_font, "Populacao: " + std::to_string(sim.citizens().size()) +
                                   " (Criancas:" + std::to_string(kids) + " Estudantes:" + std::to_string(sim.student_count()) +
                                   " Educados:" + std::to_string(sim.educated_count()) + ")", 224.0f, 182.0f, 0.82f, {0.90f, 0.94f, 0.92f, 1.0f});
                renderer.draw_text(font, tex_font, "Capacidade Residencial: " + std::to_string(sim.total_housing_capacity()) +
                                   " | Edificios Prontos: " + std::to_string(sim.completed_building_count()), 224.0f, 218.0f, 0.82f, {0.88f, 0.92f, 0.94f, 1.0f});
                renderer.draw_text(font, tex_font, "Dieta Balanceada: " + std::to_string(sim.diet_variety_count()) +
                                   "/4 grupos | Conquistas: " + std::to_string(sim.unlocked_achievement_count()) + "/" +
                                   std::to_string(sim.achievements().size()), 224.0f, 254.0f, 0.82f, {0.96f, 0.90f, 0.65f, 1.0f});
            } else if (st.townhall_tab == 1) {
                renderer.draw_text(font, tex_font, "Alimentos (" + std::to_string(res.food) + "): Prot=" + std::to_string(res.food_protein) +
                                   " Graos=" + std::to_string(res.food_grain) + " Veg=" + std::to_string(res.food_vegetable) +
                                   " Frutas=" + std::to_string(res.food_fruit), 224.0f, 182.0f, 0.80f, {0.90f, 0.95f, 0.88f, 1.0f});
                renderer.draw_text(font, tex_font, "Materiais: Madeira=" + std::to_string(res.logs) + " Pedra=" + std::to_string(res.stone) +
                                   " Ferro=" + std::to_string(res.iron) + " Carvao=" + std::to_string(res.coal) + " Lenha=" + std::to_string(res.firewood),
                                   224.0f, 218.0f, 0.80f, {0.88f, 0.92f, 0.94f, 1.0f});
                renderer.draw_text(font, tex_font, "Equipamentos: Ferram.Ferro=" + std::to_string(res.iron_tools) + " Aco=" + std::to_string(res.steel_tools) +
                                   " | Casacos Couro=" + std::to_string(res.leather_coats) + " La=" + std::to_string(res.wool_coats) +
                                   " Quente=" + std::to_string(res.warm_coats), 224.0f, 254.0f, 0.78f, {0.92f, 0.90f, 0.82f, 1.0f});
                renderer.draw_text(font, tex_font, "Outros: Ervas=" + std::to_string(res.herbs) + " La=" + std::to_string(res.wool) +
                                   " Couro=" + std::to_string(res.leather) + " Cerveja(Ale)=" + std::to_string(res.ale),
                                   224.0f, 290.0f, 0.80f, {0.88f, 0.92f, 0.94f, 1.0f});
            } else if (st.townhall_tab == 2) {
                const auto& cf = sim.current_year_flow();
                const auto& pf = sim.prev_year_flow();
                renderer.draw_text(font, tex_font, "Fluxo Ano Atual: Comida +" + std::to_string(cf.food_produced) + " / -" + std::to_string(cf.food_used) +
                                   " | Ferram +" + std::to_string(cf.tools_produced) + " | Casacos +" + std::to_string(cf.coats_produced),
                                   224.0f, 182.0f, 0.80f, {0.90f, 0.96f, 0.88f, 1.0f});
                renderer.draw_text(font, tex_font, "Fluxo Ano Anterior: Comida +" + std::to_string(pf.food_produced) + " / -" + std::to_string(pf.food_used) +
                                   " | Ferram +" + std::to_string(pf.tools_produced) + " | Casacos +" + std::to_string(pf.coats_produced),
                                   224.0f, 222.0f, 0.80f, {0.84f, 0.88f, 0.92f, 1.0f});
            } else if (st.townhall_tab == 3) {
                renderer.draw_text(font, tex_font, "Historico (ate 100 anos) - Verde=Comida | Ouro=Populacao | Azul=Lenha", 224.0f, 174.0f, 0.78f, {0.96f, 0.92f, 0.72f, 1.0f});
                renderer.draw_rect(224.0f, 206.0f, 830.0f, 320.0f, {0.04f, 0.05f, 0.07f, 0.92f});
                const auto& hist = sim.history();
                const size_t n = std::min<size_t>(hist.size(), 40);
                if (n > 0) {
                    const float slot_w = 810.0f / static_cast<float>(std::max<size_t>(1, n));
                    for (size_t i = 0; i < n; ++i) {
                        const auto& hs = hist[hist.size() - n + i];
                        const float x = 234.0f + static_cast<float>(i) * slot_w;
                        const float h_food = std::min(300.0f, static_cast<float>(hs.food) * 0.20f);
                        const float h_pop  = std::min(300.0f, static_cast<float>(hs.population) * 5.0f);
                        const float h_fw   = std::min(300.0f, static_cast<float>(hs.firewood) * 0.60f);
                        renderer.draw_rect(x, 520.0f - h_food, std::max(3.0f, slot_w * 0.28f), h_food, {0.28f, 0.76f, 0.36f, 0.90f});
                        renderer.draw_rect(x + slot_w * 0.30f, 520.0f - h_pop, std::max(3.0f, slot_w * 0.28f), h_pop, {0.96f, 0.80f, 0.26f, 0.95f});
                        renderer.draw_rect(x + slot_w * 0.60f, 520.0f - h_fw, std::max(3.0f, slot_w * 0.28f), h_fw, {0.34f, 0.62f, 0.92f, 0.90f});
                    }
                }
            } else {
                renderer.draw_text(font, tex_font, "Total de Estruturas: " + std::to_string(sim.buildings().size()) +
                                   " | Nomades aguardando: " + std::to_string(sim.pending_nomads()), 224.0f, 182.0f, 0.84f, {0.94f, 0.92f, 0.84f, 1.0f});
                renderer.draw_rect(220.0f, 506.0f, 180.0f, 38.0f, {0.22f, 0.38f, 0.24f, 0.95f});
                renderer.draw_text(font, tex_font, "Aceitar Nomades", 240.0f, 515.0f, 0.80f, {0.95f, 1.0f, 0.95f, 1.0f});
                renderer.draw_rect(420.0f, 506.0f, 180.0f, 38.0f, {0.46f, 0.18f, 0.18f, 0.95f});
                renderer.draw_text(font, tex_font, "Recusar Nomades", 438.0f, 515.0f, 0.80f, {1.0f, 0.94f, 0.94f, 1.0f});
            }
        }

        // 5. Phase 6: Editable Resource Limits Window (I)
        if (st.show_limits && !st.show_menu) {
            renderer.draw_rect(360.0f, 100.0f, 560.0f, 410.0f, {0.07f, 0.08f, 0.10f, 0.96f});
            renderer.draw_rect(360.0f, 100.0f, 560.0f, 38.0f, {0.16f, 0.14f, 0.11f, 0.98f});
            renderer.draw_text(font, tex_font, "Limites de Producao - UtilityLimits (I)", 378.0f, 108.0f, 0.90f, {0.98f, 0.90f, 0.64f, 1.0f});
            renderer.draw_rect(884.0f, 108.0f, 28.0f, 24.0f, {0.42f, 0.16f, 0.16f, 0.95f});
            renderer.draw_text(font, tex_font, "X", 892.0f, 109.0f, 0.85f, {1.0f, 0.92f, 0.92f, 1.0f});

            const auto& L = sim.limits();
            const std::pair<const char*, int> rows[10] = {
                {"Food (Comida)", L.food}, {"Logs (Madeira)", L.logs}, {"Stone (Pedra)", L.stone},
                {"Iron (Ferro)", L.iron}, {"Coal (Carvao)", L.coal}, {"Firewood (Lenha)", L.firewood},
                {"Tools (Ferram.)", L.tools}, {"Coats (Casacos)", L.coats}, {"Herbs (Ervas)", L.herbs}, {"Ale (Cerveja)", L.ale}
            };
            for (int r = 0; r < 10; ++r) {
                const float ry = 152.0f + static_cast<float>(r) * 32.0f;
                renderer.draw_text(font, tex_font, rows[r].first, 380.0f, ry + 4.0f, 0.80f, {0.90f, 0.93f, 0.95f, 1.0f});
                renderer.draw_text(font, tex_font, std::to_string(rows[r].second), 680.0f, ry + 4.0f, 0.84f, {0.98f, 0.92f, 0.62f, 1.0f});
                renderer.draw_rect(770.0f, ry + 2.0f, 42.0f, 24.0f, {0.30f, 0.22f, 0.22f, 0.95f});
                renderer.draw_text(font, tex_font, "-", 786.0f, ry + 2.0f, 0.84f, {1.0f, 0.95f, 0.95f, 1.0f});
                renderer.draw_rect(824.0f, ry + 2.0f, 42.0f, 24.0f, {0.22f, 0.34f, 0.24f, 0.95f});
                renderer.draw_text(font, tex_font, "+", 839.0f, ry + 2.0f, 0.84f, {0.95f, 1.0f, 0.95f, 1.0f});
            }
        }

        // 6. Phase 6: Options Menu & 4 Tutorials (O)
        if (st.show_options && !st.show_menu) {
            renderer.draw_rect(320.0f, 100.0f, 640.0f, 430.0f, {0.07f, 0.08f, 0.10f, 0.96f});
            renderer.draw_rect(320.0f, 100.0f, 640.0f, 38.0f, {0.16f, 0.14f, 0.11f, 0.98f});
            renderer.draw_text(font, tex_font, "Opcoes (Audio, Video, Auto-Save & Tutoriais) (O)", 338.0f, 108.0f, 0.88f, {0.98f, 0.90f, 0.64f, 1.0f});
            renderer.draw_rect(924.0f, 108.0f, 28.0f, 24.0f, {0.42f, 0.16f, 0.16f, 0.95f});
            renderer.draw_text(font, tex_font, "X", 932.0f, 109.0f, 0.85f, {1.0f, 0.92f, 0.92f, 1.0f});

            auto draw_cfg = [&](float y, const char* lbl, const std::string& val) {
                renderer.draw_text(font, tex_font, lbl, 344.0f, y + 4.0f, 0.80f, {0.88f, 0.92f, 0.96f, 1.0f});
                renderer.draw_rect(560.0f, y, 360.0f, 32.0f, {0.16f, 0.19f, 0.24f, 0.95f});
                renderer.draw_text(font, tex_font, val, 580.0f, y + 5.0f, 0.80f, {0.98f, 0.92f, 0.68f, 1.0f});
            };
            draw_cfg(156.0f, "Volume Master:", std::to_string(static_cast<int>(audio.channel_volume(bani::audio::AudioChannel::Master) * 100.0f)) + "%");
            draw_cfg(198.0f, "Volume Musica:", std::to_string(static_cast<int>(audio.channel_volume(bani::audio::AudioChannel::Music) * 100.0f)) + "%");
            draw_cfg(240.0f, "Volume SFX:", std::to_string(static_cast<int>(audio.channel_volume(bani::audio::AudioChannel::Sfx) * 100.0f)) + "%");
            draw_cfg(282.0f, "Volume Ambiente:", std::to_string(static_cast<int>(audio.channel_volume(bani::audio::AudioChannel::Ambient) * 100.0f)) + "%");
            draw_cfg(324.0f, "Temperatura:", st.use_fahrenheit ? "Fahrenheit (F)" : "Celsius (C)");
            draw_cfg(366.0f, "Sombras PCF 3D:", st.shadows_enabled ? "Ativadas (ON)" : "Desativadas (OFF)");
            draw_cfg(408.0f, "Auto-Save:", st.autosave_interval_min == 0 ? "Desativado" : ("A cada " + std::to_string(st.autosave_interval_min) + " min"));

            static const char* TUT_BTNS[4] = {"Tut 1: Inicio", "Tut 2: Sobrev.", "Tut 3: Comida", "Tut 4: Comerc."};
            for (int t = 0; t < 4; ++t) {
                const float bx = 340.0f + static_cast<float>(t) * 150.0f;
                renderer.draw_rect(bx, 464.0f, 142.0f, 38.0f, {0.22f, 0.34f, 0.24f, 0.95f});
                renderer.draw_text(font, tex_font, TUT_BTNS[t], bx + 12.0f, 473.0f, 0.74f, {0.95f, 1.0f, 0.95f, 1.0f});
            }
        }

        // 7. Phase 6: 36 Achievements Gallery (V)
        if (st.show_achievements && !st.show_menu) {
            renderer.draw_rect(200.0f, 86.0f, 880.0f, 494.0f, {0.07f, 0.08f, 0.10f, 0.96f});
            renderer.draw_rect(200.0f, 86.0f, 880.0f, 38.0f, {0.16f, 0.14f, 0.11f, 0.98f});
            renderer.draw_text(font, tex_font, "Conquistas Banished (" + std::to_string(sim.unlocked_achievement_count()) + "/" +
                               std::to_string(sim.achievements().size()) + ") (V)", 218.0f, 94.0f, 0.90f, {0.98f, 0.90f, 0.64f, 1.0f});
            renderer.draw_rect(1044.0f, 94.0f, 28.0f, 24.0f, {0.42f, 0.16f, 0.16f, 0.95f});
            renderer.draw_text(font, tex_font, "X", 1052.0f, 95.0f, 0.85f, {1.0f, 0.92f, 0.92f, 1.0f});
            const auto& achs = sim.achievements();
            for (size_t i = 0; i < achs.size() && i < 36; ++i) {
                const int col = static_cast<int>(i) / 18;
                const int row = static_cast<int>(i) % 18;
                const float ax = 216.0f + static_cast<float>(col) * 428.0f;
                const float ay = 132.0f + static_cast<float>(row) * 24.0f;
                renderer.draw_text(font, tex_font, std::string(achs[i].unlocked ? "[OK] " : "[  ] ") + achs[i].title,
                                   ax, ay, 0.70f,
                                   achs[i].unlocked ? bani::video::Color4{0.62f, 0.98f, 0.56f, 1.0f}
                                                    : bani::video::Color4{0.76f, 0.78f, 0.82f, 1.0f});
            }
        }

        // 8. Phase 6: Help Encyclopedia (F1)
        if (st.show_help && !st.show_menu) {
            renderer.draw_rect(220.0f, 86.0f, 840.0f, 474.0f, {0.07f, 0.08f, 0.10f, 0.96f});
            renderer.draw_rect(220.0f, 86.0f, 840.0f, 38.0f, {0.16f, 0.14f, 0.11f, 0.98f});
            renderer.draw_text(font, tex_font, "Enciclopedia & Ajuda Banished (F1)", 238.0f, 94.0f, 0.90f, {0.98f, 0.90f, 0.64f, 1.0f});
            renderer.draw_rect(1024.0f, 94.0f, 28.0f, 24.0f, {0.42f, 0.16f, 0.16f, 0.95f});
            renderer.draw_text(font, tex_font, "X", 1032.0f, 95.0f, 0.85f, {1.0f, 0.92f, 0.92f, 1.0f});
            for (size_t i = 0; i < st.help_topics.size(); ++i) {
                renderer.draw_text(font, tex_font, std::to_string(i + 1) + ". " + st.help_topics[i],
                                   244.0f, 140.0f + static_cast<float>(i) * 34.0f, 0.82f, {0.90f, 0.94f, 0.96f, 1.0f});
            }
        }

        // 9. Active Tutorial Goal Tracker Banner
        if (sim.tutorial().active && !st.show_menu) {
            renderer.draw_rect(16.0f, 76.0f, 520.0f, 54.0f, {0.08f, 0.12f, 0.16f, 0.92f});
            renderer.draw_rect(16.0f, 76.0f, 520.0f, 2.0f, {0.96f, 0.82f, 0.30f, 0.95f});
            renderer.draw_text(font, tex_font, sim.tutorial().scenario_title, 26.0f, 82.0f, 0.78f, {0.98f, 0.90f, 0.56f, 1.0f});
            renderer.draw_text(font, tex_font, sim.tutorial().step_goal, 26.0f, 104.0f, 0.74f, {0.90f, 0.96f, 0.92f, 1.0f});
        }

        // 10. Authentic Banished Startup Main Menu (Dialog\MainMenu floating over live orbiting 3D village!)
        if (st.on_title_screen && !st.show_menu && !st.show_new_game && !st.show_options && !st.show_achievements) {
            renderer.draw_rect(0.0f, 0.0f, 1280.0f, 720.0f, {0.0f, 0.0f, 0.0f, 0.24f});
            const std::string title = loc.get("mainMenu", "Title", "Banished");
            const float tw = bani::video::D3D11Renderer::measure_text_width(font_lg, title, 1.35f);
            // Subtle shadow + rich gold Banished title
            renderer.draw_text(font_lg, tex_font_lg, title, (1280.0f - tw) * 0.5f + 3.0f, 118.0f + 3.0f, 1.35f, {0.04f, 0.03f, 0.02f, 0.90f});
            renderer.draw_text(font_lg, tex_font_lg, title, (1280.0f - tw) * 0.5f, 118.0f, 1.35f, {0.98f, 0.82f, 0.24f, 1.0f});

            chrome.draw_panel(renderer, 490.0f, 248.0f, 300.0f, 404.0f, bani::video::PanelStyle::Dialog);
            const std::string labels[7] = {
                loc.get("mainMenu", "NewGame", "New"),
                loc.get("mainMenu", "Resume", "Resume"),
                loc.get("mainMenu", "LoadGame", "Load"),
                loc.get("mainMenu", "Tutorial", "Tutorial"),
                loc.get("mainMenu", "Achievement", "Achievements"),
                loc.get("mainMenu", "Mod", "Mods"),
                loc.get("mainMenu", "Options", "Options"),
            };
            for (int i = 0; i < 7; ++i) {
                const float by = 268.0f + static_cast<float>(i) * 46.0f;
                const bool hov = (st.mouse_x >= 516 && st.mouse_x <= 764 && st.mouse_y >= by && st.mouse_y <= by + 38.0f);
                chrome.draw_button(renderer, font_md, tex_font_md, 516.0f, by, 248.0f, 38.0f,
                                   labels[i], hov ? bani::video::ButtonState::Hover : bani::video::ButtonState::Normal, 1.0f);
            }
            const bool qhov = (st.mouse_x >= 516 && st.mouse_x <= 764 && st.mouse_y >= 596 && st.mouse_y <= 634);
            chrome.draw_button(renderer, font_md, tex_font_md, 516.0f, 596.0f, 248.0f, 38.0f,
                               loc.get("mainMenu", "Quit", "Quit"),
                               qhov ? bani::video::ButtonState::Hover : bani::video::ButtonState::Normal, 1.0f);
        }

        renderer.end_frame(!smoke_test);
    };

    if (smoke_test) {
        st.show_professions = true;
        st.show_paths = true;
        st.show_menu = false;
        st.hovered_toolbar_idx = 0;
        sim.tick(2.0f);
        render_frame(0.016f);
        std::cout << "[OK] Playable Village v7 Smoke Test: "
                  << applied_templates << " templates applied, "
                  << loaded_achievements << " achievements, "
                  << bicon_sheet.sprites().size() << "+" << cicon_sheet.sprites().size() << " status icons, "
                  << citizen_anims.clips().size() << " citizen anim clips, "
                  << mod_mgr.mods().size() << " .pkm mods discovered (" << enabled_mods.size() << " enabled), "
                  << st.save_items.size() << " .sav files previewed, "
                  << "rendered on " << renderer.adapter_name() << " | Audio: " << (audio_ok ? "yes" : "no") << "\n";
        return 0;
    }

    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&st));
    ShowWindow(hwnd, SW_SHOW);

    // Phase 3 Dynamic 16-Track Seasonal/Event Music Playlist + Spatial 3D Ambient Loops
    static const char* WINTER_TRACKS[] = {
        "Audio\\Music\\Snowfall_music.crs", "Audio\\Music\\IceStorm_music.crs", "Audio\\Music\\ShiveringPines_music.crs"
    };
    static const char* AUTUMN_TRACKS[] = {
        "Audio\\Music\\Wheat_music.crs", "Audio\\Music\\Gatherers_music.crs", "Audio\\Music\\Tailor_music.crs"
    };
    static const char* SUMMER_TRACKS[] = {
        "Audio\\Music\\Awesomer_music.crs", "Audio\\Music\\CalmWaters_music.crs", "Audio\\Music\\Mountain_music.crs",
        "Audio\\Music\\Blacksmith_music.crs", "Audio\\Music\\Interlude_music.crs", "Audio\\Music\\Zoom_music.crs"
    };
    size_t playlist_cursor = 0;
    auto pick_music_track = [&]() -> const char* {
        if (st.show_menu || st.on_title_screen) return "Audio\\Music\\Menu_music.crs";
        if (sim.sick_count() > 0) return "Audio\\Music\\Outbreak_music.crs";
        if (sim.trader_boat().docked) return "Audio\\Music\\Merchant_music.crs";
        if (sim.is_winter()) return WINTER_TRACKS[playlist_cursor % 3];
        if (sim.is_autumn()) return AUTUMN_TRACKS[playlist_cursor % 3];
        return SUMMER_TRACKS[playlist_cursor % 6];
    };

    if (audio_ok) {
        if (!music.audio_data().empty()) {
            st.current_music_track = "Audio\\Music\\Awesomer_music.crs";
            audio.play_tagged("music", music, bani::audio::AudioChannel::Music, false, 1.0f);
        }
        if (!sfx_river.audio_data().empty()) audio.play_tagged("ambient_river", sfx_river, bani::audio::AudioChannel::Ambient, true, 0.0f);
        if (!sfx_wind.audio_data().empty())  audio.play_tagged("ambient_wind",  sfx_wind,  bani::audio::AudioChannel::Ambient, true, 0.0f);
        if (!sfx_crowd.audio_data().empty()) audio.play_tagged("ambient_crowd", sfx_crowd, bani::audio::AudioChannel::Ambient, true, 0.0f);
        if (!sfx_rain.audio_data().empty())  audio.play_tagged("ambient_rain",  sfx_rain,  bani::audio::AudioChannel::Ambient, true, 0.0f);
        if (!sfx_fire.audio_data().empty())  audio.play_tagged("ambient_fire",  sfx_fire,  bani::audio::AudioChannel::Ambient, true, 0.0f);
        if (!sfx_tornado.audio_data().empty()) audio.play_tagged("ambient_tornado", sfx_tornado, bani::audio::AudioChannel::Ambient, true, 0.0f);
    }

    float sfx_work_timer = 0.0f;
    float sfx_animal_timer = 0.0f;
    int prev_fires = 0;
    int prev_sick = 0;
    int prev_nomads = 0;
    bool prev_tornado = false;
    uint32_t sfx_rng = 42u;

    auto last = std::chrono::steady_clock::now();
    MSG msg{};
    bool running = true;
    while (running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::min(0.1f, std::chrono::duration<float>(now - last).count());
        last = now;

        const float pan_spd = st.cam_dist * 0.75f * dt;
        const float fwd_x = -std::cos(st.cam_yaw);
        const float fwd_y = -std::sin(st.cam_yaw);
        const float right_x = -fwd_y;
        const float right_y = fwd_x;

        bool manual_pan = false;
        if (GetAsyncKeyState('W') & 0x8000 || GetAsyncKeyState(VK_UP) & 0x8000) {
            st.cam_x += fwd_x * pan_spd;
            st.cam_y += fwd_y * pan_spd;
            manual_pan = true;
        }
        if (GetAsyncKeyState('S') & 0x8000 || GetAsyncKeyState(VK_DOWN) & 0x8000) {
            st.cam_x -= fwd_x * pan_spd;
            st.cam_y -= fwd_y * pan_spd;
            manual_pan = true;
        }
        if (GetAsyncKeyState('A') & 0x8000 || GetAsyncKeyState(VK_LEFT) & 0x8000) {
            st.cam_x -= right_x * pan_spd;
            st.cam_y -= right_y * pan_spd;
            manual_pan = true;
        }
        if (GetAsyncKeyState('D') & 0x8000 || GetAsyncKeyState(VK_RIGHT) & 0x8000) {
            st.cam_x += right_x * pan_spd;
            st.cam_y += right_y * pan_spd;
            manual_pan = true;
        }
        if (manual_pan) st.follow_citizen_id = 0;
        if (st.follow_citizen_id != 0) {
            if (const auto* fc = sim.find_citizen_by_id(st.follow_citizen_id)) {
                st.cam_x += (fc->pos.x - st.cam_x) * std::min(1.0f, dt * 8.0f);
                st.cam_y += (fc->pos.y - st.cam_y) * std::min(1.0f, dt * 8.0f);
            } else {
                st.follow_citizen_id = 0;
            }
        }
        if (GetAsyncKeyState('Q') & 0x8000) st.cam_yaw -= 1.4f * dt;
        if (GetAsyncKeyState('E') & 0x8000) st.cam_yaw += 1.4f * dt;
        if ((GetAsyncKeyState(VK_PRIOR) & 0x8000) || (GetAsyncKeyState('Z') & 0x8000)) {
            st.cam_pitch = std::clamp(st.cam_pitch + 1.0f * dt, 0.22f, 1.38f);
        }
        if ((GetAsyncKeyState(VK_NEXT) & 0x8000) || (GetAsyncKeyState('X') & 0x8000)) {
            st.cam_pitch = std::clamp(st.cam_pitch - 1.0f * dt, 0.22f, 1.38f);
        }

        st.cam_x = std::clamp(st.cam_x, 6.0f, static_cast<float>(sim.terrain().width() - 6));
        st.cam_y = std::clamp(st.cam_y, 6.0f, static_cast<float>(sim.terrain().height() - 6));

        if (!st.paused) {
            sim.tick(dt * st.sim_speed);
            if (st.autosave_interval_min > 0) {
                st.autosave_timer += dt;
                if (st.autosave_timer >= static_cast<float>(st.autosave_interval_min * 60)) {
                    st.autosave_timer = 0.0f;
                    const std::filesystem::path auto_path = R"(D:\projects\bani\04_dumps\AutoSave.sav)";
                    if (sim.save_banished_sav(auto_path, enabled_mods)) {
                        set_banner(st, "Auto-Save concluido (AutoSave.sav)!");
                    }
                }
            }
        }

        // Update Phase 3 Dynamic Audio (Playlist + Spatial Ambient + Positional Tool/Animal SFX + Alerts)
        if (audio_ok) {
            audio.update();
            if (st.music_on && !audio.is_tagged_playing("music")) {
                ++playlist_cursor;
                const char* next_track = pick_music_track();
                if (music.load(vfs, next_track, true)) {
                    st.current_music_track = next_track;
                    audio.play_tagged("music", music, bani::audio::AudioChannel::Music, false, 1.0f);
                }
            }

            // Spatial Ambient Gains: River proximity, Wind altitude, Village Crowd density, Rain, Fire, Tornado
            float min_water_d2 = 9999.0f;
            const int ctx = static_cast<int>(st.cam_x);
            const int cty = static_cast<int>(st.cam_y);
            for (int dy = -16; dy <= 16; dy += 2) {
                for (int dx = -16; dx <= 16; dx += 2) {
                    if (sim.terrain().tile(ctx + dx, cty + dy) == bani::game::TileState::Water) {
                        const float d2 = static_cast<float>(dx * dx + dy * dy);
                        if (d2 < min_water_d2) min_water_d2 = d2;
                    }
                }
            }
            const float river_vol = std::clamp(1.0f - std::sqrt(min_water_d2) / 18.0f, 0.0f, 1.0f) * 0.65f;
            const float wind_vol = std::clamp((st.cam_dist - 14.0f) / 42.0f, 0.08f, 0.65f);
            int near_pop = 0;
            for (const auto& c : sim.citizens()) {
                const float dx = c.pos.x - st.cam_x;
                const float dy = c.pos.y - st.cam_y;
                if (dx * dx + dy * dy < 22.0f * 22.0f) ++near_pop;
            }
            const float crowd_vol = std::clamp(static_cast<float>(near_pop) / 30.0f, 0.0f, 0.45f);
            const float rain_vol = sim.is_raining() ? (sim.rain_intensity() * 0.75f) : 0.0f;
            const float fire_vol = (sim.burning_building_count() > 0) ? 0.70f : 0.0f;
            float tornado_vol = 0.0f;
            if (sim.tornado().active) {
                const float dx = sim.tornado().x - st.cam_x;
                const float dy = sim.tornado().y - st.cam_y;
                tornado_vol = std::clamp(1.0f - std::sqrt(dx * dx + dy * dy) / 45.0f, 0.15f, 0.90f);
            }
            audio.set_tagged_volume("ambient_river", river_vol);
            audio.set_tagged_volume("ambient_wind", wind_vol);
            audio.set_tagged_volume("ambient_crowd", crowd_vol);
            audio.set_tagged_volume("ambient_rain", rain_vol);
            audio.set_tagged_volume("ambient_fire", fire_vol);
            audio.set_tagged_volume("ambient_tornado", tornado_vol);

            // Alert / Warning UI SFX on critical village events
            if (sim.burning_building_count() > prev_fires || (sim.tornado().active && !prev_tornado)) {
                audio.play_ui(sfx_alert, 0.75f);
            } else if (sim.sick_count() > prev_sick || sim.pending_nomads() > prev_nomads) {
                audio.play_ui(sfx_warning, 0.68f);
            }
            prev_fires = sim.burning_building_count();
            prev_sick = sim.sick_count();
            prev_nomads = sim.pending_nomads();
            prev_tornado = sim.tornado().active;

            // Positional 3D Tool SFX (Axe, Hammer, PickAxe, Saw, Hoe, Anvil) & Animal SFX (Cow, Sheep, Chicken)
            if (!st.paused) {
                sfx_work_timer += dt;
                sfx_animal_timer += dt;
                if (sfx_work_timer >= 0.85f) {
                    sfx_work_timer = 0.0f;
                    for (const auto& c : sim.citizens()) {
                        if (c.task != bani::game::CitizenTask::Building &&
                            c.task != bani::game::CitizenTask::Harvesting &&
                            c.task != bani::game::CitizenTask::Working) continue;
                        const float dx = c.pos.x - st.cam_x;
                        const float dy = c.pos.y - st.cam_y;
                        const float dist = std::sqrt(dx * dx + dy * dy);
                        if (dist > 28.0f) continue;
                        size_t tool_idx = 0; // AxeChop default
                        if (c.task == bani::game::CitizenTask::Building) tool_idx = 1; // Hammer
                        else if (c.job == bani::game::CitizenJob::Miner || c.job == bani::game::CitizenJob::Stonecutter) tool_idx = 2; // PickAxe
                        else if (c.job == bani::game::CitizenJob::Woodcutter) tool_idx = 3; // Saw
                        else if (c.job == bani::game::CitizenJob::Farmer) tool_idx = 4; // Hoe
                        else if (c.job == bani::game::CitizenJob::Blacksmith) tool_idx = 5; // Anvil
                        if (!sfx_tools[tool_idx].empty()) {
                            sfx_rng = sfx_rng * 1664525u + 1013904223u;
                            const auto& clip = sfx_tools[tool_idx][sfx_rng % sfx_tools[tool_idx].size()];
                            audio.play_sfx_3d(clip, dist, 28.0f, 0.50f);
                            break;
                        }
                    }
                }
                if (sfx_animal_timer >= 3.2f) {
                    sfx_animal_timer = 0.0f;
                    for (const auto& a : sim.livestock()) {
                        const float dx = a.pos.x - st.cam_x;
                        const float dy = a.pos.y - st.cam_y;
                        const float dist = std::sqrt(dx * dx + dy * dy);
                        if (dist < 26.0f && a.species < 3 && !sfx_animals[a.species].empty()) {
                            sfx_rng = sfx_rng * 1664525u + 1013904223u;
                            const auto& clip = sfx_animals[a.species][sfx_rng % sfx_animals[a.species].size()];
                            audio.play_sfx_3d(clip, dist, 26.0f, 0.48f);
                            break;
                        }
                    }
                }
            }
        }
        if (st.request_quit) {
            running = false;
            continue;
        }
        if (st.on_title_screen) {
            st.cam_yaw += dt * 0.14f;
        }
        render_frame(dt);
    }

    audio.shutdown();
    renderer.shutdown();
    return 0;
}
