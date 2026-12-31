#include "asset/graphics_mesh.h"
#include "asset/material_instance.h"
#include "io/crs_reader.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace bani::asset {

namespace {
bool read_ext_ref(io::BinaryReader& r, std::string& out) {
    bool has_ref = false;
    if (!r.read_bool(has_ref)) return false;
    if (has_ref) return r.read_string(out);
    out.clear();
    return true;
}

bool read_gpu_buffer(io::BinaryReader& r, std::vector<uint8_t>& out) {
    uint8_t flag = 0;
    int32_t byte_len = 0;
    if (!r.read(flag) || !r.read(byte_len) || byte_len < 0) return false;
    out.resize(static_cast<size_t>(byte_len));
    if (byte_len > 0 && !r.read_bytes(out.data(), static_cast<size_t>(byte_len))) {
        return false;
    }
    return true;
}
} // namespace

bool GraphicsMesh::load_from_bytes(const std::vector<uint8_t>& crs_data) {
    source_fbx_.clear();
    aabb_min_ = {};
    aabb_max_ = {};
    lods_.clear();
    material_sets_.clear();
    nodes_.clear();

    io::CrsHeader hdr;
    if (!io::parse_crs_header(crs_data, hdr)) return false;
    if (hdr.concrete_type_hash != TYPE_HASH_GRAPHICS_MESH) return false;

    io::BinaryReader r(crs_data.data() + hdr.body_offset, hdr.body_size);

    math::Vec3 raw_min{}, raw_max{};
    int32_t i0 = 0;
    float f0 = 0.0f, f1 = 0.0f;
    if (!r.read_string(source_fbx_) ||
        !r.read(raw_min) || !r.read(raw_max) ||
        !r.read(i0) || !r.read(f0) || !r.read(f1)) {
        return false;
    }

    int32_t lod_count = 0;
    if (!r.read(lod_count) || lod_count < 0 || lod_count > 32) return false;
    lods_.resize(static_cast<size_t>(lod_count));
    for (int32_t i = 0; i < lod_count; ++i) {
        auto& lod = lods_[static_cast<size_t>(i)];
        if (!r.read(lod.max_distance) ||
            !r.read_string(lod.name) ||
            !read_ext_ref(r, lod.ao_texture_ref)) {
            return false;
        }
    }

    int32_t mat_set_count = 0;
    if (!r.read(mat_set_count) || mat_set_count < 0 || mat_set_count > 64) return false;
    material_sets_.resize(static_cast<size_t>(mat_set_count));
    for (int32_t i = 0; i < mat_set_count; ++i) {
        int32_t sub_count = 0;
        if (!r.read(sub_count) || sub_count < 0 || sub_count > 256) return false;
        material_sets_[static_cast<size_t>(i)].resize(static_cast<size_t>(sub_count));
        for (int32_t j = 0; j < sub_count; ++j) {
            if (!read_ext_ref(r, material_sets_[static_cast<size_t>(i)][static_cast<size_t>(j)])) {
                return false;
            }
        }
    }

    int32_t node_count = 0;
    if (!r.read(node_count) || node_count < 0 || node_count > 2048) return false;
    nodes_.resize(static_cast<size_t>(node_count));
    for (int32_t i = 0; i < node_count; ++i) {
        auto& n = nodes_[static_cast<size_t>(i)];
        if (!r.read_string(n.name) || !r.read(n.parent) ||
            !r.read_bytes(n.q1, sizeof(n.q1)) || !r.read(n.t1) ||
            !r.read_bytes(n.q2, sizeof(n.q2)) || !r.read(n.t2)) {
            return false;
        }
    }

    if (!r.read(aabb_min_) || !r.read(aabb_max_)) return false;
    if (hdr.inner_version < 1) return true;

    // PlatformSerialize: Chunk 1 = DX9 (skip), Chunk 2 = DX11 (parse)
    uint32_t dx9_magic = 0, dx9_size = 0, dx9_ver = 0;
    if (!r.read(dx9_magic) || dx9_magic != io::CRS_CHUNK_MAGIC ||
        !r.read(dx9_size) || !r.read(dx9_ver)) {
        return false;
    }
    if (!r.seek(r.pos() + dx9_size)) return false;

    uint32_t dx11_magic = 0, dx11_size = 0, dx11_ver = 0;
    if (!r.read(dx11_magic) || dx11_magic != io::CRS_CHUNK_MAGIC ||
        !r.read(dx11_size) || !r.read(dx11_ver)) {
        return false;
    }

    int32_t dx11_hdr = 0;
    if (!r.read(dx11_hdr)) return false;

    for (auto& lod : lods_) {
        int32_t tl_count = 0;
        if (!r.read(tl_count) || tl_count < 0 || tl_count > 1024) return false;
        lod.sections.resize(static_cast<size_t>(tl_count));
        size_t static_verts = 0;
        size_t skin_verts = 0;
        for (int32_t t = 0; t < tl_count; ++t) {
            auto& s = lod.sections[static_cast<size_t>(t)];
            // Verified exact DX11 section layout: (start_vertex, vertex_count, start_index, index_count, material_index, bone_index)
            if (!r.read(s.start_vertex) || !r.read(s.vertex_count) ||
                !r.read(s.start_index) || !r.read(s.index_count) ||
                !r.read(s.material_index) || !r.read(s.bone_index)) {
                return false;
            }
            const size_t end_v = static_cast<size_t>(s.start_vertex + s.vertex_count);
            if (s.bone_index < 0) {
                if (end_v > skin_verts) skin_verts = end_v;
            } else {
                if (end_v > static_verts) static_verts = end_v;
            }
        }

        std::vector<uint8_t> static_ib, static_vb, skin_ib, skin_vb;
        if (!read_gpu_buffer(r, static_ib) ||
            !read_gpu_buffer(r, static_vb) ||
            !read_gpu_buffer(r, skin_ib) ||
            !read_gpu_buffer(r, skin_vb)) {
            return false;
        }
        int32_t trailing_flags = 0;
        if (!r.read(trailing_flags)) return false;

        const bool use_skin = static_vb.empty() && !skin_vb.empty();
        lod.is_skinned = use_skin;
        const auto& ib_raw = use_skin ? skin_ib : static_ib;
        const auto& vb_raw = use_skin ? skin_vb : static_vb;
        size_t total_verts = use_skin ? skin_verts : static_verts;
        if (total_verts == 0 && !vb_raw.empty()) {
            total_verts = vb_raw.size() / (use_skin ? 32u : 24u);
        }

        if (!ib_raw.empty()) {
            lod.indices.resize(ib_raw.size() / 2);
            std::memcpy(lod.indices.data(), ib_raw.data(), lod.indices.size() * sizeof(uint16_t));
        }

        if (!vb_raw.empty() && total_verts > 0) {
            const uint32_t stride = static_cast<uint32_t>(vb_raw.size() / total_verts);
            lod.vertex_stride = stride;
            if (stride >= 20) {
                lod.vertices.resize(total_verts);
                for (size_t i = 0; i < total_verts; ++i) {
                    const uint8_t* vp = vb_raw.data() + i * stride;
                    int16_t pos_uv[8]{};
                    std::memcpy(pos_uv, vp, 16);

                    auto& v = lod.vertices[i];
                    // Exact match to disassembled Banished shaders (shader_opaque_vs / shader_skin_vs / shader_billboard_vs):
                    //   position = v0.xyz / 512.0
                    //   uv_diffuse (t0) = v1.xy / 512.0
                    //   uv_ao      (t3) = v1.zw / 8192.0
                    //   normal          = v2.xyz * 2.0 - 1.0  (at byte offset 16 for ALL 3 layouts!)
                    v.pos = {
                        static_cast<float>(pos_uv[0]) / 512.0f,
                        static_cast<float>(pos_uv[1]) / 512.0f,
                        static_cast<float>(pos_uv[2]) / 512.0f,
                    };
                    v.uv_diffuse = {
                        static_cast<float>(pos_uv[4]) / 512.0f,
                        static_cast<float>(pos_uv[5]) / 512.0f,
                    };
                    v.uv_ao = {
                        static_cast<float>(pos_uv[6]) / 8192.0f,
                        static_cast<float>(pos_uv[7]) / 8192.0f,
                    };
                    v.normal = math::Vec3{
                        static_cast<float>(vp[16]) / 127.5f - 1.0f,
                        static_cast<float>(vp[17]) / 127.5f - 1.0f,
                        static_cast<float>(vp[18]) / 127.5f - 1.0f,
                    }.normalized();

                    if (!use_skin && stride >= 24) {
                        // ModelBillboardLayout userData (int16[2] at offset 20)
                        int16_t ud[2]{};
                        std::memcpy(ud, vp + 20, 4);
                        const float fx = static_cast<float>(ud[0]);
                        const float fy = static_cast<float>(ud[1]);
                        if (fx * fx + fy * fy >= 0.05f) {
                            v.billboard = {fx / 8192.0f, fy / 8192.0f};
                            lod.has_billboards = true;
                        }
                    } else if (use_skin && stride >= 32) {
                        // ModelSkinLayout: offset 24 = weight (uint8[4]), offset 28 = index (uint8[4])
                        float wsum = 0.0f;
                        for (int k = 0; k < 4; ++k) {
                            v.weights[k] = static_cast<float>(vp[24 + k]) / 255.0f;
                            v.bone_indices[k] = vp[28 + k];
                            wsum += v.weights[k];
                        }
                        if (wsum > 1e-5f) {
                            for (int k = 0; k < 4; ++k) v.weights[k] /= wsum;
                        } else {
                            v.weights[0] = 1.0f;
                            v.bone_indices[0] = 0;
                        }
                    }
                }
            }
        }
    }

    return true;
}

