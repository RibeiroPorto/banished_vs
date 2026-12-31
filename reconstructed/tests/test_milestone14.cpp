#include "asset/animation_group.h"
#include "asset/font.h"
#include "asset/graphics_mesh.h"
#include "asset/image_buffer.h"
#include "io/virtual_fs.h"

#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>

static bool verify_skinned_mesh(const bani::io::VirtualFS& vfs,
                                const char* label,
                                const char* mesh_path,
                                const char* anim_path,
                                const char* clip_name,
                                float min_h, float max_h) {
    bani::asset::GraphicsMesh m;
    bani::asset::AnimationGroup ag;
    if (!m.load(vfs, mesh_path) || !ag.load(vfs, anim_path)) {
        std::cerr << "FAIL load " << label << "\n";
        return false;
    }
    const auto* clip = ag.find_clip(clip_name);
    if (!clip) {
        std::cerr << "FAIL clip " << clip_name << " in " << label << "\n";
        return false;
    }
    std::vector<bani::asset::BoneTransform> pose;
    if (!clip->sample_pose(0.25f, pose)) {
        std::cerr << "FAIL sample_pose " << label << "\n";
        return false;
    }
    std::vector<bani::math::Mat4> skin;
    m.compute_skin_matrices(pose, skin);
    bani::math::Vec3 smin{1e9f, 1e9f, 1e9f}, smax{-1e9f, -1e9f, -1e9f};
    for (const auto& v : m.lods()[0].vertices) {
        bani::math::Vec3 p{0, 0, 0};
        for (int k = 0; k < 4; ++k) {
            const uint32_t bi = v.bone_indices[k];
            const float w = v.weights[k];
            if (w <= 0.0f || bi >= skin.size()) continue;
            const auto& M = skin[bi];
            p.x += (v.pos.x * M.m[0][0] + v.pos.y * M.m[1][0] + v.pos.z * M.m[2][0] + M.m[3][0]) * w;
            p.y += (v.pos.x * M.m[0][1] + v.pos.y * M.m[1][1] + v.pos.z * M.m[2][1] + M.m[3][1]) * w;
            p.z += (v.pos.x * M.m[0][2] + v.pos.y * M.m[1][2] + v.pos.z * M.m[2][2] + M.m[3][2]) * w;
        }
        if (p.x < smin.x) smin.x = p.x;
        if (p.y < smin.y) smin.y = p.y;
        if (p.z < smin.z) smin.z = p.z;
        if (p.x > smax.x) smax.x = p.x;
        if (p.y > smax.y) smax.y = p.y;
        if (p.z > smax.z) smax.z = p.z;
    }
    const float h = smax.z - smin.z;
    const float w = std::max(smax.x - smin.x, smax.y - smin.y);
    std::printf("  %-14s Z=[%.2f..%.2f] H=%.2f W=%.2f (X=[%.2f..%.2f] Y=[%.2f..%.2f])\n",
                label, smin.z, smax.z, h, w, smin.x, smax.x, smin.y, smax.y);
    if (!std::isfinite(h) || h < min_h || h > max_h || smin.z < -0.25f || w > 3.5f) {
        std::cerr << "FAIL AABB check for " << label << "\n";
        return false;
    }
    return true;
}

