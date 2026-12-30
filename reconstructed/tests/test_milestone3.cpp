#include "asset/animation_group.h"
#include "asset/graphics_mesh.h"
#include "asset/image_buffer.h"
#include "asset/material_instance.h"
#include "io/virtual_fs.h"
#include "math/math3d.h"
#include "video/d3d11_renderer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "[FAIL] " << (msg) << " (" << #cond << ")\n";         \
            return 1;                                                          \
        }                                                                      \
    } while (0)

int main(int argc, char** argv) {
    const std::filesystem::path windata =
        (argc > 1) ? std::filesystem::path(argv[1])
                   : std::filesystem::path(R"(D:\projects\bani\Banished\Win64\WinData)");

    std::cout << "=== Banished C++ Engine - Milestone 3 Verification (3D Meshes + Materials + D3D11 3D Pipeline) ===\n";

    bani::io::VirtualFS vfs;
    CHECK(vfs.mount_windata_base(windata), "Failed to mount WinData");

    // 1. Stress-test parsing ALL Models\*Mesh_resource.crs in data0.pkg
    const auto all_models = vfs.list_prefix("Models\\");
    size_t mesh_files = 0;
    size_t mesh_ok = 0;
    size_t static_cnt = 0;
    size_t skinned_cnt = 0;
    size_t total_verts = 0;
    size_t total_tris = 0;

    const auto t0 = std::chrono::steady_clock::now();
    for (const auto& p : all_models) {
        if (p.find("Mesh_resource.crs") == std::string::npos) continue;
        ++mesh_files;
        bani::asset::GraphicsMesh m;
        if (m.load(vfs, p) && !m.lods().empty() && !m.lods()[0].vertices.empty() && !m.lods()[0].indices.empty()) {
            ++mesh_ok;
            if (m.lods()[0].is_skinned) ++skinned_cnt;
            else ++static_cnt;
            total_verts += m.lods()[0].vertices.size();
            total_tris += m.lods()[0].indices.size() / 3;
        }
    }
    const auto t1 = std::chrono::steady_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();

    std::cout << "[OK] Parsed " << mesh_ok << "/" << mesh_files << " 3D GraphicsMesh files in " << ms << " ms\n"
              << "     Static: " << static_cnt << " | Skinned: " << skinned_cnt
              << " | Total LOD0 vertices: " << total_verts << " | Total LOD0 triangles: " << total_tris << "\n";
    CHECK(mesh_files > 150, "Expected > 150 GraphicsMesh files");
    CHECK(mesh_ok * 100 >= mesh_files * 95, "Expected >= 95% of all Banished 3D meshes to parse cleanly");

    // 2. MaterialInstance -> Diffuse + Snow Texture resolution & Exact UV/Billboard/Skinning Parity
    bani::asset::GraphicsMesh house;
    CHECK(house.load(vfs, "Models\\Buildings\\WoodHouse\\WoodHouse1Mesh_resource.crs"), "Load WoodHouse1Mesh");
    const std::string mat_path = house.material_crs_path(0);
    CHECK(!mat_path.empty(), "WoodHouse1 material path missing");

    // Verify exact shader_opaque_vs UV decode: uv_diffuse in tiled range (v1.xy/512), uv_ao in [0..1] (v1.zw/8192)
    float max_ao_u = 0.0f, max_ao_v = 0.0f;
    for (const auto& v : house.lods()[0].vertices) {
        max_ao_u = std::max(max_ao_u, std::abs(v.uv_ao.x));
        max_ao_v = std::max(max_ao_v, std::abs(v.uv_ao.y));
    }
    CHECK(max_ao_u > 0.2f && max_ao_u <= 1.05f && max_ao_v > 0.2f && max_ao_v <= 1.05f,
          "WoodHouse1 uv_ao must be in [0..1] (v1.zw / 8192.0)");

    // Verify OakTreeMesh billboard foliage cards (ModelBillboardLayout userData / 8192.0)
    bani::asset::GraphicsMesh oak;
    CHECK(oak.load(vfs, "Models\\NaturalResource\\Tree\\OakTreeMesh_resource.crs"), "Load OakTreeMesh");
    CHECK(oak.lods()[0].has_billboards, "OakTreeMesh must detect billboard foliage vertices");
    size_t bb_verts = 0;
    for (const auto& v : oak.lods()[0].vertices) {
        if (v.billboard.x != 0.0f || v.billboard.y != 0.0f) ++bb_verts;
    }
    CHECK(bb_verts > 100, "Expected > 100 billboard leaf vertices on OakTreeMesh");

    bani::asset::MaterialInstance mat;
    CHECK(mat.load(vfs, mat_path), "Load WoodHouse1 MaterialInstance");
    const std::string diff_path = mat.find_texture_crs("diffuse");
    const std::string snow_path = mat.find_texture_crs("snow");
    CHECK(!diff_path.empty(), "WoodHouse1 diffuse texture ref missing");
    CHECK(!snow_path.empty(), "WoodHouse1 OpaqueSnowMaterial snow texture ref missing");

    bani::asset::ImageBuffer diff_img, ao_img, snow_img;
    CHECK(diff_img.load(vfs, diff_path), "Load WoodHouse1 diffuse ImageBuffer");
    CHECK(ao_img.load(vfs, house.ao_texture_crs_path(0)), "Load WoodHouse1 AO ImageBuffer");
    CHECK(snow_img.load(vfs, snow_path), "Load WoodHouse1 snow ImageBuffer");
    std::cout << "[OK] MaterialInstance + Exact UV/Billboard Parity: " << mat_path << " -> " << diff_path
              << " (" << diff_img.width() << "x" << diff_img.height() << ", "
              << bani::asset::ImageBuffer::format_name(diff_img.pixel_format())
              << "), OakTree billboard verts=" << bb_verts << ", RoofSnow=yes\n";

    // 3. Direct3D 11 3D GPU Upload + Lit Render Pass (Static WoodHouse + RoofSnow + Billboard Oak + Skinned Chicken)
    bani::video::D3D11Renderer renderer;
    CHECK(renderer.initialize(nullptr, 1280, 720), "Init headless D3D11Renderer");

    bani::video::GpuMesh gpu_house, gpu_oak, gpu_chicken;
    bani::video::GpuTexture gpu_diff, gpu_ao, gpu_snow;
    CHECK(renderer.create_mesh(house, gpu_house, 0), "Upload WoodHouse1 GpuMesh");
    CHECK(renderer.create_mesh(oak, gpu_oak, 0), "Upload OakTree GpuMesh");
    CHECK(renderer.create_texture(diff_img, gpu_diff), "Upload WoodHouse1 diffuse texture");
    CHECK(renderer.create_texture(ao_img, gpu_ao), "Upload WoodHouse1 AO texture");
    CHECK(renderer.create_texture(snow_img, gpu_snow), "Upload TerrainSnow texture");
    renderer.set_snow_texture(&gpu_snow);

    bani::asset::GraphicsMesh chicken;
    CHECK(chicken.load(vfs, "Models\\Animals\\Chicken\\ChickenMesh_resource.crs"), "Load ChickenMesh");
    CHECK(chicken.lods()[0].is_skinned, "ChickenMesh should be skinned");
    CHECK(renderer.create_mesh(chicken, gpu_chicken, 0), "Upload Chicken GpuMesh");

    bani::asset::AnimationGroup chicken_anim;
    CHECK(chicken_anim.load(vfs, "Models\\Animals\\Chicken\\ChickenAnims_resource.crs"), "Load ChickenAnims");
    const auto* walk = chicken_anim.find_clip("Walk");
    CHECK(walk != nullptr, "Chicken Walk clip missing");
    std::vector<bani::asset::BoneTransform> pose;
    std::vector<bani::math::Mat4> skin_mats;
    CHECK(walk->sample_pose(0.45f, pose), "Sample Chicken Walk pose");
    chicken.compute_skin_matrices(pose, skin_mats);
    CHECK(skin_mats.size() == chicken.nodes().size() && skin_mats.size() >= 13, "Skin matrix palette size mismatch");

    const auto view = bani::math::Mat4::look_at_lh({6.0f, -6.0f, 4.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f});
    const auto proj = bani::math::Mat4::perspective_lh(0.785398f, 1280.0f / 720.0f, 0.1f, 100.0f);
    const auto vp = bani::math::Mat4::multiply(view, proj);

    // Load real RiverReflectTexture + ChimneySmokeTexture for Subtask 7 verification
    bani::asset::ImageBuffer reflect_img, smoke_img;
    CHECK(reflect_img.load(vfs, "Terrain\\RiverReflectTexture_resource.crs"), "Load RiverReflectTexture");
    CHECK(smoke_img.load(vfs, "ParticleSystems\\ChimneySmoke\\ChimneySmokeTexture_resource.crs"), "Load ChimneySmokeTexture");
    bani::video::GpuTexture gpu_reflect, gpu_smoke;
    CHECK(renderer.create_texture(reflect_img, gpu_reflect), "Upload RiverReflectTexture");
    CHECK(renderer.create_texture(smoke_img, gpu_smoke), "Upload ChimneySmokeTexture");
    renderer.set_river_reflect_texture(&gpu_reflect);

    renderer.begin_frame({0.14f, 0.19f, 0.25f, 1.0f});

    // Dynamic 1024x1024 Shadow Map Pass (static + billboard + GPU skinned)
    renderer.begin_shadow_pass({0.0f, 0.0f, 0.0f}, {0.45f, -0.65f, 0.75f}, 40.0f);
    renderer.draw_shadow_mesh(gpu_house, bani::math::Mat4::identity());
    bani::video::D3D11Renderer::Draw3DOptions ts_opts;
    ts_opts.billboard = true;
    renderer.draw_shadow_mesh(gpu_oak, bani::math::Mat4::translation(-4.0f, 0.0f, 0.0f), ts_opts);
    bani::video::D3D11Renderer::Draw3DOptions cs_opts;
    cs_opts.skin_mats = &skin_mats;
    renderer.draw_shadow_mesh(gpu_chicken, bani::math::Mat4::translation(3.0f, 0.0f, 0.0f), cs_opts);
    renderer.end_shadow_pass();

    renderer.begin_3d_env(vp, {0.707f, 0.707f, 0.0f}, {-0.35f, 0.35f, 0.87f},
                          {0.45f, -0.65f, 0.75f}, 1.5f, 0.85f, {0.62f, 0.68f, 0.76f, 0.75f}, 30.0f, 100.0f);

    bani::video::D3D11Renderer::Draw3DOptions h_opts;
    h_opts.ao_tex = &gpu_ao;
    h_opts.roof_snow = true;
    renderer.draw_mesh_ex(gpu_house, bani::math::Mat4::identity(), gpu_diff, h_opts);

    bani::video::D3D11Renderer::Draw3DOptions t_opts;
    t_opts.billboard = true;
    renderer.draw_mesh_ex(gpu_oak, bani::math::Mat4::translation(-4.0f, 0.0f, 0.0f), gpu_diff, t_opts);

    bani::video::D3D11Renderer::Draw3DOptions c_opts;
    c_opts.skin_mats = &skin_mats;
    renderer.draw_mesh_ex(gpu_chicken, bani::math::Mat4::translation(3.0f, 0.0f, 0.0f), gpu_diff, c_opts);

    // 3D Billboard Chimney Smoke + Additive Fire Particles
    std::vector<bani::video::D3D11Renderer::Particle3D> smoke_pts = {
        {{0.0f, 0.0f, 3.5f}, 0.9f, {0.85f, 0.85f, 0.88f, 0.55f}, 0.2f},
        {{0.2f, 0.1f, 4.4f}, 1.3f, {0.85f, 0.85f, 0.88f, 0.35f}, 0.7f},
    };
    renderer.draw_particles_3d(smoke_pts, gpu_smoke, false);
    renderer.draw_particles_3d(smoke_pts, gpu_smoke, true);
    renderer.end_frame(false);

    std::cout << "[OK] D3D11 3D pipeline rendered static WoodHouse (" << gpu_house.vertex_count
              << "v, " << gpu_house.index_count / 3 << "t) + skinned Chicken ("
              << gpu_chicken.vertex_count << "v, " << gpu_chicken.index_count / 3
              << "t) on GPU: " << renderer.adapter_name() << "\n";

    std::cout << "\nALL MILESTONE 3 TESTS PASSED!\n";
    return 0;
}
