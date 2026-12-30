#include "asset/animation_group.h"
#include "asset/font.h"
#include "asset/graphics_mesh.h"
#include "asset/image_buffer.h"
#include "asset/material_instance.h"
#include "asset/sound_buffer.h"
#include "asset/sprite_sheet.h"
#include "asset/string_table.h"
#include "audio/audio_engine.h"
#include "io/virtual_fs.h"
#include "math/math3d.h"
#include "video/d3d11_renderer.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct ModelEntry {
    std::string label;
    std::string mesh_path;
    bani::asset::GraphicsMesh mesh;
    bani::video::GpuMesh gpu_mesh;
    bani::video::GpuTexture diffuse_tex;
    bani::video::GpuTexture ao_tex;
    bani::math::Vec3 center;
    float radius = 1.0f;
    bool has_billboards = false;
    bool has_roof_snow = false;
};

struct AppState {
    bani::audio::AudioEngine* audio = nullptr;
    const bani::asset::SoundBuffer* sfx_chicken = nullptr;
    const bani::asset::SoundBuffer* sfx_2 = nullptr;
    const bani::asset::SoundBuffer* music_menu = nullptr;
    bool music_playing = true;
    bool auto_rotate = true;

    size_t model_index = 0;
    size_t model_count = 0;

    float yaw = 0.65f;
    float pitch = 0.42f;
    float zoom = 2.6f;

    bool dragging = false;
    int last_mx = 0;
    int last_my = 0;
};

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_LBUTTONDOWN:
            if (st) {
                st->dragging = true;
                st->auto_rotate = false;
                st->last_mx = static_cast<int>(static_cast<short>(LOWORD(lp)));
                st->last_my = static_cast<int>(static_cast<short>(HIWORD(lp)));
                SetCapture(hwnd);
            }
            return 0;
        case WM_LBUTTONUP:
            if (st) {
                st->dragging = false;
                ReleaseCapture();
            }
            return 0;
        case WM_MOUSEMOVE:
            if (st && st->dragging) {
                const int mx = static_cast<int>(static_cast<short>(LOWORD(lp)));
                const int my = static_cast<int>(static_cast<short>(HIWORD(lp)));
                st->yaw += static_cast<float>(mx - st->last_mx) * 0.01f;
                st->pitch = std::clamp(st->pitch + static_cast<float>(my - st->last_my) * 0.01f, 0.08f, 1.45f);
                st->last_mx = mx;
                st->last_my = my;
            }
            return 0;
        case WM_MOUSEWHEEL:
            if (st) {
                const int delta = GET_WHEEL_DELTA_WPARAM(wp);
                st->zoom = std::clamp(st->zoom * (delta > 0 ? 0.88f : 1.12f), 1.1f, 8.0f);
            }
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                PostQuitMessage(0);
                return 0;
            }
            if (!st) return 0;
            if (wp == VK_RIGHT || wp == VK_TAB) {
                if (st->model_count > 0) st->model_index = (st->model_index + 1) % st->model_count;
            } else if (wp == VK_LEFT) {
                if (st->model_count > 0) st->model_index = (st->model_index + st->model_count - 1) % st->model_count;
            } else if (wp == VK_SPACE) {
                st->auto_rotate = !st->auto_rotate;
            } else if (wp == VK_OEM_PLUS || wp == VK_ADD) {
                st->zoom = std::clamp(st->zoom * 0.88f, 1.1f, 8.0f);
            } else if (wp == VK_OEM_MINUS || wp == VK_SUBTRACT) {
                st->zoom = std::clamp(st->zoom * 1.12f, 1.1f, 8.0f);
            } else if (st->audio) {
                if (wp == '1' && st->sfx_chicken) {
                    st->audio->play_sound(*st->sfx_chicken, false, 0.8f);
                } else if (wp == '2' && st->sfx_2) {
                    st->audio->play_sound(*st->sfx_2, false, 0.8f);
                } else if (wp == 'M' && st->music_menu) {
                    if (st->music_playing) {
                        st->audio->stop_all();
                        st->music_playing = false;
                    } else {
                        st->audio->play_sound(*st->music_menu, true, 0.45f);
                        st->music_playing = true;
                    }
                }
            }
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

