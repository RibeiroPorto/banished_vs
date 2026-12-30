#include "io/virtual_fs.h"
#include "io/compressed_stream.h"

#include <algorithm>
#include <unordered_set>

namespace bani::io {

bool VirtualFS::mount_package(const std::filesystem::path& pkg_path) {
    auto pkg = std::make_unique<PackageFile>();
    if (!pkg->open(pkg_path)) {
        return false;
    }
    packages_.push_back(std::move(pkg));
    // Lower priority number overrides higher priority (patch/data1 override data0)
    std::sort(packages_.begin(), packages_.end(),
              [](const auto& a, const auto& b) {
                  return a->metadata().priority < b->metadata().priority;
              });
    return true;
}

bool VirtualFS::mount_override_package(const std::filesystem::path& pkm_path) {
    auto pkg = std::make_unique<PackageFile>();
    if (!pkg->open(pkm_path)) {
        return false;
    }
    // Insert at the front so enabled .pkm mods always override base .pkg assets
    packages_.insert(packages_.begin(), std::move(pkg));
    return true;
}

bool VirtualFS::mount_windata_base(const std::filesystem::path& windata_dir) {
    bool any = false;
    for (const char* name : {"data0.pkg", "data1.pkg", "patch0.pkg", "patch1.pkg"}) {
        auto p = windata_dir / name;
        if (std::filesystem::exists(p)) {
            if (mount_package(p)) {
                any = true;
            }
        }
    }
    return any;
}

bool VirtualFS::exists(const std::string& virtual_path) const {
    for (const auto& pkg : packages_) {
        if (pkg->find_entry(virtual_path)) return true;
    }
    return false;
}

bool VirtualFS::read_raw(const std::string& virtual_path, std::vector<uint8_t>& out) const {
    for (const auto& pkg : packages_) {
        if (const auto* e = pkg->find_entry(virtual_path)) {
            return pkg->read_raw(*e, out);
        }
    }
    return false;
}

bool VirtualFS::read_file(const std::string& virtual_path, std::vector<uint8_t>& out) const {
    std::vector<uint8_t> raw;
    if (!read_raw(virtual_path, raw)) return false;

    std::vector<uint8_t> decompressed;
    if (decompress_stream(raw.data(), raw.size(), decompressed)) {
        out = std::move(decompressed);
        return true;
    }
    out = std::move(raw);
    return true;
}

size_t VirtualFS::total_entry_count() const {
    size_t total = 0;
    for (const auto& pkg : packages_) {
        total += pkg->entries().size();
    }
    return total;
}

std::vector<std::string> VirtualFS::list_prefix(const std::string& prefix) const {
    const std::string norm_prefix = PackageFile::normalize_path(prefix);
    std::unordered_set<std::string> seen;
    std::vector<std::string> result;
    for (const auto& pkg : packages_) {
        for (const auto& e : pkg->entries()) {
            const std::string norm = PackageFile::normalize_path(e.path);
            if (norm.rfind(norm_prefix, 0) == 0 && seen.insert(norm).second) {
                result.push_back(e.path);
            }
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

} // namespace bani::io
