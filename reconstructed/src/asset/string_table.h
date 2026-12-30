#pragma once

#include "io/virtual_fs.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bani::asset {

constexpr uint32_t TYPE_HASH_STRING_TABLE = 0xC03519E4u;

class StringTable {
public:
    bool load_from_bytes(const std::vector<uint8_t>& crs_data);
    bool load(const io::VirtualFS& vfs, const std::string& virtual_path);

    const std::string* find(const std::string& key) const;
    size_t size() const { return entries_.size(); }
    const std::vector<std::pair<std::string, std::string>>& entries() const { return entries_; }

private:
    std::vector<std::pair<std::string, std::string>> entries_;
    std::unordered_map<std::string, size_t> lookup_;
};

} // namespace bani::asset
