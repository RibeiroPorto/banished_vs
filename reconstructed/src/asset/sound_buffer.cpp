#include "asset/sound_buffer.h"
#include "io/crs_reader.h"

#include <cstring>

namespace bani::asset {

bool SoundBuffer::load_from_bytes(const std::vector<uint8_t>& crs_data) {
    is_looping_ = false;
    is_streamed_ = false;
    source_path_.clear();
    stream_path_.clear();
    duration_sec_ = 0.0f;
    wave_format_ = {};
    raw_wfx_.fill(0);
    wma_packet_table_.clear();
    audio_data_.clear();

    io::CrsHeader hdr;
    if (!io::parse_crs_header(crs_data, hdr)) return false;
    if (hdr.concrete_type_hash != TYPE_HASH_SOUND_BUFFER) return false;

    io::BinaryReader r(crs_data.data() + hdr.body_offset, hdr.body_size);
    if (!r.read_bool(is_looping_) ||
        !r.read_bool(is_streamed_) ||
        !r.read_string(source_path_) ||
        !r.read_string(stream_path_) ||
        !r.read(duration_sec_)) {
        return false;
    }

    int32_t data_len = 0;
    int32_t wma_len = 0;
    if (!r.read(data_len) || !r.read(wma_len) || data_len < 0 || wma_len < 0) {
        return false;
    }

    if (wma_len > 0) {
        if ((wma_len % 4) != 0) return false;
        wma_packet_table_.resize(static_cast<size_t>(wma_len) / 4);
        if (!r.read_bytes(wma_packet_table_.data(), static_cast<size_t>(wma_len))) {
            return false;
        }
    }

    if (!r.read_bytes(raw_wfx_.data(), raw_wfx_.size())) {
        return false;
    }
    std::memcpy(&wave_format_, raw_wfx_.data(), sizeof(WaveFormatHeader));

    if (data_len > 0) {
        audio_data_.resize(static_cast<size_t>(data_len));
        if (!r.read_bytes(audio_data_.data(), static_cast<size_t>(data_len))) {
            return false;
        }
    }

    return true;
}

bool SoundBuffer::load(const io::VirtualFS& vfs, const std::string& virtual_path, bool load_stream_payload) {
    std::vector<uint8_t> data;
    if (!vfs.read_file(virtual_path, data)) return false;
    if (!load_from_bytes(data)) return false;

    if (load_stream_payload && is_streamed_ && !stream_path_.empty() && audio_data_.empty()) {
        if (!vfs.read_raw(stream_path_, audio_data_)) {
            return false;
        }
    }
    return true;
}

} // namespace bani::asset
