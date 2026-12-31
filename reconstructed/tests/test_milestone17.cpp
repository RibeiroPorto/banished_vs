#include "asset/localization.h"
#include "asset/template_loader.h"
#include "io/mod_manager.h"
#include "io/virtual_fs.h"

#include <filesystem>
#include <iostream>

int main(int argc, char** argv) {
    const std::string data_dir = (argc > 1) ? argv[1] : "D:\\projects\\bani\\Banished\\Win64\\WinData";
    bani::io::ModManager mm;
    const size_t count = mm.scan_directory(data_dir);
    std::cout << "[Phase 15] Scanned .pkm mods in " << data_dir << ": " << count << "\n";
    int fails = 0;
    if (count < 1) {
        std::cerr << "FAIL no .pkm mods found\n";
        return 1;
    }
    for (const auto& m : mm.mods()) {
        std::cout << "  mod: " << m.filename << " | name=\"" << m.name
                  << "\" | files=" << m.file_count
                  << " | icon=" << m.icon_width << "x" << m.icon_height << "\n";
        if (m.file_count == 0) {
            std::cerr << "FAIL empty mod archive: " << m.filename << "\n";
            ++fails;
        }
    }

    // Test load order (move_up / move_down / move_to_top) + config persistence
    if (mm.mods().size() >= 2) {
        const std::string second_name = mm.mods()[1].filename;
        if (!mm.move_up(1) || mm.mods()[0].filename != second_name) {
            std::cerr << "FAIL move_up\n"; ++fails;
        }
        if (!mm.move_down(0) || mm.mods()[1].filename != second_name) {
            std::cerr << "FAIL move_down\n"; ++fails;
        }
        if (!mm.move_to_top(1) || mm.mods()[0].filename != second_name) {
            std::cerr << "FAIL move_to_top\n"; ++fails;
        }
    }

    // Enable real mods & test mounting + TemplateLoader + LocalizationManager + Conflict detection
    mm.set_enabled("oneyearisoneyear.pkm", true);
    mm.set_enabled("DSSmallVillage.pkm", true);
    mm.set_enabled("unlimited.pkm", true);
    const size_t conflicts = mm.detect_conflicts();
    std::cout << "  Conflict scan (3 enabled mods): " << conflicts << " overlapping paths\n";

    const auto tmp_cfg = std::filesystem::temp_directory_path() / "bani_test_mods.cfg";
    if (!mm.save_config(tmp_cfg)) { std::cerr << "FAIL save_config\n"; ++fails; }
    bani::io::ModManager mm2;
    mm2.scan_directory(data_dir);
    if (!mm2.load_config(tmp_cfg) || mm2.enabled_mods().size() != mm.enabled_mods().size()) {
        std::cerr << "FAIL load_config round-trip\n"; ++fails;
    }
    std::error_code ec;
    std::filesystem::remove(tmp_cfg, ec);

    bani::io::VirtualFS vfs;
    vfs.mount_windata_base(data_dir);
    const size_t mounted = mm.mount_enabled(vfs);
    std::cout << "  Mounted enabled mods into VFS: " << mounted << "\n";

    bani::asset::CitizenTemplateData ctd;
    if (bani::asset::TemplateLoader::load_citizen_template(vfs, ctd)) {
        std::cout << "  Citizen aging_factor with oneyearisoneyear.pkm: " << ctd.aging_factor << "\n";
        if (ctd.aging_factor > 1.5f) {
            std::cerr << "FAIL expected oneyearisoneyear.pkm to lower aging_factor (<1.5)\n";
            ++fails;
        }
    }

    std::vector<bani::asset::CustomBuildingTemplate> custom_bldgs;
    const int ccnt = bani::asset::TemplateLoader::discover_custom_buildings(vfs, custom_bldgs, 64);
    std::cout << "  Discovered custom mod buildings (DSSmallVillage): " << ccnt << "\n";
    if (ccnt < 10) {
        std::cerr << "FAIL expected >=10 custom buildings from DSSmallVillage.pkm\n";
        ++fails;
    }

    bani::asset::LocalizationManager loc;
    const int tbls = loc.load_all(vfs);
    std::cout << "  Reloaded LocalizationManager with mods: " << tbls << " tables, " << loc.total_entries() << " entries\n";
    if (tbls < 42) { std::cerr << "FAIL localization reload\n"; ++fails; }

    if (fails == 0) {
        std::cout << "=== MILESTONE 17 (PHASE 15) PASSED ===\n";
    }
    return fails;
}
