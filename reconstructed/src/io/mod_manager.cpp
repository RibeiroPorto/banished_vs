#include "io/mod_manager.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <unordered_map>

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
        me.icon_width = pf.metadata().icon_width;
        me.icon_height = pf.metadata().icon_height;
        me.icon_rgba = pf.metadata().icon_rgba;
        // Banished package icons are stored BGRA; swizzle to RGBA for D3D11 display
        for (size_t i = 0; i + 3 < me.icon_rgba.size(); i += 4) {
            std::swap(me.icon_rgba[i + 0], me.icon_rgba[i + 2]);
        }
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

bool ModManager::move_up(size_t index) {
    if (index == 0 || index >= mods_.size()) return false;
    std::swap(mods_[index], mods_[index - 1]);
    return true;
}

bool ModManager::move_down(size_t index) {
    if (index + 1 >= mods_.size()) return false;
    std::swap(mods_[index], mods_[index + 1]);
    return true;
}

bool ModManager::move_to_top(size_t index) {
    if (index == 0 || index >= mods_.size()) return false;
    ModEntry tmp = std::move(mods_[index]);
    mods_.erase(mods_.begin() + static_cast<std::ptrdiff_t>(index));
    mods_.insert(mods_.begin(), std::move(tmp));
    return true;
}

std::vector<ModEntry> ModManager::enabled_mods() const {
    std::vector<ModEntry> out;
    for (const auto& m : mods_) {
        if (m.enabled) out.push_back(m);
    }
    return out;
}

size_t ModManager::detect_conflicts() {
    for (auto& m : mods_) {
        m.has_conflict = false;
        m.conflict_summary.clear();
    }
    std::unordered_map<std::string, size_t> owner;
    size_t total_conflicts = 0;

    for (size_t i = 0; i < mods_.size(); ++i) {
        if (!mods_[i].enabled) continue;
        PackageFile pf;
        if (!pf.open(mods_[i].file_path)) continue;
        for (const auto& e : pf.entries()) {
            const std::string np = PackageFile::normalize_path(e.path);
            auto it = owner.find(np);
            if (it == owner.end()) {
                owner[np] = i;
            } else if (it->second != i) {
                ++total_conflicts;
                const size_t prev = it->second;
                mods_[prev].has_conflict = true;
                mods_[i].has_conflict = true;
                if (mods_[i].conflict_summary.empty()) {
                    mods_[i].conflict_summary = "Conflicts with " + mods_[prev].filename + " (" + e.path + ")";
                }
                if (mods_[prev].conflict_summary.empty()) {
                    mods_[prev].conflict_summary = "Conflicts with " + mods_[i].filename + " (" + e.path + ")";
                }
            }
        }
    }
    return total_conflicts;
}

bool ModManager::save_config(const std::filesystem::path& cfg_path) const {
    std::ofstream f(cfg_path, std::ios::trunc);
    if (!f) return false;
    for (const auto& m : mods_) {
        f << (m.enabled ? "1 " : "0 ") << m.filename << "\n";
    }
    return true;
}

bool ModManager::load_config(const std::filesystem::path& cfg_path) {
    std::ifstream f(cfg_path);
    if (!f) return false;
    std::vector<ModEntry> ordered;
    std::vector<bool> used(mods_.size(), false);
    std::string line;
    while (std::getline(f, line)) {
        if (line.size() < 3) continue;
        const bool en = (line[0] == '1');
        std::string fname = line.substr(2);
        while (!fname.empty() && (fname.back() == '\r' || fname.back() == '\n')) fname.pop_back();
        const std::string key = to_lower(fname);
        for (size_t i = 0; i < mods_.size(); ++i) {
            if (!used[i] && to_lower(mods_[i].filename) == key) {
                used[i] = true;
                mods_[i].enabled = en;
                ordered.push_back(std::move(mods_[i]));
                break;
            }
        }
    }
    for (size_t i = 0; i < mods_.size(); ++i) {
        if (!used[i]) ordered.push_back(std::move(mods_[i]));
    }
    mods_ = std::move(ordered);
    return true;
}

size_t ModManager::mount_enabled(VirtualFS& vfs) const {
    size_t mounted = 0;
    // Mount in reverse order so index 0 (top of mod list) ends up with highest override priority!
    for (size_t i = mods_.size(); i > 0; --i) {
        const auto& m = mods_[i - 1];
        if (!m.enabled) continue;
        if (vfs.mount_override_package(m.file_path)) {
            ++mounted;
        }
    }
    return mounted;
}

} // namespace bani::io
