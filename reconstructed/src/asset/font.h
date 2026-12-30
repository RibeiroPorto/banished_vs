#pragma once

#include "asset/sprite_sheet.h"
#include "io/virtual_fs.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bani::asset {

constexpr uint32_t TYPE_HASH_FONT = 0xE3D8954Eu;

struct GlyphMetrics {
    int32_t bearing_left = 0;
    int32_t bearing_right = 0;
    int32_t advance = 0;
    int32_t y_offset = 0;
};

class Font {
public:
    bool load_from_bytes(const std::vector<uint8_t>& crs_data);
    bool load(const io::VirtualFS& vfs, const std::string& virtual_path);

    const std::string& font_name() const { return font_name_; }
    int32_t font_size() const { return font_size_; }
    int32_t line_gap() const { return line_gap_; }
    int32_t line_height() const { return font_size_ + line_gap_; }
    int32_t space_width() const { return space_width_; }
    const std::string& sheet_ref_path() const { return sheet_ref_; }
    const SpriteSheet& sprite_sheet() const { return sheet_; }

    // Returns glyph index in sprite_sheet() and metrics(), or -1 if unavailable.
    int32_t glyph_index(uint32_t codepoint) const;
    const std::vector<GlyphMetrics>& metrics() const { return metrics_; }

private:
    static std::string rsc_ref_to_crs(const std::string& rsc_ref);

    std::string font_name_;
    int32_t font_size_ = 0;
    std::string sheet_path_;
    int32_t tex_w_ = 0;
    int32_t tex_h_ = 0;
    std::string material_path_;
    std::string image_path_;

    std::string charset_ref_;
    std::string sheet_ref_;
    std::string material_ref_;

    std::vector<int32_t> codepoint_map_;
    std::vector<GlyphMetrics> metrics_;
    int32_t line_gap_ = 0;
    int32_t ellipsis_width_ = 0;
    int32_t space_width_ = 0;

    SpriteSheet sheet_;
};

} // namespace bani::asset
