#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace bani::io {

struct PackageEntry {
    std::string path;
    uint32_t offset = 0;
    uint32_t size = 0;
};

struct PackageMetadata {
    std::string name;
    std::string author;
    std::string description;
    uint32_t version = 0;
    uint32_t game_version = 0;
    uint32_t user_version = 0;
    uint32_t priority = 0;
    uint32_t platform = 0;
    uint32_t crc = 0;
    bool can_override = false;
    uint32_t icon_width = 0;
    uint32_t icon_height = 0;
    std::vector<uint8_t> icon_rgba;
};

// Reads Banished .pkg / .pkm archives (matching IO::PackageFile::ReadPackfile).
class PackageFile {
public:
    bool open(const std::filesystem::path& file_path);

    const std::filesystem::path& file_path() const { return file_path_; }
    const PackageMetadata& metadata() const { return meta_; }
    const std::vector<PackageEntry>& entries() const { return entries_; }

    const PackageEntry* find_entry(const std::string& virtual_path) const;
    bool read_raw(const PackageEntry& entry, std::vector<uint8_t>& out) const;
    bool read_raw(const std::string& virtual_path, std::vector<uint8_t>& out) const;

    static std::string normalize_path(const std::string& p);

private:
    std::filesystem::path file_path_;
    PackageMetadata meta_;
    std::vector<PackageEntry> entries_;
    std::unordered_map<std::string, size_t> lookup_;
};

} // namespace bani::io