bool load_showcase_model(const bani::io::VirtualFS& vfs,
                         bani::video::D3D11Renderer& renderer,
                         const std::string& label,
                         const std::string& mesh_path,
                         ModelEntry& out) {
    out.label = label;
    out.mesh_path = mesh_path;
    if (!out.mesh.load(vfs, mesh_path)) return false;
    if (!renderer.create_mesh(out.mesh, out.gpu_mesh, 0)) return false;
    if (!out.mesh.lods().empty()) {
        out.has_billboards = out.mesh.lods()[0].has_billboards;
    }

    // Resolve diffuse texture via MaterialInstance
    bool got_diffuse = false;
    const std::string mat_path = out.mesh.material_crs_path(0);
    if (!mat_path.empty()) {
        bani::asset::MaterialInstance mat;
        if (mat.load(vfs, mat_path)) {
            out.has_roof_snow = !mat.find_texture_crs("snow").empty();
            const std::string diff_path = mat.find_texture_crs("diffuse");
            if (!diff_path.empty()) {
                bani::asset::ImageBuffer img;
                if (img.load(vfs, diff_path) && renderer.create_texture(img, out.diffuse_tex)) {
                    got_diffuse = true;
                }
            }
        }
    }
    if (!got_diffuse) {
        renderer.create_solid_texture(180, 170, 155, 255, out.diffuse_tex);
    }

    // Resolve optional baked Ambient Occlusion texture
    const std::string ao_path = out.mesh.ao_texture_crs_path(0);
    if (!ao_path.empty()) {
        bani::asset::ImageBuffer ao_img;
        if (ao_img.load(vfs, ao_path)) {
            renderer.create_texture(ao_img, out.ao_tex);
        }
    }

    const auto& mn = out.mesh.aabb_min();
    const auto& mx = out.mesh.aabb_max();
    out.center = {(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, (mn.z + mx.z) * 0.5f};
    const bani::math::Vec3 ext = {(mx.x - mn.x) * 0.5f, (mx.y - mn.y) * 0.5f, (mx.z - mn.z) * 0.5f};
    out.radius = std::max(0.25f, ext.length());
    return true;
}

} // namespace

