#include "io/mod_manager.h"

#include <algorithm>
#include <cctype>

namespace bani::io {

namespace {
std::string to_lower(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}
} // namespace

size_t ModManager::scan_directory(const std::filesystem::path& windata_dir) {
    mods_.clear();
    if (!std::filesystem::exists(windata_dir)) return 0;

    std::vector<std::filesystem::path> pkms;
    for (const auto& entry : std::filesystem::directory_iterator(windata_dir)) {
        if (!entry.is_regular_file()) continue;
        if (to_lower(entry.path().extension().string()) == ".pkm") {
            pkms.push_back(entry.path());
        }
    }
    std::sort(pkms.begin(), pkms.end());

    for (const auto& p : pkms) {
        PackageFile pf;
        if (!pf.open(p)) continue;
        ModEntry me;
        me.file_path = p;
        me.filename = p.filename().string();
        me.name = pf.metadata().name;
        me.author = pf.metadata().author;
        me.description = pf.metadata().description;
        me.version = pf.metadata().version;
        me.game_version = pf.metadata().game_version;
        me.user_version = pf.metadata().user_version;
        me.crc = pf.metadata().crc;
        me.file_count = pf.entries().size();
        me.enabled = false;
        mods_.push_back(std::move(me));
    }
    return mods_.size();
}

bool ModManager::set_enabled(const std::string& filename_or_name, bool enabled) {
    const std::string key = to_lower(filename_or_name);
    for (auto& m : mods_) {
        if (to_lower(m.filename) == key || to_lower(m.name) == key) {
            m.enabled = enabled;
            return true;
        }
    }
    return false;
}

std::vector<ModEntry> ModManager::enabled_mods() const {
    std::vector<ModEntry> out;
    for (const auto& m : mods_) {
        if (m.enabled) out.push_back(m);
    }
    return out;
}

size_t ModManager::mount_enabled(VirtualFS& vfs) const {
    size_t mounted = 0;
    // Mount mods as highest-priority overrides (prepended ahead of base data0/data1/patch0/patch1)
    for (const auto& m : mods_) {
        if (!m.enabled) continue;
        if (vfs.mount_override_package(m.file_path)) {
            ++mounted;
        }
    }
    return mounted;
}

} // namespace bani::io
