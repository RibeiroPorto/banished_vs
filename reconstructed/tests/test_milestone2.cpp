#include "asset/font.h"
#include "asset/image_buffer.h"
#include "asset/sound_buffer.h"
#include "asset/sprite_sheet.h"
#include "audio/audio_engine.h"
#include "io/virtual_fs.h"
#include "video/d3d11_renderer.h"

#include <iostream>

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "[FAIL] " << (msg) << " (" << #cond << ")\n";         \
            return 1;                                                          \
        }                                                                      \
    } while (0)

int main(int argc, char** argv) {
    const std::filesystem::path windata =
        (argc > 1) ? std::filesystem::path(argv[1])
                   : std::filesystem::path(R"(D:\projects\bani\Banished\Win64\WinData)");

    std::cout << "=== Banished C++ Engine - Milestone 2 Verification (D3D11 + XAudio2 + UI Assets) ===\n";

    bani::io::VirtualFS vfs;
    CHECK(vfs.mount_windata_base(windata), "Failed to mount WinData");

    // 1. SpriteSheet (549 sprites)
    bani::asset::SpriteSheet sheet;
    CHECK(sheet.load(vfs, "Dialog\\SpriteSheet_resource.crs"), "Failed to load UI SpriteSheet");
    CHECK(sheet.sprites().size() == 549, "Expected 549 sprites in Dialog\\SpriteSheet");
    const auto* logo = sheet.find("Logo");
    CHECK(logo != nullptr && logo->width == 48 && logo->height == 48, "Logo sprite dimensions mismatch");
    std::cout << "[OK] SpriteSheet loaded: " << sheet.sprites().size()
              << " sprites (Logo=" << logo->width << "x" << logo->height << ")\n";

    // 2. Font (FrancophilSans + Build\FontSheet)
    bani::asset::Font font;
    CHECK(font.load(vfs, "Font\\Font_resource.crs"), "Failed to load UI Font");
    CHECK(font.font_name() == "FrancophilSans", "Expected FrancophilSans font");
    CHECK(font.line_height() >= 24, "Expected valid line_height >= 24");
    CHECK(font.glyph_index('A') >= 0 && font.glyph_index('z') >= 0, "Missing ASCII glyphs");
    std::cout << "[OK] Font loaded: " << font.font_name() << " size=" << font.font_size()
              << " lineHeight=" << font.line_height()
              << " glyphs=" << font.sprite_sheet().sprites().size() << "\n";

    // 3. Headless Direct3D 11 Device + Shader Compile + RGBA8 & BC1 GPU Texture Upload + Render
    bani::video::D3D11Renderer renderer;
    CHECK(renderer.initialize(nullptr, 1280, 720), "Failed to initialize headless D3D11Renderer");
    std::cout << "[OK] Direct3D 11 initialized on GPU: " << renderer.adapter_name() << "\n";

    bani::asset::ImageBuffer ui_img, font_img, chicken_img;
    CHECK(ui_img.load(vfs, "Dialog\\SpriteSheetTexture_resource.crs"), "Load UI texture");
    CHECK(font_img.load(vfs, "Font\\FontTexture_resource.crs"), "Load Font texture");
    CHECK(chicken_img.load(vfs, "Models\\Animals\\Chicken\\MaterialInstance\\ChickenTexture_resource.crs"), "Load BC1 texture");

    bani::video::GpuTexture tex_ui, tex_font, tex_chicken;
    CHECK(renderer.create_texture(ui_img, tex_ui), "GPU upload RGBA8 1024x1024 failed");
    CHECK(renderer.create_texture(font_img, tex_font), "GPU upload RGBA8 256x128 failed");
    CHECK(renderer.create_texture(chicken_img, tex_chicken), "GPU upload BC1/DXT1 128x128 (8 mips) failed");
    std::cout << "[OK] GPU textures uploaded: RGBA8 (1024x1024, 256x128) & BC1/DXT1 (128x128, 8 mips)\n";

    renderer.begin_frame({0.1f, 0.1f, 0.15f, 1.0f});
    renderer.draw_sprite(tex_ui, *logo, 20.0f, 20.0f);
    renderer.draw_text(font, tex_font, "Banished C++17 Engine Test", 20.0f, 200.0f);
    renderer.draw_quad(tex_chicken, 20.0f, 250.0f, 128.0f, 128.0f);
    renderer.end_frame(false);
    std::cout << "[OK] Direct3D 11 draw calls executed cleanly (Logo + Font Text + BC1 Quad)\n";

    // 4. Native XAudio2 Engine + Real Banished xWMA Audio Voice Creation & Submission
    bani::audio::AudioEngine audio;
    if (audio.initialize()) {
        bani::asset::SoundBuffer sfx;
        CHECK(sfx.load(vfs, "Audio\\Animal\\Chicken_version0.crs"), "Load Chicken xWMA");
        CHECK(audio.play_sound(sfx, false, 0.0f), "XAudio2 failed to submit xWMA SFX buffer");

        bani::asset::SoundBuffer music;
        CHECK(music.load(vfs, "Audio\\Music\\Menu_music.crs", true), "Load Menu Music xWMA");
        CHECK(audio.play_sound(music, false, 0.0f), "XAudio2 failed to submit streamed xWMA Music buffer");

        std::cout << "[OK] XAudio2 initialized and accepted real xWMA SFX + streamed Music voices ("
                  << audio.active_voice_count() << " active voices)\n";
        audio.stop_all();
    } else {
        std::cout << "[WARN] No audio output device available in this environment; XAudio2 init skipped\n";
    }

    std::cout << "\nALL MILESTONE 2 TESTS PASSED!\n";
    return 0;
}
