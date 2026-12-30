#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace bani::io {

// Reads a windowed 32 KB LZF stream (matching IO::CompressedStream).
bool decompress_stream(const uint8_t* data, size_t size, std::vector<uint8_t>& out);

// Writes a Banished-compatible windowed 32 KB LZF stream (matching IO::CompressedStream).
bool compress_stream(const uint8_t* data, size_t size, std::vector<uint8_t>& out);

} // namespace bani::io
