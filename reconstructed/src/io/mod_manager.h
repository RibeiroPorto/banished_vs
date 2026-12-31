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
    uint32_t icon_width = 0;
    uint32_t icon_height = 0;
    std::vector<uint8_t> icon_rgba;
    bool enabled = false;
    bool has_conflict = false;
    std::string conflict_summary;
};

// Mirrors IO::Modification: discovers .pkm mods in WinData, tracks enable/priority order,
// detects file-level conflicts between enabled mods, persists mods.cfg, and mounts overrides into VirtualFS.
class ModManager {
public:
    size_t scan_directory(const std::filesystem::path& windata_dir);

    const std::vector<ModEntry>& mods() const { return mods_; }
    bool set_enabled(const std::string& filename_or_name, bool enabled);
    bool move_up(size_t index);
    bool move_down(size_t index);
    bool move_to_top(size_t index);
    std::vector<ModEntry> enabled_mods() const;

    // Detects overlapping .crs/.rsc paths across currently enabled mods (marks ModEntry::has_conflict).
    size_t detect_conflicts();

    // Persists enabled mod order to/from a simple text config (mods.cfg).
    bool save_config(const std::filesystem::path& cfg_path) const;
    bool load_config(const std::filesystem::path& cfg_path);

    // Mounts all enabled .pkm mods into `vfs` respecting priority order (top mod = highest priority).
    size_t mount_enabled(VirtualFS& vfs) const;

private:
    std::vector<ModEntry> mods_;
};

} // namespace bani::io
