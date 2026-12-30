#include "asset/image_buffer.h"
#include "asset/sound_buffer.h"
#include "asset/sprite_sheet.h"
#include "audio/audio_engine.h"
#include "game/simulation.h"
#include "io/virtual_fs.h"
#include "math/math3d.h"
#include "video/d3d11_renderer.h"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

int fail(const std::string& msg) {
    std::cerr << "[FAIL] " << msg << "\n";
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path windata =
        (argc > 1) ? std::filesystem::path(argv[1]) : std::filesystem::path(R"(D:\projects\bani\Banished\Win64\WinData)");

    std::cout << "=== Banished C++ Engine - Milestone 8 Verification (Phase 3 Audio, StatusIcons, TiledDecals, Radius & Paths) ===\n";

    bani::io::VirtualFS vfs;
    if (!vfs.mount_windata_base(windata)) return fail("Failed to mount WinData");

    // 1. Verify all 16 Banished Music tracks (header + stream metadata)
    static const char* MUSIC_TRACKS[16] = {
        "Audio\\Music\\Awesomer_music.crs",      "Audio\\Music\\Blacksmith_music.crs",
        "Audio\\Music\\CalmWaters_music.crs",    "Audio\\Music\\Cemetery_music.crs",
        "Audio\\Music\\Gatherers_music.crs",     "Audio\\Music\\IceStorm_music.crs",
        "Audio\\Music\\Interlude_music.crs",     "Audio\\Music\\Menu_music.crs",
        "Audio\\Music\\Merchant_music.crs",      "Audio\\Music\\Mountain_music.crs",
        "Audio\\Music\\Outbreak_music.crs",      "Audio\\Music\\ShiveringPines_music.crs",
        "Audio\\Music\\Snowfall_music.crs",      "Audio\\Music\\Tailor_music.crs",
        "Audio\\Music\\Wheat_music.crs",         "Audio\\Music\\Zoom_music.crs",
    };
    bani::asset::SoundBuffer first_music;
    for (int i = 0; i < 16; ++i) {
        bani::asset::SoundBuffer sb;
        if (!sb.load(vfs, MUSIC_TRACKS[i], i == 0)) {
            return fail(std::string("Failed to load Music track: ") + MUSIC_TRACKS[i]);
        }
        if (i == 0) first_music = std::move(sb);
    }

    // 2. Verify all 9 UI SFX + 24 Tool SFX (6x4) + 12 Animal SFX (3x4) + 3 Spatial Ambient Loops
    static const char* UI_SFX[9] = {
        "Audio\\UI\\Alert_resource.crs",          "Audio\\UI\\BeginDrag_resource.crs",
        "Audio\\UI\\ButtonDown_resource.crs",     "Audio\\UI\\ButtonUp_resource.crs",
        "Audio\\UI\\EndDrag_resource.crs",        "Audio\\UI\\PlacementError_resource.crs",
        "Audio\\UI\\PlacementMove_resource.crs",  "Audio\\UI\\PlacementThunk_resource.crs",
        "Audio\\UI\\Warning_resource.crs",
    };
    bani::asset::SoundBuffer ui_btn, tool_axe, amb_river;
    for (int i = 0; i < 9; ++i) {
        bani::asset::SoundBuffer sb;
        if (!sb.load(vfs, UI_SFX[i])) return fail(std::string("Failed to load UI SFX: ") + UI_SFX[i]);
        if (i == 2) ui_btn = std::move(sb);
    }

    static const char* TOOL_BASES[6] = {
        "Audio\\Tool\\AxeChopEffect", "Audio\\Tool\\HammerEffect", "Audio\\Tool\\PickAxeEffect",
        "Audio\\Tool\\SawEffect", "Audio\\Tool\\HoeEffect", "Audio\\Tool\\AnvilEffect",
    };
    int tool_clips = 0;
    for (int t = 0; t < 6; ++t) {
        for (int v = 0; v < 4; ++v) {
            bani::asset::SoundBuffer sb;
            const std::string p = std::string(TOOL_BASES[t]) + "_version" + std::to_string(v) + ".crs";
            if (!sb.load(vfs, p)) return fail("Failed to load Tool SFX: " + p);
            if (t == 0 && v == 0) tool_axe = std::move(sb);
            ++tool_clips;
        }
    }

    static const char* ANIMAL_BASES[3] = {"Audio\\Animal\\Cow", "Audio\\Animal\\Sheep", "Audio\\Animal\\Chicken"};
    int animal_clips = 0;
    for (int a = 0; a < 3; ++a) {
        for (int v = 0; v < 4; ++v) {
            bani::asset::SoundBuffer sb;
            const std::string p = std::string(ANIMAL_BASES[a]) + "_version" + std::to_string(v) + ".crs";
            if (!sb.load(vfs, p)) return fail("Failed to load Animal SFX: " + p);
            ++animal_clips;
        }
    }

    static const char* AMBIENT_SFX[3] = {
        "Audio\\Effects\\RiverEffect_version0.crs",
        "Audio\\Effects\\WindEffect_version0.crs",
        "Audio\\Effects\\CrowdEffect_version0.crs",
    };
    for (int i = 0; i < 3; ++i) {
        bani::asset::SoundBuffer sb;
        if (!sb.load(vfs, AMBIENT_SFX[i])) return fail(std::string("Failed to load Ambient SFX: ") + AMBIENT_SFX[i]);
        if (i == 0) amb_river = std::move(sb);
    }

    bani::audio::AudioEngine audio;
    if (!audio.initialize()) return fail("AudioEngine initialize failed");
    audio.set_channel_volume(bani::audio::AudioChannel::Music, 0.25f);
    audio.set_channel_volume(bani::audio::AudioChannel::Ambient, 0.40f);
    if (!audio.play_tagged("music", first_music, bani::audio::AudioChannel::Music, false, 1.0f)) {
        return fail("Failed to start tagged music stream");
    }
    if (!audio.play_tagged("ambient_river", amb_river, bani::audio::AudioChannel::Ambient, true, 0.5f)) {
        return fail("Failed to start tagged spatial ambient loop");
    }
    audio.set_tagged_volume("ambient_river", 0.3f);
    if (!audio.is_tagged_playing("music") || !audio.is_tagged_playing("ambient_river")) {
        return fail("Tagged voices should report active");
    }
    if (!audio.play_ui(ui_btn, 0.5f) || !audio.play_sfx_3d(tool_axe, 10.0f, 30.0f, 0.5f)) {
        return fail("Failed to play UI or 3D positional SFX");
    }
    std::cout << "[OK] Audio Phase 3 verified: 16 Music tracks, 9 UI SFX, " << tool_clips
              << " Tool SFX, " << animal_clips << " Animal SFX, 3 Spatial Ambients (active voices="
              << audio.active_voice_count() << ")\n";
    audio.shutdown();

    // 3. Verify StatusIcons SpriteSheets & Textures
    bani::asset::SpriteSheet bicon_sheet, cicon_sheet;
    bani::asset::ImageBuffer bicon_img, cicon_img;
    if (!bicon_sheet.load(vfs, "StatusIcons\\BuildingIconSpriteSheet_resource.crs") ||
        !bicon_img.load(vfs, "StatusIcons\\BuildingIconSpriteSheetTexture_resource.crs") ||
        !bicon_sheet.find("WorkersUnavailable") || !bicon_sheet.find("WorkDisabled") ||
        !bicon_sheet.find("LimitProduction")) {
        return fail("Failed to load BuildingIconSpriteSheet");
    }
    if (!cicon_sheet.load(vfs, "StatusIcons\\CitizenIconSpriteSheet_resource.crs") ||
        !cicon_img.load(vfs, "StatusIcons\\CitizenIconSpriteSheetTexture_resource.crs") ||
        !cicon_sheet.find("CitizenDiseaseSmall") || !cicon_sheet.find("CitizenColdSmall") ||
        !cicon_sheet.find("CitizenHomeSmall")) {
        return fail("Failed to load CitizenIconSpriteSheet");
    }

    // 4. Verify all 8 Terrain TiledDecals textures + GPU draw_world_tris & world_to_screen
    static const char* DECAL_TEXS[8] = {
        "Terrain\\TiledDecals\\CropFieldTexture_resource.crs",
        "Terrain\\TiledDecals\\OrchardTexture_resource.crs",
        "Terrain\\TiledDecals\\PastureTexture_resource.crs",
        "Terrain\\TiledDecals\\StorageYardTexture_resource.crs",
        "Terrain\\TiledDecals\\BuildingFootprint1Texture_resource.crs",
        "Terrain\\TiledDecals\\BuildingFootprint7Texture_resource.crs",
        "Terrain\\TiledDecals\\SelectAreaTexture_resource.crs",
        "Terrain\\TiledDecals\\ClearAreaTexture_resource.crs",
    };

    bani::video::D3D11Renderer renderer;
    if (!renderer.initialize(nullptr, 640, 360)) return fail("Failed to init headless D3D11Renderer");

    bani::video::GpuTexture tex_bicon, tex_cicon, tex_decal_first;
    if (!renderer.create_texture(bicon_img, tex_bicon) || !renderer.create_texture(cicon_img, tex_cicon)) {
        return fail("Failed to upload StatusIcons textures to GPU");
    }
    for (int i = 0; i < 8; ++i) {
        bani::asset::ImageBuffer dimg;
        if (!dimg.load(vfs, DECAL_TEXS[i])) return fail(std::string("Failed to load TiledDecal: ") + DECAL_TEXS[i]);
        bani::video::GpuTexture gt;
        if (!renderer.create_texture(dimg, gt)) return fail(std::string("Failed to upload TiledDecal: ") + DECAL_TEXS[i]);
        if (i == 0) tex_decal_first = std::move(gt);
    }

    // Verify building_radius, building_job, world_to_screen, draw_world_tris & draw_sprite_sized
    if (bani::game::VillageSimulation::building_radius(bani::game::BuildingType::Market) < 15.0f ||
        bani::game::VillageSimulation::building_job(bani::game::BuildingType::Blacksmith) != bani::game::CitizenJob::Blacksmith) {
        return fail("building_radius / building_job mismatch");
    }

    const auto view = bani::math::Mat4::look_at_lh({48.0f, 30.0f, 18.0f}, {48.0f, 48.0f, 1.0f}, {0.0f, 0.0f, 1.0f});
    const auto proj = bani::math::Mat4::perspective_lh(0.785398f, 640.0f / 360.0f, 0.2f, 200.0f);
    const auto vp = bani::math::Mat4::multiply(view, proj);
    float sx = 0.0f, sy = 0.0f;
    if (!bani::math::Mat4::world_to_screen({48.0f, 48.0f, 1.0f}, vp, 640.0f, 360.0f, sx, sy) ||
        std::abs(sx - 320.0f) > 5.0f || std::abs(sy - 180.0f) > 5.0f) {
        return fail("world_to_screen projection failed");
    }

    renderer.begin_frame({0.1f, 0.2f, 0.3f, 1.0f});
    renderer.begin_3d(vp);
    std::vector<bani::video::D3D11Renderer::WorldVertex> tris = {
        {{46.0f, 46.0f, 1.1f}, 0.0f, 0.0f, {1, 1, 1, 0.85f}},
        {{50.0f, 46.0f, 1.1f}, 1.0f, 0.0f, {1, 1, 1, 0.85f}},
        {{50.0f, 50.0f, 1.1f}, 1.0f, 1.0f, {1, 1, 1, 0.85f}},
    };
    renderer.draw_world_tris(tris, &tex_decal_first);
    renderer.draw_world_tris(tris, nullptr);
    renderer.begin_2d();
    renderer.draw_sprite_sized(tex_bicon, *bicon_sheet.find("WorkersUnavailable"), sx - 14.0f, sy - 14.0f, 28.0f, 28.0f);
    renderer.draw_sprite_sized(tex_cicon, *cicon_sheet.find("CitizenDiseaseSmall"), sx + 16.0f, sy - 10.0f, 20.0f, 20.0f);
    renderer.end_frame(false);

    std::cout << "[OK] StatusIcons (" << bicon_sheet.sprites().size() << "+" << cicon_sheet.sprites().size()
              << " sprites), 8 TiledDecals, world_to_screen & GPU draw_world_tris verified on "
              << renderer.adapter_name() << "\n";
    std::cout << "\nALL MILESTONE 8 TESTS PASSED!\n";
    return 0;
}
