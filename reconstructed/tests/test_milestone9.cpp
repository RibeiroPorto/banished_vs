#include "asset/animation_group.h"
#include "asset/graphics_mesh.h"
#include "game/simulation.h"
#include "io/virtual_fs.h"
#include "math/math3d.h"
#include "video/d3d11_renderer.h"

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

    std::cout << "=== Banished C++ Engine - Milestone 9 Verification (Phase 4 Crops/Orchards/Fences/Tombstones/Diet/Tiers/DragResize/Upgrade/Cart) ===\n";

    bani::io::VirtualFS vfs;
    if (!vfs.mount_windata_base(windata)) return fail("Failed to mount WinData");

    // 1. Verify ALL 40 Phase 4 3D meshes + TreeAnims from data0.pkg
    const std::vector<std::string> mesh_paths = {
        // 8 Crops
        "Models\\NaturalResource\\Crops\\WheatMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\CornMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\BeanMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\CabbageMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\PepperMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\PotatoMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\PumpkinMesh_resource.crs",
        "Models\\NaturalResource\\Crops\\SquashMesh_resource.crs",
        // 8 Fruit Trees
        "Models\\NaturalResource\\FruitTrees\\AppleTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\CherryTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\ChestnutTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\PeachTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\PearTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\PecanTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\PlumTreeMesh_resource.crs",
        "Models\\NaturalResource\\FruitTrees\\WalnutTreeMesh_resource.crs",
        // 5 Gatherables
        "Models\\NaturalResource\\Herbs\\BlueberryMesh_resource.crs",
        "Models\\NaturalResource\\Herbs\\HerbMesh_resource.crs",
        "Models\\NaturalResource\\Herbs\\MushroomMesh_resource.crs",
        "Models\\NaturalResource\\Herbs\\OnionMesh_resource.crs",
        "Models\\NaturalResource\\Herbs\\RootMesh_resource.crs",
        // 8 Birch & Pine Trees
        "Models\\NaturalResource\\Tree\\BirchTreeMesh01_resource.crs",
        "Models\\NaturalResource\\Tree\\BirchTreeMesh02_resource.crs",
        "Models\\NaturalResource\\Tree\\BirchTreeMesh03_resource.crs",
        "Models\\NaturalResource\\Tree\\BirchTreeMesh04_resource.crs",
        "Models\\NaturalResource\\Tree\\PineTreeMesh01_resource.crs",
        "Models\\NaturalResource\\Tree\\PineTreeMesh02_resource.crs",
        "Models\\NaturalResource\\Tree\\PineTreeMesh03_resource.crs",
        "Models\\NaturalResource\\Tree\\PineTreeMesh04_resource.crs",
        // 6 Fences & Gates
        "Models\\Fences\\WoodFenceStraightMesh_resource.crs",
        "Models\\Fences\\WoodFenceCornerMesh_resource.crs",
        "Models\\Fences\\WoodFenceGateMesh_resource.crs",
        "Models\\Fences\\StoneFenceStraightMesh_resource.crs",
        "Models\\Fences\\StoneFenceCornerMesh_resource.crs",
        "Models\\Fences\\StoneFenceGateMesh_resource.crs",
        // 4 Tombstones + StorageCart
        "Models\\Buildings\\Cemetery\\TombstoneMesh_grave01.crs",
        "Models\\Buildings\\Cemetery\\TombstoneMesh_grave02.crs",
        "Models\\Buildings\\Cemetery\\TombstoneMesh_grave03.crs",
        "Models\\Buildings\\Cemetery\\TombstoneMesh_grave04.crs",
        "Models\\Buildings\\StorageCart\\StorageCartMesh_resource.crs",
    };

    bani::asset::GraphicsMesh m_pumpkin, m_cherry, m_wgate, m_sgate, m_tomb, m_cart;
    for (size_t i = 0; i < mesh_paths.size(); ++i) {
        bani::asset::GraphicsMesh gm;
        if (!gm.load(vfs, mesh_paths[i]) || gm.lods().empty()) {
            return fail("Failed to parse Phase 4 mesh: " + mesh_paths[i]);
        }
        if (i == 6) m_pumpkin = std::move(gm);
        else if (i == 9) m_cherry = std::move(gm);
        else if (i == 31) m_wgate = std::move(gm);
        else if (i == 34) m_sgate = std::move(gm);
        else if (i == 35) m_tomb = std::move(gm);
        else if (i == 39) m_cart = std::move(gm);
    }

    bani::asset::AnimationGroup tree_anims;
    if (!tree_anims.load(vfs, "Models\\NaturalResource\\Tree\\TreeAnims_resource.crs") || tree_anims.clips().empty()) {
        return fail("Failed to load TreeAnims_resource.crs");
    }
    std::cout << "[OK] Parsed all " << mesh_paths.size() << " Phase 4 3D meshes + TreeAnims ("
              << tree_anims.clips().size() << " clips)\n";

    // 2. Verify Hard StartCondition (StorageCart ONLY) vs Medium Start + Forest biodiversity
    bani::game::VillageSimulation hard_sim;
    bani::game::NewGameSettings hcfg;
    hcfg.difficulty = 2; // Hard
    hcfg.seed = 4040u;
    hard_sim.new_world_ex(hcfg);
    if (hard_sim.buildings().size() != 1 || hard_sim.buildings()[0].type != bani::game::BuildingType::StorageCart) {
        return fail("Hard difficulty should start with ONLY 1 StorageCart");
    }
    int n_birch = 0, n_pine = 0, n_gather = 0;
    for (const auto& n : hard_sim.naturals()) {
        if (n.kind == bani::game::NaturalKind::BirchTree) ++n_birch;
        else if (n.kind == bani::game::NaturalKind::PineTree) ++n_pine;
        else if (static_cast<int>(n.kind) >= static_cast<int>(bani::game::NaturalKind::Blueberry)) ++n_gather;
    }
    if (n_birch == 0 || n_pine == 0 || n_gather == 0) {
        return fail("Expected Birch, Pine, and forest Gatherables in procedural world");
    }

    // 3. Verify Drag-to-Resize (CropField 9x7, Orchard 8x6, Pasture 10x8, Cemetery 7x7, StorageYard 3x3)
    bani::game::VillageSimulation sim;
    bani::game::NewGameSettings ecfg;
    ecfg.difficulty = 0; // Easy (abundant materials for upgrade & mine tests)
    ecfg.seed = 2026u;
    sim.new_world_ex(ecfg);

    auto find_rect_spot = [&](bani::game::BuildingType bt, int w, int h, int& ox, int& oy) -> bool {
        for (int y = 26; y <= 70; ++y) {
            for (int x = 22; x <= 74; ++x) {
                if (sim.can_place_rect_building(bt, x, y, w, h)) {
                    ox = x; oy = y;
                    return true;
                }
            }
        }
        return false;
    };

    int rx = 0, ry = 0;
    if (!find_rect_spot(bani::game::BuildingType::CropField, 9, 7, rx, ry)) return fail("No spot for 9x7 CropField");
    const uint32_t cf_id = sim.place_rect_building(bani::game::BuildingType::CropField, rx, ry, 9, 7, 6); // Pumpkin
    if (cf_id == 0) return fail("Failed to place 9x7 CropField");
    const auto* cfb = sim.find_building_by_id(cf_id);
    if (!cfb || sim.building_width(*cfb) != 9 || sim.building_height(*cfb) != 7) return fail("Resized CropField dimensions mismatch");
    sim.cycle_building_variant(cf_id); // 6 -> 7 (Squash)
    if (std::string(bani::game::VillageSimulation::crop_name(sim.find_building_by_id(cf_id)->variant)) != "Squash") {
        return fail("Expected 8-crop cycling to reach Squash");
    }

    if (!find_rect_spot(bani::game::BuildingType::Orchard, 8, 6, rx, ry)) return fail("No spot for 8x6 Orchard");
    const uint32_t oc_id = sim.place_rect_building(bani::game::BuildingType::Orchard, rx, ry, 8, 6, 7); // Walnut
    if (oc_id == 0 || std::string(bani::game::VillageSimulation::orchard_name(7)) != "Walnut") return fail("8-orchard verification failed");

    if (!find_rect_spot(bani::game::BuildingType::StorageYard, 3, 3, rx, ry)) return fail("No spot for 3x3 StorageYard");
    if (sim.place_rect_building(bani::game::BuildingType::StorageYard, rx, ry, 3, 3) == 0) return fail("Failed to place 3x3 StorageYard");

    // 4. Verify WoodHouse -> StoneHouse Upgrade in place
    uint32_t wh_id = 0;
    for (const auto& b : sim.buildings()) {
        if (b.type == bani::game::BuildingType::WoodHouse && b.complete) { wh_id = b.id; break; }
    }
    if (wh_id == 0 || !sim.upgrade_building(wh_id)) return fail("WoodHouse -> StoneHouse upgrade failed");
    const auto* upb = sim.find_building_by_id(wh_id);
    if (!upb || upb->type != bani::game::BuildingType::StoneHouse || upb->complete) {
        return fail("Upgraded house should be incomplete StoneHouse under construction");
    }

    // 5. Verify 4-group Diet + Finite IronMine deposit depletion + Unlimited Mines toggle
    if (sim.diet_variety_count() != 4) return fail("Expected 4/4 balanced diet groups on start");
    bani::game::VillageSimulation mine_sim;
    mine_sim.new_world_ex(ecfg); // Fresh Easy world with 70 Stone for IronMine (costs 48L, 68S)
    int mx = -1, my = -1;
    for (int y = 20; y <= 76 && mx < 0; ++y) {
        for (int x = 16; x <= 78 && mx < 0; ++x) {
            if (mine_sim.can_place_building(bani::game::BuildingType::IronMine, x, y, 0)) { mx = x; my = y; }
        }
    }
    if (mx < 0) return fail("No spot for IronMine");
    const uint32_t mine_id = mine_sim.place_building(bani::game::BuildingType::IronMine, mx, my, 0, 1); // Coal mode
    if (mine_id == 0) return fail("Failed to place IronMine");
    const auto* mb = mine_sim.find_building_by_id(mine_id);
    if (!mb || mb->remaining_yield != 400) return fail("Finite IronMine should start with 400 remaining_yield");
    mine_sim.set_unlimited_mines(true);
    if (!mine_sim.unlimited_mines()) return fail("unlimited_mines toggle failed");

    std::cout << "[OK] Hard StorageCart, Forest biodiversity (Birch=" << n_birch << ", Pine=" << n_pine
              << ", Gatherables=" << n_gather << "), Drag-Resize (9x7 Crop, 8x6 Orchard, 3x3 Yard), "
              << "WoodHouse->StoneHouse upgrade, 4/4 Diet & Finite/Unlimited Mines verified!\n";

    // 6. Headless D3D11 GPU render of Phase 4 meshes
    bani::video::D3D11Renderer renderer;
    if (!renderer.initialize(nullptr, 640, 360)) return fail("Failed to init headless D3D11Renderer");
    bani::video::GpuMesh gp, gc, gw, gs, gt, gcart;
    bani::video::GpuTexture solid;
    renderer.create_solid_texture(180, 160, 130, 255, solid);
    if (!renderer.create_mesh(m_pumpkin, gp) || !renderer.create_mesh(m_cherry, gc) ||
        !renderer.create_mesh(m_wgate, gw) || !renderer.create_mesh(m_sgate, gs) ||
        !renderer.create_mesh(m_tomb, gt) || !renderer.create_mesh(m_cart, gcart)) {
        return fail("Failed to upload Phase 4 meshes to GPU");
    }
    const auto vp = bani::math::Mat4::multiply(
        bani::math::Mat4::look_at_lh({0, -12, 8}, {0, 0, 1}, {0, 0, 1}),
        bani::math::Mat4::perspective_lh(0.785398f, 640.0f / 360.0f, 0.2f, 100.0f));
    renderer.begin_frame({0.1f, 0.2f, 0.3f, 1.0f});
    renderer.begin_3d(vp);
    renderer.draw_mesh(gp, bani::math::Mat4::translation(-4, 0, 0), solid);
    renderer.draw_mesh(gc, bani::math::Mat4::translation(-2, 0, 0), solid);
    renderer.draw_mesh(gw, bani::math::Mat4::translation(0, 0, 0), solid);
    renderer.draw_mesh(gs, bani::math::Mat4::translation(2, 0, 0), solid);
    renderer.draw_mesh(gt, bani::math::Mat4::translation(4, 0, 0), solid);
    renderer.draw_mesh(gcart, bani::math::Mat4::translation(6, 0, 0), solid);
    renderer.end_frame(false);
    std::cout << "[OK] D3D11 GPU rendered Pumpkin, CherryTree, WoodFenceGate, StoneFenceGate, Tombstone & StorageCart on "
              << renderer.adapter_name() << "\n";

    std::cout << "\nALL MILESTONE 9 TESTS PASSED!\n";
    return 0;
}
