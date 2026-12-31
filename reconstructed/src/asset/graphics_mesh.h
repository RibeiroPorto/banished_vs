#pragma once

#include "asset/animation_group.h"
#include "io/virtual_fs.h"
#include "math/math3d.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bani::asset {

constexpr uint32_t TYPE_HASH_GRAPHICS_MESH = 0xE61C2FFEu;

struct Vertex3D {
    math::Vec3 pos;
    math::Vec3 normal;
    math::Vec2 uv_diffuse;      // v1.xy / 512.0  (exact match to Banished shader_opaque_vs)
    math::Vec2 uv_ao;           // v1.zw / 8192.0 (exact match to Banished shader_opaque_vs)
    math::Vec2 billboard;       // userData / 8192.0 for BillboardMaterial foliage cards
    float weights[4]{1.0f, 0.0f, 0.0f, 0.0f};
    uint32_t bone_indices[4]{0, 0, 0, 0};
};

struct MeshSubSection {
    int32_t material_index = 0;
    int32_t vertex_count = 0;
    int32_t start_vertex = 0;
    int32_t index_count = 0;
    int32_t start_index = 0;
    int32_t bone_index = 0;
};

struct MeshNode {
    std::string name;
    int32_t parent = -1;
    float q1[4]{0.0f, 0.0f, 0.0f, 1.0f}; // Local bind rotation
    math::Vec3 t1;                        // Local bind translation
    float q2[4]{0.0f, 0.0f, 0.0f, 1.0f}; // Inverse bind rotation
    math::Vec3 t2;                        // Inverse bind translation
};

struct MeshLOD {
    float max_distance = 0.0f;
    std::string name;
    std::string ao_texture_ref;
    bool is_skinned = false;
    bool has_billboards = false;
    uint32_t vertex_stride = 0;
    std::vector<MeshSubSection> sections;
    std::vector<Vertex3D> vertices;
    std::vector<uint16_t> indices;
};

class GraphicsMesh {
public:
    bool load_from_bytes(const std::vector<uint8_t>& crs_data);
    bool load(const io::VirtualFS& vfs, const std::string& virtual_path);

    const std::string& source_fbx() const { return source_fbx_; }
    const math::Vec3& aabb_min() const { return aabb_min_; }
    const math::Vec3& aabb_max() const { return aabb_max_; }
    const std::vector<MeshLOD>& lods() const { return lods_; }
    const std::vector<std::vector<std::string>>& material_sets() const { return material_sets_; }
    const std::vector<MeshNode>& nodes() const { return nodes_; }

    std::string material_crs_path(size_t mat_idx = 0) const;
    std::string ao_texture_crs_path(size_t lod_idx = 0) const;

    // Computes skinning palette (invBind[i] * animatedWorld[i]) from AnimationClip sampled pose.
    void compute_skin_matrices(const std::vector<BoneTransform>& anim_pose,
                               std::vector<math::Mat4>& out_skin_mats) const;

    // Computes animated world-space bone transforms (for attaching 3D tools/barrows to hand bones).
    void compute_bone_worlds(const std::vector<BoneTransform>& anim_pose,
                             std::vector<math::Mat4>& out_bone_worlds) const;

    // Finds a bone node index whose name contains `substr` (case-insensitive), or -1 if not found.
    int32_t find_node_index(const std::string& substr) const;

private:
    std::string source_fbx_;
    math::Vec3 aabb_min_;
    math::Vec3 aabb_max_;
    std::vector<MeshLOD> lods_;
    std::vector<std::vector<std::string>> material_sets_;
    std::vector<MeshNode> nodes_;
};

} // namespace bani::asset
