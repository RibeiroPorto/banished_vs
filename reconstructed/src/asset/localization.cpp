#include "asset/localization.h"

#include <algorithm>
#include <cctype>

namespace bani::asset {

namespace {
std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

int LocalizationManager::load_all(const io::VirtualFS& vfs) {
    tables_.clear();
    total_entries_ = 0;

    static const char* OFFICIAL_TABLES[] = {
        "achievement", "autoSave", "citizenActions", "climate", "clothing",
        "common", "disaster", "diseases", "events", "gameDialogs",
        "gameKeys", "general", "globalNames", "graphKeys", "graphTypes",
        "graphYears", "inventorySort", "inventoryType", "keyNames",
        "loadingDetails", "mainMenu", "merchant", "modBrowserSort",
        "modUpload", "multiSample", "newGame", "objects", "options",
        "professions", "purchase", "rawMaterial", "seasons",
        "startConditions", "status", "terrainSize", "terrainType",
        "toolBar", "townHall", "trade", "tutorial", "weather", "work",
    };

    // First load all known official tables
    int loaded = 0;
    for (const char* name : OFFICIAL_TABLES) {
        const std::string path = std::string("Dialog\\StringTable_") + name + ".crs";
        StringTable st;
        if (st.load(vfs, path)) {
            total_entries_ += st.size();
            tables_[to_lower(name)] = std::move(st);
            ++loaded;
        }
    }

    // Also discover any additional Dialog\StringTable_*.crs from base or .pkm mods
    for (const auto& path : vfs.list_prefix("Dialog\\StringTable_")) {
        if (path.size() <= 23) continue; // "Dialog\StringTable_" (19) + ".crs" (4)
        const std::string low = to_lower(path);
        if (low.size() < 4 || low.substr(low.size() - 4) != ".crs") continue;
        std::string short_name = low.substr(19, low.size() - 23);
        if (tables_.find(short_name) != tables_.end()) continue;
        StringTable st;
        if (st.load(vfs, path)) {
            total_entries_ += st.size();
            tables_[short_name] = std::move(st);
            ++loaded;
        }
    }
    return loaded;
}

const std::string* LocalizationManager::find(const std::string& table_name, const std::string& key) const {
    auto it = tables_.find(to_lower(table_name));
    if (it == tables_.end()) return nullptr;
    return it->second.find(key);
}

std::string LocalizationManager::get(const std::string& table_name, const std::string& key,
                                     const std::string& fallback) const {
    if (const std::string* v = find(table_name, key)) {
        if (!v->empty()) return *v;
    }
    return fallback.empty() ? key : fallback;
}

std::string LocalizationManager::get_any(const std::string& key, const std::string& fallback) const {
    for (const auto& kv : tables_) {
        if (const std::string* v = kv.second.find(key)) {
            if (!v->empty()) return *v;
        }
    }
    return fallback.empty() ? key : fallback;
}

} // namespace bani::asset
