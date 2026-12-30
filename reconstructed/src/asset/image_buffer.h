#pragma once

#include "io/virtual_fs.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bani::asset {

constexpr uint32_t TYPE_HASH_IMAGE_BUFFER = 0x84E6F2DDu;

enum class PixelFormat {
    Unknown,
    RGBA8_UNORM,
    BC1_UNORM, // DXT1 (4 bits/pixel, 8 bytes per 4x4 block)
    BC3_UNORM, // DXT5 (8 bits/pixel, 16 bytes per 4x4 block)
};

class ImageBuffer {
public:
    bool load_from_bytes(const std::vector<uint8_t>& crs_data);
    bool load(const io::VirtualFS& vfs, const std::string& virtual_path);

    int32_t width() const { return width_; }
    int32_t height() const { return height_; }
    uint32_t raw_format() const { return raw_format_; }
    uint32_t usage() const { return usage_; }
    PixelFormat pixel_format() const { return pixel_format_; }
    const std::string& source_path() const { return source_path_; }
    const std::vector<std::vector<uint8_t>>& mips() const { return mips_; }

    static const char* format_name(PixelFormat fmt);

private:
    int32_t width_ = 0;
    int32_t height_ = 0;
    uint32_t raw_format_ = 0;
    uint32_t usage_ = 0;
    uint32_t sampler_params_[6]{};
    PixelFormat pixel_format_ = PixelFormat::Unknown;
    std::string source_path_;
    std::vector<std::vector<uint8_t>> mips_;
};

} // namespace bani::asset