int main(int argc, char** argv) {
    const std::string data_dir = (argc > 1) ? argv[1] : "D:\\projects\\bani\\Banished\\Win64\\WinData";
    bani::io::VirtualFS vfs;
    if (!vfs.mount_package(data_dir + "\\data0.pkg")) {
        std::cerr << "Failed to mount data0.pkg\n";
        return 1;
    }

    int fails = 0;
    std::cout << "[Phase 9] Verifying Skinned Meshes (Z-up upright AABBs):\n";
    if (!verify_skinned_mesh(vfs, "CitizenMale",   "Models\\Citizen\\CitizenMaleMesh_resource.crs",   "Models\\Citizen\\CitizenAnims_resource.crs", "Walk", 0.65f, 1.35f)) ++fails;
    if (!verify_skinned_mesh(vfs, "CitizenFemale", "Models\\Citizen\\CitizenFemaleMesh_resource.crs", "Models\\Citizen\\CitizenAnims_resource.crs", "Walk", 0.65f, 1.35f)) ++fails;
    if (!verify_skinned_mesh(vfs, "Deer",          "Models\\Animals\\Deer\\DeerMesh_resource.crs",    "Models\\Animals\\Deer\\DeerAnims_resource.crs", "Walk", 0.45f, 2.20f)) ++fails;
    if (!verify_skinned_mesh(vfs, "Cow",           "Models\\Animals\\Cow\\CowMesh_resource.crs",      "Models\\Animals\\Cow\\CowAnims_resource.crs", "Walk", 0.45f, 2.20f)) ++fails;
    if (!verify_skinned_mesh(vfs, "Sheep",         "Models\\Animals\\Sheep\\SheepMesh_resource.crs",  "Models\\Animals\\Sheep\\SheepAnims_resource.crs", "Walk", 0.25f, 1.50f)) ++fails;
    if (!verify_skinned_mesh(vfs, "Chicken",       "Models\\Animals\\Chicken\\ChickenMesh_resource.crs", "Models\\Animals\\Chicken\\ChickenAnims_resource.crs", "Walk", 0.10f, 0.80f)) ++fails;

    // Verify all 17 CitizenAnims clips & tool bone exist
    bani::asset::GraphicsMesh male;
    bani::asset::AnimationGroup canims;
    male.load(vfs, "Models\\Citizen\\CitizenMaleMesh_resource.crs");
    canims.load(vfs, "Models\\Citizen\\CitizenAnims_resource.crs");
    const int32_t tool_bone = male.find_node_index("tool");
    const int32_t rhand_bone = male.find_node_index("righthand");
    std::cout << "  tool_bone=" << tool_bone << " righthand_bone=" << rhand_bone << "\n";
    if (tool_bone < 0 || rhand_bone < 0) { std::cerr << "FAIL missing tool/rightHand bone\n"; ++fails; }
    static const char* CLIPS[] = {
        "Idle", "Walk", "WalkTool", "WalkLongTool", "WalkInventory", "WalkBarrow",
        "AnvilWork", "AxeWork", "BendDown", "FishingWork", "GenericWork",
        "HammerWork", "HoeWork", "PickAxeWork", "SawWork", "ScytheWork", "StandUp"
    };
    for (const char* cn : CLIPS) {
        if (!canims.find_clip(cn)) { std::cerr << "FAIL missing CitizenAnims clip: " << cn << "\n"; ++fails; }
    }

    // Check all 4 official fonts
    static const char* FONTS[] = {
        "Font\\FontSmall_resource.crs", "Font\\FontMedium_resource.crs",
        "Font\\Font_resource.crs", "Font\\FontLarge_resource.crs"
    };
    for (const char* fp : FONTS) {
        bani::asset::Font f;
        if (!f.load(vfs, fp) || f.font_size() <= 0) {
            std::cerr << "FAIL font: " << fp << "\n";
            ++fails;
        } else {
            std::cout << "  Font OK: " << fp << " size=" << f.font_size() << " gap=" << f.line_gap() << "\n";
        }
    }

    // Check DirtRoad & StoneRoad diffuse textures
    bani::asset::ImageBuffer dirt_rd, stone_rd;
    if (!dirt_rd.load(vfs, "Terrain\\TiledDecals\\DirtRoadTexture_resource.crs") || dirt_rd.width() == 0) {
        std::cerr << "FAIL DirtRoadTexture\n"; ++fails;
    }
    if (!stone_rd.load(vfs, "Terrain\\TiledDecals\\StoneRoadTexture_resource.crs") || stone_rd.width() == 0) {
        std::cerr << "FAIL StoneRoadTexture\n"; ++fails;
    }

    if (fails == 0) {
        std::cout << "=== MILESTONE 14 (PHASE 9) PASSED ===\n";
    }
    return fails;
}
