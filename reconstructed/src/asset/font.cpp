#include "asset/font.h"
#include "io/crs_reader.h"

namespace bani::asset {

namespace {
bool read_ext_ref(io::BinaryReader& r, std::string& out) {
    bool has_ref = false;
    if (!r.read_bool(has_ref)) return false;
    if (has_ref) {
        return r.read_string(out);
    }
    out.clear();
    return true;
}
} // namespace

std::string Font::rsc_ref_to_crs(const std::string& rsc_ref) {
    // Converts e.g. "Build\FontSheet.rsc:resource" -> "Build\FontSheet_resource.crs"
    auto colon = rsc_ref.find(':');
    std::string file = (colon == std::string::npos) ? rsc_ref : rsc_ref.substr(0, colon);
    std::string sub = (colon == std::string::npos) ? "resource" : rsc_ref.substr(colon + 1);
    auto dot = file.rfind(".rsc");
    if (dot != std::string::npos) {
        file = file.substr(0, dot);
    }
    return file + "_" + sub + ".crs";
}

bool Font::load_from_bytes(const std::vector<uint8_t>& crs_data) {
    codepoint_map_.clear();
    metrics_.clear();

    io::CrsHeader hdr;
    if (!io::parse_crs_header(crs_data, hdr)) return false;
    if (hdr.concrete_type_hash != TYPE_HASH_FONT) return false;

    io::BinaryReader r(crs_data.data() + hdr.body_offset, hdr.body_size);
    if (!r.read_string(font_name_) ||
        !r.read(font_size_) ||
        !r.read_string(sheet_path_) ||
        !r.read(tex_w_) ||
        !r.read(tex_h_) ||
        !r.read_string(material_path_) ||
        !r.read_string(image_path_)) {
        return false;
    }

    if (!read_ext_ref(r, charset_ref_) ||
        !read_ext_ref(r, sheet_ref_) ||
        !read_ext_ref(r, material_ref_)) {
        return false;
    }

    int32_t map_count = 0;
    if (!r.read(map_count) || map_count < 0 || map_count > 131072) return false;
    codepoint_map_.resize(static_cast<size_t>(map_count));
    if (hdr.inner_version < 2) {
        for (int32_t i = 0; i < map_count; ++i) {
            uint16_t v = 0;
            if (!r.read(v)) return false;
            codepoint_map_[static_cast<size_t>(i)] = (v == 0xFFFFu) ? -1 : static_cast<int32_t>(v);
        }
    } else {
        if (map_count > 0 && !r.read_bytes(codepoint_map_.data(), static_cast<size_t>(map_count) * 4)) {
            return false;
        }
    }

    int32_t metric_count = 0;
    if (!r.read(metric_count) || metric_count < 0 || metric_count > 65536) return false;
    metrics_.resize(static_cast<size_t>(metric_count));
    for (int32_t i = 0; i < metric_count; ++i) {
        auto& m = metrics_[static_cast<size_t>(i)];
        if (!r.read(m.bearing_left) ||
            !r.read(m.bearing_right) ||
            !r.read(m.advance) ||
            !r.read(m.y_offset)) {
            return false;
        }
    }

    if (!r.read(line_gap_)) return false;
    if (hdr.inner_version >= 1) {
        if (!r.read(ellipsis_width_) || !r.read(space_width_)) return false;
    } else {
        space_width_ = font_size_ / 3;
    }
    return true;
}

bool Font::load(const io::VirtualFS& vfs, const std::string& virtual_path) {
    std::vector<uint8_t> data;
    if (!vfs.read_file(virtual_path, data)) return false;
    if (!load_from_bytes(data)) return false;
    if (!sheet_ref_.empty()) {
        if (!sheet_.load(vfs, rsc_ref_to_crs(sheet_ref_))) {
            return false;
        }
    }
    return true;
}

int32_t Font::glyph_index(uint32_t codepoint) const {
    if (codepoint >= codepoint_map_.size()) return -1;
    int32_t idx = codepoint_map_[codepoint];
    if (idx < 0 || idx == 0xFFFF || static_cast<size_t>(idx) >= sheet_.sprites().size()) {
        return -1;
    }
    return idx;
}

} // namespace bani::asset
