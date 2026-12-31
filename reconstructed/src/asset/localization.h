#pragma once

#include "asset/string_table.h"
#include "io/virtual_fs.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace bani::asset {

// Loads all official Dialog\StringTable_*.crs files from VirtualFS (with .pkm mod overrides).
class LocalizationManager {
public:
    // Loads all Dialog\StringTable_*.crs entries present in VFS; returns count of tables loaded.
    int load_all(const io::VirtualFS& vfs);

    // Lookup by table short name (e.g., "mainMenu", "professions", "rawMaterial") and key.
    const std::string* find(const std::string& table_name, const std::string& key) const;
    std::string get(const std::string& table_name, const std::string& key, const std::string& fallback = {}) const;

    // Fallback search across all loaded tables.
    std::string get_any(const std::string& key, const std::string& fallback = {}) const;

    size_t table_count() const { return tables_.size(); }
    size_t total_entries() const { return total_entries_; }

private:
    std::unordered_map<std::string, StringTable> tables_;
    size_t total_entries_ = 0;
};

} // namespace bani::asset
