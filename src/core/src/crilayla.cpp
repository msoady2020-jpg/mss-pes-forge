#include "mss/crilayla.h"
#include "mss/cri_utf.h"   // readLE32
#include <algorithm>
#include <cstring>
#include <unordered_map>

namespace mss::cri {
namespace {

// Largest output we are willing to allocate for one entry (guards against a corrupt header).
constexpr uint64_t kMaxUncompressed = 1ull << 31;
// Back references reach at most 8194 bytes back: 13 distance bits + the minimum of 3.
constexpr size_t kMaxDistance = 8191 + 3;
// Per-level widths of the back-reference length code.
constexpr int kLengthBits[4] = {2, 3, 5, 8};

// Bit reader that walks a CRILAYLA bit stream backwards, MSB first, byte by byte — the same order
// as CriPakTools' get_next_bits(). Returns false when the stream runs out instead of reading past
// the start of the block.
class BackwardBitReader {
public:
  BackwardBitReader(const uint8_t* data, size_t size) : data_(data), pos_(size) {}

  bool read(int count, uint32_t& out) {
    out = 0;
    for (int produced = 0; produced < count;) {
      if (bitsLeft_ == 0) {
        if (pos_ == 0) return false;
        pool_ = data_[--pos_];
        bitsLeft_ = 8;
      }
      const int take = std::min(bitsLeft_, count - produced);
      out = (out << take) | ((uint32_t(pool_) >> (bitsLeft_ - take)) & ((1u << take) - 1));
      bitsLeft_ -= take;
      produced += take;
    }
    return true;
  }

private:
  const uint8_t* data_;
  size_t pos_;
  uint8_t pool_ = 0;
  int bitsLeft_ = 0;
};

// Decodes `outSize` body bytes from the bit stream. The bytes come out in reverse order; the caller
// reverses them (kamikat's cpktools does the same with out[::-1]).
bool decodeBody(const uint8_t* stream, size_t streamSize, size_t outSize, std::vector<uint8_t>& out,
                std::string& err) {
  out.assign(outSize, 0);
  BackwardBitReader bits(stream, streamSize);
  size_t pos = 0;
  while (pos < outSize) {
    uint32_t flag = 0;
    if (!bits.read(1, flag)) {
      err = "CRILAYLA: the bit stream ended after " + std::to_string(pos) + " of " +
            std::to_string(outSize) + " bytes";
      return false;
    }
    if (flag) {
      uint32_t rawDistance = 0;
      if (!bits.read(13, rawDistance)) { err = "CRILAYLA: truncated back-reference distance"; return false; }
      const size_t distance = size_t(rawDistance) + 3;
      size_t length = 3;
      int level = 0;
      for (; level < 4; ++level) {
        uint32_t v = 0;
        if (!bits.read(kLengthBits[level], v)) { err = "CRILAYLA: truncated back-reference length"; return false; }
        length += v;
        if (v != ((1u << kLengthBits[level]) - 1)) break;
      }
      if (level == 4) {  // every level saturated: 8-bit chunks, 0xFF means "another chunk"
        uint32_t v = 0;
        do {
          if (!bits.read(8, v)) { err = "CRILAYLA: truncated back-reference length"; return false; }
          length += v;
          if (length > outSize) { err = "CRILAYLA: back-reference longer than the declared size"; return false; }
        } while (v == 255);
      }
      if (distance > pos) {
        err = "CRILAYLA: back-reference points " + std::to_string(distance) +
              " bytes back with only " + std::to_string(pos) + " bytes produced";
        return false;
      }
      if (length > outSize - pos) {
        err = "CRILAYLA: back-reference would write past the declared uncompressed size";
        return false;
      }
      // Byte by byte: the source may run into the bytes this same copy is producing (overlap).
      size_t src = pos - distance;
      for (size_t i = 0; i < length; ++i) out[pos + i] = out[src + i];
      pos += length;
    } else {
      uint32_t byte = 0;
      if (!bits.read(8, byte)) { err = "CRILAYLA: truncated literal byte"; return false; }
      out[pos++] = static_cast<uint8_t>(byte);
    }
  }
  std::reverse(out.begin(), out.end());
  return true;
}

// Packs bits in reading order, MSB first, then reverses the bytes so that the last byte holds the
// first eight bits — which is exactly where the decoder starts reading.
class BackwardBitWriter {
public:
  void put(uint32_t value, int count) {
    for (int i = count - 1; i >= 0; --i) {
      cur_ = static_cast<uint8_t>((cur_ << 1) | ((value >> i) & 1u));
      if (++filled_ == 8) {
        bytes_.push_back(cur_);
        cur_ = 0;
        filled_ = 0;
      }
    }
  }
  std::vector<uint8_t> finish() {
    if (filled_ > 0) bytes_.push_back(static_cast<uint8_t>(cur_ << (8 - filled_)));
    std::reverse(bytes_.begin(), bytes_.end());
    return bytes_;
  }

private:
  std::vector<uint8_t> bytes_;
  uint8_t cur_ = 0;
  int filled_ = 0;
};

uint32_t key3(const uint8_t* p) {
  return (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | p[2];
}

} // namespace

bool crilaylaLooksCompressed(const uint8_t* data, size_t size) {
  return data != nullptr && size >= 8 && std::memcmp(data, "CRILAYLA", 8) == 0;
}

bool crilaylaDecompress(const uint8_t* data, size_t size, std::vector<uint8_t>& out, std::string& err,
                        uint64_t expectedSize) {
  out.clear();
  if (data == nullptr || size < kCrilaylaHeaderSize) {
    err = "CRILAYLA: block is shorter than the 0x10-byte header";
    return false;
  }
  if (!crilaylaLooksCompressed(data, size)) {
    err = "CRILAYLA: magic mismatch (the entry is not a CRILAYLA block)";
    return false;
  }
  uint64_t uncompressedSize = readLE32(data + 8);
  uint64_t compressedSize = readLE32(data + 12);
  if (uncompressedSize > kMaxUncompressed) {
    err = "CRILAYLA: declared uncompressed size " + std::to_string(uncompressedSize) + " is implausible";
    return false;
  }
  if (compressedSize > size - kCrilaylaHeaderSize) {
    // A zero field is the only one we can repair from the block itself (the prefix sits at the end,
    // so the stream is whatever is left). Any other mismatch is a corrupt block: report it.
    if (compressedSize == 0 && size >= kCrilaylaHeaderSize + kCrilaylaPrefixSize) {
      compressedSize = size - kCrilaylaHeaderSize - kCrilaylaPrefixSize;
    } else {
      err = "CRILAYLA: the header says the stream is " + std::to_string(compressedSize) +
            " bytes but the block holds " + std::to_string(size - kCrilaylaHeaderSize);
      return false;
    }
  }
  const size_t prefixOffset = kCrilaylaHeaderSize + static_cast<size_t>(compressedSize);
  if (prefixOffset + kCrilaylaPrefixSize > size) {
    err = "CRILAYLA: the 0x100-byte prefix falls outside the stored block (" + std::to_string(size) +
          " bytes)";
    return false;
  }

  std::vector<uint8_t> body;
  if (!decodeBody(data + kCrilaylaHeaderSize, static_cast<size_t>(compressedSize),
                  static_cast<size_t>(uncompressedSize), body, err)) {
    return false;
  }
  out.reserve(kCrilaylaPrefixSize + body.size());
  out.insert(out.end(), data + prefixOffset, data + prefixOffset + kCrilaylaPrefixSize);
  out.insert(out.end(), body.begin(), body.end());
  if (expectedSize != 0 && out.size() != expectedSize) {
    err = "CRILAYLA: decompressed " + std::to_string(out.size()) + " bytes but the TOC says " +
          std::to_string(expectedSize);
    out.clear();
    return false;
  }
  return true;
}

bool crilaylaCompress(const uint8_t* data, size_t size, std::vector<uint8_t>& out, std::string& err) {
  out.clear();
  if (data == nullptr || size < kCrilaylaPrefixSize) {
    err = "CRILAYLA: input shorter than 0x100 bytes cannot be compressed";
    return false;
  }
  // The decoder produces the body in reverse order, so encode the reversed body.
  std::vector<uint8_t> body(data + kCrilaylaPrefixSize, data + size);
  std::reverse(body.begin(), body.end());
  const size_t n = body.size();

  BackwardBitWriter bits;
  // Hash chains over 3-byte sequences: recent positions only, so memory stays bounded on big files.
  std::unordered_map<uint32_t, std::vector<uint32_t>> chains;
  chains.reserve(std::min<size_t>(n, 1 << 16));
  auto remember = [&](size_t p) {
    if (p + 3 > n) return;
    auto& v = chains[key3(&body[p])];
    if (v.size() >= 64) v.erase(v.begin(), v.begin() + 32);
    v.push_back(static_cast<uint32_t>(p));
  };

  size_t pos = 0;
  while (pos < n) {
    size_t bestLength = 0, bestDistance = 0;
    if (pos + 3 <= n) {
      auto it = chains.find(key3(&body[pos]));
      if (it != chains.end()) {
        int tried = 0;
        for (auto pit = it->second.rbegin(); pit != it->second.rend() && tried < 48; ++pit, ++tried) {
          const size_t cand = *pit;
          if (cand + 3 > pos) continue;        // the code stores distance - 3, so 1 and 2 do not exist
          const size_t distance = pos - cand;
          if (distance > kMaxDistance) break;  // older entries are only further away
          size_t len = 0;
          while (pos + len < n && body[cand + len] == body[pos + len]) ++len;
          if (len > bestLength) { bestLength = len; bestDistance = distance; }
        }
      }
    }
    if (bestLength >= 3) {
      bits.put(1, 1);
      bits.put(static_cast<uint32_t>(bestDistance - 3), 13);
      size_t rem = bestLength - 3;
      bool saturated = true;
      for (int level = 0; level < 4; ++level) {
        const uint32_t maxv = (1u << kLengthBits[level]) - 1;
        const uint32_t v = static_cast<uint32_t>(std::min<size_t>(rem, maxv));
        bits.put(v, kLengthBits[level]);
        rem -= v;
        if (v != maxv) { saturated = false; break; }
      }
      if (saturated) {
        while (rem >= 255) { bits.put(255, 8); rem -= 255; }
        bits.put(static_cast<uint32_t>(rem), 8);
      }
      for (size_t i = 0; i < bestLength; ++i) remember(pos + i);
      pos += bestLength;
    } else {
      bits.put(0, 1);
      bits.put(body[pos], 8);
      remember(pos);
      ++pos;
    }
  }

  std::vector<uint8_t> stream = bits.finish();
  out.reserve(kCrilaylaHeaderSize + stream.size() + kCrilaylaPrefixSize);
  out.insert(out.end(), {'C', 'R', 'I', 'L', 'A', 'Y', 'L', 'A'});
  appendLE32(out, static_cast<uint32_t>(n));
  appendLE32(out, static_cast<uint32_t>(stream.size()));
  out.insert(out.end(), stream.begin(), stream.end());
  out.insert(out.end(), data, data + kCrilaylaPrefixSize);
  return true;
}

} // namespace mss::cri
