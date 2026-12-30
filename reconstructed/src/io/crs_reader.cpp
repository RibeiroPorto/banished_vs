#include "io/crs_reader.h"

namespace bani::io {

namespace {
void append_utf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}
} // namespace

bool BinaryReader::read_string(std::string& out) {
    uint32_t header = 0;
    if (!read(header)) return false;

    const bool is_utf8 = (header & 0x80000000u) != 0;
    const size_t len = static_cast<size_t>(header & 0x7FFFFFFFu);
    out.clear();

    if (len == 0) return true;

    if (is_utf8) {
        if (pos_ + len > size_) return false;
        out.assign(reinterpret_cast<const char*>(data_ + pos_), len);
        pos_ += len;
        while (!out.empty() && out.back() == '\0') {
            out.pop_back();
        }
        return true;
    } else {
        const size_t byte_len = len * 2;
        if (pos_ + byte_len > size_) return false;
        out.reserve(len);
        for (size_t i = 0; i < len; ++i) {
            uint16_t wc = 0;
            std::memcpy(&wc, data_ + pos_ + i * 2, sizeof(uint16_t));
            if (wc == 0) continue;
            append_utf8(out, wc);
        }
        pos_ += byte_len;
        return true;
    }
}

bool parse_crs_header(const std::vector<uint8_t>& data, CrsHeader& out) {
    out = {};
    BinaryReader r(data.data(), data.size());

    uint32_t magic = 0;
    uint32_t outer_size = 0;
    uint32_t chunk_ver = 0;
    uint32_t dep_count = 0;
    if (!r.read(magic) || magic != CRS_CHUNK_MAGIC) return false;
    if (!r.read(outer_size) || !r.read(chunk_ver)) return false;
    if (!r.read(out.outer_type_hash) ||
        !r.read(out.concrete_type_hash) ||
        !r.read(out.file_version) ||
        !r.read(dep_count)) {
        return false;
    }

    out.source_dependencies.reserve(dep_count);
    for (uint32_t i = 0; i < dep_count; ++i) {
        std::string dep_path;
        uint64_t filetime = 0;
        if (!r.read_string(dep_path) || !r.read(filetime)) return false;
        out.source_dependencies.emplace_back(std::move(dep_path), filetime);
    }

    uint32_t inner_magic = 0;
    uint32_t inner_size = 0;
    if (!r.read(inner_magic) || inner_magic != CRS_CHUNK_MAGIC) return false;
    if (!r.read(inner_size) || !r.read(out.inner_version)) return false;

    out.body_offset = r.pos();
    // Clamp to available bytes (outer chunk may include 4-byte closing marker)
    out.body_size = (out.body_offset + inner_size <= data.size())
                        ? inner_size
                        : (data.size() - out.body_offset);
    return true;
}

} // namespace bani::io
