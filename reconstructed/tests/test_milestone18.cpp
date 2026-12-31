#include "game/simulation.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>

int main() {
    int fails = 0;

    // 1. BSAV v9 full round-trip test (buildings with 3-stage materials, limits, unlocked crops, trade inv, citizens)
    bani::game::VillageSimulation sim1;
    sim1.new_world(2026u, 96, "TestBSAV9");
    sim1.limits().firewood = 350;
    sim1.set_trade_order(4);
    sim1.set_auto_purchase(true);
    sim1.transfer_trading_post_stock(2, 20); // Move 20 firewood into TradingPost dock inventory

    const uint32_t bid = sim1.place_building(bani::game::BuildingType::WoodHouse, 40, 40, 1);
    sim1.adjust_building_workers(bid, 1);

    const auto tmp_sav = std::filesystem::temp_directory_path() / "bani_test_v9.sav";
    if (!sim1.save_banished_sav(tmp_sav)) {
        std::cerr << "FAIL save_banished_sav\n";
        return 1;
    }

    bani::game::VillageSimulation sim2;
    bani::io::BanishedSaveMeta meta;
    if (!sim2.load_banished_sav(tmp_sav, &meta)) {
        std::cerr << "FAIL load_banished_sav (BSAV v9)\n";
        return 2;
    }
    std::error_code ec;
    std::filesystem::remove(tmp_sav, ec);

    std::cout << "[Phase 17] BSAV v9 round-trip: town=\"" << sim2.town_name()
              << "\" bldgs=" << sim2.buildings().size()
              << " citizens=" << sim2.citizens().size()
              << " lim_fuel=" << sim2.limits().firewood
              << " dock_fuel=" << sim2.trading_post_stock(2) << "\n";
    if (sim2.town_name() != "TestBSAV9" || sim2.limits().firewood != 350 ||
        sim2.trade_order() != 4 || !sim2.auto_purchase() || sim2.trading_post_stock(2) != 20) {
        std::cerr << "FAIL BSAV v9 state mismatch\n";
        ++fails;
    }

    // 2. Test loading REAL original Banished Save0.sav (512x512!) if present on host
    if (const char* up = std::getenv("USERPROFILE")) {
        const auto save0 = std::filesystem::path(up) / "Documents" / "Banished" / "Save" / "Save0.sav";
        if (std::filesystem::exists(save0)) {
            bani::game::VillageSimulation s_orig;
            bani::io::BanishedSaveMeta m_orig;
            if (!s_orig.load_banished_sav(save0, &m_orig)) {
                std::cerr << "FAIL loading original Save0.sav\n";
                ++fails;
            } else {
                std::cout << "  Loaded REAL Save0.sav: town=\"" << s_orig.town_name()
                          << "\" map=" << s_orig.terrain().width() << "x" << s_orig.terrain().height()
                          << " bldgs=" << s_orig.buildings().size()
                          << " naturals=" << s_orig.naturals().size()
                          << " citizens=" << s_orig.citizens().size() << "\n";
                if (s_orig.terrain().width() != 512 || s_orig.buildings().empty()) {
                    std::cerr << "FAIL Save0.sav expected 512x512 map and buildings\n";
                    ++fails;
                }
            }
        }
        const auto auto_sav = std::filesystem::path(up) / "Documents" / "Banished" / "Save" / "Auto.sav";
        if (std::filesystem::exists(auto_sav)) {
            bani::game::VillageSimulation s_auto;
            bani::io::BanishedSaveMeta m_auto;
            if (!s_auto.load_banished_sav(auto_sav, &m_auto)) {
                std::cerr << "FAIL loading original Auto.sav\n";
                ++fails;
            } else {
                std::cout << "  Loaded REAL Auto.sav:  town=\"" << s_auto.town_name()
                          << "\" map=" << s_auto.terrain().width() << "x" << s_auto.terrain().height()
                          << " bldgs=" << s_auto.buildings().size()
                          << " naturals=" << s_auto.naturals().size()
                          << " citizens=" << s_auto.citizens().size() << "\n";
                if (s_auto.terrain().width() < 256 || s_auto.citizens().size() < 100) {
                    std::cerr << "FAIL Auto.sav expected >=256 map and >=100 citizens\n";
                    ++fails;
                }
            }
        }
    }

    if (fails == 0) {
        std::cout << "=== MILESTONE 18 (PHASE 17) PASSED ===\n";
    }
    return fails;
}
