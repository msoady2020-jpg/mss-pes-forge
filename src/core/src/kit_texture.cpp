#include "mss/kit_texture.h"
#include "mss/zlib_util.h"
#include <cmath>
#include <cstring>
#include <fstream>

namespace mss {

Rgba RgbaImage::at(int x, int y) const {
  size_t i = (static_cast<size_t>(y) * width + x) * 4;
  return Rgba{pixels[i], pixels[i + 1], pixels[i + 2], pixels[i + 3]};
}

RgbaImage renderKitFront(const KitDesign& d) {
  RgbaImage img;
  img.width = d.width; img.height = d.height;
  img.pixels.assign(static_cast<size_t>(d.width) * d.height * 4, 0);
  auto put = [&](int x, int y, Rgba c) {
    size_t i = (static_cast<size_t>(y) * d.width + x) * 4;
    img.pixels[i] = c.r; img.pixels[i + 1] = c.g; img.pixels[i + 2] = c.b; img.pixels[i + 3] = c.a;
  };
  for (int y = 0; y < d.height; ++y) {
    double v = static_cast<double>(y) / d.height;          // 0 top .. 1 bottom
    for (int x = 0; x < d.width; ++x) {
      double u = static_cast<double>(x) / d.width;         // 0 left .. 1 right
      // sleeves: outer 18% of the width, top 45% of the height
      bool sleeve = (u < 0.18 || u > 0.82) && v < 0.45;
      Rgba c = d.primary;
      if (sleeve) c = d.secondary;
      else {
        switch (d.pattern) {
          case KitPattern::Stripes: if (static_cast<int>(u * 12) % 2 == 1) c = d.secondary; break;
          case KitPattern::Hoops:   if (static_cast<int>(v * 8) % 2 == 1) c = d.secondary; break;
          case KitPattern::Sash: {
            double diag = std::fabs((u - 0.5) * 1.2 + (v - 0.35) * 0.9);
            if (diag < 0.08) c = d.secondary; break;
          }
          case KitPattern::Solid: break;
        }
      }
      // collar band at the very top
      if (v < 0.05) c = d.accent;
      // hem band at the bottom
      if (v > 0.95) c = d.accent;
      put(x, y, c);
    }
  }
  if (d.crest) {
    // crest placeholder: disc on the left chest (viewer's right) — position only, no artwork yet
    double cx = 0.30 * d.width, cy = 0.22 * d.height, r = 0.07 * d.width;
    for (int y = 0; y < d.height; ++y)
      for (int x = 0; x < d.width; ++x)
        if (std::hypot(x - cx, y - cy) < r) put(x, y, d.accent);
  }
  return img;
}

// ---- PNG ----
namespace {
uint32_t crcTable[256];
bool crcReady = false;
uint32_t crc32(const uint8_t* p, size_t n, uint32_t crc = 0xFFFFFFFFu) {
  if (!crcReady) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      crcTable[i] = c;
    }
    crcReady = true;
  }
  for (size_t i = 0; i < n; ++i) crc = crcTable[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
  return crc;
}
void be32(std::vector<uint8_t>& v, uint32_t x) { for (int s = 24; s >= 0; s -= 8) v.push_back(uint8_t(x >> s)); }
void chunk(std::ofstream& o, const char* type, const std::vector<uint8_t>& data) {
  std::vector<uint8_t> len; be32(len, static_cast<uint32_t>(data.size()));
  o.write(reinterpret_cast<const char*>(len.data()), 4);
  std::vector<uint8_t> td(type, type + 4);
  td.insert(td.end(), data.begin(), data.end());
  o.write(reinterpret_cast<const char*>(td.data()), static_cast<std::streamsize>(td.size()));
  uint32_t c = crc32(td.data(), td.size()) ^ 0xFFFFFFFFu;
  std::vector<uint8_t> cb; be32(cb, c);
  o.write(reinterpret_cast<const char*>(cb.data()), 4);
}
}

bool writePng(const std::string& path, const RgbaImage& img, std::string& err) {
  if (img.width <= 0 || img.height <= 0 || img.pixels.size() != static_cast<size_t>(img.width) * img.height * 4) {
    err = "bad image buffer"; return false;
  }
  // raw scanlines: filter byte 0 + RGBA row
  std::vector<uint8_t> raw;
  raw.reserve((static_cast<size_t>(img.width) * 4 + 1) * img.height);
  for (int y = 0; y < img.height; ++y) {
    raw.push_back(0);
    raw.insert(raw.end(), img.pixels.begin() + static_cast<long>(y) * img.width * 4,
               img.pixels.begin() + static_cast<long>(y + 1) * img.width * 4);
  }
  std::vector<uint8_t> z;
  if (!zlibDeflate(raw, z, err)) return false;
  std::ofstream o(path, std::ios::binary | std::ios::trunc);
  if (!o) { err = "cannot write " + path; return false; }
  const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  o.write(reinterpret_cast<const char*>(sig), 8);
  std::vector<uint8_t> ihdr;
  be32(ihdr, img.width); be32(ihdr, img.height);
  ihdr.push_back(8); ihdr.push_back(6); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
  chunk(o, "IHDR", ihdr);
  chunk(o, "IDAT", z);
  chunk(o, "IEND", {});
  if (!o) { err = "write failed"; return false; }
  return true;
}

bool readPngHeader(const std::string& path, int& w, int& h, std::string& err) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { err = "cannot open"; return false; }
  uint8_t buf[24] = {};
  f.read(reinterpret_cast<char*>(buf), 24);
  const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  if (f.gcount() < 24 || std::memcmp(buf, sig, 8) != 0 || std::memcmp(buf + 12, "IHDR", 4) != 0) {
    err = "not a PNG file"; return false;
  }
  w = int((uint32_t(buf[16]) << 24) | (uint32_t(buf[17]) << 16) | (uint32_t(buf[18]) << 8) | buf[19]);
  h = int((uint32_t(buf[20]) << 24) | (uint32_t(buf[21]) << 16) | (uint32_t(buf[22]) << 8) | buf[23]);
  return true;
}

} // namespace mss
