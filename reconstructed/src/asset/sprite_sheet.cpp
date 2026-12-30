#include "asset/sprite_sheet.h"
#include "io/crs_reader.h"

namespace bani::asset {

bool SpriteSheet::load_from_bytes(const std::vector<uint8_t>& crs_data) {
    material_path_.clear();
    image_path_.clear();
    sheet_width_ = 0;
    sheet_height_ = 0;
    flag_ = false;
    sprites_.clear();
    lookup_.clear();

    io::CrsHeader hdr;
    if (!io::parse_crs_header(crs_data, hdr)) return false;
    if (hdr.concrete_type_hash != TYPE_HASH_SPRITE_SHEET) return false;

    io::BinaryReader r(crs_data.data() + hdr.body_offset, hdr.body_size);
    if (!r.read_string(material_path_) ||
        !r.read_string(image_path_) ||
        !r.read(sheet_width_) ||
        !r.read(sheet_height_) ||
        !r.read_bool(flag_)) {
        return false;
    }

    int32_t count = 0;
    if (!r.read(count) || count < 0 || count > 65536) return false;

    sprites_.reserve(static_cast<size_t>(count));
    lookup_.reserve(static_cast<size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        SpriteRect s;
        if (!r.read_string(s.name) ||
            !r.read_string(s.source_path) ||
            !r.read(s.pad_x) ||
            !r.read(s.pad_y) ||
            !r.read(s.width) ||
            !r.read(s.height) ||
            !r.read(s.flags) ||
            !r.read(s.u0) ||
            !r.read(s.v0) ||
            !r.read(s.u1) ||
            !r.read(s.v1)) {
            return false;
        }
        lookup_[s.name] = sprites_.size();
        sprites_.push_back(std::move(s));
    }
    return true;
}

bool SpriteSheet::load(const io::VirtualFS& vfs, const std::string& virtual_path) {
    std::vector<uint8_t> data;
    if (!vfs.read_file(virtual_path, data)) return false;
    return load_from_bytes(data);
}

const SpriteRect* SpriteSheet::find(const std::string& name) const {
    auto it = lookup_.find(name);
    if (it == lookup_.end()) return nullptr;
    return &sprites_[it->second];
}

} // namespace bani::asset
