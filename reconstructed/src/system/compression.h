#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace bani::sys {

// Decompresses an LZF-compressed block (matching System::Compression::Decompress).
bool decompress_lzf(const uint8_t* src, size_t src_len, std::vector<uint8_t>& out, size_t max_out = 0x8000);

// Compresses a block with LZF (matching System::Compression::Compress).
// Returns true if compressed output is smaller than input; false if incompressible.
bool compress_lzf(const uint8_t* src, size_t src_len, std::vector<uint8_t>& out);

// Standard IEEE 802.3 CRC-32 checksum.
uint32_t crc32(const uint8_t* data, size_t len, uint32_t seed = 0u);

} // namespace bani::sys
