#include "asset/animation_group.h"
#include "asset/font.h"
#include "asset/graphics_mesh.h"
#include "asset/image_buffer.h"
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
    bani::video::GpuTexture diffuse;
    bani::video::GpuTexture ao;
    bool has_billboards = false;
    bool is_skinned = false;
    bool has_roof_snow = false;
    bool loaded = false;
};

bool load_render_model(const bani::io::VirtualFS& vfs,
                       bani::video::D3D11Renderer& renderer,
                       const std::string& mesh_path,
                       RenderModel& out) {
    if (mesh_path.empty()) return false;
    if (!out.raw_mesh.load(vfs, mesh_path)) return false;
    if (!renderer.create_mesh(out.raw_mesh, out.mesh, 0)) return false;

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
    TogglePause = 2,
    SpeedNormal = 3,
    SpeedFast = 4,
    CamBookmark = 5,
    ToggleProfessions = 6,
    ToggleMenu = 7,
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

    bool build_mode = false;
    bool harvest_mode = false;
    bani::game::BuildingType selected_build = bani::game::BuildingType::WoodHouse;
    int build_rot = 0;
    uint8_t build_variant = 0; // Cycles WoodHouse1/2/3 or Wheat/Corn via 'F'

    bool lmb_area_drag = false;
    int drag_start_mx = 0;
    int drag_start_my = 0;
    int drag_start_tx = 0;
    int drag_start_ty = 0;

    bool paused = false;
    float sim_speed = 1.0f;
    bool music_on = true;

    // Interactive Banished in-game dialogs (F2 Professions + K Trade + Esc Mods/Saves/Disasters Menu)
    bool show_professions = false;
    bool show_trade = false;
    bool show_menu = false;
    int selected_save_idx = 0;
    bool request_rescan_saves = false;
    bool request_rebuild_terrain = false;
    std::vector<SaveListItem> save_items;

    std::vector<ToolbarButton> toolbar;
    int hovered_toolbar_idx = -1;

    bani::game::RayHit hover_hit{};
    std::string status_banner = "Banished Reconstructed | [F2] Profissoes | [Esc] Mods & Saves | [MMB] Girar | [R/T] Rotacao | [F] Variante";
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
    st.selected_build = bt;
    if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
    if (st.sim) {
        const auto& sp = st.sim->spec(bt);
        std::string msg = std::string("Construir: ") + sp.name +
                          " (Logs:" + std::to_string(sp.cost_logs) +
                          " Stone:" + std::to_string(sp.cost_stone) +
                          " Iron:" + std::to_string(sp.cost_iron) + ")";
        if (bt == bani::game::BuildingType::WoodHouse) {
            msg += " | [R/T] Girar  [F] Modelo " + std::to_string(static_cast<int>(st.build_variant) + 1) + "/3";
        } else if (bt == bani::game::BuildingType::DirtRoad) {
            msg += " | Arraste com Botao Esquerdo para tracar estrada";
        } else {
            msg += " | [R/T] Girar";
        }
        set_banner(st, msg);
    }
}

void trigger_toolbar_button(GameUIState& st, const ToolbarButton& btn, bool right_click) {
    if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
    switch (btn.action) {
        case ToolbarAction::Build:
            select_building_tool(st, static_cast<bani::game::BuildingType>(btn.param));
            break;
        case ToolbarAction::HarvestTool:
            st.build_mode = false;
            st.harvest_mode = !st.harvest_mode;
            set_banner(st, st.harvest_mode
                ? "Colheita/Limpeza: Arraste com Botao Esquerdo sobre arvores/rochas para marcar."
                : "Ferramenta de colheita cancelada.");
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
        case ToolbarAction::ToggleMenu:
            st.show_menu = !st.show_menu;
            if (st.show_menu) st.request_rescan_saves = true;
            break;
    }
}

