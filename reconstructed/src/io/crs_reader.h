#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace bani::io {

constexpr uint32_t CRS_CHUNK_MAGIC = 0xAAAAAAAAu;

class BinaryReader {
public:
    BinaryReader(const uint8_t* data, size_t size) : data_(data), size_(size), pos_(0) {}

    size_t pos() const { return pos_; }
    size_t size() const { return size_; }
    size_t remaining() const { return pos_ <= size_ ? (size_ - pos_) : 0; }
    bool seek(size_t new_pos) {
        if (new_pos > size_) return false;
        pos_ = new_pos;
        return true;
    }

    template <typename T>
    bool read(T& out) {
        if (pos_ + sizeof(T) > size_) return false;
        std::memcpy(&out, data_ + pos_, sizeof(T));
        pos_ += sizeof(T);
        return true;
    }

    bool read_bool(bool& out) {
        uint8_t b = 0;
        if (!read(b)) return false;
        out = (b != 0);
        return true;
    }

    bool read_bytes(void* dst, size_t count) {
        if (pos_ + count > size_) return false;
        if (count > 0 && dst) {
            std::memcpy(dst, data_ + pos_, count);
        }
        pos_ += count;
        return true;
    }

    // Reads Banished System::String (bit 31 = UTF-8; bit 31 clear = UTF-16LE).
    bool read_string(std::string& out);

private:
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
    size_t pos_ = 0;
};

struct CrsHeader {
    uint32_t outer_type_hash = 0;
    uint32_t concrete_type_hash = 0;
    uint32_t file_version = 0;
    uint32_t inner_version = 0;
    std::vector<std::pair<std::string, uint64_t>> source_dependencies;
    size_t body_offset = 0;
    size_t body_size = 0;
};

// Parses the outer and inner 0xAAAAAAAA chunks of a decompressed .crs file.
bool parse_crs_header(const std::vector<uint8_t>& data, CrsHeader& out);

} // namespace bani::io
