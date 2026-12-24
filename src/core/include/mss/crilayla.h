#pragma once
// CRILAYLA — the LZSS codec CRIWARE uses for compressed entries inside CPK archives
// (PES 2017: DT*.cpk and download/*.cpk). No external dependency, pure C++20.
//
// Stored block layout (all integers little endian):
//   0x00  char[8]  "CRILAYLA"
//   0x08  u32      uncompressed_size        bytes after the 0x100 prefix
//   0x0C  u32      compressed_size          size of the bit stream that follows the header
//   0x10  u8[compressed_size]               bit stream (read BACKWARDS, see below)
//   0x10+compressed_size  u8[0x100]         the first 0x100 output bytes, stored verbatim
//
// So a stored entry occupies 0x10 + compressed_size + 0x100 bytes, and the TOC's ExtractSize is
// uncompressed_size + 0x100. The 0x100-byte block is the head of the file and is not compressed.
//
// Bit stream: bytes are consumed from the END of the stream towards its start, most significant bit
// first. Each token starts with a 1-bit flag:
//   0 -> literal: 8 bits follow, one output byte
//   1 -> back reference: 13 bits (distance - 3), then a variable length code for (length - 3):
//        levels of 2, 3, 5 and 8 bits; a level that reads its maximum value continues into the next
//        level, and after the 8-bit level every further 0xFF byte adds 255 more.
// The bytes produced in that order come out REVERSED, so the output is reversed at the end.
//
// Followed source (both agree on the layout and the bit order):
//   * CriPakTools (esperknight, uyjulian, CaptainSwag101) — LibCPK/CPK.cs, DecompressCRILAYLA()
//     and get_next_bits(): the reference tool the CPK modding scene uses.
//   * kamikat/cpktools — cpk/crilayla.py, uncompress()/deflate_crilayla(): the only implementation
//     that spells the layout out with assertions (datasize + 0x100 == file_size - 0x10).
// Where the two differ in style (backwards write vs. reverse at the end) they are equivalent; this
// file uses the forward-write-then-reverse form, which is easier to bounds check.
//
// NOT verified against a real PES 2017 archive (none available in this environment). The codec is
// verified against fixture data produced by the compressor below and cross-decoded with the two
// reference implementations named above — see docs/CPK_READER_AR.md and tests/test_main.cpp.
#include <cstdint>
#include <string>
#include <vector>

namespace mss::cri {

inline constexpr size_t kCrilaylaHeaderSize = 0x10;
inline constexpr size_t kCrilaylaPrefixSize = 0x100;

// True when `data` starts with the CRILAYLA magic.
bool crilaylaLooksCompressed(const uint8_t* data, size_t size);

// Decompresses one stored CRILAYLA block (header + bit stream + 0x100 prefix) into `out`, which
// receives prefix + decoded body (that is the whole original file). When expectedSize is not 0 the
// result must be exactly that many bytes, otherwise the block is rejected.
bool crilaylaDecompress(const uint8_t* data, size_t size, std::vector<uint8_t>& out, std::string& err,
                        uint64_t expectedSize = 0);

// Compresses `data` (at least 0x100 bytes) into a stored CRILAYLA block. Used by the CPK writer and
// by the tests. The first 0x100 bytes are stored verbatim, the rest is LZ77-compressed.
bool crilaylaCompress(const uint8_t* data, size_t size, std::vector<uint8_t>& out, std::string& err);

} // namespace mss::cri
