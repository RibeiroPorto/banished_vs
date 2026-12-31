#include "asset/localization.h"
#include "asset/sprite_sheet.h"
#include "io/virtual_fs.h"
#include "video/ui_chrome.h"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    const std::string data_dir = (argc > 1) ? argv[1] : "D:\\projects\\bani\\Banished\\Win64\\WinData";
    bani::io::VirtualFS vfs;
    if (!vfs.mount_package(data_dir + "\\data0.pkg")) {
        std::cerr << "Failed to mount data0.pkg\n";
        return 1;
    }

    int fails = 0;

    // 1. Verify LocalizationManager loads all 42 official StringTable_*.crs files
    bani::asset::LocalizationManager loc;
    const int tables = loc.load_all(vfs);
    std::cout << "[Phase 10] Loaded StringTables: " << tables
              << " total entries=" << loc.total_entries() << "\n";
    if (tables < 42 || loc.total_entries() < 1200) {
        std::cerr << "FAIL expected >=42 StringTables and >=1200 entries\n";
        ++fails;
    }
    std::cout << "  mainMenu:Title       = " << loc.get("mainMenu", "Title") << "\n";
    std::cout << "  mainMenu:NewGame     = " << loc.get("mainMenu", "NewGame") << "\n";
    std::cout << "  mainMenu:Options     = " << loc.get("mainMenu", "Options") << "\n";
    std::cout << "  mainMenu:Quit        = " << loc.get("mainMenu", "Quit") << "\n";
    std::cout << "  seasons:EarlySpring  = " << loc.get("seasons", "EarlySpring") << "\n";

    // 2. Verify Dialog\SpriteSheet_resource.crs 9-slice buttons & icons
    bani::asset::SpriteSheet ui_sheet;
    if (!ui_sheet.load(vfs, "Dialog\\SpriteSheet_resource.crs")) {
        std::cerr << "FAIL load Dialog\\SpriteSheet_resource.crs\n";
        return 2;
    }
    bani::video::GpuTexture dummy_tex;
    dummy_tex.width = 1024;
    dummy_tex.height = 1024;
    bani::video::UiChrome chrome;
    chrome.init(&ui_sheet, &dummy_tex);
    std::cout << "  Dialog\\SpriteSheet sprites=" << ui_sheet.sprites().size()
              << " resolved_buttons=" << chrome.resolved_button_sprites()
              << " resolved_borders=" << chrome.resolved_border_sprites() << "\n";
    if (chrome.resolved_button_sprites() < 36 || chrome.resolved_border_sprites() < 36) {
        std::cerr << "FAIL expected 36 button sprites and >=36 border sprites\n";
        ++fails;
    }

    // Print exact sprite names for borders / icons so Phase 11 uses 100% exact keys
    int printed = 0;
    for (const auto& sp : ui_sheet.sprites()) {
        if (sp.name.find("Small") != std::string::npos ||
            sp.name.find("Heart") != std::string::npos ||
            sp.name.find("Star") != std::string::npos ||
            sp.name.find("Close") != std::string::npos ||
            sp.name.find("Pin") != std::string::npos ||
            sp.name.find("Border") != std::string::npos ||
            sp.name.find("Dialog") != std::string::npos) {
            if (printed < 35) {
                std::cout << "  sprite: " << sp.name << " (" << sp.width << "x" << sp.height << ")\n";
                ++printed;
            }
        }
    }

    if (fails == 0) {
        std::cout << "=== MILESTONE 15 (PHASE 10) PASSED ===\n";
    }
    return fails;
}
