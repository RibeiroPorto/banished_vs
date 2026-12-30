#include "asset/image_buffer.h"
#include "game/pathfinding.h"
#include "game/simulation.h"
#include "game/terrain.h"
#include "io/virtual_fs.h"
#include "video/d3d11_renderer.h"
#include "video/win_cursor.h"

#include <filesystem>
#include <iostream>

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "[FAIL] " << (msg) << " (" << #cond << ")\n";         \
            return 1;                                                          \
        }                                                                      \
    } while (0)

int main() {
    std::cout << "=== Banished C++ Engine - Milestone 4 Verification (Terrain + A* + Village Sim + Save/Load + 3D World) ===\n";

    // 1. Procedural Terrain + River + Raycast
    bani::game::VillageSimulation sim;
    sim.new_world(2026u, 96);

    int water_tiles = 0;
    for (int y = 0; y < sim.terrain().height(); ++y) {
        for (int x = 0; x < sim.terrain().width(); ++x) {
            if (sim.terrain().tile(x, y) == bani::game::TileState::Water) ++water_tiles;
        }
    }
    CHECK(water_tiles > 200, "Expected procedural river water tiles");
    CHECK(sim.buildings().size() >= 5, "Expected starter buildings");
    CHECK(sim.citizens().size() == 10, "Expected 10 starter citizens");
    CHECK(sim.naturals().size() > 150, "Expected procedural forest & ore");

    const auto hit = sim.terrain().raycast({48.0f, 48.0f, 25.0f}, {0.0f, 0.0f, -1.0f});
    CHECK(hit.hit && hit.tx == 48 && hit.ty == 48, "Vertical terrain raycast failed");
    std::cout << "[OK] Procedural 96x96 world generated: " << water_tiles << " river tiles, "
              << sim.naturals().size() << " trees/ores, " << sim.buildings().size()
              << " starter buildings, raycast exact hit (" << hit.tx << "," << hit.ty << ")\n";

    // 2. A* Pathfinding around buildings
    std::vector<bani::game::GridPos> path;
    CHECK(bani::game::Pathfinder::find_path(sim.terrain(), {36, 48}, {60, 48}, path, true),
          "A* failed to find path across village");
    CHECK(path.size() >= 20, "A* path unexpectedly short");
    std::cout << "[OK] A* Pathfinder routed across village around buildings (" << path.size() << " steps)\n";

    // 3. Interactive Building Placement + Citizen Builder AI Completion
    int place_x = -1, place_y = -1;
    for (int y = 40; y <= 60 && place_x < 0; ++y) {
        for (int x = 36; x <= 60 && place_x < 0; ++x) {
            if (sim.can_place_building(bani::game::BuildingType::WoodHouse, x, y, 0)) {
                place_x = x;
                place_y = y;
            }
        }
    }
    CHECK(place_x >= 0, "Could not find buildable spot for WoodHouse");
    const int logs_before = sim.resources().logs;
    const uint32_t new_id = sim.place_building(bani::game::BuildingType::WoodHouse, place_x, place_y, 0);
    CHECK(new_id != 0, "Failed to place new WoodHouse");
    CHECK(sim.resources().logs == logs_before - 16, "WoodHouse should deduct 16 logs");

    // Simulate until builders walk via A* and complete the new house!
    bool completed = false;
    for (int step = 0; step < 300; ++step) {
        sim.tick(0.25f);
        for (const auto& b : sim.buildings()) {
            if (b.id == new_id && b.complete) {
                completed = true;
                break;
            }
        }
        if (completed) break;
    }
    CHECK(completed, "Citizens failed to walk to and construct the placed WoodHouse");
    std::cout << "[OK] Placed WoodHouse at (" << place_x << "," << place_y
              << ") and Citizen A* Builder AI completed construction!\n";

    // 4. Mark harvest area + Professions + Tailor + CropField + Seasonal Calendar & Family Growth into Year 2
    CHECK(sim.adjust_profession(bani::game::CitizenJob::Tailor, +1), "Assign 1 Laborer to Tailor");
    CHECK(sim.profession_count(bani::game::CitizenJob::Tailor) == 1, "Expected 1 Tailor");
    int cf_x = -1, cf_y = -1;
    for (int y = 34; y <= 62 && cf_x < 0; ++y) {
        for (int x = 32; x <= 62 && cf_x < 0; ++x) {
            if (sim.can_place_building(bani::game::BuildingType::CropField, x, y, 0)) {
                cf_x = x; cf_y = y;
            }
        }
    }
    CHECK(cf_x >= 0 && sim.place_building(bani::game::BuildingType::CropField, cf_x, cf_y, 0) != 0, "Place CropField");

    const int marked = sim.mark_harvest_area(48, 48, 22);
    CHECK(marked > 0, "Expected harvestable trees/rocks in radius");
    bool saw_winter = false;
    for (int step = 0; step < 500; ++step) {
        sim.tick(0.5f);
        if (sim.is_winter()) saw_winter = true;
        if (sim.year() >= 2) break;
    }
    CHECK(saw_winter && sim.year() >= 2, "Expected calendar to pass through Winter into Year 2");
    CHECK(sim.citizens().size() > 10, "Expected household population growth after building extra WoodHouse");
    std::cout << "[OK] Calendar, Professions, CropField & Households simulated through Winter into Year " << sim.year()
              << " (Pop=" << sim.citizens().size() << "/" << sim.total_housing_capacity()
              << ", Logs=" << sim.resources().logs << ", Firewood=" << sim.resources().firewood
              << ", Food=" << sim.resources().food << ", Coats=" << sim.resources().coats << ")\n";

    // 5. Binary Save & Load Roundtrip
    const std::filesystem::path tmp_save = R"(D:\projects\bani\04_dumps\test_milestone4.bsav)";
    CHECK(sim.save_to_file(tmp_save), "Save failed");

    bani::game::VillageSimulation loaded;
    CHECK(loaded.load_from_file(tmp_save), "Load failed");
    CHECK(loaded.year() == sim.year(), "Loaded year mismatch");
    CHECK(loaded.buildings().size() == sim.buildings().size(), "Loaded building count mismatch");
    CHECK(loaded.citizens().size() == sim.citizens().size(), "Loaded citizen count mismatch");
    CHECK(loaded.resources().food == sim.resources().food, "Loaded food mismatch");
    std::filesystem::remove(tmp_save);
    std::cout << "[OK] Binary Save/Load roundtrip verified (Year " << loaded.year()
              << ", " << loaded.buildings().size() << " buildings, " << loaded.citizens().size() << " citizens)\n";

    // 6. Headless D3D11 Multi-Layer Terrain Splatting + Animated Water + Road Drag + Harvest Box + Native Cursors
    const int roads_laid = sim.place_road_line(44, 48, 52, 52);
    CHECK(roads_laid > 0, "place_road_line should lay visible DirtRoad tiles");
    const int rect_marked = sim.mark_harvest_rect(0, 0, 95, 95);
    (void)rect_marked;

    // Verify real Banished hardware cursors (Cursor\Arrow/Place/Move_resource.crs)
    bani::io::VirtualFS vfs;
    CHECK(vfs.mount_windata_base(R"(D:\projects\bani\Banished\Win64\WinData)"), "Mount WinData for cursor test");
    for (const char* cp : {"Cursor\\Arrow_resource.crs", "Cursor\\Place_resource.crs", "Cursor\\Move_resource.crs", "Cursor\\Query_resource.crs", "Cursor\\Hand_resource.crs"}) {
        bani::asset::ImageBuffer cimg;
        CHECK(cimg.load(vfs, cp), std::string("Load cursor ") + cp);
        bani::video::WinCursor wc;
        CHECK(wc.create_from_image(cimg, 2, 2) && wc.valid(), std::string("Create Win32 HCURSOR ") + cp);
    }
    std::cout << "[OK] Native Win32 Banished cursors created (5/5: Arrow, Place, Move, Query, Hand) & road drag (" << roads_laid << " tiles)\n";

    std::vector<uint8_t> splat_rgba;
    int splat_w = 0, splat_h = 0;
    sim.terrain().build_splat_rgba(splat_rgba, splat_w, splat_h);
    CHECK(splat_w == 192 && splat_h == 192 && splat_rgba.size() == 192u * 192u * 4u, "Splat map dimensions mismatch");
    int rock_px = 0, dirt_px = 0, road_px = 0;
    for (size_t i = 0; i < splat_rgba.size(); i += 4) {
        if (splat_rgba[i + 1] > 40) ++rock_px;
        if (splat_rgba[i + 2] > 40) ++dirt_px;
        if (splat_rgba[i + 3] > 200) ++road_px;
    }
    CHECK(rock_px > 500 && dirt_px > 500 && road_px >= 4, "Splat map missing rock/dirt/road channels");

    bani::video::D3D11Renderer renderer;
    CHECK(renderer.initialize(nullptr, 1280, 720), "Init headless D3D11");
    std::vector<bani::asset::Vertex3D> tv, wv;
    std::vector<uint32_t> ti, wi;
    sim.terrain().build_terrain_mesh(tv, ti);
    sim.terrain().build_water_mesh(wv, wi);
    bani::video::GpuMesh gt, gw;
    bani::video::GpuTexture solid, tex_splat;
    CHECK(renderer.create_mesh_raw(tv, ti, gt), "Upload 32-bit terrain mesh");
    CHECK(renderer.create_mesh_raw(wv, wi, gw), "Upload water mesh");
    CHECK(renderer.create_solid_texture(90, 130, 70, 255, solid), "Create solid tex");
    CHECK(renderer.create_rgba_texture(splat_w, splat_h, splat_rgba.data(), tex_splat, true), "Create dynamic splat tex");
    CHECK(renderer.update_dynamic_texture(tex_splat, splat_rgba.data(), splat_w, splat_h), "Update dynamic splat tex");

    const auto vp = bani::math::Mat4::multiply(
        bani::math::Mat4::look_at_lh({64.0f, 30.0f, 18.0f}, {48.0f, 48.0f, 1.0f}, {0.0f, 0.0f, 1.0f}),
        bani::math::Mat4::perspective_lh(0.785398f, 1280.0f / 720.0f, 0.2f, 200.0f));
    renderer.begin_frame({0.4f, 0.6f, 0.8f, 1.0f});
    renderer.begin_3d_env(vp, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.45f, -0.65f, 0.75f}, 2.5f, 0.35f);
    bani::video::D3D11Renderer::TerrainTextures t_tex{&solid, &solid, &solid, &solid, &solid, &tex_splat};
    renderer.draw_terrain(gt, t_tex);
    renderer.draw_water(gw, solid);
    renderer.end_frame(false);
    std::cout << "[OK] D3D11 multi-layer terrain splatting (192x192 splat: rock=" << rock_px
              << ", dirt=" << dirt_px << ", road=" << road_px << ") + animated water rendered on GPU: "
              << renderer.adapter_name() << "\n";

    std::cout << "\nALL MILESTONE 4 TESTS PASSED!\n";
    return 0;
}