int main(int argc, char** argv) {
    std::filesystem::path windata = R"(D:\projects\bani\Banished\Win64\WinData)";
    bool smoke_test = false;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--smoke-test") {
            smoke_test = true;
        } else {
            windata = arg;
        }
    }

    bani::io::VirtualFS vfs;
    if (!vfs.mount_windata_base(windata)) {
        std::cerr << "Failed to mount WinData at: " << windata.string() << "\n";
        return 1;
    }

    bani::asset::ImageBuffer ui_img, font_img;
    bani::asset::SpriteSheet ui_sheet;
    bani::asset::Font font;
    bani::asset::SoundBuffer music_menu, sfx_chicken, sfx_2;

    ui_img.load(vfs, "Dialog\\SpriteSheetTexture_resource.crs");
    ui_sheet.load(vfs, "Dialog\\SpriteSheet_resource.crs");
    font_img.load(vfs, "Font\\FontTexture_resource.crs");
    font.load(vfs, "Font\\Font_resource.crs");
    music_menu.load(vfs, "Audio\\Music\\Menu_music.crs", true);
    sfx_chicken.load(vfs, "Audio\\Animal\\Chicken_version0.crs");
    sfx_2.load(vfs, "Audio\\Animal\\Chicken_version1.crs");

    bani::audio::AudioEngine audio;
    const bool audio_ok = audio.initialize();

    HWND hwnd = nullptr;
    if (!smoke_test) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"BanishedReconstructed3DWnd";
        RegisterClassExW(&wc);

        RECT rc{0, 0, 1280, 720};
        AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
        hwnd = CreateWindowExW(
            0, wc.lpszClassName, L"Banished Reconstructed 3D (C++17 / Direct3D 11 / XAudio2)",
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

    bani::video::GpuTexture tex_ui, tex_font;
    renderer.create_texture(ui_img, tex_ui);
    renderer.create_texture(font_img, tex_font);

    // Load curated real 3D Banished models (buildings + billboard trees + animated skinned characters/animals)
    const std::pair<const char*, const char*> gallery_defs[] = {
        {"Wood House (Casa de Madeira)", "Models\\Buildings\\WoodHouse\\WoodHouse1Mesh_resource.crs"},
        {"Oak Tree (Folhagem Billboard)", "Models\\NaturalResource\\Tree\\OakTreeMesh_resource.crs"},
        {"Chapel (Capela)",              "Models\\Buildings\\Chapel\\ChapelMesh_resource.crs"},
        {"Storage Barn (Celeiro)",       "Models\\Buildings\\StorageBarn\\StorageBarnMesh_resource.crs"},
        {"Blacksmith (Ferreiro)",        "Models\\Buildings\\Blacksmith\\BlacksmithMesh_resource.crs"},
        {"Town Hall (Prefeitura)",       "Models\\Buildings\\TownHall\\TownHallMesh_resource.crs"},
        {"Citizen (Skinned Animado)",    "Models\\Citizen\\CitizenMaleMesh_resource.crs"},
        {"Chicken (Galinha - Skinned)",  "Models\\Animals\\Chicken\\ChickenMesh_resource.crs"},
        {"Cow (Vaca - Skinned)",         "Models\\Animals\\Cow\\CowMesh_resource.crs"},
        {"Deer (Cervo - Skinned)",       "Models\\Animals\\Deer\\DeerMesh_resource.crs"},
    };

    bani::asset::AnimationGroup citizen_anims, chicken_anims;
    citizen_anims.load(vfs, "Models\\Citizen\\CitizenAnims_resource.crs");
    chicken_anims.load(vfs, "Models\\Animals\\Chicken\\ChickenAnims_resource.crs");
    const auto* cit_walk = citizen_anims.find_clip("Walk");
    const auto* chk_walk = chicken_anims.find_clip("Walk");

    std::vector<ModelEntry> models;
    for (const auto& [label, path] : gallery_defs) {
        ModelEntry entry;
        if (load_showcase_model(vfs, renderer, label, path, entry)) {
            models.push_back(std::move(entry));
        }
    }
    if (models.empty()) {
        std::cerr << "No 3D models loaded!\n";
        return 4;
    }

    const auto* logo = ui_sheet.find("Logo");
    const float aspect = static_cast<float>(renderer.width()) / static_cast<float>(renderer.height());
    const bani::math::Mat4 proj = bani::math::Mat4::perspective_lh(0.785398f, aspect, 0.05f, 200.0f);

    float anim_clock = 0.0f;
    auto render_current = [&](const AppState& st) {
        const auto& m = models[st.model_index];
        const float dist = m.radius * st.zoom;
        const bani::math::Vec3 eye = {
            m.center.x + dist * std::cos(st.pitch) * std::cos(st.yaw),
            m.center.y + dist * std::cos(st.pitch) * std::sin(st.yaw),
            m.center.z + dist * std::sin(st.pitch),
        };
        const bani::math::Vec3 fwd = (m.center - eye).normalized();
        const bani::math::Vec3 right = bani::math::Vec3::cross({0.0f, 0.0f, 1.0f}, fwd).normalized();
        const bani::math::Vec3 up = bani::math::Vec3::cross(fwd, right).normalized();
        const bani::math::Mat4 view = bani::math::Mat4::look_at_lh(eye, m.center, {0.0f, 0.0f, 1.0f});
        const bani::math::Mat4 vp = bani::math::Mat4::multiply(view, proj);

        std::vector<bani::asset::BoneTransform> pose;
        std::vector<bani::math::Mat4> skin_mats;
        bool has_skin = false;
        if (m.mesh.lods()[0].is_skinned) {
            const bani::asset::AnimationClip* clip = nullptr;
            if (m.mesh_path.find("Citizen") != std::string::npos) clip = cit_walk;
            else if (m.mesh_path.find("Chicken") != std::string::npos) clip = chk_walk;
            if (clip && clip->sample_pose(anim_clock, pose)) {
                m.mesh.compute_skin_matrices(pose, skin_mats);
                has_skin = !skin_mats.empty();
            }
        }

        renderer.begin_frame({0.14f, 0.19f, 0.25f, 1.0f});
        renderer.begin_3d_env(vp, right, up, {0.55f, -0.45f, 0.78f},
                              anim_clock, 0.0f, {0.14f, 0.19f, 0.25f, 0.0f}, 80.0f, 200.0f);
        bani::video::D3D11Renderer::Draw3DOptions opts;
        opts.ao_tex = m.ao_tex.valid() ? &m.ao_tex : nullptr;
        opts.skin_mats = has_skin ? &skin_mats : nullptr;
        opts.billboard = m.has_billboards;
        renderer.draw_mesh_ex(m.gpu_mesh, bani::math::Mat4::identity(), m.diffuse_tex, opts);

        renderer.begin_2d();
        if (logo) {
            renderer.draw_sprite(tex_ui, *logo, 20.0f, 18.0f, 1.4f);
        }
        renderer.draw_text(font, tex_font,
            "Banished Reconstructed 3D - " + m.label +
            "  [" + std::to_string(st.model_index + 1) + "/" + std::to_string(models.size()) + "]",
            102.0f, 24.0f, 1.1f, {0.96f, 0.90f, 0.68f, 1.0f});

        const std::string stats =
            "Vertices: " + std::to_string(m.gpu_mesh.vertex_count) +
            "  |  Triangulos: " + std::to_string(m.gpu_mesh.index_count / 3) +
            "  |  Tipo: " + std::string(m.mesh.lods()[0].is_skinned ? "Skinned (32B)" : "Static (24B)") +
            "  |  AO: " + std::string(m.ao_tex.valid() ? "Sim" : "Nao");
        renderer.draw_text(font, tex_font, stats, 102.0f, 56.0f, 0.9f, {0.82f, 0.92f, 0.85f, 1.0f});

        renderer.draw_text(font, tex_font,
            "[Arrastar Mouse] Girar 3D  [Scroll/+/-] Zoom  [Setas/Tab] Trocar Modelo  [Espaco] Auto-girar  [1/2] SFX  [M] Musica  [ESC] Sair",
            20.0f, 682.0f, 0.85f, {0.86f, 0.90f, 0.96f, 1.0f});

        renderer.end_frame(!smoke_test);
    };

    AppState st;
    st.audio = &audio;
    st.sfx_chicken = &sfx_chicken;
    st.sfx_2 = &sfx_2;
    st.music_menu = &music_menu;
    st.model_count = models.size();

    if (smoke_test) {
        for (size_t i = 0; i < models.size(); ++i) {
            st.model_index = i;
            render_current(st);
        }
        std::cout << "[OK] 3D Smoke test rendered " << models.size()
                  << " real Banished models on GPU: " << renderer.adapter_name()
                  << " | Audio: " << (audio_ok ? "yes" : "no") << "\n";
        return 0;
    }

    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&st));
    ShowWindow(hwnd, SW_SHOW);

    if (audio_ok) {
        audio.play_sound(music_menu, true, 0.45f);
    }

    auto last_time = std::chrono::steady_clock::now();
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
        const float dt = std::chrono::duration<float>(now - last_time).count();
        last_time = now;

        anim_clock += dt;
        if (st.auto_rotate) {
            st.yaw += dt * 0.45f;
        }
        audio.update();
        render_current(st);
    }

    audio.shutdown();
    renderer.shutdown();
    return 0;
}
