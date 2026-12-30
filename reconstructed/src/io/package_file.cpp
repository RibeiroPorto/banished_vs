#include "io/package_file.h"
#include "io/compressed_stream.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>

namespace bani::io {

namespace {
template <typename T>
bool read_pod(const std::vector<uint8_t>& buf, size_t& pos, T& out) {
    if (pos + sizeof(T) > buf.size()) return false;
    std::memcpy(&out, buf.data() + pos, sizeof(T));
    pos += sizeof(T);
    return true;
}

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

// Reads a package directory string: prefix is byte length; UTF-16LE for v1/v2, UTF-8 for v3+.
bool read_dir_string(const std::vector<uint8_t>& buf, size_t& pos, bool utf16, std::string& out) {
    uint32_t byte_len = 0;
    if (!read_pod(buf, pos, byte_len)) return false;
    if (pos + byte_len > buf.size()) return false;

    out.clear();
    if (utf16) {
        const size_t chars = byte_len / 2;
        out.reserve(chars);
        for (size_t i = 0; i < chars; ++i) {
            uint16_t wc = 0;
            std::memcpy(&wc, buf.data() + pos + i * 2, sizeof(uint16_t));
            if (wc == 0) continue;
            append_utf8(out, wc);
        }
    } else {
        out.assign(reinterpret_cast<const char*>(buf.data() + pos), byte_len);
        while (!out.empty() && out.back() == '\0') {
            out.pop_back();
        }
    }
    pos += byte_len;
    return true;
}
} // namespace

std::string PackageFile::normalize_path(const std::string& p) {
    std::string out;
    out.reserve(p.size());
    for (char c : p) {
        if (c == '/') c = '\\';
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

bool PackageFile::open(const std::filesystem::path& file_path) {
    file_path_ = file_path;
    entries_.clear();
    lookup_.clear();
    meta_ = {};

    std::ifstream f(file_path, std::ios::binary);
    if (!f) return false;

    uint32_t header_word = 0;
    f.read(reinterpret_cast<char*>(&header_word), sizeof(header_word));
    if (!f) return false;

    const uint32_t dir_offset = header_word & 0x7FFFFFFFu;
    f.seekg(static_cast<std::streamoff>(dir_offset), std::ios::beg);
    if (!f) return false;

    uint32_t dir_comp_size = 0;
    f.read(reinterpret_cast<char*>(&dir_comp_size), sizeof(dir_comp_size));
    if (!f || dir_comp_size == 0) return false;

    std::vector<uint8_t> dir_comp(dir_comp_size);
    f.read(reinterpret_cast<char*>(dir_comp.data()), static_cast<std::streamsize>(dir_comp_size));
    if (!f) return false;

    std::vector<uint8_t> raw;
    if (!decompress_stream(dir_comp.data(), dir_comp.size(), raw)) {
        return false;
    }

    size_t pos = 0;
    uint32_t file_count = 0;
    uint8_t can_override = 0;
    if (!read_pod(raw, pos, file_count) ||
        !read_pod(raw, pos, meta_.version) ||
        !read_pod(raw, pos, meta_.game_version) ||
        !read_pod(raw, pos, meta_.user_version) ||
        !read_pod(raw, pos, meta_.priority) ||
        !read_pod(raw, pos, meta_.platform) ||
        !read_pod(raw, pos, can_override) ||
        !read_pod(raw, pos, meta_.crc) ||
        !read_pod(raw, pos, meta_.icon_width) ||
        !read_pod(raw, pos, meta_.icon_height)) {
        return false;
    }
    meta_.can_override = (can_override != 0);

    const size_t icon_bytes = static_cast<size_t>(meta_.icon_width) * static_cast<size_t>(meta_.icon_height) * 4;
    if (pos + icon_bytes > raw.size()) return false;
    meta_.icon_rgba.assign(raw.begin() + static_cast<std::ptrdiff_t>(pos),
                           raw.begin() + static_cast<std::ptrdiff_t>(pos + icon_bytes));
    pos += icon_bytes;

    // v2+ includes preview image blob; some 1.0.7 mods store 0xE1E1E1E1 sentinel when absent.
    if (meta_.version >= 2) {
        uint32_t preview_size = 0;
        if (!read_pod(raw, pos, preview_size)) return false;
        if (preview_size != 0xE1E1E1E1u) {
            if (pos + preview_size > raw.size()) return false;
            pos += preview_size;
        }
    }

    const bool utf16 = (meta_.version <= 2);
    if (!read_dir_string(raw, pos, utf16, meta_.name) ||
        !read_dir_string(raw, pos, utf16, meta_.author) ||
        !read_dir_string(raw, pos, utf16, meta_.description)) {
        return false;
    }

    entries_.reserve(file_count);
    lookup_.reserve(file_count);
    for (uint32_t i = 0; i < file_count; ++i) {
        PackageEntry e;
        if (!read_dir_string(raw, pos, utf16, e.path) ||
            !read_pod(raw, pos, e.offset) ||
            !read_pod(raw, pos, e.size)) {
            return false;
        }
        lookup_[normalize_path(e.path)] = entries_.size();
        entries_.push_back(std::move(e));
    }

    return pos == raw.size();
}

const PackageEntry* PackageFile::find_entry(const std::string& virtual_path) const {
    auto it = lookup_.find(normalize_path(virtual_path));
    if (it == lookup_.end()) return nullptr;
    return &entries_[it->second];
}

bool PackageFile::read_raw(const PackageEntry& entry, std::vector<uint8_t>& out) const {
    std::ifstream f(file_path_, std::ios::binary);
    if (!f) return false;
    f.seekg(static_cast<std::streamoff>(entry.offset), std::ios::beg);
    if (!f) return false;
    out.resize(entry.size);
    if (entry.size > 0) {
        f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(entry.size));
        if (!f) return false;
    }
    return true;
}

bool PackageFile::read_raw(const std::string& virtual_path, std::vector<uint8_t>& out) const {
    const PackageEntry* e = find_entry(virtual_path);
    if (!e) return false;
    return read_raw(*e, out);
}

} // namespace bani::io
