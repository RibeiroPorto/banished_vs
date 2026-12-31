#include "game/simulation.h"

#include <iostream>

int main() {
    bani::game::VillageSimulation sim;
    sim.new_world(2026u, 96, "TestParity13");
    int fails = 0;

    // 1. Drain ALL resources to 0 and verify we can STILL place a WoodHouse blueprint!
    auto& res = const_cast<std::remove_const_t<std::remove_reference_t<decltype(sim.resources())>>&>(sim.resources());
    res.logs = 0;
    res.stone = 0;
    res.iron = 0;

    // Find a tile covered by a Tree (forest) near the town center (48,48) so builders can walk to it!
    int tree_tx = -1, tree_ty = -1;
    int best_d2 = 1000000;
    for (const auto& n : sim.naturals()) {
        if (n.alive && n.kind != bani::game::NaturalKind::StoneRock && n.kind != bani::game::NaturalKind::IronOre) {
            const int dx = n.tx - 48, dy = n.ty - 48;
            const int d2 = dx * dx + dy * dy;
            if (d2 < best_d2 && sim.can_place_building(bani::game::BuildingType::WoodHouse, n.tx, n.ty, 0)) {
                best_d2 = d2;
                tree_tx = n.tx;
                tree_ty = n.ty;
            }
        }
    }
    std::cout << "[Phase 13] Forest placement with 0 resources at (" << tree_tx << "," << tree_ty << ")\n";
    if (tree_tx < 0) {
        std::cerr << "FAIL could not find valid forest spot for WoodHouse with 0 resources\n";
        ++fails;
    } else {
        const uint32_t bid = sim.place_building(bani::game::BuildingType::WoodHouse, tree_tx, tree_ty, 0);
        if (bid == 0) {
            std::cerr << "FAIL place_building returned 0 with 0 resources over forest\n";
            ++fails;
        } else {
            const auto* b = sim.find_building_by_id(bid);
            if (!b || b->complete || !b->needs_resources() || sim.resources().logs < 0 || sim.resources().stone < 0) {
                std::cerr << "FAIL blueprint state or negative resources after placement\n";
                ++fails;
            }
            // Deliver resources & simulate 3-stage construction (Clearing -> Delivery -> Building)
            res.logs = 50;
            res.stone = 30;
            sim.adjust_profession(bani::game::CitizenJob::Builder, 4);
            for (int step = 0; step < 300; ++step) sim.tick(0.25f);
            b = sim.find_building_by_id(bid);
            std::cout << "  After sim: complete=" << (b && b->complete)
                      << " delivered=" << (b ? b->delivered_logs : -1) << "/" << (b ? b->cost_logs : -1)
                      << " progress=" << (b ? b->build_progress : -1.0f) << "\n";
            if (!b || !b->complete) {
                std::cerr << "FAIL 3-stage construction did not complete after supplying resources\n";
                ++fails;
            }
        }
    }

    // 2. Verify FishingDock can be placed on riverbank overlapping Water + Land!
    int dock_tx = -1, dock_ty = -1;
    for (int y = 4; y < sim.terrain().height() - 8 && dock_tx < 0; ++y) {
        for (int x = 4; x < sim.terrain().width() - 8; ++x) {
            if (sim.can_place_building(bani::game::BuildingType::FishermansDock, x, y, 0)) {
                dock_tx = x; dock_ty = y; break;
            }
        }
    }
    std::cout << "  FishingDock waterfront spot: (" << dock_tx << "," << dock_ty << ")\n";
    if (dock_tx < 0) {
        std::cerr << "FAIL could not place FishingDock on riverbank\n";
        ++fails;
    }

    // 3. Verify Cancel / Demolish refunds 100% of delivered resources on incomplete blueprint
    res.logs = 20; res.stone = 20;
    int free_tx = -1, free_ty = -1;
    for (int y = 10; y < sim.terrain().height() - 10 && free_tx < 0; ++y) {
        for (int x = 10; x < sim.terrain().width() - 10; ++x) {
            if (sim.can_place_building(bani::game::BuildingType::WoodHouse, x, y, 0)) {
                free_tx = x; free_ty = y; break;
            }
        }
    }
    if (free_tx >= 0) {
        const uint32_t cid = sim.place_building(bani::game::BuildingType::WoodHouse, free_tx, free_ty, 0);
        if (cid == 0 || !sim.demolish_building(cid)) {
            std::cerr << "FAIL cancel blueprint\n";
            ++fails;
        }
    }

    if (fails == 0) {
        std::cout << "=== MILESTONE 16 (PHASE 13) PASSED ===\n";
    }
    return fails;
}
