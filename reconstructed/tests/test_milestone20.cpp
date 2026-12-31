#include "game/simulation.h"

#include <cstdlib>
#include <iostream>

#define CHECK(cond) do { if (!(cond)) { std::cerr << "[FAIL] Line " << __LINE__ << ": " #cond "\n"; return 1; } } while (0)

int main() {
    using namespace bani::game;
    std::cout << "=== Banished Phase 21-25 Verification (bani_tests20) ===\n";

    VillageSimulation sim;
    sim.new_world(2026u, 96, "ParityTown");

    // 1. Authentic Professions: NO phantom Farmers/Gatherers/Blacksmiths at start!
    CHECK(sim.profession_count(CitizenJob::Farmer) == 0);
    CHECK(sim.profession_count(CitizenJob::Gatherer) == 0);
    CHECK(sim.profession_count(CitizenJob::Blacksmith) == 0);
    CHECK(sim.profession_count(CitizenJob::Builder) == 2);
    CHECK(sim.profession_count(CitizenJob::Woodcutter) == 1);
    CHECK(sim.profession_count(CitizenJob::Laborer) == 7);
    CHECK(sim.adult_count() == 10);
    CHECK(sim.home_count() >= 2);
    std::cout << "[OK] Starting professions: Laborers=" << sim.profession_count(CitizenJob::Laborer)
              << " Builders=" << sim.profession_count(CitizenJob::Builder)
              << " Woodcutter=" << sim.profession_count(CitizenJob::Woodcutter) << "\n";

    // 2. Itemized Per-Building Storage & % full
    CHECK(sim.item_count_global(ItemId::Log, 0) > 0);
    CHECK(sim.item_count_global(ItemId::Venison, 0) > 0);
    CHECK(sim.item_count_global(ItemId::IronTool, 0) > 0);
    bool found_barn_fill = false;
    for (const auto& b : sim.buildings()) {
        if (b.type == BuildingType::StorageBarn && b.storage_fill_ratio() > 0.0f) {
            found_barn_fill = true;
            std::cout << "[OK] StorageBarn itemized stock: " << b.storage_used() << "/" << b.storage_capacity
                      << " (" << static_cast<int>(b.storage_fill_ratio() * 100.0f) << "% full)\n";
        }
    }
    CHECK(found_barn_fill);

    // 3. Place a CropField, let it complete, verify 0 workers = 0 growth!
    const int cx = sim.terrain().width() / 2;
    const int cy = sim.terrain().height() / 2;
    uint32_t field_id = 0;
    for (int dy = -20; dy <= 20 && field_id == 0; ++dy) {
        for (int dx = -20; dx <= 20 && field_id == 0; ++dx) {
            if (sim.can_place_rect_building(BuildingType::CropField, cx + dx, cy + dy, 6, 6)) {
                field_id = sim.place_rect_building(BuildingType::CropField, cx + dx, cy + dy, 6, 6, 0);
            }
        }
    }
    CHECK(field_id != 0);
    for (int i = 0; i < 600; ++i) {
        sim.tick(0.25f);
        if (const auto* fb = sim.find_building_by_id(field_id); fb && fb->complete) break;
    }
    const auto* fb0 = sim.find_building_by_id(field_id);
    CHECK(fb0 && fb0->complete);
    CHECK(fb0->assigned_workers == 0);
    const float growth_before = fb0->crop_growth;
    for (int i = 0; i < 20; ++i) sim.tick(0.25f);
    CHECK(sim.find_building_by_id(field_id)->crop_growth == growth_before);
    std::cout << "[OK] 0 assigned farmers => 0 crop growth (no phantom farming!)\n";

    // Now assign 2 Farmers and verify growth advances!
    CHECK(sim.adjust_profession(CitizenJob::Farmer, 2));
    CHECK(sim.find_building_by_id(field_id)->assigned_workers >= 1);
    CHECK(sim.profession_job_slots(CitizenJob::Farmer) >= 2);
    CHECK(sim.profession_location_count(CitizenJob::Farmer) == 1);
    CHECK(sim.next_building_for_job(CitizenJob::Farmer) == field_id);
    if (!sim.is_winter()) {
        for (int i = 0; i < 20; ++i) sim.tick(0.25f);
        CHECK(sim.find_building_by_id(field_id)->crop_growth > growth_before);
    }
    std::cout << "[OK] Assigned farmers (" << sim.find_building_by_id(field_id)->assigned_workers
              << ") actively grow CropField!\n";

    // 4. Empty Pastures + Purchased Livestock + Split + Empty!
    uint32_t past1 = 0, past2 = 0;
    for (int dy = -26; dy <= 26 && (past1 == 0 || past2 == 0); ++dy) {
        for (int dx = -26; dx <= 26 && (past1 == 0 || past2 == 0); ++dx) {
            if (sim.can_place_rect_building(BuildingType::Pasture, cx + dx, cy + dy, 6, 6)) {
                uint32_t id = sim.place_rect_building(BuildingType::Pasture, cx + dx, cy + dy, 6, 6, 0);
                if (past1 == 0) past1 = id; else past2 = id;
            }
        }
    }
    CHECK(past1 != 0 && past2 != 0);
    for (int i = 0; i < 800; ++i) {
        sim.tick(0.25f);
        if (sim.find_building_by_id(past1)->complete && sim.find_building_by_id(past2)->complete) break;
    }
    CHECK(sim.find_building_by_id(past1)->complete && sim.find_building_by_id(past2)->complete);
    CHECK(sim.pasture_animal_count(past1) == 0);
    CHECK(sim.find_building_by_id(past1)->pasture_species == -1);
    std::cout << "[OK] Newly built Pastures start EMPTY (0 animals)!\n";

    const int placed = sim.deliver_purchased_livestock(0, 4);
    CHECK(placed == 4);
    CHECK(sim.pasture_animal_count(past1) == 4);
    CHECK(sim.split_pasture(past1));
    CHECK(sim.pasture_animal_count(past1) == 2 && sim.pasture_animal_count(past2) == 2);
    CHECK(sim.empty_pasture(past2));
    CHECK(sim.pasture_animal_count(past2) == 0);
    std::cout << "[OK] Purchased Cattle delivered, split (2+2), and emptied cleanly!\n";

    // 5. Trading Post 4-Tab API (Desired, Auto-Purchase priority, Orders +25%, Itemized Values)
    CHECK(VillageSimulation::item_info(ItemId::Beef).trade_value == 3);
    CHECK(VillageSimulation::item_info(ItemId::Squash).trade_value == 1);
    CHECK(VillageSimulation::item_info(ItemId::Stone).trade_value == 7);
    CHECK(VillageSimulation::item_info(ItemId::HideCoat).trade_value == 15);
    sim.adjust_trade_desired(ItemId::Firewood, 100);
    CHECK(sim.trade_desired(ItemId::Firewood) == 100);
    sim.set_auto_purchase_mode(AutoPurchaseMode::OnArrive);
    CHECK(sim.auto_purchase_mode() == AutoPurchaseMode::OnArrive);
    const auto cat0_before = sim.auto_purchase_rules()[0].category;
    sim.move_auto_purchase_rule(1, -1);
    CHECK(sim.auto_purchase_rules()[1].category == cat0_before);
    sim.set_order_frequency(OrderFrequency::EveryVisit);
    sim.toggle_order_item(3);
    CHECK(sim.is_order_item_selected(3));
    std::cout << "[OK] Trading Post 4-tab API (Inventory/Trade/Purchase/Orders) verified!\n";

    // 6. Multi-Year History & TownHall Production/Graphs data
    CHECK(!sim.history().empty());
    CHECK(sim.history().back().adults > 0);
    sim.adjust_category_limit(ResourceCategory::Textiles, 100);
    CHECK(sim.category_limit(ResourceCategory::Textiles) == 300);
    std::cout << "[OK] Multi-year History & Production/Graphs categories verified!\n";

    std::cout << "=== ALL PHASE 21-25 TESTS PASSED! ===\n";
    return 0;
}
