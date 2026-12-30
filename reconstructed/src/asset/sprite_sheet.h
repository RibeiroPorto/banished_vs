#pragma once

#include "io/virtual_fs.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace bani::asset {

constexpr uint32_t TYPE_HASH_SPRITE_SHEET = 0x1821D6A5u;

struct SpriteRect {
    std::string name;
    std::string source_path;
    int32_t pad_x = 0;
    int32_t pad_y = 0;
    int32_t width = 0;
    int32_t height = 0;
    int32_t flags = 0;
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 0.0f;
    float v1 = 0.0f;
};

class SpriteSheet {
public:
    bool load_from_bytes(const std::vector<uint8_t>& crs_data);
    bool load(const io::VirtualFS& vfs, const std::string& virtual_path);

    const std::string& material_path() const { return material_path_; }
    const std::string& image_path() const { return image_path_; }
    int32_t sheet_width() const { return sheet_width_; }
    int32_t sheet_height() const { return sheet_height_; }
    const std::vector<SpriteRect>& sprites() const { return sprites_; }
    const SpriteRect* find(const std::string& name) const;

private:
    std::string material_path_;
    std::string image_path_;
    int32_t sheet_width_ = 0;
    int32_t sheet_height_ = 0;
    bool flag_ = false;
    std::vector<SpriteRect> sprites_;
    std::unordered_map<std::string, size_t> lookup_;
};

} // namespace bani::asset
