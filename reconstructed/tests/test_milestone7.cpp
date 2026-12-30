#include "asset/graphics_mesh.h"
#include "asset/sound_buffer.h"
#include "game/pathfinding.h"
#include "game/simulation.h"
#include "io/virtual_fs.h"
#include "video/d3d11_renderer.h"

#include <iostream>

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "[FAIL] " << (msg) << " (" << #cond << ")\n";         \
            return 1;                                                          \
        }                                                                      \
    } while (0)

int main() {
    const std::filesystem::path windata = R"(D:\projects\bani\Banished\Win64\WinData)";
    std::cout << "=== Banished C++ Engine - Milestone 7 Verification (All 30 Buildings, Bridges, StoneRoad, Nomads, Minimap, Limits, SFX) ===\n";

    bani::io::VirtualFS vfs;
    CHECK(vfs.mount_windata_base(windata), "Mount WinData");

    // 1. Verify ALL remaining Banished 3D building, bridge, shelter, and resource pile meshes + environmental SFX!
    const char* meshes[] = {
        "Models\\Buildings\\StoneHouse\\StoneHouse1Mesh_resource.crs",
        "Models\\Buildings\\Hostel\\HostelMesh_resource.crs",
        "Models\\Buildings\\Market\\MarketMesh_resource.crs",
        "Models\\Buildings\\TownHall\\TownHallMesh_resource.crs",
        "Models\\Buildings\\HunterLodge\\HunterLodgeMesh_resource.crs",
        "Models\\Buildings\\Tavern\\TavernMesh_resource.crs",
        "Models\\Buildings\\IronMine\\IronMineMesh_resource.crs",
        "Models\\Buildings\\Quarry\\QuarryMesh_resource.crs",
        "Models\\Buildings\\Cemetery\\CemeteryMesh_resource.crs",
        "Models\\Buildings\\AnimalShelter\\AnimalShelterMesh_resource.crs",
        "Models\\Bridges\\WoodBridge\\WoodBridge1Mesh_resource.crs",
        "Models\\Resources\\StonePile2Mesh_resource.crs",
        "Models\\Resources\\IronPile2Mesh_resource.crs",
        "Models\\Resources\\CoalPile2Mesh_resource.crs",
        "Models\\Resources\\FirewoodPile2Mesh_resource.crs",
    };
    for (const char* mp : meshes) {
        bani::asset::GraphicsMesh gm;
        CHECK(gm.load(vfs, mp) && !gm.lods().empty() && !gm.lods()[0].vertices.empty(), std::string("Load ") + mp);
    }
    const char* sfxs[] = {
        "Audio\\Effects\\RainEffect_version0.crs",
        "Audio\\Effects\\FireEffect_version0.crs",
        "Audio\\Effects\\TornadoEffect_version0.crs",
        "Audio\\Effects\\TreeFallEffect_version0.crs",
    };
    for (const char* sp : sfxs) {
        bani::asset::SoundBuffer sb;
        CHECK(sb.load(vfs, sp) && !sb.audio_data().empty(), std::string("Load SFX ") + sp);
    }
    std::cout << "[OK] Loaded all 15 new Banished 3D meshes (StoneHouse..WoodBridge..Piles) + 4 real environmental SFX\n";

    // 2. Test NewGameSettings (Mountains + Easy + Seed) & all new structures!
    bani::game::VillageSimulation sim;
    const int applied = sim.apply_templates(vfs);
    CHECK(applied >= 20, "Expected >= 20 real Banished templates applied from data0.pkg");

    bani::game::NewGameSettings cfg;
    cfg.town_name = "ValeDePedra";
    cfg.seed = 4242u;
    cfg.map_size = 96;
    cfg.terrain_style = bani::game::TerrainStyle::Valleys;
    cfg.climate = 0; // Mild
    cfg.difficulty = 0; // Easy (extra starting materials)
    sim.new_world_ex(cfg);

    // 3. Build a Wooden Bridge straight across the river & verify A* Pathfinder routes across it!
    int river_x = 48;
    int north_bank_y = -1, south_bank_y = -1;
    for (int y = 10; y < 50; ++y) {
        if (sim.terrain().tile(river_x, y) == bani::game::TileState::Water) {
            if (south_bank_y < 0) south_bank_y = y - 1;
            north_bank_y = y + 1;
        }
    }
    CHECK(south_bank_y > 0 && north_bank_y > south_bank_y, "Could not locate river banks for bridge test");
    const int br_tiles = sim.place_bridge_line(river_x, south_bank_y, river_x, north_bank_y);
    CHECK(br_tiles >= 5, "Wooden Bridge should span the river");

    std::vector<bani::game::GridPos> cross_path;
    CHECK(bani::game::Pathfinder::find_path(sim.terrain(), {river_x, south_bank_y - 1}, {river_x, north_bank_y + 1}, cross_path),
          "A* Pathfinder must cross the river via Wooden Bridge!");
    std::cout << "[OK] Wooden Bridge built across river (" << br_tiles << " segments) & A* routed across (" << cross_path.size() << " steps)\n";

    // 4. StoneRoad placement, StorageYard, Orchard, TownHall + Nomads, HunterLodge, Demolish & Event Log
    const int sr = sim.place_road_line(40, 48, 46, 48, true);
    CHECK(sr > 0, "Place StoneRoad line");

    auto find_place = [&](bani::game::BuildingType bt) -> uint32_t {
        for (int y = 32; y <= 66; ++y) {
            for (int x = 30; x <= 68; ++x) {
                if (sim.can_place_building(bt, x, y, 0)) return sim.place_building(bt, x, y, 0);
            }
        }
        return 0;
    };

    const uint32_t id_sy = find_place(bani::game::BuildingType::StorageYard);
    const uint32_t id_or = find_place(bani::game::BuildingType::Orchard);
    CHECK(id_sy != 0 && id_or != 0, "Place StorageYard and Orchard");

    // Test pause, variant cycle, and demolish (50% refund!)
    CHECK(sim.toggle_building_pause(id_or), "Toggle Orchard pause");
    CHECK(sim.cycle_building_variant(id_or), "Cycle Orchard variant");
    CHECK(sim.demolish_building(id_sy), "Demolish StorageYard");

    // Test TownHall Nomads acceptance + Event Log + Minimap RGBA
    const size_t pop_before = sim.citizens().size();
    sim.trigger_nomads(5);
    CHECK(sim.pending_nomads() == 5, "Expected 5 pending nomads");
    CHECK(sim.accept_nomads() == 5 && sim.citizens().size() == pop_before + 5, "Accepting nomads should add 5 citizens");
    CHECK(sim.event_log().size() >= 3, "Event log should record town milestones");

    std::vector<uint8_t> minimap;
    sim.terrain().build_minimap_rgba(minimap);
    CHECK(minimap.size() == 96u * 96u * 4u, "Minimap RGBA8 size mismatch");

    // Verify D3D11 uploads minimap texture cleanly
    bani::video::D3D11Renderer renderer;
    CHECK(renderer.initialize(nullptr, 1280, 720), "Init headless D3D11");
    bani::video::GpuTexture tex_mm;
    CHECK(renderer.create_rgba_texture(96, 96, minimap.data(), tex_mm, true), "Upload dynamic minimap texture");
    std::cout << "[OK] StoneRoad (" << sr << "), Orchard, Demolish, Nomads (+5 -> Pop=" << sim.citizens().size()
              << "), EventLog (" << sim.event_log().size() << " entries), & GPU Minimap (96x96) verified!\n";

    std::cout << "\nALL MILESTONE 7 TESTS PASSED!\n";
    return 0;
}
