#include "io/banished_save.h"
#include "io/compressed_stream.h"
#include "io/crs_reader.h"
#include "system/compression.h"

#include <cstring>
#include <fstream>
#include <unordered_map>

namespace bani::io {

namespace {
struct BlockDesc {
    uint32_t id = 0;
    uint32_t offset = 0;
    uint32_t size = 0;
};

void write_u32(std::vector<uint8_t>& buf, uint32_t v) {
    const size_t pos = buf.size();
    buf.resize(pos + 4);
    std::memcpy(buf.data() + pos, &v, 4);
}

void write_i32(std::vector<uint8_t>& buf, int32_t v) {
    write_u32(buf, static_cast<uint32_t>(v));
}

void write_crs_string(std::vector<uint8_t>& buf, const std::string& s) {
    const uint32_t len = static_cast<uint32_t>(s.size() + 1);
    write_u32(buf, len | 0x80000000u);
    buf.insert(buf.end(), s.begin(), s.end());
    buf.push_back('\0');
}

bool parse_metadata_block(const std::vector<uint8_t>& dec0, BanishedSaveMeta& out) {
    BinaryReader r(dec0.data(), dec0.size());
    uint32_t magic = 0, chunk_sz = 0, chunk_ver = 0;
    if (!r.read(magic) || magic != CRS_CHUNK_MAGIC ||
        !r.read(chunk_sz) || !r.read(chunk_ver)) {
        return false;
    }

    if (!r.read_string(out.town_name) ||
        !r.read(out.thumb_width) ||
        !r.read(out.thumb_height) ||
        out.thumb_width < 0 || out.thumb_height < 0 ||
        out.thumb_width > 2048 || out.thumb_height > 2048) {
        return false;
    }

    const size_t thumb_bytes = static_cast<size_t>(out.thumb_width) * static_cast<size_t>(out.thumb_height) * 4;
    out.thumb_rgba.resize(thumb_bytes);
    if (thumb_bytes > 0 && !r.read_bytes(out.thumb_rgba.data(), thumb_bytes)) {
        return false;
    }

    if (!r.read(out.game_version)) return false;

    int32_t mod_count = 0;
    if (!r.read(mod_count) || mod_count < 0 || mod_count > 1024) return false;
    out.mods.resize(static_cast<size_t>(mod_count));
    for (int32_t i = 0; i < mod_count; ++i) {
        auto& m = out.mods[static_cast<size_t>(i)];
        if (!r.read_string(m.mod_name) ||
            !r.read_string(m.pkm_path) ||
            !r.read(m.crc) ||
            !r.read(m.version) ||
            !r.read(m.user_version)) {
            return false;
        }
    }
    return true;
}

bool read_save_internal(const std::filesystem::path& sav_path, BanishedSaveFile& out_file, bool load_state) {
    out_file = {};
    std::ifstream f(sav_path, std::ios::binary);
    if (!f) return false;

    uint16_t ver = 0, block_count = 0;
    uint32_t magic = 0, crc = 0;
    f.read(reinterpret_cast<char*>(&ver), 2);
    f.read(reinterpret_cast<char*>(&block_count), 2);
    f.read(reinterpret_cast<char*>(&magic), 4);
    f.read(reinterpret_cast<char*>(&crc), 4);
    if (!f || magic != BANISHED_SAVE_MAGIC || block_count == 0 || block_count > 32) {
        return false;
    }

    out_file.meta.file_version = ver;
    out_file.meta.file_crc = crc;

    std::vector<BlockDesc> blocks(block_count);
    for (uint16_t i = 0; i < block_count; ++i) {
        f.read(reinterpret_cast<char*>(&blocks[i]), sizeof(BlockDesc));
    }
    if (!f) return false;

    // Block 0: MetaData
    f.seekg(static_cast<std::streamoff>(blocks[0].offset), std::ios::beg);
    std::vector<uint8_t> comp0(blocks[0].size);
    f.read(reinterpret_cast<char*>(comp0.data()), static_cast<std::streamsize>(blocks[0].size));
    if (!f) return false;

    std::vector<uint8_t> dec0;
    if (!decompress_stream(comp0.data(), comp0.size(), dec0)) return false;
    if (!parse_metadata_block(dec0, out_file.meta)) return false;

    if (load_state && block_count >= 2) {
        f.seekg(static_cast<std::streamoff>(blocks[1].offset), std::ios::beg);
        std::vector<uint8_t> comp1(blocks[1].size);
        f.read(reinterpret_cast<char*>(comp1.data()), static_cast<std::streamsize>(blocks[1].size));
        if (!f) return false;
        if (!decompress_stream(comp1.data(), comp1.size(), out_file.state_block)) {
            return false;
        }
    }
    return true;
}
} // namespace

bool BanishedSaveCodec::read_metadata(const std::filesystem::path& sav_path, BanishedSaveMeta& out_meta) {
    BanishedSaveFile tmp;
    if (!read_save_internal(sav_path, tmp, false)) return false;
    out_meta = std::move(tmp.meta);
    return true;
}

bool BanishedSaveCodec::read_full(const std::filesystem::path& sav_path, BanishedSaveFile& out_file) {
    return read_save_internal(sav_path, out_file, true);
}

bool BanishedSaveCodec::write_full(const std::filesystem::path& sav_path, const BanishedSaveFile& file) {
    // 1. Serialize Block 0 (MetaData inside 0xAAAAAAAA chunk v3)
    std::vector<uint8_t> payload0;
    write_crs_string(payload0, file.meta.town_name.empty() ? "BanishedTown" : file.meta.town_name);

    const int32_t tw = file.meta.thumb_width > 0 ? file.meta.thumb_width : 172;
    const int32_t th = file.meta.thumb_height > 0 ? file.meta.thumb_height : 128;
    const size_t thumb_bytes = static_cast<size_t>(tw) * static_cast<size_t>(th) * 4;
    write_i32(payload0, tw);
    write_i32(payload0, th);
    if (file.meta.thumb_rgba.size() == thumb_bytes) {
        payload0.insert(payload0.end(), file.meta.thumb_rgba.begin(), file.meta.thumb_rgba.end());
    } else {
        // Generate subtle default thumbnail RGBA (dark slate gradient)
        payload0.reserve(payload0.size() + thumb_bytes);
        for (int32_t y = 0; y < th; ++y) {
            for (int32_t x = 0; x < tw; ++x) {
                payload0.push_back(static_cast<uint8_t>(48 + (x * 40) / tw));
                payload0.push_back(static_cast<uint8_t>(72 + (y * 35) / th));
                payload0.push_back(58);
                payload0.push_back(255);
            }
        }
    }

    write_i32(payload0, file.meta.game_version);
    write_i32(payload0, static_cast<int32_t>(file.meta.mods.size()));
    for (const auto& m : file.meta.mods) {
        write_crs_string(payload0, m.mod_name);
        write_crs_string(payload0, m.pkm_path);
        write_u32(payload0, m.crc);
        write_u32(payload0, m.version);
        write_u32(payload0, m.user_version);
    }
    write_u32(payload0, 0xBBBBBBBBu);

    std::vector<uint8_t> raw0;
    raw0.reserve(12 + payload0.size());
    write_u32(raw0, CRS_CHUNK_MAGIC);
    write_u32(raw0, static_cast<uint32_t>(payload0.size()));
    write_u32(raw0, 3u); // MetaData chunk version 3 (matches Save::SaveLoad::SaveMetaData)
    raw0.insert(raw0.end(), payload0.begin(), payload0.end());

    // 2. Compress both blocks using Banished IO::CompressedStream (LZF 32 KB windows)
    std::vector<uint8_t> comp0, comp1;
    if (!compress_stream(raw0.data(), raw0.size(), comp0)) return false;
    if (!compress_stream(file.state_block.data(), file.state_block.size(), comp1)) return false;

    // 3. Build header + 2-entry block table (36 bytes total) + compute CRC32
    const uint16_t ver = BANISHED_SAVE_VERSION;
    const uint16_t block_count = 2;
    const uint32_t magic = BANISHED_SAVE_MAGIC;

    BlockDesc b0{0u, 36u, static_cast<uint32_t>(comp0.size())};
    BlockDesc b1{1u, 36u + static_cast<uint32_t>(comp0.size()), static_cast<uint32_t>(comp1.size())};

    uint32_t crc = sys::crc32(comp0.data(), comp0.size(), 0u);
    crc = sys::crc32(comp1.data(), comp1.size(), crc);

    std::ofstream f(sav_path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(&ver), 2);
    f.write(reinterpret_cast<const char*>(&block_count), 2);
    f.write(reinterpret_cast<const char*>(&magic), 4);
    f.write(reinterpret_cast<const char*>(&crc), 4);
    f.write(reinterpret_cast<const char*>(&b0), sizeof(b0));
    f.write(reinterpret_cast<const char*>(&b1), sizeof(b1));
    f.write(reinterpret_cast<const char*>(comp0.data()), static_cast<std::streamsize>(comp0.size()));
    f.write(reinterpret_cast<const char*>(comp1.data()), static_cast<std::streamsize>(comp1.size()));
    return static_cast<bool>(f);
}

bool BanishedSaveCodec::parse_original_gamestate(const std::vector<uint8_t>& b1, OriginalSaveWorld& out) {
    out = {};
    if (b1.size() < 64) return false;

    auto rd_u32 = [&](size_t off) -> uint32_t {
        uint32_t v = 0;
        std::memcpy(&v, b1.data() + off, 4);
        return v;
    };
    auto rd_i16 = [&](size_t off) -> int16_t {
        int16_t v = 0;
        std::memcpy(&v, b1.data() + off, 2);
        return v;
    };

    if (rd_u32(0) != CRS_CHUNK_MAGIC) return false;
    if (rd_u32(12) != CRS_CHUNK_MAGIC) return false;
    const uint32_t ref_chunk_sz = rd_u32(16);
    const size_t ref_chunk_end = 24u + ref_chunk_sz;
    if (ref_chunk_end + 20 > b1.size()) return false;

    BinaryReader rr(b1.data() + 24, ref_chunk_sz);
    uint32_t ref_cnt = 0;
    if (!rr.read(ref_cnt) || ref_cnt > 200000u) return false;
    out.external_ref_count = static_cast<int>(ref_cnt);

    std::unordered_map<uint32_t, std::string> refs;
    refs.reserve(ref_cnt);
    std::unordered_map<uint32_t, std::string> tpl_names;
    uint32_t citizen_rid = 0;
    for (uint32_t i = 0; i < ref_cnt; ++i) {
        uint32_t rid = 0;
        std::string s;
        if (!rr.read(rid) || !rr.read_string(s)) break;
        if (s == "Template\\Citizen.rsc:resource") {
            citizen_rid = rid;
        } else if (s.size() > 22 && s.compare(0, 9, "Template\\") == 0 &&
                   s.compare(s.size() - 13, 13, ".rsc:resource") == 0) {
            tpl_names[rid] = s.substr(9, s.size() - 22);
        }
        refs.emplace(rid, std::move(s));
    }

    size_t q = ref_chunk_end;
    if (q + 20 <= b1.size() && rd_u32(q) == CRS_CHUNK_MAGIC) {
        q += 12u + rd_u32(q + 4);
    }
    if (q + 16 > b1.size()) return false;

    const uint32_t r0 = rd_u32(q);
    const uint32_t r1 = rd_u32(q + 4);
    const uint32_t r2 = rd_u32(q + 8);
    out.seed = rd_u32(q + 12);
    if (auto it = refs.find(r0); it != refs.end()) out.climate_ref = it->second;
    if (auto it = refs.find(r1); it != refs.end()) out.start_ref = it->second;
    if (auto it = refs.find(r2); it != refs.end()) out.terrain_ref = it->second;

    size_t p = q + 16;
    while (p + 12 <= b1.size()) {
        if (rd_u32(p) == CRS_CHUNK_MAGIC) break;
        ++p;
    }

    struct TopChunk { size_t body_off; uint32_t size; uint32_t ver; };
    std::vector<TopChunk> chunks;
    while (p + 12 <= b1.size() && chunks.size() < 32) {
        if (rd_u32(p) != CRS_CHUNK_MAGIC) break;
        const uint32_t csz = rd_u32(p + 4);
        const uint32_t cver = rd_u32(p + 8);
        if (p + 12u + csz > b1.size()) break;
        chunks.push_back({p + 12u, csz, cver});
        p += 12u + csz;
    }

    // Chunk[5]: Real Banished Terrain Heightmap (signed int16, dim = 2*grid + 1)
    if (chunks.size() > 5 && chunks[5].size > 64) {
        const size_t off5 = chunks[5].body_off;
        const uint32_t grid_w = rd_u32(off5 + 4);
        const uint32_t vdim = rd_u32(off5 + 16);
        const uint32_t vcnt = rd_u32(off5 + 24);
        if (grid_w >= 64 && grid_w <= 2048 && vdim == grid_w * 2u + 1u &&
            vcnt == vdim * vdim && 28u + static_cast<size_t>(vcnt) * 2u <= chunks[5].size) {
            out.grid_size = static_cast<int>(grid_w);
            out.heightmap_dim = static_cast<int>(vdim);
            out.heightmap.resize(vcnt);
            std::memcpy(out.heightmap.data(), b1.data() + off5 + 28, static_cast<size_t>(vcnt) * 2u);
        }
    }

    // Chunk[12]: Environment (season/month index at offset +12)
    if (chunks.size() > 12 && chunks[12].size >= 20) {
        const uint32_t m = rd_u32(chunks[12].body_off + 12);
        if (m < 12u) out.month_index = static_cast<int>(m);
    }

    // Chunk[4]: Entity Graph — extract ALL placed buildings & citizens via verified MapComponent pattern
    if (chunks.size() > 4 && chunks[4].size > 128) {
        const size_t off4 = chunks[4].body_off;
        const size_t end4 = off4 + chunks[4].size;
        const uint32_t map_type_hash = 0xF0DB0FC9u;

        for (size_t i = off4; i + 98 <= end4; ++i) {
            if (b1[i] != 0xAA || b1[i + 1] != 0xAA || b1[i + 2] != 0xAA || b1[i + 3] != 0xAA) continue;
            if (rd_u32(i + 8) != 0u) continue;
            const uint32_t trid = rd_u32(i + 12);

            if (citizen_rid != 0 && trid == citizen_rid) {
                if (b1[i + 20] == 0x01 && rd_u32(i + 33) == CRS_CHUNK_MAGIC && rd_u32(i + 37) == 25u) {
                    ++out.citizen_count;
                    i += 40;
                    continue;
                }
            }

            auto it = tpl_names.find(trid);
            if (it == tpl_names.end()) continue;

            if (b1[i + 20] == 0x01 && rd_u32(i + 29) == map_type_hash &&
                rd_u32(i + 33) == CRS_CHUNK_MAGIC && rd_u32(i + 37) == 25u && rd_u32(i + 41) == 0u) {
                const size_t sub1 = i + 33 + 12 + 25;
                if (sub1 + 28 <= end4 &&
                    rd_u32(sub1) == CRS_CHUNK_MAGIC && rd_u32(sub1 + 4) == 16u && rd_u32(sub1 + 8) == 0u) {
                    const int tx = rd_i16(sub1 + 12);
                    const int ty = rd_i16(sub1 + 14);
                    const int fw = rd_i16(sub1 + 16);
                    const int fh = rd_i16(sub1 + 18);
                    const int ang = rd_i16(sub1 + 20);
                    if (tx >= 0 && ty >= 0 && fw > 0 && fw <= 32 && fh > 0 && fh <= 32 &&
                        (out.grid_size == 0 || (tx < out.grid_size && ty < out.grid_size))) {
                        out.buildings.push_back({it->second, tx, ty, fw, fh, ang});
                        i = sub1 + 24;
                    }
                }
            }
        }
    }

    return out.heightmap_dim > 0 || !out.buildings.empty();
}

bool BanishedSaveCodec::read_original_world(const std::filesystem::path& sav_path,
                                            BanishedSaveMeta& out_meta,
                                            OriginalSaveWorld& out_world) {
    BanishedSaveFile sf;
    if (!read_full(sav_path, sf)) return false;
    if (!parse_original_gamestate(sf.state_block, out_world)) return false;
    out_meta = std::move(sf.meta);
    return true;
}

} // namespace bani::io
