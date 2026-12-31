#include "asset/graphics_mesh.h"
#include "game/simulation.h"
#include "io/banished_save.h"
#include "io/mod_manager.h"
#include "io/virtual_fs.h"
#include "math/math3d.h"
#include "video/d3d11_renderer.h"

#include <filesystem>
#include <iostream>
#include <string>

namespace {

int fail(const std::string& msg) {
    std::cerr << "[FAIL] " << msg << "\n";
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path windata =
        (argc > 1) ? std::filesystem::path(argv[1]) : std::filesystem::path(R"(D:\projects\bani\Banished\Win64\WinData)");

    std::cout << "=== Banished C++ Engine - Milestone 13 Verification (Phase 8 Data-Driven .pkm Mod Buildings & Bidirectional Block 1 .sav) ===\n";

    bani::io::VirtualFS vfs;
    if (!vfs.mount_windata_base(windata)) return fail("Failed to mount WinData");

    // 1. Mount real DSSmallVillage.pkm (1,447 files) and discover custom data-driven buildings!
    bani::io::ModManager mod_mgr;
    mod_mgr.scan_directory(windata);
    const bool has_ds = mod_mgr.set_enabled("DSSmallVillage.pkm", true);
    if (!has_ds) return fail("DSSmallVillage.pkm not found in WinData");
    mod_mgr.mount_enabled(vfs);

    bani::game::VillageSimulation sim;
    sim.apply_templates(vfs);
    if (sim.custom_buildings().empty()) {
        return fail("Data-driven TemplateLoader failed to discover custom buildings from DSSmallVillage.pkm");
    }

    const auto& first_mod_b = sim.custom_buildings()[0];
    bani::asset::GraphicsMesh mod_mesh;
    if (!mod_mesh.load(vfs, first_mod_b.mesh_crs_path) || mod_mesh.lods().empty()) {
        return fail("Failed to parse custom mod 3D mesh: " + first_mod_b.mesh_crs_path);
    }

    // Place the discovered custom mod building into a live village & render it on D3D11!
    bani::game::NewGameSettings cfg;
    cfg.difficulty = 0; // Easy
    cfg.seed = 8080u;
    cfg.town_name = "ModTownB1";
    sim.new_world_ex(cfg);

    int mx = -1, my = -1;
    for (int y = 26; y <= 70 && mx < 0; ++y) {
        for (int x = 22; x <= 74 && mx < 0; ++x) {
            if (sim.can_place_custom_building(0, x, y, 0)) { mx = x; my = y; }
        }
    }
    if (mx < 0 || sim.place_custom_building(0, mx, my, 0) == 0) {
        return fail("Failed to place data-driven custom .pkm building");
    }

    bani::video::D3D11Renderer renderer;
    if (!renderer.initialize(nullptr, 640, 360)) return fail("Init headless D3D11");
    bani::video::GpuMesh g_mod;
    bani::video::GpuTexture solid;
    renderer.create_solid_texture(180, 155, 130, 255, solid);
    if (!renderer.create_mesh(mod_mesh, g_mod, 0)) return fail("Upload custom .pkm mesh to GPU");
    const auto vp = bani::math::Mat4::multiply(
        bani::math::Mat4::look_at_lh({0, -10, 6}, {0, 0, 1}, {0, 0, 1}),
        bani::math::Mat4::perspective_lh(0.785398f, 640.0f / 360.0f, 0.2f, 100.0f));
    renderer.begin_frame({0.1f, 0.2f, 0.3f, 1.0f});
    renderer.begin_3d(vp);
    renderer.draw_mesh(g_mod, bani::math::Mat4::identity(), solid);
    renderer.end_frame(false);

    std::cout << "[OK] Data-driven .pkm discovery found " << sim.custom_buildings().size()
              << " custom buildings in DSSmallVillage.pkm (first=\"" << first_mod_b.display_name
              << "\", mesh=\"" << first_mod_b.mesh_crs_path << "\", rendered on " << renderer.adapter_name() << ")\n";

    // 2. Bidirectional Original Banished Block 1 (0xAAAAAAAA) .sav Export + Decode + Re-Import!
    const std::filesystem::path b1_sav = R"(D:\projects\bani\04_dumps\test_milestone13_block1.sav)";
    if (!sim.export_original_banished_sav(b1_sav, mod_mgr.enabled_mods())) {
        return fail("export_original_banished_sav failed");
    }

    bani::io::BanishedSaveMeta meta;
    bani::io::OriginalSaveWorld decoded;
    if (!bani::io::BanishedSaveCodec::read_original_world(b1_sav, meta, decoded)) {
        return fail("Failed to decode exported original Block 1 (0xAAAAAAAA) .sav");
    }
    if (meta.town_name != "ModTownB1" || decoded.seed != 8080u ||
        decoded.grid_size != 96 || decoded.heightmap_dim != 193 ||
        decoded.buildings.size() < 5 || decoded.citizen_count != static_cast<int>(sim.citizens().size())) {
        return fail("Exported Block 1 metadata/world fields mismatch");
    }

    // Re-import the exported Block 1 .sav directly through VillageSimulation::load_banished_sav!
    bani::game::VillageSimulation reimported;
    bani::io::BanishedSaveMeta rmeta;
    if (!reimported.load_banished_sav(b1_sav, &rmeta) || reimported.buildings().size() < 5) {
        return fail("VillageSimulation failed to re-import exported Block 1 .sav");
    }
    std::filesystem::remove(b1_sav);

    std::cout << "[OK] Bidirectional Block 1 (0xAAAAAAAA) .sav verified: town=\"" << meta.town_name
              << "\", seed=" << decoded.seed << ", hmap=" << decoded.heightmap_dim << "x" << decoded.heightmap_dim
              << ", buildings=" << decoded.buildings.size() << ", citizens=" << decoded.citizen_count
              << ", re-imported cleanly!\n";

    std::cout << "\nALL MILESTONE 13 TESTS PASSED!\n";
    return 0;
}