bool GraphicsMesh::load(const io::VirtualFS& vfs, const std::string& virtual_path) {
    std::vector<uint8_t> data;
    if (!vfs.read_file(virtual_path, data)) return false;
    return load_from_bytes(data);
}

std::string GraphicsMesh::material_crs_path(size_t mat_idx) const {
    if (material_sets_.empty() || mat_idx >= material_sets_[0].size()) return {};
    return rsc_ref_to_crs_path(material_sets_[0][mat_idx]);
}

std::string GraphicsMesh::ao_texture_crs_path(size_t lod_idx) const {
    if (lod_idx >= lods_.size()) return {};
    return rsc_ref_to_crs_path(lods_[lod_idx].ao_texture_ref);
}

void GraphicsMesh::compute_skin_matrices(const std::vector<BoneTransform>& anim_pose,
                                         std::vector<math::Mat4>& out_skin_mats) const {
    const size_t n = nodes_.size();
    out_skin_mats.assign(n, math::Mat4::identity());
    if (n == 0) return;

    std::vector<math::Mat4> bind_world(n, math::Mat4::identity());
    std::vector<math::Mat4> anim_world(n, math::Mat4::identity());

    for (size_t i = 0; i < n; ++i) {
        const auto& nd = nodes_[i];
        const math::Mat4 bind_local = math::Mat4::from_quat_translation(nd.q1, nd.t1);
        const math::Mat4 anim_local = (i < anim_pose.size())
            ? math::Mat4::from_quat_translation(anim_pose[i].q, anim_pose[i].pos)
            : bind_local;

        if (nd.parent >= 0 && static_cast<size_t>(nd.parent) < i) {
            bind_world[i] = math::Mat4::multiply(bind_local, bind_world[static_cast<size_t>(nd.parent)]);
            anim_world[i] = math::Mat4::multiply(anim_local, anim_world[static_cast<size_t>(nd.parent)]);
        } else {
            bind_world[i] = bind_local;
            anim_world[i] = anim_local;
        }
        const math::Mat4 inv_bind = math::Mat4::invert_rigid(bind_world[i]);
        out_skin_mats[i] = math::Mat4::multiply(inv_bind, anim_world[i]);
    }
}