bool handle_overlay_click(GameUIState& st, int mx, int my) {
    // 1. Pause / Mods & Savegames Menu (x=130..1150, y=88..616)
    if (st.show_menu) {
        if (mx < 130 || mx > 1150 || my < 88 || my > 616) {
            st.show_menu = false;
            return true;
        }
        // Close [X] button (top right of dialog)
        if (mx >= 1112 && mx <= 1142 && my >= 96 && my <= 126) {
            st.show_menu = false;
            if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
            return true;
        }
        // Left Panel: Mods list (x=152..620, rows starting y=160, rowH=30)
        if (st.mod_mgr && mx >= 152 && mx <= 620 && my >= 160 && my <= 520) {
            const int row = (my - 160) / 30;
            if (row >= 0 && static_cast<size_t>(row) < st.mod_mgr->mods().size()) {
                const auto& m = st.mod_mgr->mods()[static_cast<size_t>(row)];
                st.mod_mgr->set_enabled(m.filename, !m.enabled);
                if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
                return true;
            }
        }
        // [Aplicar Mods] button (x=152..340, y=552..594)
        if (mx >= 152 && mx <= 340 && my >= 552 && my <= 594 && st.vfs && st.mod_mgr && st.sim) {
            st.vfs->mount_windata_base(st.windata_path);
            st.mod_mgr->mount_enabled(*st.vfs);
            if (st.enabled_mods) *st.enabled_mods = st.mod_mgr->enabled_mods();
            const int applied = st.sim->apply_templates(*st.vfs);
            if (st.audio && st.sfx_place) st.audio->play_sound(*st.sfx_place, false, 0.65f);
            set_banner(st, "Mods aplicados ao VirtualFS! (" + std::to_string(st.enabled_mods ? st.enabled_mods->size() : 0) +
                           " ativos, " + std::to_string(applied) + " templates recarregados)");
            return true;
        }
        // Disaster Test & Toggle buttons (x=352..620, y=552..594)
        if (st.sim && mx >= 352 && mx <= 436 && my >= 552 && my <= 594) {
            st.sim->trigger_fire();
            set_banner(st, "Desastre: Incendio iniciado em um edificio (Pocos apagam automaticamente)!");
            st.show_menu = false;
            return true;
        }
        if (st.sim && mx >= 444 && mx <= 532 && my >= 552 && my <= 594) {
            st.sim->trigger_tornado();
            set_banner(st, "Desastre: Tornado 3D atravessando o vale!");
            st.show_menu = false;
            return true;
        }
        if (st.sim && mx >= 540 && mx <= 620 && my >= 552 && my <= 594) {
            st.sim->summon_trader_boat();
            set_banner(st, "Barco Mercador navegando pelo rio! Pressione [K] para abrir Comércio.");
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
                    st.cam_x = static_cast<float>(st.sim->terrain().width()) * 0.5f;
                    st.cam_y = static_cast<float>(st.sim->terrain().height()) * 0.5f;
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

    // 2. Trade Window (K) (x=820..1256, y=86..430)
    if (st.show_trade && mx >= 820 && mx <= 1256 && my >= 86 && my <= 430) {
        if (mx >= 1220 && mx <= 1248 && my >= 94 && my <= 122) {
            st.show_trade = false;
            return true;
        }
        if (st.sim) {
            // [Chamar Barco] button (x=838..1040, y=382..416)
            if (mx >= 838 && mx <= 1040 && my >= 382 && my <= 416) {
                st.sim->summon_trader_boat();
                if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
                set_banner(st, "Barco Mercador chamado no rio!");
                return true;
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

    // 3. Professions Window (x=22..374, y=86..580)
    if (st.show_professions && mx >= 22 && mx <= 374 && my >= 86 && my <= 580) {
        // Close [X]
        if (mx >= 338 && mx <= 366 && my >= 94 && my <= 122) {
            st.show_professions = false;
            if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
            return true;
        }
        if (st.sim && my >= 132) {
            const int row = (my - 132) / 29;
            if (row >= 1 && row < static_cast<int>(bani::game::CitizenJob::Count)) {
                const auto job = static_cast<bani::game::CitizenJob>(row);
                if (mx >= 278 && mx <= 308) {
                    if (st.sim->adjust_profession(job, -1) && st.audio && st.sfx_click) {
                        st.audio->play_sound(*st.sfx_click, false, 0.55f);
                    }
                    return true;
                }
                if (mx >= 324 && mx <= 354) {
                    if (st.sim->adjust_profession(job, +1)) {
                        if (st.audio && st.sfx_click) st.audio->play_sound(*st.sfx_click, false, 0.55f);
                    } else if (st.audio && st.sfx_error) {
                        st.audio->play_sound(*st.sfx_error, false, 0.55f);
                        set_banner(st, "Sem Laborers disponiveis para atribuir a " + std::string(bani::game::VillageSimulation::job_name(job)) + "!");
                    }
                    return true;
                }
            }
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
    } else if (st.hovered_toolbar_idx >= 0 && st.cur_hand.valid()) {
        hc = st.cur_hand.handle();
    } else if ((st.build_mode || st.harvest_mode) && st.cur_place.valid()) {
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
                if (st->build_mode || st->harvest_mode || st->lmb_area_drag) {
                    st->build_mode = false;
                    st->harvest_mode = false;
                    st->lmb_area_drag = false;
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
                    if (st->harvest_mode || (st->build_mode && st->selected_build == bani::game::BuildingType::DirtRoad)) {
                        st->lmb_area_drag = true;
                        st->drag_start_mx = mx;
                        st->drag_start_my = my;
                        st->drag_start_tx = st->hover_hit.tx;
                        st->drag_start_ty = st->hover_hit.ty;
                        SetCapture(hwnd);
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
                if (st->sim && st->hover_hit.hit) {
                    if (st->harvest_mode) {
                        const int n = st->sim->mark_harvest_rect(
                            st->drag_start_tx, st->drag_start_ty, st->hover_hit.tx, st->hover_hit.ty);
                        if (n > 0 && st->audio && st->sfx_place) st->audio->play_sound(*st->sfx_place, false, 0.6f);
                        set_banner(*st, "Marcados " + std::to_string(n) + " arvores/minerios na area selecionada!");
                    } else if (st->build_mode && st->selected_build == bani::game::BuildingType::DirtRoad) {
                        const int laid = st->sim->place_road_line(
                            st->drag_start_tx, st->drag_start_ty, st->hover_hit.tx, st->hover_hit.ty);
                        if (laid > 0) {
                            if (st->audio && st->sfx_place) st->audio->play_sound(*st->sfx_place, false, 0.75f);
                            set_banner(*st, "Estrada de terra tracada (" + std::to_string(laid) + " blocos).");
                        } else if (st->audio && st->sfx_error) {
                            st->audio->play_sound(*st->sfx_error, false, 0.6f);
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
                // Exact Banished: F = Change Structure Model Variant (WoodHouse1/2/3!)
                st->build_variant = static_cast<uint8_t>((st->build_variant + 1) % 3);
                if (st->audio && st->sfx_click) st->audio->play_sound(*st->sfx_click, false, 0.5f);
                set_banner(*st, "Variante do modelo: " + std::to_string(static_cast<int>(st->build_variant) + 1) + "/3");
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
            } else if (wp == 'M' && st->audio && st->music) {
                if (st->music_on) {
                    st->audio->stop_all();
                    st->music_on = false;
                } else {
                    st->audio->play_sound(*st->music, true, 0.35f);
                    st->music_on = true;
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
    std::vector<std::string> requested_mods;
    std::filesystem::path inspect_sav;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--smoke-test") {
            smoke_test = true;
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

    // Scan and mount any user-requested Banished .pkm mods (mirrors IO::Modification!)
    bani::io::ModManager mod_mgr;
    mod_mgr.scan_directory(windata);
    for (const auto& mname : requested_mods) {
        mod_mgr.set_enabled(mname, true);
    }
    mod_mgr.mount_enabled(vfs);
    auto enabled_mods = mod_mgr.enabled_mods();

    // Load Banished UI, strings, animations, and audio
    bani::asset::ImageBuffer ui_img, font_img, grass_img, dirt_img, snow_img, rock_img, road_img, water_img, reflect_img, smoke_img;
    bani::asset::SpriteSheet ui_sheet;
    bani::asset::Font font;
    bani::asset::StringTable seasons;
    bani::asset::SoundBuffer music, sfx_place, sfx_error, sfx_click;
    bani::asset::AnimationGroup citizen_anims, chicken_anims, deer_anims, cow_anims, sheep_anims;

    ui_img.load(vfs, "Dialog\\SpriteSheetTexture_resource.crs");
    ui_sheet.load(vfs, "Dialog\\SpriteSheet_resource.crs");
    font_img.load(vfs, "Font\\FontTexture_resource.crs");
    font.load(vfs, "Font\\Font_resource.crs");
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
    road_img.load(vfs, "Terrain\\RoadTileTexture_resource.crs");
    water_img.load(vfs, "Terrain\\RiverWaterTexture_resource.crs");
    reflect_img.load(vfs, "Terrain\\RiverReflectTexture_resource.crs");
    smoke_img.load(vfs, "ParticleSystems\\ChimneySmoke\\ChimneySmokeTexture_resource.crs");

    if (!music.load(vfs, "Audio\\Music\\Awesomer_music.crs", true)) {
        music.load(vfs, "Audio\\Music\\Menu_music.crs", true);
    }
    sfx_place.load(vfs, "Audio\\UI\\PlacementThunk_resource.crs");
    sfx_error.load(vfs, "Audio\\UI\\PlacementError_resource.crs");
    sfx_click.load(vfs, "Audio\\UI\\ButtonUp_resource.crs");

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

    bani::video::GpuTexture tex_ui, tex_font, tex_grass, tex_dirt, tex_snow, tex_rock, tex_road, tex_water, tex_reflect, tex_smoke, tex_splat;
    renderer.create_texture(ui_img, tex_ui);
    renderer.create_texture(font_img, tex_font);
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

    RenderModel m_oak, m_apple, m_stone, m_iron, m_male, m_female, m_deer, m_chicken, m_cow, m_sheep, m_boat, m_wheat, m_corn;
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
    load_render_model(vfs, renderer, "Models\\NaturalResource\\Crops\\WheatMesh_resource.crs", m_wheat);
    load_render_model(vfs, renderer, "Models\\NaturalResource\\Crops\\CornMesh_resource.crs", m_corn);

    std::vector<bani::asset::Vertex3D> t_verts, w_verts;
    std::vector<uint32_t> t_idx, w_idx;
    sim.terrain().build_terrain_mesh(t_verts, t_idx);
    sim.terrain().build_water_mesh(w_verts, w_idx);

    bani::video::GpuMesh gpu_terrain, gpu_water;
    renderer.create_mesh_raw(t_verts, t_idx, gpu_terrain);
    renderer.create_mesh_raw(w_verts, w_idx, gpu_water);

    std::vector<uint8_t> splat_rgba;
    int splat_w = 0, splat_h = 0;
    uint32_t last_splat_rev = UINT32_MAX;
    auto sync_terrain_splat = [&]() {
        if (sim.terrain().revision() != last_splat_rev) {
            sim.terrain().build_splat_rgba(splat_rgba, splat_w, splat_h);
            renderer.update_dynamic_texture(tex_splat, splat_rgba.data(), splat_w, splat_h);
            last_splat_rev = sim.terrain().revision();
        }
    };
    sync_terrain_splat();

    const auto* logo = ui_sheet.find("Logo");
    const auto* walk_clip = citizen_anims.find_clip("Walk");
    const auto* idle_clip = citizen_anims.find_clip("Idle");
    const auto* chicken_walk_clip = chicken_anims.find_clip("Walk");
    const auto* deer_walk_clip = deer_anims.find_clip("Walk");
    const auto* cow_walk_clip = cow_anims.find_clip("Walk");
    const auto* sheep_walk_clip = sheep_anims.find_clip("Walk");
    const float fov = 0.785398f;
    const float aspect = static_cast<float>(renderer.width()) / static_cast<float>(renderer.height());
    const bani::math::Mat4 proj = bani::math::Mat4::perspective_lh(fov, aspect, 0.2f, 260.0f);

    GameUIState st;
    st.sim = &sim;
    st.audio = &audio;
    st.vfs = &vfs;
    st.mod_mgr = &mod_mgr;
    st.enabled_mods = &enabled_mods;
    st.windata_path = windata;
    st.sfx_place = &sfx_place;
    st.sfx_error = &sfx_error;
    st.sfx_click = &sfx_click;
    st.music = &music;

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

    // Build clickable Banished bottom toolbar using real Dialog\SpriteSheet_resource.crs icons
    struct TbDef { const char* sp; const char* tip; ToolbarAction act; int param; };
    const TbDef tb_defs[] = {
        {"BuildHouse",           "[1] Wood House (Casa) | F=Variante", ToolbarAction::Build, 0},
        {"BuildStorageBarn",     "[2] Storage Barn (Celeiro)",         ToolbarAction::Build, 1},
        {"BuildCutterYard",      "[3] Woodcutter (Lenhador)",          ToolbarAction::Build, 2},
        {"BuildGathererShelter", "[4] Gatherer Hut (Coletor)",         ToolbarAction::Build, 3},
        {"BuildForesterLodge",   "[5] Forester Lodge (Silvicultor)",   ToolbarAction::Build, 4},
        {"BuildWell",            "[6] Well (Poco - Apaga Incendio)",   ToolbarAction::Build, 5},
        {"BuildChapel",          "[7] Chapel (Capela)",                ToolbarAction::Build, 6},
        {"BuildToolMaker",       "[8] Blacksmith (Ferreiro)",          ToolbarAction::Build, 7},
        {"BuildFishermansDock",  "[9] Fishing Dock (Pesca)",           ToolbarAction::Build, 8},
        {"BuildTailor",          "Tailor (Alfaiate - Casacos)",        ToolbarAction::Build, 10},
        {"BuildField",           "Crop Field (Trigo/Milho | F=Tipo)",  ToolbarAction::Build, 11},
        {"BuildPasture",         "Pasture (Vacas/Ovelhas/Galinhas | F)", ToolbarAction::Build, 15},
        {"BuildSchoolHouse",     "School House (Educacao +50%)",       ToolbarAction::Build, 12},
        {"BuildHerbalist",       "Herbalist (Ervas Medicinais)",       ToolbarAction::Build, 13},
        {"BuildDoctor",          "Hospital (Cura Doencas)",            ToolbarAction::Build, 14},
        {"BuildTradingPost",     "Trading Post (Comercio | K=Troca)",  ToolbarAction::Build, 16},
        {"BuildRoad",            "[0] Dirt Road (Arrastar Estrada)",   ToolbarAction::Build, 9},
        {"ClearResources",       "[H] Colher/Limpar (Arrastar Caixa)", ToolbarAction::HarvestTool, 0},
        {"ToolProfession",       "[F2] Janela de Profissoes (15)",     ToolbarAction::ToggleProfessions, 0},
        {"ToolbarPause",         "[Espaco] Pausar / Retomar",          ToolbarAction::TogglePause, 0},
        {"ToolbarPlay",          "Velocidade 1x",                      ToolbarAction::SpeedNormal, 0},
        {"ToolbarFast",          "[+] Velocidade 2x / 5x / 10x",       ToolbarAction::SpeedFast, 0},
        {"ToolCamera0",          "Camera 1 (Esq=Ir, Dir=Salvar)",      ToolbarAction::CamBookmark, 0},
        {"ToolbarOptions",       "[Esc] Menu: Mods, Saves & Desastres", ToolbarAction::ToggleMenu, 0},
    };
    const float btn_sz = 42.0f;
    const float btn_gap = 4.0f;
    const size_t tb_cnt = sizeof(tb_defs) / sizeof(tb_defs[0]);
    const float total_tb_w = static_cast<float>(tb_cnt) * btn_sz + static_cast<float>(tb_cnt - 1) * btn_gap;
    const float tb_x0 = (1280.0f - total_tb_w) * 0.5f;
    for (size_t i = 0; i < tb_cnt; ++i) {
        st.toolbar.push_back({
            tb_x0 + static_cast<float>(i) * (btn_sz + btn_gap),
            665.0f, btn_sz, btn_sz,
            tb_defs[i].sp, tb_defs[i].tip, tb_defs[i].act, tb_defs[i].param
        });
    }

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

        const float snow_amount = sim.is_winter() ? 1.0f : std::clamp((2.0f - sim.temperature_c()) / 6.0f, 0.0f, 0.7f);
        const bani::video::Color4 sky = sim.is_winter()
            ? bani::video::Color4{0.66f, 0.72f, 0.79f, 0.78f}
            : bani::video::Color4{0.52f, 0.65f, 0.78f, 0.65f};

        renderer.begin_frame({sky.r, sky.g, sky.b, 1.0f});

        // 1. Dynamic 1024x1024 Directional Shadow Map Pass (buildings + nearby trees)
        const bani::math::Vec3 sun_dir = sim.sun_direction();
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
        renderer.end_shadow_pass();

        // 2. Main 3D Lit Pass with PCF Shadows + Terrain Splatting + River Reflections + 3D Particles
        renderer.begin_3d_env(vp, cam_right, cam_up, sun_dir,
                              snow_clock, snow_amount, sky, 38.0f, 115.0f);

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

        const float cull_r2 = 54.0f * 54.0f;
        for (const auto& n : sim.naturals()) {
            if (!n.alive) continue;
            const float wx = static_cast<float>(n.tx) + 0.5f;
            const float wy = static_cast<float>(n.ty) + 0.5f;
            const float dx = wx - st.cam_x;
            const float dy = wy - st.cam_y;
            if (dx * dx + dy * dy > cull_r2) continue;

            const RenderModel* rm = &m_oak;
            if (n.kind == bani::game::NaturalKind::AppleTree) rm = &m_apple;
            else if (n.kind == bani::game::NaturalKind::StoneRock) rm = &m_stone;
            else if (n.kind == bani::game::NaturalKind::IronOre) rm = &m_iron;
            if (!rm->loaded) continue;

            const float wz = sim.terrain().height_at_world(wx, wy);
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::multiply(bani::math::Mat4::scale(n.scale), bani::math::Mat4::rotation_z(n.yaw)),
                bani::math::Mat4::translation(wx, wy, wz));
            bani::video::D3D11Renderer::Draw3DOptions opts;
            opts.ao_tex = rm->ao.valid() ? &rm->ao : nullptr;
            opts.billboard = rm->has_billboards;
            opts.roof_snow = rm->has_roof_snow;
            opts.tint = n.marked_for_harvest
                ? bani::video::Color4{1.25f, 0.95f, 0.55f, 1.0f}
                : bani::video::Color4{1.0f, 1.0f, 1.0f, 1.0f};
            renderer.draw_mesh_ex(rm->mesh, world, rm->diffuse, opts);
        }

        for (const auto& b : sim.buildings()) {
            const size_t idx = static_cast<size_t>(b.type);
            const auto& sp = sim.spec(b.type);

            // Render real 3D Wheat / Corn stalks inside completed CropFields!
            if (b.type == bani::game::BuildingType::CropField) {
                if (!b.complete) continue;
                const RenderModel& crop_rm = (b.variant % 2 == 0) ? m_wheat : m_corn;
                if (!crop_rm.loaded) continue;
                const float g_scale = 0.25f + 0.75f * b.crop_growth;
                const int fw = (b.rotation % 2 == 0) ? sp.footprint_w : sp.footprint_h;
                const int fh = (b.rotation % 2 == 0) ? sp.footprint_h : sp.footprint_w;
                for (int cy = 0; cy < fh; ++cy) {
                    for (int cx = 0; cx < fw; ++cx) {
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

            // Multi-stage construction: Build01 (<50%) -> Build02 (50..99%) -> Complete (100%)
            const bool stage2 = !b.complete && (b.build_progress >= sp.work_required * 0.5f);
            const RenderModel* rm_ptr = b.complete ? &bldg_complete[idx]
                                                   : (stage2 && bldg_build2[idx].loaded ? &bldg_build2[idx] : &bldg_build[idx]);
            if (b.type == bani::game::BuildingType::WoodHouse) {
                const size_t vi = static_cast<size_t>(b.variant % 3);
                const auto& cand = b.complete ? house_variants[vi]
                                              : (stage2 && house_build2_variants[vi].loaded ? house_build2_variants[vi] : house_build_variants[vi]);
                if (cand.loaded) rm_ptr = &cand;
            }
            const RenderModel& rm = *rm_ptr;
            if (!rm.loaded) continue;

            const int fw = (b.rotation % 2 == 0) ? sp.footprint_w : sp.footprint_h;
            const int fh = (b.rotation % 2 == 0) ? sp.footprint_h : sp.footprint_w;
            const float wx = static_cast<float>(b.tx) + static_cast<float>(fw) * 0.5f;
            const float wy = static_cast<float>(b.ty) + static_cast<float>(fh) * 0.5f;
            const float wz = sim.terrain().height_at_world(wx, wy);
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::rotation_z(static_cast<float>(b.rotation) * 1.5707963f),
                bani::math::Mat4::translation(wx, wy, wz));
            bani::video::D3D11Renderer::Draw3DOptions opts;
            opts.ao_tex = rm.ao.valid() ? &rm.ao : nullptr;
            opts.roof_snow = rm.has_roof_snow;
            renderer.draw_mesh_ex(rm.mesh, world, rm.diffuse, opts);
        }

        std::vector<bani::asset::BoneTransform> sampled_pose;
        std::vector<bani::math::Mat4> skin_mats;
        for (const auto& c : sim.citizens()) {
            const RenderModel& rm = c.is_female ? m_female : m_male;
            if (!rm.loaded) continue;
            const auto* clip = (c.task != bani::game::CitizenTask::Idle && walk_clip) ? walk_clip : idle_clip;
            bool has_skin = false;
            if (rm.is_skinned && clip && clip->sample_pose(c.anim_time, sampled_pose)) {
                rm.raw_mesh.compute_skin_matrices(sampled_pose, skin_mats);
                has_skin = !skin_mats.empty();
            }
            const auto world = bani::math::Mat4::multiply(
                bani::math::Mat4::rotation_z(c.yaw - 1.5707963f),
                bani::math::Mat4::translation(c.pos.x, c.pos.y, c.pos.z));
            bani::video::D3D11Renderer::Draw3DOptions opts;
            opts.ao_tex = rm.ao.valid() ? &rm.ao : nullptr;
            opts.skin_mats = has_skin ? &skin_mats : nullptr;
            renderer.draw_mesh_ex(rm.mesh, world, rm.diffuse, opts);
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

        renderer.begin_2d();

        // Winter snowfall overlay particles
        if (sim.is_winter()) {
            for (int i = 0; i < 64; ++i) {
                const float sx = std::fmod(static_cast<float>(i * 97) + snow_clock * (25.0f + (i % 7) * 6.0f), 1280.0f);
                const float sy = std::fmod(static_cast<float>(i * 53) + snow_clock * (70.0f + (i % 5) * 18.0f), 640.0f);
                renderer.draw_rect(sx, sy, 3.0f, 3.0f, {0.95f, 0.97f, 1.0f, 0.72f});
            }
        }

        // Top HUD bar
        renderer.draw_rect(0.0f, 0.0f, 1280.0f, 68.0f, {0.07f, 0.08f, 0.10f, 0.86f});
        if (logo) renderer.draw_sprite(tex_ui, *logo, 12.0f, 10.0f, 1.0f);

        const std::string season_key = "Month" + std::to_string(sim.month_index());
        const std::string* sname = seasons.find(season_key);
        const std::string date_str =
            sim.town_name() + "  |  " +
            (sname ? *sname : season_key) + " - Year " + std::to_string(sim.year()) +
            "  (" + std::to_string(static_cast<int>(sim.temperature_c())) + " C)" +
            (st.paused ? "  [PAUSED]" : ("  [" + std::to_string(static_cast<int>(st.sim_speed)) + "x]")) +
            "  |  Mods: " + std::to_string(enabled_mods.size());
        renderer.draw_text(font, tex_font, date_str, 72.0f, 10.0f, 1.0f, {0.96f, 0.89f, 0.66f, 1.0f});

        const auto& res = sim.resources();
        std::string res_str =
            "Pop: " + std::to_string(sim.citizens().size()) + "/" + std::to_string(sim.total_housing_capacity()) +
            " (Edu:" + std::to_string(sim.educated_count()) + ")" +
            " | Logs:" + std::to_string(res.logs) +
            " Stone:" + std::to_string(res.stone) +
            " Iron:" + std::to_string(res.iron) +
            " Fuel:" + std::to_string(res.firewood) +
            " Food:" + std::to_string(res.food) +
            " Tools:" + std::to_string(res.tools) +
            " Coats:" + std::to_string(res.coats) +
            " Herbs:" + std::to_string(res.herbs);
        if (sim.trader_boat().docked) res_str += "  [BARCO ATRACADO: K]";
        if (sim.burning_building_count() > 0) res_str += "  [INCENDIO!]";
        if (sim.tornado().active) res_str += "  [TORNADO!]";
        if (sim.sick_count() > 0) res_str += "  [DOENTES:" + std::to_string(sim.sick_count()) + "]";
        renderer.draw_text(font, tex_font, res_str, 72.0f, 38.0f, 0.80f, {0.88f, 0.94f, 0.90f, 1.0f});

        // Drag selection box (Harvest/Clear or Road Line indicator)
        if (st.lmb_area_drag) {
            const float x0 = static_cast<float>(std::min(st.drag_start_mx, st.mouse_x));
            const float y0 = static_cast<float>(std::min(st.drag_start_my, st.mouse_y));
            const float bw = static_cast<float>(std::abs(st.mouse_x - st.drag_start_mx));
            const float bh = static_cast<float>(std::abs(st.mouse_y - st.drag_start_my));
            const bani::video::Color4 fill = st.harvest_mode
                ? bani::video::Color4{0.95f, 0.78f, 0.20f, 0.22f}
                : bani::video::Color4{0.55f, 0.85f, 0.45f, 0.22f};
            const bani::video::Color4 edge = st.harvest_mode
                ? bani::video::Color4{1.0f, 0.88f, 0.30f, 0.90f}
                : bani::video::Color4{0.65f, 0.98f, 0.55f, 0.90f};
            renderer.draw_rect(x0, y0, bw, bh, fill);
            renderer.draw_rect(x0, y0, bw, 2.0f, edge);
            renderer.draw_rect(x0, y0 + bh - 2.0f, bw, 2.0f, edge);
            renderer.draw_rect(x0, y0, 2.0f, bh, edge);
            renderer.draw_rect(x0 + bw - 2.0f, y0, 2.0f, bh, edge);
        }

        // Bottom clickable Banished toolbar dock with real SpriteSheet icons
        renderer.draw_rect(0.0f, 642.0f, 1280.0f, 78.0f, {0.06f, 0.07f, 0.09f, 0.88f});
        renderer.draw_rect(0.0f, 642.0f, 1280.0f, 2.0f, {0.38f, 0.34f, 0.26f, 0.85f});

        for (size_t i = 0; i < st.toolbar.size(); ++i) {
            const auto& btn = st.toolbar[i];
            const bool hovered = (static_cast<int>(i) == st.hovered_toolbar_idx);
            bool active = false;
            if (btn.action == ToolbarAction::Build && st.build_mode && static_cast<int>(st.selected_build) == btn.param) active = true;
            else if (btn.action == ToolbarAction::HarvestTool && st.harvest_mode) active = true;
            else if (btn.action == ToolbarAction::ToggleProfessions && st.show_professions) active = true;
            else if (btn.action == ToolbarAction::ToggleMenu && st.show_menu) active = true;
            else if (btn.action == ToolbarAction::TogglePause && st.paused) active = true;
            else if (btn.action == ToolbarAction::SpeedNormal && !st.paused && st.sim_speed <= 1.1f) active = true;
            else if (btn.action == ToolbarAction::SpeedFast && !st.paused && st.sim_speed >= 1.9f) active = true;

            const bani::video::Color4 bg = active
                ? bani::video::Color4{0.46f, 0.38f, 0.18f, 0.95f}
                : (hovered ? bani::video::Color4{0.25f, 0.28f, 0.34f, 0.95f}
                           : bani::video::Color4{0.13f, 0.14f, 0.17f, 0.92f});
            renderer.draw_rect(btn.x, btn.y, btn.w, btn.h, bg);

            if (const auto* sp = ui_sheet.find(btn.sprite_name)) {
                const float sc = std::min((btn.w - 8.0f) / static_cast<float>(std::max(1, sp->width)),
                                          (btn.h - 8.0f) / static_cast<float>(std::max(1, sp->height)));
                const float dw = static_cast<float>(sp->width) * sc;
                const float dh = static_cast<float>(sp->height) * sc;
                renderer.draw_sprite(tex_ui, *sp, btn.x + (btn.w - dw) * 0.5f, btn.y + (btn.h - dh) * 0.5f, sc);
            }
        }

        // Status banner or hovered icon tooltip just above the icons
        if (st.hovered_toolbar_idx >= 0 && static_cast<size_t>(st.hovered_toolbar_idx) < st.toolbar.size()) {
            const auto& hbtn = st.toolbar[static_cast<size_t>(st.hovered_toolbar_idx)];
            renderer.draw_text(font, tex_font, hbtn.tooltip, 16.0f, 643.0f, 0.78f, {0.99f, 0.93f, 0.62f, 1.0f});
        } else if (st.banner_timer > 0.0f) {
            st.banner_timer = std::max(0.0f, st.banner_timer - dt);
            renderer.draw_text(font, tex_font, st.status_banner, 16.0f, 643.0f, 0.78f, {0.96f, 0.90f, 0.64f, 1.0f});
        }

        // 1. Clickable Banished Professions Dialog (F2 - all 15 professions!)
        if (st.show_professions) {
            renderer.draw_rect(22.0f, 86.0f, 352.0f, 492.0f, {0.07f, 0.08f, 0.10f, 0.93f});
            renderer.draw_rect(22.0f, 86.0f, 352.0f, 38.0f, {0.16f, 0.14f, 0.11f, 0.95f});
            renderer.draw_text(font, tex_font, "Professions (F2)", 34.0f, 94.0f, 0.95f, {0.97f, 0.90f, 0.65f, 1.0f});
            renderer.draw_rect(338.0f, 94.0f, 28.0f, 24.0f, {0.42f, 0.16f, 0.16f, 0.95f});
            renderer.draw_text(font, tex_font, "X", 346.0f, 95.0f, 0.85f, {1.0f, 0.92f, 0.92f, 1.0f});

            static const char* PROF_SPRITES[static_cast<size_t>(bani::game::CitizenJob::Count)] = {
                "ProfessionLaborer", "ProfessionBuilder", "ProfessionCutter", "ProfessionGatherer",
                "ProfessionForester", "ProfessionToolMaker", "ProfessionFisherman", "ProfessionTailor",
                "ProfessionFarmer", "ProfessionPriest", "ProfessionTeacher", "ProfessionHerbalist",
                "ProfessionDoctor", "ProfessionHerdsman", "ProfessionTrader",
            };
            for (int r = 0; r < static_cast<int>(bani::game::CitizenJob::Count); ++r) {
                const float ry = 132.0f + static_cast<float>(r) * 29.0f;
                const auto job = static_cast<bani::game::CitizenJob>(r);
                if (r % 2 == 1) renderer.draw_rect(28.0f, ry, 340.0f, 26.0f, {0.11f, 0.12f, 0.15f, 0.7f});
                if (const auto* ps = ui_sheet.find(PROF_SPRITES[r])) {
                    renderer.draw_sprite(tex_ui, *ps, 34.0f, ry + 2.0f, 0.74f);
                }
                renderer.draw_text(font, tex_font, bani::game::VillageSimulation::job_name(job),
                                   64.0f, ry + 2.0f, 0.80f, {0.90f, 0.93f, 0.95f, 1.0f});
                renderer.draw_text(font, tex_font, std::to_string(sim.profession_count(job)),
                                   232.0f, ry + 2.0f, 0.85f, {0.98f, 0.91f, 0.62f, 1.0f});
                if (r > 0) {
                    renderer.draw_rect(278.0f, ry + 2.0f, 30.0f, 22.0f, {0.24f, 0.24f, 0.28f, 0.95f});
                    renderer.draw_text(font, tex_font, "-", 289.0f, ry + 0.0f, 0.85f, {1.0f, 0.95f, 0.95f, 1.0f});
                    renderer.draw_rect(324.0f, ry + 2.0f, 30.0f, 22.0f, {0.22f, 0.34f, 0.24f, 0.95f});
                    renderer.draw_text(font, tex_font, "+", 334.0f, ry + 0.0f, 0.85f, {0.95f, 1.0f, 0.95f, 1.0f});
                }
            }
        }

        // 1b. Interactive Trading Post Dialog (K)
        if (st.show_trade) {
            renderer.draw_rect(820.0f, 86.0f, 436.0f, 344.0f, {0.07f, 0.08f, 0.10f, 0.94f});
            renderer.draw_rect(820.0f, 86.0f, 436.0f, 38.0f, {0.16f, 0.14f, 0.11f, 0.96f});
            renderer.draw_text(font, tex_font, "Trading Post - Escambo (K)", 834.0f, 94.0f, 0.92f, {0.98f, 0.90f, 0.65f, 1.0f});
            renderer.draw_rect(1220.0f, 94.0f, 28.0f, 24.0f, {0.42f, 0.16f, 0.16f, 0.95f});
            renderer.draw_text(font, tex_font, "X", 1228.0f, 95.0f, 0.85f, {1.0f, 0.92f, 0.92f, 1.0f});

            const auto& tb = sim.trader_boat();
            const std::string status = tb.docked ? ("Barco atracado: " + tb.merchant_name)
                                                 : (tb.active ? "Barco navegando no rio..." : "Nenhum barco atracado.");
            renderer.draw_text(font, tex_font, status, 836.0f, 134.0f, 0.80f, {0.82f, 0.94f, 0.86f, 1.0f});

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
            renderer.draw_rect(838.0f, 382.0f, 202.0f, 34.0f, {0.22f, 0.32f, 0.44f, 0.95f});
            renderer.draw_text(font, tex_font, "Chamar Barco no Rio", 854.0f, 389.0f, 0.80f, {0.95f, 0.98f, 1.0f, 1.0f});
        }

        // 2. Interactive Pause / Mods (.pkm) & Savegames (.sav) Dialog (Esc)
        if (st.show_menu) {
            if (st.request_rescan_saves) rescan_save_items();
            renderer.draw_rect(0.0f, 0.0f, 1280.0f, 720.0f, {0.0f, 0.0f, 0.0f, 0.45f});
            renderer.draw_rect(130.0f, 88.0f, 1020.0f, 528.0f, {0.07f, 0.08f, 0.10f, 0.96f});
            renderer.draw_rect(130.0f, 88.0f, 1020.0f, 44.0f, {0.16f, 0.14f, 0.11f, 0.98f});
            renderer.draw_text(font, tex_font, "Banished Menu - Mods (.pkm) & Savegames (.sav)", 152.0f, 98.0f, 1.0f, {0.98f, 0.90f, 0.64f, 1.0f});
            renderer.draw_rect(1112.0f, 96.0f, 30.0f, 28.0f, {0.46f, 0.16f, 0.16f, 0.95f});
            renderer.draw_text(font, tex_font, "X", 1121.0f, 98.0f, 0.90f, {1.0f, 0.95f, 0.95f, 1.0f});

            // Left panel: .pkm Mods
            renderer.draw_text(font, tex_font, "Mods (.pkm) em WinData (clique para ativar):", 152.0f, 136.0f, 0.80f, {0.82f, 0.90f, 0.96f, 1.0f});
            const auto& all_mods = mod_mgr.mods();
            for (size_t i = 0; i < all_mods.size() && i < 12; ++i) {
                const float ry = 160.0f + static_cast<float>(i) * 30.0f;
                const auto& m = all_mods[i];
                renderer.draw_rect(152.0f, ry, 468.0f, 26.0f,
                                   m.enabled ? bani::video::Color4{0.18f, 0.34f, 0.22f, 0.92f}
                                             : bani::video::Color4{0.12f, 0.13f, 0.16f, 0.88f});
                const std::string line = std::string(m.enabled ? "[ON]  " : "[OFF] ") + m.filename +
                                         " (v" + std::to_string(m.version) + ", " + std::to_string(m.file_count) + "f)";
                renderer.draw_text(font, tex_font, line, 160.0f, ry + 3.0f, 0.78f,
                                   m.enabled ? bani::video::Color4{0.85f, 1.0f, 0.86f, 1.0f}
                                             : bani::video::Color4{0.84f, 0.86f, 0.90f, 1.0f});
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

        renderer.end_frame(!smoke_test);
    };

    if (smoke_test) {
        st.show_professions = true;
        st.show_menu = true;
        sim.tick(2.0f);
        render_frame(0.016f);
        std::cout << "[OK] Playable Village v5 Smoke Test: "
                  << applied_templates << " templates applied, "
                  << citizen_anims.clips().size() << " citizen anim clips, "
                  << mod_mgr.mods().size() << " .pkm mods discovered (" << enabled_mods.size() << " enabled), "
                  << st.save_items.size() << " .sav files previewed, "
                  << "rendered on " << renderer.adapter_name() << " | Audio: " << (audio_ok ? "yes" : "no") << "\n";
        return 0;
    }

    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&st));
    ShowWindow(hwnd, SW_SHOW);

    if (audio_ok && !music.audio_data().empty()) {
        audio.play_sound(music, true, 0.35f);
    }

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

        if (GetAsyncKeyState('W') & 0x8000 || GetAsyncKeyState(VK_UP) & 0x8000) {
            st.cam_x += fwd_x * pan_spd;
            st.cam_y += fwd_y * pan_spd;
        }
        if (GetAsyncKeyState('S') & 0x8000 || GetAsyncKeyState(VK_DOWN) & 0x8000) {
            st.cam_x -= fwd_x * pan_spd;
            st.cam_y -= fwd_y * pan_spd;
        }
        if (GetAsyncKeyState('A') & 0x8000 || GetAsyncKeyState(VK_LEFT) & 0x8000) {
            st.cam_x -= right_x * pan_spd;
            st.cam_y -= right_y * pan_spd;
        }
        if (GetAsyncKeyState('D') & 0x8000 || GetAsyncKeyState(VK_RIGHT) & 0x8000) {
            st.cam_x += right_x * pan_spd;
            st.cam_y += right_y * pan_spd;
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
        }
        audio.update();
        render_frame(dt);
    }

    audio.shutdown();
    renderer.shutdown();
    return 0;
}
