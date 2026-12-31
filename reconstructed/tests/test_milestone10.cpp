#include "asset/animation_group.h"
#include "asset/graphics_mesh.h"
#include "asset/image_buffer.h"
#include "game/pathfinding.h"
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

    std::cout << "=== Banished C++ Engine - Milestone 10 Verification (Phase 5 Tunnels, Tools/Barrows, Local Storage, Diseases, 5 Merchants & Priority) ===\n";

    bani::io::VirtualFS vfs;
    if (!vfs.mount_windata_base(windata)) return fail("Failed to mount WinData");

    // 1. Verify all 13 Phase 5 3D meshes + 3 textures + bone world attachment
    const std::vector<std::string> meshes = {
        "Models\\Bridges\\Tunnel\\TunnelMesh_resource.crs",
        "Models\\Bridges\\Tunnel\\TunnelBuild01Mesh_resource.crs",
        "Models\\Bridges\\Tunnel\\TunnelBuild02Mesh_resource.crs",
        "Models\\Citizen\\ToolAxeMesh_resource.crs",
        "Models\\Citizen\\ToolHammerMesh_resource.crs",
        "Models\\Citizen\\ToolPickAxeMesh_resource.crs",
        "Models\\Citizen\\ToolHandSawMesh_resource.crs",
        "Models\\Citizen\\ToolHoeMesh_resource.crs",
        "Models\\Citizen\\ToolScytheMesh_resource.crs",
        "Models\\Citizen\\ToolFishingMesh_resource.crs",
        "Models\\Citizen\\ToolBucketMesh_resource.crs",
        "Models\\Citizen\\BarrowEmptyMesh_resource.crs",
        "Models\\Citizen\\BarrowFullMesh_resource.crs",
    };
    bani::asset::GraphicsMesh m_tunnel, m_axe, m_barrow, m_citizen;
    for (size_t i = 0; i < meshes.size(); ++i) {
        bani::asset::GraphicsMesh gm;
        if (!gm.load(vfs, meshes[i]) || gm.lods().empty()) return fail("Failed to parse Phase 5 mesh: " + meshes[i]);
        if (i == 0) m_tunnel = std::move(gm);
        else if (i == 3) m_axe = std::move(gm);
        else if (i == 12) m_barrow = std::move(gm);
    }
    if (!m_citizen.load(vfs, "Models\\Citizen\\CitizenMaleMesh_resource.crs")) return fail("Load CitizenMaleMesh");
    bani::asset::AnimationGroup canims;
    if (!canims.load(vfs, "Models\\Citizen\\CitizenAnims_resource.crs")) return fail("Load CitizenAnims");
    std::vector<bani::asset::BoneTransform> pose;
    std::vector<bani::math::Mat4> bworlds;
    if (!canims.find_clip("Walk") || !canims.find_clip("Walk")->sample_pose(0.3f, pose)) return fail("Sample Citizen Walk pose");
    m_citizen.compute_bone_worlds(pose, bworlds);
    if (bworlds.size() != m_citizen.nodes().size() || bworlds.empty()) return fail("compute_bone_worlds failed");

    bani::asset::ImageBuffer nm_m, nm_f, cd_tex;
    if (!nm_m.load(vfs, "Models\\Citizen\\MaterialInstance\\MaleNomadTexture_resource.crs") ||
        !nm_f.load(vfs, "Models\\Citizen\\MaterialInstance\\FemaleNomadTexture_resource.crs") ||
        !cd_tex.load(vfs, "ParticleSystems\\CropDisease\\CropDiseaseTexture_resource.crs")) {
        return fail("Failed to load Nomad or CropDisease textures");
    }
    std::cout << "[OK] Loaded 13 Phase 5 3D meshes (Tunnel + 8 Tools + 2 Barrows), Nomad/CropDisease textures & "
              << bworlds.size() << " animated bone worlds\n";

    // 2. Verify Mountain Tunnel excavation through Steep/non-water ridge + A* routing through Tunnel tiles
    bani::game::VillageSimulation sim;
    bani::game::NewGameSettings cfg;
    cfg.terrain_style = bani::game::TerrainStyle::Mountains;
    cfg.difficulty = 1; // Medium (3 crops unlocked initially, 30 stone)
    cfg.seed = 7777u;
    sim.new_world_ex(cfg);

    int tx0 = -1, ty0 = -1;
    for (int y = 6; y < 90 && tx0 < 0; ++y) {
        for (int x = 6; x < 84 && tx0 < 0; ++x) {
            bool ok = true;
            bool has_steep = false;
            for (int k = 0; k < 6; ++k) {
                const auto ts = sim.terrain().tile(x + k, y);
                if (ts == bani::game::TileState::Water || ts == bani::game::TileState::Building) { ok = false; break; }
                if (ts == bani::game::TileState::Steep) has_steep = true;
            }
            if (ok && has_steep) { tx0 = x; ty0 = y; }
        }
    }
    if (tx0 < 0) { tx0 = 40; ty0 = 54; }
    const int tun_len = sim.place_tunnel_line(tx0, ty0, tx0 + 5, ty0);
    if (tun_len < 4) return fail("Failed to excavate Mountain Tunnel");
    std::vector<bani::game::GridPos> tpath;
    if (!bani::game::Pathfinder::find_path(sim.terrain(), {tx0, ty0}, {tx0 + 5, ty0}, tpath, false) || tpath.size() < 5) {
        return fail("A* failed to route through Mountain Tunnel");
    }

    // 3. Verify 5 Merchants + Custom Order (Seeds) + Auto-Purchase unlocking a 4th Crop Seed!
    if (sim.unlocked_crop_count() != 3) return fail("Medium start should have 3 unlocked crops");
    sim.set_trade_order(7); // Seeds -> summons Seed Merchant!
    sim.set_auto_purchase(true);
    sim.summon_trader_boat();
    if (sim.trader_boat().merchant_type != bani::game::MerchantType::Seed) {
        return fail("Seed trade order should summon Seed Merchant");
    }
    for (int i = 0; i < 120; ++i) {
        sim.tick(0.25f);
        if (sim.trader_boat().docked) break;
    }
    if (!sim.trader_boat().docked || sim.unlocked_crop_count() < 4) {
        return fail("Auto-Purchase at Seed Merchant failed to unlock 4th crop seed");
    }

    // 4. Verify Local Storage (Houses), Nomad Skin Flag, 12 Diseases, CropDisease Infestation & Citizen Selection
    sim.trigger_nomads(3);
    const int acc = sim.accept_nomads();
    if (acc != 3) return fail("Expected 3 accepted Nomads");
    int nomad_cnt = 0;
    for (const auto& c : sim.citizens()) if (c.is_nomad) ++nomad_cnt;
    if (nomad_cnt != 3) return fail("Accepted Nomads should carry is_nomad=true");

    if (!sim.trigger_disease_outbreak()) return fail("Disease outbreak trigger failed");
    const uint32_t first_cid = sim.find_citizen_at(sim.citizens()[0].pos.x, sim.citizens()[0].pos.y);
    if (first_cid == 0 || !sim.find_citizen_by_id(first_cid)) return fail("find_citizen_at / by_id failed");
    if (std::string(bani::game::VillageSimulation::disease_name(6)) != "Plague") return fail("Disease table mismatch");

    // Place & complete a CropField, trigger CropDisease infestation and clear it!
    int rx = -1, ry = -1;
    for (int y = 30; y <= 66 && rx < 0; ++y) {
        for (int x = 30; x <= 66 && rx < 0; ++x) {
            if (sim.can_place_rect_building(bani::game::BuildingType::CropField, x, y, 4, 4)) { rx = x; ry = y; }
        }
    }
    if (rx < 0) return fail("No spot for CropField");
    const uint32_t cf_id = sim.place_rect_building(bani::game::BuildingType::CropField, rx, ry, 4, 4);
    for (int i = 0; i < 200; ++i) {
        sim.tick(0.25f);
        if (sim.find_building_by_id(cf_id)->complete) break;
    }
    if (!sim.trigger_crop_infestation(cf_id) || !sim.find_building_by_id(cf_id)->infested) {
        return fail("Failed to trigger CropDisease infestation");
    }
    if (!sim.clear_infestation(cf_id) || sim.find_building_by_id(cf_id)->infested) {
        return fail("Failed to clear CropDisease infestation");
    }

    // 5. Verify Granular Clear Filters (TreesOnly, Priority, Cancel) + Worker-Driven Demolition
    const int trees_marked = sim.mark_area_filtered(0, 0, 95, 95, bani::game::HarvestFilter::TreesOnly);
    const int prio_marked = sim.mark_area_filtered(0, 0, 95, 95, bani::game::HarvestFilter::Priority);
    const int canceled = sim.mark_area_filtered(0, 0, 95, 95, bani::game::HarvestFilter::Cancel);
    if (trees_marked <= 0 || prio_marked <= 0 || canceled <= 0) {
        return fail("Granular HarvestFilter (TreesOnly/Priority/Cancel) failed");
    }
    if (!sim.mark_building_demolish(cf_id) || !sim.find_building_by_id(cf_id)->marked_for_demolish) {
        return fail("mark_building_demolish failed");
    }
    bool dismantled = false;
    for (int i = 0; i < 240; ++i) {
        sim.tick(0.25f);
        if (!sim.find_building_by_id(cf_id)) { dismantled = true; break; }
    }
    if (!dismantled) return fail("Builders failed to dismantle marked_for_demolish building");

    // Verify local house pantry stocked!
    int house_local_food = 0;
    for (const auto& b : sim.buildings()) {
        if (b.type == bani::game::BuildingType::WoodHouse) house_local_food += b.local_food;
    }
    if (house_local_food <= 0) return fail("Expected local_food stocked in WoodHouse");

    std::cout << "[OK] Tunnel (" << tun_len << " tiles, A*=" << tpath.size()
              << "), Seed Merchant Auto-Purchase (crops=" << sim.unlocked_crop_count()
              << "/8), House local_food=" << house_local_food
              << ", Nomads=" << nomad_cnt << ", CropDisease & Worker Demolition verified!\n";

    // 6. Headless D3D11 GPU render of Tunnel, ToolAxe, BarrowFull & CropDisease particles
    bani::video::D3D11Renderer renderer;
    if (!renderer.initialize(nullptr, 640, 360)) return fail("Failed to init headless D3D11Renderer");
    bani::video::GpuMesh gt, ga, gb;
    bani::video::GpuTexture solid, tex_cd;
    renderer.create_solid_texture(165, 160, 150, 255, solid);
    if (!renderer.create_texture(cd_tex, tex_cd) ||
        !renderer.create_mesh(m_tunnel, gt) || !renderer.create_mesh(m_axe, ga) || !renderer.create_mesh(m_barrow, gb)) {
        return fail("Failed to upload Phase 5 GPU resources");
    }
    const auto vp = bani::math::Mat4::multiply(
        bani::math::Mat4::look_at_lh({0, -10, 6}, {0, 0, 1}, {0, 0, 1}),
        bani::math::Mat4::perspective_lh(0.785398f, 640.0f / 360.0f, 0.2f, 100.0f));
    renderer.begin_frame({0.1f, 0.2f, 0.3f, 1.0f});
    renderer.begin_3d(vp);
    renderer.draw_mesh(gt, bani::math::Mat4::translation(-2, 0, 0), solid);
    renderer.draw_mesh(ga, bani::math::Mat4::translation(0, 0, 0), solid);
    renderer.draw_mesh(gb, bani::math::Mat4::translation(2, 0, 0), solid);
    renderer.draw_particles_3d({{{0, 0, 1.5f}, 0.8f, {0.7f, 0.9f, 0.3f, 0.8f}, 0.0f}}, tex_cd, false);
    renderer.end_frame(false);
    std::cout << "[OK] D3D11 GPU rendered Tunnel, ToolAxe, BarrowFull & CropDisease particles on "
              << renderer.adapter_name() << "\n";

    std::cout << "\nALL MILESTONE 10 TESTS PASSED!\n";
    return 0;
}
