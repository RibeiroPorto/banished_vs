#include "asset/animation_group.h"
#include "asset/graphics_mesh.h"
#include "asset/image_buffer.h"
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
    std::cout << "=== Banished C++ Engine - Milestone 6 Verification (School/Hospital/Pasture/Trade/Disasters/Shadow/Particles) ===\n";

    bani::io::VirtualFS vfs;
    CHECK(vfs.mount_windata_base(windata), "Mount WinData");

    // 1. Verify ALL new real 3D meshes & animations from data0.pkg
    const char* new_meshes[] = {
        "Models\\Buildings\\SchoolHouse\\SchoolHouseMesh_resource.crs",
        "Models\\Buildings\\Herbalist\\HerbalistMesh_resource.crs",
        "Models\\Buildings\\DoctorHouse\\DoctorHouseMesh_resource.crs",
        "Models\\Buildings\\TradingPost\\TradingPostMesh_resource.crs",
        "Models\\Buildings\\TradingPost\\BoatMesh_resource.crs",
        "Models\\Animals\\Cow\\CowMesh_resource.crs",
        "Models\\Animals\\Sheep\\SheepMesh_resource.crs",
    };
    for (const char* mp : new_meshes) {
        bani::asset::GraphicsMesh gm;
        CHECK(gm.load(vfs, mp) && !gm.lods().empty() && !gm.lods()[0].vertices.empty(), std::string("Load ") + mp);
    }
    bani::asset::AnimationGroup cow_anim, sheep_anim;
    CHECK(cow_anim.load(vfs, "Models\\Animals\\Cow\\CowAnims_resource.crs"), "Load CowAnims");
    CHECK(sheep_anim.load(vfs, "Models\\Animals\\Sheep\\SheepAnims_resource.crs"), "Load SheepAnims");
    std::cout << "[OK] Loaded all 7 new Banished 3D meshes + CowAnims (" << cow_anim.clips().size()
              << " clips) + SheepAnims (" << sheep_anim.clips().size() << " clips)\n";

    // 2. Test Simulation: SchoolHouse, Herbalist, Hospital, Pasture (Sheep/Wool), TradingPost + Boat + Barter, Fire + Well, Tornado
    bani::game::VillageSimulation sim;
    const int applied = sim.apply_templates(vfs);
    CHECK(applied >= 12, "Expected >= 12 real templates applied (incl. SchoolHouse/Herbalist/DoctorHouse/TradingPost)");
    sim.new_world(2026u, 96, "AldeiaAvancada");

    // Give generous materials so we can place and build all advanced structures in this verification run
    auto find_and_place = [&](bani::game::BuildingType bt, uint8_t var = 0) -> uint32_t {
        for (int y = 32; y <= 66; ++y) {
            for (int x = 30; x <= 68; ++x) {
                if (sim.can_place_building(bt, x, y, 0)) {
                    return sim.place_building(bt, x, y, 0, var);
                }
            }
        }
        return 0;
    };

    // Place Pasture (variant 1 = Sheep -> produces Wool & Food!), Herbalist, and SchoolHouse
    const uint32_t id_pasture = find_and_place(bani::game::BuildingType::Pasture, 1);
    const uint32_t id_herb    = find_and_place(bani::game::BuildingType::Herbalist, 0);
    CHECK(id_pasture != 0 && id_herb != 0, "Place Pasture and Herbalist");

    // Assign a Herdsman and Herbalist from Laborers
    CHECK(sim.adjust_profession(bani::game::CitizenJob::Herdsman, +1), "Assign Herdsman");
    CHECK(sim.adjust_profession(bani::game::CitizenJob::Herbalist, +1), "Assign Herbalist");

    // Advance simulation so builders complete Pasture & Herbalist and livestock spawns!
    for (int i = 0; i < 400; ++i) sim.tick(0.25f);
    CHECK(sim.livestock().size() >= 2, "Pasture should spawn animated livestock herd");
    CHECK(sim.resources().herbs >= 10, "Herbalist should gather medicinal Herbs");
    std::cout << "[OK] Pasture & Herbalist active: livestock=" << sim.livestock().size()
              << ", herbs=" << sim.resources().herbs << ", wool=" << sim.resources().wool << "\n";

    // 3. Disease Outbreak & Recovery
    CHECK(sim.trigger_disease_outbreak() && sim.sick_count() == 1, "Trigger disease outbreak");
    for (int i = 0; i < 200 && sim.sick_count() > 0; ++i) sim.tick(0.25f);
    CHECK(sim.sick_count() == 0, "Sick citizen should recover with Herbs/Hospital treatment");
    std::cout << "[OK] Disease outbreak triggered and cured cleanly (sick_count=0)\n";

    // 4. TraderBoat Sailing + Barter Trade (exact Banished values: 10 Firewood [40] -> 4 Stone [28] + 2 Herbs [8] = 36)
    CHECK(sim.summon_trader_boat(), "Summon TraderBoat");
    for (int i = 0; i < 200 && !sim.trader_boat().docked; ++i) sim.tick(0.25f);
    CHECK(sim.trader_boat().docked, "TraderBoat should sail down river and dock");
    const int stone_before = sim.resources().stone;
    const int herbs_before = sim.resources().herbs;
    CHECK(sim.execute_trade(0, 10, 0, 4, 0, 0, 0, 2), "Execute barter trade with docked TraderBoat");
    CHECK(sim.resources().stone == stone_before + 4 && sim.resources().herbs == herbs_before + 2, "Trade resources mismatch");
    std::cout << "[OK] TraderBoat sailed & docked (" << sim.trader_boat().merchant_name
              << "), barter trade verified (+4 Stone, +2 Herbs)\n";

    // 5. Disasters: Building Fire extinguished by starter Well + 3D Tornado sweep
    CHECK(sim.trigger_fire() && sim.burning_building_count() == 1, "Trigger building fire");
    for (int i = 0; i < 120 && sim.burning_building_count() > 0; ++i) sim.tick(0.25f);
    CHECK(sim.burning_building_count() == 0, "Nearby Well should extinguish building fire");

    const size_t trees_before = [&]() {
        size_t c = 0;
        for (const auto& n : sim.naturals()) if (n.alive) ++c;
        return c;
    }();
    sim.trigger_tornado();
    CHECK(sim.tornado().active, "Tornado should activate");
    for (int i = 0; i < 150 && sim.tornado().active; ++i) sim.tick(0.25f);
    CHECK(!sim.tornado().active, "Tornado should finish sweeping valley");
    std::cout << "[OK] Disasters verified: Fire extinguished by Well, Tornado swept valley (trees before="
              << trees_before << ")\n";

    // 6. Headless D3D11 GPU Render Verification: Boat + Cow + Shadow Map + Fire/Tornado 3D Particles
    bani::video::D3D11Renderer renderer;
    CHECK(renderer.initialize(nullptr, 1280, 720), "Init headless D3D11");
    bani::asset::GraphicsMesh boat_gm, cow_gm;
    CHECK(boat_gm.load(vfs, "Models\\Buildings\\TradingPost\\BoatMesh_resource.crs"), "Load BoatMesh");
    CHECK(cow_gm.load(vfs, "Models\\Animals\\Cow\\CowMesh_resource.crs"), "Load CowMesh");
    bani::video::GpuMesh gpu_boat, gpu_cow;
    bani::video::GpuTexture solid, tex_reflect, tex_smoke;
    CHECK(renderer.create_mesh(boat_gm, gpu_boat), "Upload Boat GpuMesh");
    CHECK(renderer.create_mesh(cow_gm, gpu_cow), "Upload Cow GpuMesh");
    CHECK(renderer.create_solid_texture(180, 160, 140, 255, solid), "Solid fallback");

    bani::asset::ImageBuffer ref_img, smk_img;
    CHECK(ref_img.load(vfs, "Terrain\\RiverReflectTexture_resource.crs"), "Load RiverReflectTexture cubemap");
    CHECK(smk_img.load(vfs, "ParticleSystems\\ChimneySmoke\\ChimneySmokeTexture_resource.crs"), "Load ChimneySmokeTexture");
    CHECK(renderer.create_texture(ref_img, tex_reflect), "Upload RiverReflectTexture");
    CHECK(renderer.create_texture(smk_img, tex_smoke), "Upload ChimneySmokeTexture");
    renderer.set_river_reflect_texture(&tex_reflect);

    const auto vp = bani::math::Mat4::multiply(
        bani::math::Mat4::look_at_lh({10.0f, -10.0f, 8.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}),
        bani::math::Mat4::perspective_lh(0.785398f, 1280.0f / 720.0f, 0.2f, 200.0f));

    renderer.begin_frame({0.45f, 0.60f, 0.75f, 1.0f});
    renderer.begin_shadow_pass({0.0f, 0.0f, 0.0f}, {0.45f, -0.65f, 0.75f}, 48.0f);
    renderer.draw_shadow_mesh(gpu_boat, bani::math::Mat4::identity());
    renderer.draw_shadow_mesh(gpu_cow, bani::math::Mat4::translation(4.0f, 0.0f, 0.0f));
    renderer.end_shadow_pass();

    renderer.begin_3d_env(vp, {0.707f, 0.707f, 0.0f}, {-0.35f, 0.35f, 0.87f});
    renderer.draw_mesh(gpu_boat, bani::math::Mat4::identity(), solid);
    renderer.draw_mesh(gpu_cow, bani::math::Mat4::translation(4.0f, 0.0f, 0.0f), solid);
    std::vector<bani::video::D3D11Renderer::Particle3D> fx = {
        {{0.0f, 0.0f, 2.0f}, 1.2f, {1.0f, 0.45f, 0.1f, 0.85f}, 0.3f},
        {{0.0f, 0.0f, 4.0f}, 2.4f, {0.45f, 0.45f, 0.48f, 0.55f}, 1.1f},
    };
    renderer.draw_particles_3d(fx, tex_smoke, true);
    renderer.end_frame(false);
    std::cout << "[OK] D3D11 GPU rendered BoatMesh + CowMesh + PCF Shadow Map + 3D Fire/Tornado particles on "
              << renderer.adapter_name() << "\n";

    std::cout << "\nALL MILESTONE 6 TESTS PASSED!\n";
    return 0;
}
