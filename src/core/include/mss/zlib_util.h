#pragma once
// zlib inflate for PES ".bin" tables stored zlib-compressed inside DT*.cpk (the "unzlib" step of community tools).
#include <cstdint>
#include <string>
#include <vector>
namespace mss {
bool zlibInflate(const std::vector<uint8_t>& in, std::vector<uint8_t>& out, std::string& err);
// Same, but also reports bytes left over after the stream ended. Returns false only when the data is
// not a valid zlib stream (or is truncated); a stream with trailing bytes still inflates, and
// trailingBytes says how many bytes followed it. Used to accept a rebuilt .bin the way a game-side
// loader would: the stream must end exactly where the file ends.
bool zlibInflateStrict(const std::vector<uint8_t>& in, std::vector<uint8_t>& out,
                       size_t& trailingBytes, std::string& err);
bool zlibDeflate(const std::vector<uint8_t>& in, std::vector<uint8_t>& out, std::string& err);
}
