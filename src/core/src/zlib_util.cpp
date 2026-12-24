#include "mss/zlib_util.h"
#include <zlib.h>
namespace mss {
bool zlibInflate(const std::vector<uint8_t>& in, std::vector<uint8_t>& out, std::string& err) {
  z_stream s{}; 
  if (inflateInit(&s) != Z_OK) { err = "inflateInit failed"; return false; }
  s.next_in = const_cast<Bytef*>(in.data()); s.avail_in = static_cast<uInt>(in.size());
  out.clear();
  std::vector<uint8_t> chunk(1 << 16);
  int rc = Z_OK;
  do {
    s.next_out = chunk.data(); s.avail_out = static_cast<uInt>(chunk.size());
    rc = inflate(&s, Z_NO_FLUSH);
    if (rc != Z_OK && rc != Z_STREAM_END) { err = "inflate failed (not zlib data?)"; inflateEnd(&s); return false; }
    out.insert(out.end(), chunk.begin(), chunk.begin() + (chunk.size() - s.avail_out));
  } while (rc != Z_STREAM_END && s.avail_in > 0);
  inflateEnd(&s);
  if (rc != Z_STREAM_END) { err = "truncated zlib stream"; return false; }
  return true;
}
bool zlibInflateStrict(const std::vector<uint8_t>& in, std::vector<uint8_t>& out,
                       size_t& trailingBytes, std::string& err) {
  trailingBytes = 0;
  z_stream s{};
  if (inflateInit(&s) != Z_OK) { err = "inflateInit failed"; return false; }
  s.next_in = const_cast<Bytef*>(in.data()); s.avail_in = static_cast<uInt>(in.size());
  out.clear();
  std::vector<uint8_t> chunk(1 << 16);
  int rc = Z_OK;
  do {
    s.next_out = chunk.data(); s.avail_out = static_cast<uInt>(chunk.size());
    rc = inflate(&s, Z_NO_FLUSH);
    if (rc != Z_OK && rc != Z_STREAM_END) { err = "inflate failed (not zlib data?)"; inflateEnd(&s); return false; }
    out.insert(out.end(), chunk.begin(), chunk.begin() + (chunk.size() - s.avail_out));
  } while (rc != Z_STREAM_END && (s.avail_in > 0 || s.avail_out == 0));
  trailingBytes = s.avail_in;
  inflateEnd(&s);
  if (rc != Z_STREAM_END) { err = "truncated zlib stream"; return false; }
  return true;
}
bool zlibDeflate(const std::vector<uint8_t>& in, std::vector<uint8_t>& out, std::string& err) {
  uLongf cap = compressBound(static_cast<uLong>(in.size()));
  out.resize(cap);
  if (compress2(out.data(), &cap, in.data(), static_cast<uLong>(in.size()), Z_BEST_COMPRESSION) != Z_OK) {
    err = "deflate failed"; return false;
  }
  out.resize(cap);
  return true;
}
}
