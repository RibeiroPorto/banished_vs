#pragma once

#include "io/package_file.h"
#include "io/virtual_fs.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bani::io {

struct ModEntry {
    std::filesystem::path file_path;
    std::string filename;
    std::string name;
    std::string author;
    std::string description;
    uint32_t version = 0;
    uint32_t game_version = 0;
    uint32_t user_version = 0;
    uint32_t crc = 0;
    size_t file_count = 0;
    bool enabled = false;
};

// Mirrors IO::Modification: discovers .pkm mods in WinData, tracks enable/priority order, and mounts overrides into VirtualFS.
class ModManager {
public:
    size_t scan_directory(const std::filesystem::path& windata_dir);

    const std::vector<ModEntry>& mods() const { return mods_; }
    bool set_enabled(const std::string& filename_or_name, bool enabled);
    std::vector<ModEntry> enabled_mods() const;

    // Mounts all enabled .pkm mods into `vfs` with higher override priority than base data0/data1 packages.
    size_t mount_enabled(VirtualFS& vfs) const;

private:
    std::vector<ModEntry> mods_;
};

} // namespace bani::io
