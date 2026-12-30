#include "asset/image_buffer.h"
#include "asset/sound_buffer.h"
#include "asset/string_table.h"
#include "io/crs_reader.h"
#include "io/virtual_fs.h"

#include <chrono>
#include <iostream>

#define CHECK(cond, msg)                                                           \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::cerr << "[FAIL] " << (msg) << " (" << #cond << ")\n";             \
            return 1;                                                              \
        }                                                                          \
    } while (0)

int main(int argc, char** argv) {
    const std::filesystem::path windata =
        (argc > 1) ? std::filesystem::path(argv[1])
                   : std::filesystem::path(R"(D:\projects\bani\Banished\Win64\WinData)");

    std::cout << "=== Banished C++ Engine - Milestone 1 Verification ===\n";
    std::cout << "WinData: " << windata.string() << "\n\n";

    // 1. Mount all base packages into VirtualFS
    bani::io::VirtualFS vfs;
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(vfs.mount_windata_base(windata), "Failed to mount WinData base packages");
    const auto t1 = std::chrono::steady_clock::now();
    const auto mount_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();

    std::cout << "[OK] Mounted " << vfs.package_count() << " packages ("
              << vfs.total_entry_count() << " entries) in " << mount_ms << " ms\n";
    CHECK(vfs.package_count() >= 2, "Expected at least data0.pkg and data1.pkg");
    CHECK(vfs.total_entry_count() >= 5800, "Expected >= 5800 total asset entries");

    // 2. Test StringTable loading
    bani::asset::StringTable seasons;
    CHECK(seasons.load(vfs, "Dialog\\StringTable_seasons.crs"), "Failed to load StringTable_seasons");
    std::cout << "[OK] StringTable_seasons loaded (" << seasons.size() << " entries): ";
    for (size_t i = 0; i < seasons.entries().size() && i < 4; ++i) {
        std::cout << seasons.entries()[i].first << "=\"" << seasons.entries()[i].second << "\" ";
    }
    std::cout << "\n";

    bani::asset::StringTable achievements;
    CHECK(achievements.load(vfs, "Dialog\\StringTable_achievement.crs"), "Failed to load StringTable_achievement");
    CHECK(achievements.size() > 20, "Expected > 20 achievement strings");
    std::cout << "[OK] StringTable_achievement loaded (" << achievements.size() << " entries)\n";

    // 3. Test Audio::SoundBuffer (in-memory SFX + streamed music .str)
    bani::asset::SoundBuffer chicken_sfx;
    CHECK(chicken_sfx.load(vfs, "Audio\\Animal\\Chicken_version0.crs"), "Failed to load Chicken SFX");
    CHECK(!chicken_sfx.is_streamed(), "Chicken SFX should not be streamed");
    CHECK(chicken_sfx.wave_format().format_tag == 0x0161, "Expected xWMA format tag 0x0161");
    CHECK(chicken_sfx.wave_format().samples_per_sec == 44100, "Expected 44100 Hz");
    CHECK(!chicken_sfx.audio_data().empty(), "Expected non-empty SFX audio payload");
    std::cout << "[OK] SFX Audio\\Animal\\Chicken_version0.crs: "
              << chicken_sfx.wave_format().samples_per_sec << " Hz, "
              << chicken_sfx.wave_format().channels << " ch, "
              << chicken_sfx.duration_seconds() << " s, "
              << chicken_sfx.audio_data().size() << " bytes xWMA\n";

    bani::asset::SoundBuffer menu_music;
    CHECK(menu_music.load(vfs, "Audio\\Music\\Menu_music.crs", true), "Failed to load Menu music + .str");
    CHECK(menu_music.is_streamed(), "Menu music should be streamed");
    CHECK(!menu_music.audio_data().empty(), "Expected non-empty streamed .str payload");
    std::cout << "[OK] Music Audio\\Music\\Menu_music.crs: "
              << menu_music.wave_format().samples_per_sec << " Hz, "
              << menu_music.wave_format().channels << " ch, "
              << menu_music.duration_seconds() << " s, "
              << menu_music.audio_data().size() << " bytes (.str)\n";

    // 4. Test Video::ImageBuffer (UI RGBA8 + 3D BC1/DXT1 textures)
    const char* img_paths[] = {
        "Cursor\\Arrow_resource.crs",
        "Dialog\\SpriteSheetTexture_resource.crs",
        "Font\\FontTexture_resource.crs",
        "Models\\Animals\\Chicken\\MaterialInstance\\ChickenTexture_resource.crs",
    };
    for (const char* p : img_paths) {
        bani::asset::ImageBuffer img;
        CHECK(img.load(vfs, p), std::string("Failed to load ImageBuffer: ") + p);
        CHECK(img.width() > 0 && img.height() > 0, "Invalid image dimensions");
        CHECK(!img.mips().empty(), "Expected at least 1 mip level");
        CHECK(img.pixel_format() != bani::asset::PixelFormat::Unknown, "Unknown pixel format");
        std::cout << "[OK] Texture " << p << ": "
                  << img.width() << "x" << img.height()
                  << ", " << bani::asset::ImageBuffer::format_name(img.pixel_format())
                  << ", " << img.mips().size() << " mip(s)\n";
    }

    // 5. Stress test: decompress and parse CRS headers across ALL Audio & Font & Cursor .crs assets
    size_t crs_ok = 0;
    const auto t2 = std::chrono::steady_clock::now();
    for (const char* prefix : {"Audio\\", "Font\\", "Cursor\\", "Dialog\\StringTable"}) {
        for (const auto& path : vfs.list_prefix(prefix)) {
            if (path.size() < 4 || path.substr(path.size() - 4) != ".crs") continue;
            std::vector<uint8_t> buf;
            CHECK(vfs.read_file(path, buf), "Failed to read " + path);
            bani::io::CrsHeader hdr;
            CHECK(bani::io::parse_crs_header(buf, hdr), "Failed to parse CRS header " + path);
            ++crs_ok;
        }
    }
    const auto t3 = std::chrono::steady_clock::now();
    const auto scan_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t3 - t2).count();
    std::cout << "[OK] Stress-tested " << crs_ok << " .crs assets (LZF + CRS header) in "
              << scan_ms << " ms\n";

    std::cout << "\nALL MILESTONE 1 TESTS PASSED!\n";
    return 0;
}
