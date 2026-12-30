#include "io/compressed_stream.h"
#include "system/compression.h"

#include <algorithm>
#include <cstring>

namespace bani::io {

namespace {
template <typename T>
T read_le(const uint8_t* p) {
    T val{};
    std::memcpy(&val, p, sizeof(T));
    return val;
}

template <typename T>
void write_le(uint8_t* p, T val) {
    std::memcpy(p, &val, sizeof(T));
}
} // namespace

bool decompress_stream(const uint8_t* data, size_t size, std::vector<uint8_t>& out) {
    out.clear();
    if (!data || size < 4) {
        return false;
    }

    const uint32_t win_count = read_le<uint32_t>(data);
    const size_t table_bytes = 4 + static_cast<size_t>(win_count) * 8;
    if (win_count == 0 || table_bytes > size) {
        return false;
    }

    size_t expected_total = table_bytes;
    size_t total_uncomp = 0;
    for (uint32_t i = 0; i < win_count; ++i) {
        const uint8_t* entry = data + 4 + static_cast<size_t>(i) * 8;
        const uint32_t off = read_le<uint32_t>(entry + 0);
        const uint16_t csize = read_le<uint16_t>(entry + 4);
        const uint16_t usize = read_le<uint16_t>(entry + 6);
        const size_t stored = (csize != 0) ? csize : usize;
        if (static_cast<size_t>(off) + stored > size) {
            return false;
        }
        expected_total += stored;
        total_uncomp += usize;
    }
    if (expected_total != size) {
        return false;
    }

    out.reserve(total_uncomp);
    std::vector<uint8_t> window_buf;
    for (uint32_t i = 0; i < win_count; ++i) {
        const uint8_t* entry = data + 4 + static_cast<size_t>(i) * 8;
        const uint32_t off = read_le<uint32_t>(entry + 0);
        const uint16_t csize = read_le<uint16_t>(entry + 4);
        const uint16_t usize = read_le<uint16_t>(entry + 6);

        if (csize != 0) {
            const size_t max_win = usize > 0x8000u ? usize : 0x8000u;
            if (!sys::decompress_lzf(data + off, csize, window_buf, max_win)) {
                return false;
            }
            if (window_buf.size() != usize) {
                return false;
            }
            out.insert(out.end(), window_buf.begin(), window_buf.end());
        } else {
            out.insert(out.end(), data + off, data + off + usize);
        }
    }
    return true;
}

bool compress_stream(const uint8_t* data, size_t size, std::vector<uint8_t>& out) {
    out.clear();
    if (!data && size > 0) return false;

    constexpr size_t WIN_SIZE = 0x8000u;
    const uint32_t win_count = size == 0 ? 1u : static_cast<uint32_t>((size + WIN_SIZE - 1) / WIN_SIZE);
    const size_t header_bytes = 4 + static_cast<size_t>(win_count) * 8;

    out.resize(header_bytes, 0);
    write_le<uint32_t>(out.data(), win_count);

    std::vector<uint8_t> cbuf;
    for (uint32_t i = 0; i < win_count; ++i) {
        const size_t src_off = static_cast<size_t>(i) * WIN_SIZE;
        const size_t usize = (size == 0) ? 0 : std::min(WIN_SIZE, size - src_off);
        const uint32_t dst_off = static_cast<uint32_t>(out.size());

        uint16_t csize = 0;
        if (usize > 0 && sys::compress_lzf(data + src_off, usize, cbuf) && cbuf.size() < usize && cbuf.size() < 0xFFFFu) {
            csize = static_cast<uint16_t>(cbuf.size());
            out.insert(out.end(), cbuf.begin(), cbuf.end());
        } else if (usize > 0) {
            csize = 0; // Stored uncompressed (exact IO::CompressedStream rule)
            out.insert(out.end(), data + src_off, data + src_off + usize);
        }

        uint8_t* entry = out.data() + 4 + static_cast<size_t>(i) * 8;
        write_le<uint32_t>(entry + 0, dst_off);
        write_le<uint16_t>(entry + 4, csize);
        write_le<uint16_t>(entry + 6, static_cast<uint16_t>(usize));
    }
    return true;
}

} // namespace bani::io
