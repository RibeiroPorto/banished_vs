#include "game/simulation.h"

#include <iostream>

int main() {
    bani::game::VillageSimulation sim;
    sim.new_world(2026u, 96, "EconomyTest");
    int fails = 0;

    // 1. Verify Official RawMaterial trade values & +25% custom order surcharge
    if (bani::game::VillageSimulation::trade_value(0) != 1 ||   // Food=1
        bani::game::VillageSimulation::trade_value(1) != 2 ||   // Log=2
        bani::game::VillageSimulation::trade_value(2) != 4 ||   // Firewood=4
        bani::game::VillageSimulation::trade_value(6) != 7 ||   // Stone=7
        bani::game::VillageSimulation::trade_value(7) != 8 ||   // Tools=8
        bani::game::VillageSimulation::trade_value(10) != 20 || // WarmCoat=20
        bani::game::VillageSimulation::trade_value(11) != 2500) { // Seed=2500
        std::cerr << "FAIL official trade_value mismatch\n";
        ++fails;
    }

    // 2. Transfer firewood into TradingPost dock inventory & execute value-based trade
    sim.summon_trader_boat();
    for (int i = 0; i < 120 && !sim.trader_boat().docked; ++i) sim.tick(0.25f);
    if (!sim.trader_boat().docked) {
        std::cerr << "FAIL trader boat did not dock\n";
        ++fails;
    } else {
        sim.transfer_trading_post_stock(2, 20); // 20 Firewood = value 80
        // Attempt unfair trade (buy 100 food = val 100 for 20 firewood = val 80) -> MUST fail!
        if (sim.execute_value_trade(0, 100, 2, 20, false)) {
            std::cerr << "FAIL unfair trade should be rejected\n";
            ++fails;
        }
        // Fair trade: buy 80 food (val 80) for 20 firewood (val 80) -> MUST succeed!
        if (!sim.execute_value_trade(0, 80, 2, 20, false)) {
            std::cerr << "FAIL fair value trade failed\n";
            ++fails;
        }
        // Custom order (+25% surcharge): buy 80 food -> cost 100; 20 firewood (val 80) MUST fail, 25 firewood (val 100) MUST succeed!
        if (sim.execute_value_trade(0, 80, 2, 20, true)) {
            std::cerr << "FAIL +25% order surcharge not enforced\n";
            ++fails;
        }
        if (!sim.execute_value_trade(0, 80, 2, 25, true)) {
            std::cerr << "FAIL fair +25% order trade failed\n";
            ++fails;
        }
        if (!sim.dismiss_trader_boat() || sim.trader_boat().docked) {
            std::cerr << "FAIL dismiss_trader_boat\n";
            ++fails;
        }
    }

    // 3. Verify rich events with 3D world coordinates & categories
    std::cout << "[Phase 20] Rich events recorded: " << sim.rich_events().size() << "\n";
    bool found_pos_event = false;
    for (const auto& ev : sim.rich_events()) {
        if (ev.has_pos) { found_pos_event = true; break; }
    }
    if (!found_pos_event) {
        std::cerr << "FAIL expected at least one rich event with 3D world coordinates\n";
        ++fails;
    }

    if (fails == 0) {
        std::cout << "=== MILESTONE 19 (PHASE 20) PASSED ===\n";
    }
    return fails;
}