void GraphicsMesh::compute_bone_worlds(const std::vector<BoneTransform>& anim_pose,
                                       std::vector<math::Mat4>& out_bone_worlds) const {
    const size_t n = nodes_.size();
    out_bone_worlds.assign(n, math::Mat4::identity());
    for (size_t i = 0; i < n; ++i) {
        const auto& nd = nodes_[i];
        const math::Mat4 anim_local = (i < anim_pose.size())
            ? math::Mat4::from_quat_translation(anim_pose[i].q, anim_pose[i].pos)
            : math::Mat4::from_quat_translation(nd.q1, nd.t1);
        if (nd.parent >= 0 && static_cast<size_t>(nd.parent) < i) {
            out_bone_worlds[i] = math::Mat4::multiply(anim_local, out_bone_worlds[static_cast<size_t>(nd.parent)]);
        } else {
            out_bone_worlds[i] = anim_local;
        }
    }
}

int32_t GraphicsMesh::find_node_index(const std::string& substr) const {
    std::string needle = substr;
    for (char& c : needle) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (size_t i = 0; i < nodes_.size(); ++i) {
        std::string hay = nodes_[i].name;
        for (char& c : hay) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (hay.find(needle) != std::string::npos) return static_cast<int32_t>(i);
    }
    return -1;
}

} // namespace bani::asset
