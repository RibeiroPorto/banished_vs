#include "asset/material_instance.h"
#include "io/crs_reader.h"

namespace bani::asset {

namespace {
bool read_ext_ref(io::BinaryReader& r, std::string& out) {
    bool has_ref = false;
    if (!r.read_bool(has_ref)) return false;
    if (has_ref) return r.read_string(out);
    out.clear();
    return true;
}
} // namespace

std::string rsc_ref_to_crs_path(const std::string& rsc_ref) {
    if (rsc_ref.empty()) return {};
    const auto colon = rsc_ref.find(':');
    std::string file = (colon == std::string::npos) ? rsc_ref : rsc_ref.substr(0, colon);
    const std::string sub = (colon == std::string::npos) ? "resource" : rsc_ref.substr(colon + 1);
    const auto dot = file.rfind(".rsc");
    if (dot != std::string::npos) {
        file = file.substr(0, dot);
    }
    return file + "_" + sub + ".crs";
}

bool MaterialInstance::load_from_bytes(const std::vector<uint8_t>& crs_data) {
    base_material_ref_.clear();
    textures_.clear();
    vectors_.clear();

    io::CrsHeader hdr;
    if (!io::parse_crs_header(crs_data, hdr)) return false;
    if (hdr.concrete_type_hash != TYPE_HASH_MATERIAL_INSTANCE) return false;

    io::BinaryReader r(crs_data.data() + hdr.body_offset, hdr.body_size);
    if (!read_ext_ref(r, base_material_ref_)) return false;

    int32_t tex_count = 0;
    if (!r.read(tex_count) || tex_count < 0 || tex_count > 256) return false;
    for (int32_t i = 0; i < tex_count; ++i) {
        std::string name;
        std::string ref;
        if (!r.read_string(name) || !read_ext_ref(r, ref)) return false;
        textures_[std::move(name)] = std::move(ref);
    }

    int32_t vec_count = 0;
    if (!r.read(vec_count) || vec_count < 0 || vec_count > 256) return false;
    for (int32_t i = 0; i < vec_count; ++i) {
        std::string name;
        std::array<float, 4> val{};
        if (!r.read_string(name) || !r.read_bytes(val.data(), sizeof(val))) return false;
        vectors_[std::move(name)] = val;
    }

    return true;
}

bool MaterialInstance::load(const io::VirtualFS& vfs, const std::string& virtual_path) {
    std::vector<uint8_t> data;
    if (!vfs.read_file(virtual_path, data)) return false;
    return load_from_bytes(data);
}

std::string MaterialInstance::find_texture_crs(const std::string& param_name) const {
    auto it = textures_.find(param_name);
    if (it == textures_.end() || it->second.empty()) return {};
    return rsc_ref_to_crs_path(it->second);
}

} // namespace bani::asset
