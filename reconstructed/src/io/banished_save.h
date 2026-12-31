#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bani::io {

constexpr uint16_t BANISHED_SAVE_VERSION = 2u;
constexpr uint32_t BANISHED_SAVE_MAGIC = 0x80808080u;

struct SaveModInfo {
    std::string mod_name;
    std::string pkm_path;
    uint32_t crc = 0;
    uint32_t version = 0;
    uint32_t user_version = 0;
};

struct BanishedSaveMeta {
    uint16_t file_version = BANISHED_SAVE_VERSION;
    uint32_t file_crc = 0;
    std::string town_name;
    int32_t thumb_width = 172;
    int32_t thumb_height = 128;
    std::vector<uint8_t> thumb_rgba;
    int32_t game_version = 2;
    std::vector<SaveModInfo> mods;
};

struct BanishedSaveFile {
    BanishedSaveMeta meta;
    std::vector<uint8_t> state_block; // Decompressed Block 1 payload
};

struct OriginalSaveBuilding {
    std::string template_name; // e.g. "WoodHouse", "StorageBarn", "Chapel"
    int tx = 0;
    int ty = 0;
    int fw = 1;
    int fh = 1;
    int angle_deg = 0; // 0, 90, 180, 270
};

struct OriginalSaveWorld {
    std::string climate_ref;
    std::string start_ref;
    std::string terrain_ref;
    uint32_t seed = 0;
    int grid_size = 0;      // 256, 384, or 512
    int heightmap_dim = 0;  // 2 * grid_size + 1 (e.g. 1025)
    std::vector<int16_t> heightmap; // signed int16 (meters = val / 512.0f, <0 = underwater)
    int month_index = 0;
    int external_ref_count = 0;
    int citizen_count = 0;
    std::vector<OriginalSaveBuilding> buildings;
};

// Reads and writes Banished-native .sav files + decodes original Application-x64.exe Block 1 GameState.
class BanishedSaveCodec {
public:
    // Reads only header + Block 0 metadata (fast, works on multi-MB Banished saves).
    static bool read_metadata(const std::filesystem::path& sav_path, BanishedSaveMeta& out_meta);

    // Reads full .sav file (Block 0 metadata + decompressed Block 1 game state).
    static bool read_full(const std::filesystem::path& sav_path, BanishedSaveFile& out_file);

    // Writes a Banished-native v2 .sav file (magic 0x80808080, CRC32, LZF CompressedStream blocks 0 & 1).
    static bool write_full(const std::filesystem::path& sav_path, const BanishedSaveFile& file);

    // Decodes an original Banished Application-x64.exe Block 1 GameState (0xAAAAAAAA outer chunk).
    static bool parse_original_gamestate(const std::vector<uint8_t>& state_block, OriginalSaveWorld& out_world);

    // Serializes an OriginalSaveWorld back into an authentic Banished Application-x64.exe Block 1 GameState (0xAAAAAAAA).
    static bool serialize_original_gamestate(const OriginalSaveWorld& world, std::vector<uint8_t>& out_state_block);

    // Convenience helper: reads .sav metadata + decodes original Banished Block 1 GameState.
    static bool read_original_world(const std::filesystem::path& sav_path,
                                    BanishedSaveMeta& out_meta,
                                    OriginalSaveWorld& out_world);

    // Writes a full Banished v2 .sav with authentic Block 0 MetaData + Block 1 0xAAAAAAAA GameState.
    static bool write_original_world(const std::filesystem::path& sav_path,
                                     const BanishedSaveMeta& meta,
                                     const OriginalSaveWorld& world);
};

} // namespace bani::io
