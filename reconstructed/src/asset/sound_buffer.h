#pragma once

#include "io/virtual_fs.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace bani::asset {

constexpr uint32_t TYPE_HASH_SOUND_BUFFER = 0x15B34526u;

#pragma pack(push, 1)
struct WaveFormatHeader {
    uint16_t format_tag = 0;        // 0x0001 = PCM, 0x0161 = xWMA (WMAUDIO2)
    uint16_t channels = 0;
    uint32_t samples_per_sec = 0;
    uint32_t avg_bytes_per_sec = 0;
    uint16_t block_align = 0;
    uint16_t bits_per_sample = 0;
    uint16_t cb_size = 0;
};
#pragma pack(pop)

class SoundBuffer {
public:
    bool load_from_bytes(const std::vector<uint8_t>& crs_data);
    bool load(const io::VirtualFS& vfs, const std::string& virtual_path, bool load_stream_payload = false);

    bool is_looping() const { return is_looping_; }
    bool is_streamed() const { return is_streamed_; }
    const std::string& source_path() const { return source_path_; }
    const std::string& stream_path() const { return stream_path_; }
    float duration_seconds() const { return duration_sec_; }

    const WaveFormatHeader& wave_format() const { return wave_format_; }
    const std::array<uint8_t, 40>& raw_wave_format_extensible() const { return raw_wfx_; }
    const std::vector<uint32_t>& wma_decoded_packet_bytes() const { return wma_packet_table_; }
    const std::vector<uint8_t>& audio_data() const { return audio_data_; }

private:
    bool is_looping_ = false;
    bool is_streamed_ = false;
    std::string source_path_;
    std::string stream_path_;
    float duration_sec_ = 0.0f;
    WaveFormatHeader wave_format_{};
    std::array<uint8_t, 40> raw_wfx_{};
    std::vector<uint32_t> wma_packet_table_;
    std::vector<uint8_t> audio_data_;
};

} // namespace bani::asset
