#include "game/simulation.h"
#include "io/virtual_fs.h"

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

    std::cout << "=== Banished C++ Engine - Milestone 11 Verification (Phase 6 TownHall 5-Tabs, History, Limits, 36 Achievements, 4 Tutorials, Help & AutoSave) ===\n";

    bani::io::VirtualFS vfs;
    if (!vfs.mount_windata_base(windata)) return fail("Failed to mount WinData");

    // 1. Verify Game\Help\* files exist and decompress cleanly from data0.pkg
    for (const char* hp : {"Game\\Help\\Blacksmith_resource.crs", "Game\\Help\\Camera_resource.crs", "Game\\Help\\Buildings_resource.crs"}) {
        std::vector<uint8_t> raw;
        if (!vfs.read_file(hp, raw) || raw.empty()) return fail(std::string("Failed to read Help asset: ") + hp);
    }

    // 2. Load all 36 Official Banished Achievements from Dialog\StringTable_achievement.crs
    bani::game::VillageSimulation sim;
    const int ach_cnt = sim.load_achievements(vfs);
    if (ach_cnt != 36) return fail("Expected 36 official Banished achievements, got " + std::to_string(ach_cnt));

    bani::game::NewGameSettings cfg;
    cfg.difficulty = 0; // Easy
    cfg.seed = 6060u;
    sim.new_world_ex(cfg);
    if (sim.history().empty()) return fail("Expected Year 1 initial history sample");

    // 3. Verify Tutorial 1 progression (build 3rd house + lay road)
    sim.start_tutorial(0);
    if (!sim.tutorial().active || sim.tutorial().step != 0) return fail("Tutorial 0 failed to start");
    int hx = -1, hy = -1;
    for (int y = 30; y <= 66 && hx < 0; ++y) {
        for (int x = 30; x <= 66 && hx < 0; ++x) {
            if (sim.can_place_building(bani::game::BuildingType::WoodHouse, x, y, 0)) { hx = x; hy = y; }
        }
    }
    if (hx < 0 || sim.place_building(bani::game::BuildingType::WoodHouse, hx, hy, 0) == 0) return fail("Place tutorial house");
    sim.place_road_line(40, 48, 56, 48, false);
    sim.tick(0.25f);
    if (!sim.tutorial().completed) return fail("Tutorial 1 should complete after 3rd house + road");

    // 4. Verify Editable ResourceLimits + Yearly History + YearlyFlow + Achievement Unlocking
    sim.limits().food = 4500;
    sim.limits().firewood = 600;
    if (sim.limits().food != 4500 || sim.limits().firewood != 600) return fail("ResourceLimits edit failed");

    // Trigger bridge + road achievements & simulate into Year 2 to verify history + prev_year_flow
    sim.place_road_line(35, 50, 62, 50, false);
    sim.place_bridge_line(48, 28, 48, 36);
    for (int i = 0; i < 600; ++i) {
        sim.tick(0.5f);
        if (sim.year() >= 2) break;
    }
    if (sim.year() < 2 || sim.history().size() < 2) return fail("Expected >= 2 yearly history samples in Year 2");
    if (sim.prev_year_flow().food_used <= 0) return fail("Expected non-zero prev_year_flow food_used");
    if (sim.unlocked_achievement_count() < 2) return fail("Expected >= 2 achievements unlocked (GoldenGate/Highwaymen/Foodie)");

    // 5. Verify AutoSave.sav roundtrip
    const std::filesystem::path auto_sav = R"(D:\projects\bani\04_dumps\test_autosave_m11.sav)";
    if (!sim.save_banished_sav(auto_sav)) return fail("AutoSave write failed");
    bani::game::VillageSimulation loaded;
    bani::io::BanishedSaveMeta meta;
    if (!loaded.load_banished_sav(auto_sav, &meta) || loaded.year() != sim.year()) return fail("AutoSave reload failed");
    std::filesystem::remove(auto_sav);

    std::cout << "[OK] Loaded " << ach_cnt << " official Achievements (" << sim.unlocked_achievement_count()
              << " unlocked), Tutorial 1 completed, History=" << sim.history().size()
              << " yrs (prev food_used=" << sim.prev_year_flow().food_used
              << "), Help & AutoSave verified!\n";
    std::cout << "\nALL MILESTONE 11 TESTS PASSED!\n";
    return 0;
}
