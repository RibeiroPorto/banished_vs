#include "asset/template_loader.h"
#include "io/crs_reader.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_set>

namespace bani::asset {

namespace {
bool read_ext_ref(io::BinaryReader& r, std::string& out) {
    bool has = false;
    if (!r.read_bool(has)) return false;
    if (has) return r.read_string(out);
    out.clear();
    return true;
}
} // namespace

bool TemplateLoader::load_building_template(const io::VirtualFS& vfs,
                                            const std::string& template_name,
                                            BuildingTemplateData& out) {
    out = {};
    const std::string prefix = "Template\\" + template_name;

    // 1. _build.crs (exact resource build costs + workRequired)
    std::vector<uint8_t> raw;
    if (vfs.read_file(prefix + "_build.crs", raw)) {
        io::CrsHeader hdr;
        if (io::parse_crs_header(raw, hdr)) {
            io::BinaryReader r(raw.data() + hdr.body_offset, hdr.body_size);
            int32_t req_cnt = 0;
            if (r.read(req_cnt) && req_cnt >= 0 && req_cnt <= 32) {
                bool ok = true;
                out.requirements.resize(static_cast<size_t>(req_cnt));
                for (int32_t i = 0; i < req_cnt; ++i) {
                    if (!r.read(out.requirements[static_cast<size_t>(i)].count) ||
                        !read_ext_ref(r, out.requirements[static_cast<size_t>(i)].material_ref)) {
                        ok = false;
                        break;
                    }
                }
                if (ok && r.read(out.work_required)) {
                    out.loaded_build = true;
                }
            }
        }
    }

    // 2. _map.crs (exact footprint grid mask, e.g. "#### #### #### ###_ ....")
    if (vfs.read_file(prefix + "_map.crs", raw)) {
        io::CrsHeader hdr;
        if (io::parse_crs_header(raw, hdr)) {
            io::BinaryReader r(raw.data() + hdr.body_offset, hdr.body_size);
            int32_t rows = 0;
            std::string mask;
            if (r.read(rows) && r.read_string(mask) && rows > 0) {
                std::istringstream iss(mask);
                std::string token;
                int solid_rows = 0;
                int max_w = 0;
                while (iss >> token) {
                    max_w = std::max(max_w, static_cast<int>(token.size()));
                    if (token.find('#') != std::string::npos || token.find('_') != std::string::npos) {
                        ++solid_rows;
                    }
                }
                out.footprint_w = max_w;
                out.footprint_h = solid_rows > 0 ? solid_rows : rows;
                out.loaded_map = (out.footprint_w > 0 && out.footprint_h > 0);
            }
        }
    }

    // 3. _residence.crs (optional: maxFamilies, maxOccupants, warmth, fuel)
    if (vfs.read_file(prefix + "_residence.crs", raw)) {
        io::CrsHeader hdr;
        if (io::parse_crs_header(raw, hdr)) {
            io::BinaryReader r(raw.data() + hdr.body_offset, hdr.body_size);
            if (r.read(out.max_families) && r.read(out.max_occupants) &&
                r.read(out.warmth) && r.read(out.fuel_cap)) {
                out.loaded_residence = true;
            }
        }
    }

    return out.loaded_build || out.loaded_map || out.loaded_residence;
}

bool TemplateLoader::load_citizen_template(const io::VirtualFS& vfs, CitizenTemplateData& out) {
    out = {};
    std::vector<uint8_t> raw;
    if (!vfs.read_file("Template\\Citizen_citizen.crs", raw)) return false;

    io::CrsHeader hdr;
    if (!io::parse_crs_header(raw, hdr)) return false;

    io::BinaryReader r(raw.data() + hdr.body_offset, hdr.body_size);
    if (!r.read_bytes(out.base_params, sizeof(out.base_params))) return false;
    out.aging_factor = out.base_params[0];
    out.loaded = true;
    return true;
}

namespace {
std::string extract_mesh_crs_from_model_crs(const io::VirtualFS& vfs, const std::string& template_name) {
    std::vector<uint8_t> raw;
    if (!vfs.read_file("Template\\" + template_name + "_model.crs", raw)) return {};
    // Scan ASCII/UTF-8 substrings in _model.crs for "Models\...\*Mesh.rsc" or "*Mesh"
    std::string text;
    text.reserve(raw.size());
    for (uint8_t b : raw) {
        if (b >= 32 && b < 127) text.push_back(static_cast<char>(b));
        else text.push_back('\n');
    }
    size_t pos = 0;
    while ((pos = text.find("Models\\", pos)) != std::string::npos ||
           (pos = text.find("Models/", 0)) != std::string::npos) {
        size_t end = pos;
        while (end < text.size() && text[end] != '\n' && text[end] != ':' && text[end] != '"') ++end;
        std::string ref = text.substr(pos, end - pos);
        for (char& ch : ref) if (ch == '/') ch = '\\';
        // Strip ".rsc" and append "_resource.crs"
        if (ref.size() > 4 && ref.compare(ref.size() - 4, 4, ".rsc") == 0) {
            ref.resize(ref.size() - 4);
        }
        const std::string cand = ref + "_resource.crs";
        if (vfs.exists(cand)) return cand;
        const std::string cand_mesh = ref + "Mesh_resource.crs";
        if (vfs.exists(cand_mesh)) return cand_mesh;
        pos = end + 1;
        if (pos >= text.size()) break;
    }
    return {};
}
} // namespace

int TemplateLoader::discover_custom_buildings(const io::VirtualFS& vfs,
                                              std::vector<CustomBuildingTemplate>& out,
                                              size_t max_count) {
    out.clear();
    static const std::unordered_set<std::string> VANILLA = {
        "WoodHouse", "StoneHouse", "Hostel", "StorageBarn", "StorageYard", "StorageCart",
        "Market", "CutterYard", "GathererShelter", "HunterLodge", "ForesterLodge",
        "Well", "Chapel", "TownHall", "Blacksmith", "ToolMaker", "FishermansDock",
        "TradingPost", "Tailor", "CropField", "Orchard", "SchoolHouse", "Herbalist",
        "DoctorHouse", "Pasture", "Tavern", "IronMine", "Quarry", "Cemetery",
        "DirtRoad", "StoneRoad", "WoodBridge", "Tunnel", "AnimalShelter", "CemeteryGate",
    };

    const auto files = vfs.list_prefix("Template\\");
    std::unordered_set<std::string> seen;
    for (const auto& f : files) {
        if (out.size() >= max_count) break;
        const std::string suffix = "_build.crs";
        if (f.size() <= 9 + suffix.size()) continue;
        if (f.compare(f.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
        const std::string tname = f.substr(9, f.size() - 9 - suffix.size());
        if (tname.find('\\') != std::string::npos || VANILLA.count(tname) || !seen.insert(tname).second) continue;

        BuildingTemplateData td;
        if (!load_building_template(vfs, tname, td) || !td.loaded_build) continue;

        CustomBuildingTemplate cb;
        cb.template_name = tname;
        cb.display_name = tname;
        cb.mesh_crs_path = extract_mesh_crs_from_model_crs(vfs, tname);
        if (cb.mesh_crs_path.empty()) continue; // Only include buildings with a real 3D mesh in VFS!

        int logs = 0, stone = 0, iron = 0;
        for (const auto& req : td.requirements) {
            if (req.material_ref.find("Wood") != std::string::npos || req.material_ref.find("Log") != std::string::npos) logs += req.count;
            else if (req.material_ref.find("Stone") != std::string::npos) stone += req.count;
            else if (req.material_ref.find("Iron") != std::string::npos) iron += req.count;
        }
        cb.cost_logs = logs;
        cb.cost_stone = stone;
        cb.cost_iron = iron;
        cb.work_required = td.work_required > 0 ? std::max(4.0f, static_cast<float>(td.work_required) * 0.28f) : 10.0f;
        cb.footprint_w = td.loaded_map ? std::clamp(td.footprint_w, 2, 12) : 4;
        cb.footprint_h = td.loaded_map ? std::clamp(td.footprint_h, 2, 12) : 4;
        cb.housing_capacity = td.loaded_residence ? std::max(0, td.max_occupants) : 0;
        cb.max_workers = vfs.exists("Template\\" + tname + "_workplace.crs") ? 2 : 0;
        out.push_back(std::move(cb));
    }
    return static_cast<int>(out.size());
}

} // namespace bani::asset
