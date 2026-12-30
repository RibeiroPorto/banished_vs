#include "asset/animation_group.h"
#include "asset/template_loader.h"
#include "game/simulation.h"
#include "io/banished_save.h"
#include "io/compressed_stream.h"
#include "io/mod_manager.h"
#include "io/virtual_fs.h"

#include <cmath>
#include <cstdlib>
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
    const std::filesystem::path windata = R"(D:\projects\bani\Banished\Win64\WinData)";
    std::cout << "=== Banished C++ Engine - Milestone 5 Verification (Mods .pkm + Real .sav + Templates + Animations) ===\n";

    // 1. Scan & parse ALL 12 real .pkm mods (v1, v2 UTF-16LE + JPEG preview, v3 UTF-8 + 0xE1E1E1E1)
    bani::io::ModManager mod_mgr;
    const size_t mod_count = mod_mgr.scan_directory(windata);
    std::cout << "[OK] ModManager scanned " << mod_count << " real .pkm mods in WinData:\n";
    for (const auto& m : mod_mgr.mods()) {
        std::cout << "     - " << m.filename << " (v" << m.version << ", " << m.file_count
                  << " files, \"" << m.name.substr(0, 32) << "\")\n";
    }
    CHECK(mod_count == 12, "Expected all 12/12 real .pkm mods in WinData to parse cleanly");

    // 2. Mount base packages & read REAL Banished Template\*.crs (WoodHouse + Citizen)
    bani::io::VirtualFS vfs;
    CHECK(vfs.mount_windata_base(windata), "Mount WinData base");

    bani::asset::BuildingTemplateData house_tpl;
    CHECK(bani::asset::TemplateLoader::load_building_template(vfs, "WoodHouse", house_tpl), "Load WoodHouse template");
    CHECK(house_tpl.loaded_build && house_tpl.loaded_map && house_tpl.loaded_residence, "Missing WoodHouse template sections");
    CHECK(house_tpl.max_occupants == 5 && house_tpl.work_required == 30, "WoodHouse template values mismatch");
    std::cout << "[OK] Real Template\\WoodHouse parsed from data0.pkg: footprint="
              << house_tpl.footprint_w << "x" << house_tpl.footprint_h
              << ", work=" << house_tpl.work_required
              << ", maxOccupants=" << house_tpl.max_occupants << "\n";

    bani::asset::CitizenTemplateData base_cit;
    CHECK(bani::asset::TemplateLoader::load_citizen_template(vfs, base_cit), "Load base Citizen template");
    CHECK(std::abs(base_cit.aging_factor - 2.0f) < 0.01f, "Expected base aging_factor == 2.0");

    // 3. Enable oneyearisoneyear.pkm mod and verify VirtualFS dynamically overrides Template\Citizen_citizen.crs!
    CHECK(mod_mgr.set_enabled("oneyearisoneyear.pkm", true), "Enable oneyearisoneyear.pkm");
    CHECK(mod_mgr.mount_enabled(vfs) == 1, "Mount enabled mod into VirtualFS");

    bani::asset::CitizenTemplateData mod_cit;
    CHECK(bani::asset::TemplateLoader::load_citizen_template(vfs, mod_cit), "Load modded Citizen template");
    CHECK(std::abs(mod_cit.aging_factor - 1.2f) < 0.01f, "Expected modded aging_factor == 1.2 from oneyearisoneyear.pkm");
    std::cout << "[OK] .pkm Mod Override verified! Template\\Citizen_citizen.crs aging_factor: "
              << base_cit.aging_factor << " (base) -> " << mod_cit.aging_factor << " (oneyearisoneyear.pkm)\n";

    // 4. Read REAL Banished .sav files from Documents\Banished\Save (read-only!)
    const char* userprofile = std::getenv("USERPROFILE");
    if (userprofile) {
        const std::filesystem::path sav_dir = std::filesystem::path(userprofile) / "Documents" / "Banished" / "Save";
        if (std::filesystem::exists(sav_dir)) {
            int sav_ok = 0;
            for (const char* sname : {"Save0.sav", "Save1.sav", "Auto.sav"}) {
                const auto p = sav_dir / sname;
                if (!std::filesystem::exists(p)) continue;
                bani::io::BanishedSaveMeta meta;
                CHECK(bani::io::BanishedSaveCodec::read_metadata(p, meta), std::string("Failed reading real ") + sname);
                CHECK(meta.thumb_width == 172 && meta.thumb_height == 128, "Expected 172x128 thumbnail");
                std::cout << "[OK] Real Banished " << sname << ": town=\"" << meta.town_name
                          << "\", thumb=" << meta.thumb_width << "x" << meta.thumb_height
                          << ", mods=" << meta.mods.size() << "\n";
                ++sav_ok;
            }
            CHECK(sav_ok >= 1, "Expected at least 1 real Banished .sav file");

            // 4b. Decode REAL original Banished Block 1 GameState (heightmap + ExternalFactory + placed buildings!)
            const auto save0 = sav_dir / "Save0.sav";
            if (std::filesystem::exists(save0)) {
                bani::io::BanishedSaveMeta m0;
                bani::io::OriginalSaveWorld w0;
                CHECK(bani::io::BanishedSaveCodec::read_original_world(save0, m0, w0), "Decode Save0.sav Block 1 GameState");
                CHECK(w0.grid_size >= 256 && w0.heightmap_dim == w0.grid_size * 2 + 1, "Original heightmap dimensions mismatch");
                CHECK(w0.external_ref_count > 1000 && w0.buildings.size() >= 10, "Expected decoded real Banished buildings from Save0.sav");

                bani::game::VillageSimulation imported_sim;
                CHECK(imported_sim.load_banished_sav(save0), "Import original Save0.sav directly into playable VillageSimulation");
                CHECK(imported_sim.town_name() == m0.town_name && imported_sim.buildings().size() >= 5, "Imported original town missing buildings");
                std::cout << "[OK] Original Banished Block 1 decoded & imported (" << m0.town_name
                          << "): seed=" << w0.seed << ", hmap=" << w0.heightmap_dim << "x" << w0.heightmap_dim
                          << ", total_entities_decoded=" << w0.buildings.size()
                          << ", imported_buildings=" << imported_sim.buildings().size()
                          << ", citizens=" << imported_sim.citizens().size() << "\n";
            }
        }
    }

    // 5. Write & read back our own Banished-native v2 .sav file (LZF CompressedStream + CRC32 + ModInfo[])
    bani::game::VillageSimulation sim;
    const int applied = sim.apply_templates(vfs);
    CHECK(applied >= 9, "Expected >= 9 templates applied (incl. Tailor) from data0.pkg + mod");
    CHECK(std::abs(sim.citizen_aging_factor() - 1.2f) < 0.01f, "Simulation should adopt modded aging_factor");
    sim.new_world(777u, 96, "AldeiaCompat");
    sim.tick(4.0f);

    const std::filesystem::path test_sav = R"(D:\projects\bani\04_dumps\test_compat.sav)";
    CHECK(sim.save_banished_sav(test_sav, mod_mgr.enabled_mods()), "Failed writing Banished v2 .sav");

    bani::game::VillageSimulation loaded_sim;
    bani::io::BanishedSaveMeta loaded_meta;
    CHECK(loaded_sim.load_banished_sav(test_sav, &loaded_meta), "Failed reading back Banished v2 .sav");
    CHECK(loaded_meta.town_name == "AldeiaCompat", "Town name mismatch in .sav");
    CHECK(loaded_meta.mods.size() == 1 && loaded_meta.mods[0].pkm_path == "oneyearisoneyear.pkm", "ModInfo mismatch in .sav");
    CHECK(loaded_sim.citizens().size() == sim.citizens().size(), "Loaded citizen count mismatch");
    std::filesystem::remove(test_sav);
    std::cout << "[OK] Banished v2 .sav (LZF CompressedStream + CRC32 + 172x128 Thumb + ModInfo) roundtrip verified!\n";

    // 6. Parse REAL Graphics::AnimationGroup (CitizenAnims & ChickenAnims) and evaluate bone poses!
    bani::asset::AnimationGroup chicken_anim, citizen_anim;
    CHECK(chicken_anim.load(vfs, "Models\\Animals\\Chicken\\ChickenAnims_resource.crs"), "Load ChickenAnims");
    CHECK(citizen_anim.load(vfs, "Models\\Citizen\\CitizenAnims_resource.crs"), "Load CitizenAnims");
    const auto* walk = chicken_anim.find_clip("Walk");
    CHECK(walk != nullptr && walk->frame_count == 37 && walk->bone_count == 13, "Chicken Walk clip mismatch");

    std::vector<bani::asset::BoneTransform> pose;
    CHECK(walk->sample_pose(0.5f, pose) && pose.size() == 13, "Failed to sample bone pose");
    std::cout << "[OK] Real Graphics::AnimationGroup parsed: ChickenAnims (" << chicken_anim.clips().size()
              << " clips, Walk=37f x 13 bones), CitizenAnims (" << citizen_anim.clips().size() << " clips)\n";

    std::cout << "\nALL MILESTONE 5 TESTS PASSED!\n";
    return 0;
}
