#include "asset/template_loader.h"
#include "io/crs_reader.h"

#include <algorithm>
#include <sstream>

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

} // namespace bani::asset
