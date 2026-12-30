#pragma once

#include "io/package_file.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace bani::io {

// Priority-layered Virtual File System mounting Banished .pkg archives.
class VirtualFS {
public:
    bool mount_package(const std::filesystem::path& pkg_path);
    bool mount_override_package(const std::filesystem::path& pkm_path);
    bool mount_windata_base(const std::filesystem::path& windata_dir);

    bool exists(const std::string& virtual_path) const;

    // Reads raw bytes directly from the highest-priority package containing the file.
    bool read_raw(const std::string& virtual_path, std::vector<uint8_t>& out) const;

    // Reads a file and decompresses it if wrapped in IO::CompressedStream (e.g. .crs files).
    bool read_file(const std::string& virtual_path, std::vector<uint8_t>& out) const;

    size_t package_count() const { return packages_.size(); }
    size_t total_entry_count() const;
    std::vector<std::string> list_prefix(const std::string& prefix) const;

private:
    std::vector<std::unique_ptr<PackageFile>> packages_;
};

} // namespace bani::io
