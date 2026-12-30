#pragma once

#include "io/virtual_fs.h"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace bani::asset {

constexpr uint32_t TYPE_HASH_MATERIAL_INSTANCE = 0x2EBEED54u;

// Utility: converts Banished external references like "Dir\\Foo.rsc:bar" -> "Dir\\Foo_bar.crs"
std::string rsc_ref_to_crs_path(const std::string& rsc_ref);

class MaterialInstance {
public:
    bool load_from_bytes(const std::vector<uint8_t>& crs_data);
    bool load(const io::VirtualFS& vfs, const std::string& virtual_path);

    const std::string& base_material_ref() const { return base_material_ref_; }
    const std::unordered_map<std::string, std::string>& texture_params() const { return textures_; }
    const std::unordered_map<std::string, std::array<float, 4>>& vector_params() const { return vectors_; }

    // Returns resolved .crs path for texture param (e.g. "diffuse"), or empty string if absent.
    std::string find_texture_crs(const std::string& param_name) const;

private:
    std::string base_material_ref_;
    std::unordered_map<std::string, std::string> textures_;
    std::unordered_map<std::string, std::array<float, 4>> vectors_;
};

} // namespace bani::asset
