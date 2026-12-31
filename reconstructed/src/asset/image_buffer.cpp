#include "asset/image_buffer.h"
#include "io/crs_reader.h"

#include <algorithm>

namespace bani::asset {

const char* ImageBuffer::format_name(PixelFormat fmt) {
    switch (fmt) {
        case PixelFormat::RGBA8_UNORM: return "RGBA8_UNORM";
        case PixelFormat::BC1_UNORM:   return "BC1_UNORM (DXT1)";
        case PixelFormat::BC3_UNORM:   return "BC3_UNORM (DXT5)";
        default:                       return "Unknown";
    }
}

bool ImageBuffer::load_from_bytes(const std::vector<uint8_t>& crs_data) {
    width_ = 0;
    height_ = 0;
    raw_format_ = 0;
    usage_ = 0;
    pixel_format_ = PixelFormat::Unknown;
    source_path_.clear();
    mips_.clear();

    io::CrsHeader hdr;
    if (!io::parse_crs_header(crs_data, hdr)) return false;
    if (hdr.concrete_type_hash != TYPE_HASH_IMAGE_BUFFER) return false;

    io::BinaryReader r(crs_data.data() + hdr.body_offset, hdr.body_size);
    if (!r.read(width_) || !r.read(height_) || !r.read(raw_format_) || !r.read(usage_)) {
        return false;
    }
    for (int i = 0; i < 6; ++i) {
        if (!r.read(sampler_params_[i])) return false;
    }
    if (!r.read_string(source_path_)) return false;

    // Render target / depth images (usage 4 or 5) have no serialized mip data
    if (usage_ == 4 || usage_ == 5) {
        return true;
    }

    int32_t mip_count = 0;
    if (!r.read(mip_count) || mip_count < 0 || mip_count > 128) return false;

    mips_.resize(static_cast<size_t>(mip_count));
    for (int32_t i = 0; i < mip_count; ++i) {
        int32_t byte_len = 0;
        if (!r.read(byte_len) || byte_len < 0) return false;
        mips_[static_cast<size_t>(i)].resize(static_cast<size_t>(byte_len));
        if (byte_len > 0 && !r.read_bytes(mips_[static_cast<size_t>(i)].data(), static_cast<size_t>(byte_len))) {
            return false;
        }
    }

    // Cubemap ImageBuffers (e.g. RiverReflectTexture: 6 faces x 9 mips = 54) -> expose face 0 mip chain as 2D reflection texture
    if (raw_format_ == 1 && mip_count >= 6 && (mip_count % 6) == 0) {
        mips_.resize(static_cast<size_t>(mip_count / 6));
    }

    if (!mips_.empty() && width_ > 0 && height_ > 0) {
        const size_t mip0_sz = mips_[0].size();
        const size_t rgba_sz = static_cast<size_t>(width_) * static_cast<size_t>(height_) * 4;
        const size_t bw = static_cast<size_t>(std::max(1, (width_ + 3) / 4));
        const size_t bh = static_cast<size_t>(std::max(1, (height_ + 3) / 4));
        const size_t bc1_sz = bw * bh * 8;
        const size_t bc3_sz = bw * bh * 16;

        if (mip0_sz == rgba_sz) {
            pixel_format_ = PixelFormat::RGBA8_UNORM;
            // Banished stores uncompressed 32-bit UI/icon textures as D3DFMT_A8R8G8B8 (BGRA byte order).
            // Swizzle B <-> R so D3D11 DXGI_FORMAT_R8G8B8A8_UNORM displays exact original colors (red hearts, gold stars).
            for (auto& mip : mips_) {
                for (size_t i = 0; i + 3 < mip.size(); i += 4) {
                    std::swap(mip[i + 0], mip[i + 2]);
                }
            }
        } else if (mip0_sz == bc1_sz) {
            pixel_format_ = PixelFormat::BC1_UNORM;
        } else if (mip0_sz == bc3_sz) {
            pixel_format_ = PixelFormat::BC3_UNORM;
        }
    }

    return true;
}

bool ImageBuffer::load(const io::VirtualFS& vfs, const std::string& virtual_path) {
    std::vector<uint8_t> data;
    if (!vfs.read_file(virtual_path, data)) return false;
    return load_from_bytes(data);
}

} // namespace bani::asset
