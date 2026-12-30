#include "system/compression.h"

#include <array>

namespace bani::sys {

bool decompress_lzf(const uint8_t* src, size_t src_len, std::vector<uint8_t>& out, size_t max_out) {
    out.clear();
    if (!src || src_len == 0) {
        return true;
    }
    out.reserve(max_out < 0x8000 ? max_out : 0x8000);

    size_t ip = 0;
    while (ip < src_len) {
        const uint32_t ctrl = src[ip++];
        if (ctrl < 0x20u) {
            const size_t count = static_cast<size_t>(ctrl) + 1;
            if (ip + count > src_len || out.size() + count > max_out) {
                return false;
            }
            out.insert(out.end(), src + ip, src + ip + count);
            ip += count;
        } else {
            size_t len = ctrl >> 5;
            size_t dist = ((static_cast<size_t>(ctrl & 0x1Fu)) << 8) + 1;
            if (len == 7) {
                if (ip >= src_len) return false;
                len += src[ip++];
            }
            if (ip >= src_len) return false;
            dist += src[ip++];

            const size_t match_len = len + 2;
            if (dist > out.size() || out.size() + match_len > max_out) {
                return false;
            }
            size_t ref = out.size() - dist;
            for (size_t k = 0; k < match_len; ++k) {
                out.push_back(out[ref++]);
            }
        }
    }
    return true;
}

bool compress_lzf(const uint8_t* src, size_t src_len, std::vector<uint8_t>& out) {
    out.clear();
    if (!src || src_len == 0) return false;

    constexpr size_t HLOG = 14;
    constexpr size_t HSIZE = 1u << HLOG;
    constexpr size_t MAX_OFF = 1u << 13;
    constexpr size_t MAX_REF = (1u << 8) + (1u << 3);

    std::vector<size_t> htab(HSIZE, 0);
    out.reserve(src_len);

    size_t ip = 0;
    size_t lit = 0;
    size_t lit_ctrl_pos = 0;

    auto flush_lit = [&]() {
        if (lit > 0) {
            out[lit_ctrl_pos] = static_cast<uint8_t>(lit - 1);
            lit = 0;
        }
    };

    auto push_lit = [&](uint8_t b) {
        if (lit == 0) {
            lit_ctrl_pos = out.size();
            out.push_back(0);
        }
        out.push_back(b);
        ++lit;
        if (lit == 32) {
            flush_lit();
        }
    };

    while (ip < src_len) {
        if (ip + 3 <= src_len) {
            const uint32_t v = (static_cast<uint32_t>(src[ip]) << 16) |
                               (static_cast<uint32_t>(src[ip + 1]) << 8) |
                               static_cast<uint32_t>(src[ip + 2]);
            const size_t h = ((v ^ (v >> 5)) * 2654435761u) >> (32 - HLOG);
            const size_t ref = htab[h];
            htab[h] = ip;

            if (ip > ref && (ip - ref) <= MAX_OFF &&
                src[ref] == src[ip] && src[ref + 1] == src[ip + 1] && src[ref + 2] == src[ip + 2]) {
                size_t len = 3;
                const size_t max_len = (src_len - ip < MAX_REF) ? (src_len - ip) : MAX_REF;
                while (len < max_len && src[ref + len] == src[ip + len]) {
                    ++len;
                }
                flush_lit();

                const size_t off = ip - ref - 1;
                const size_t enc_len = len - 2;
                if (enc_len < 7) {
                    out.push_back(static_cast<uint8_t>((enc_len << 5) | (off >> 8)));
                } else {
                    out.push_back(static_cast<uint8_t>((7u << 5) | (off >> 8)));
                    out.push_back(static_cast<uint8_t>(enc_len - 7));
                }
                out.push_back(static_cast<uint8_t>(off & 0xFFu));

                ip += len;
                if (out.size() >= src_len) return false;
                continue;
            }
        }
        push_lit(src[ip++]);
        if (out.size() >= src_len) return false;
    }

    flush_lit();
    return out.size() < src_len;
}

uint32_t crc32(const uint8_t* data, size_t len, uint32_t seed) {
    static const auto table = []() {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            t[i] = c;
        }
        return t;
    }();

    uint32_t crc = ~seed;
    for (size_t i = 0; i < len; ++i) {
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return ~crc;
}

} // namespace bani::sys
