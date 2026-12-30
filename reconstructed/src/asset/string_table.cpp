#include "asset/string_table.h"
#include "io/crs_reader.h"

namespace bani::asset {

bool StringTable::load_from_bytes(const std::vector<uint8_t>& crs_data) {
    entries_.clear();
    lookup_.clear();

    io::CrsHeader hdr;
    if (!io::parse_crs_header(crs_data, hdr)) return false;
    if (hdr.concrete_type_hash != TYPE_HASH_STRING_TABLE) return false;

    io::BinaryReader r(crs_data.data() + hdr.body_offset, hdr.body_size);
    int32_t count = 0;
    if (!r.read(count) || count < 0) return false;

    entries_.reserve(static_cast<size_t>(count));
    lookup_.reserve(static_cast<size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        std::string key;
        std::string val;
        if (!r.read_string(key) || !r.read_string(val)) return false;
        lookup_[key] = entries_.size();
        entries_.emplace_back(std::move(key), std::move(val));
    }
    return true;
}

bool StringTable::load(const io::VirtualFS& vfs, const std::string& virtual_path) {
    std::vector<uint8_t> data;
    if (!vfs.read_file(virtual_path, data)) return false;
    return load_from_bytes(data);
}

const std::string* StringTable::find(const std::string& key) const {
    auto it = lookup_.find(key);
    if (it == lookup_.end()) return nullptr;
    return &entries_[it->second].second;
}

} // namespace bani::asset
