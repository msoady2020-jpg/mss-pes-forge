#pragma once
// Kit texture generation (front panel of a shirt) and PNG writer (zlib via the project's zlib_util).
#include <cstdint>
#include <string>
#include <vector>

namespace mss {

struct Rgba { uint8_t r = 0, g = 0, b = 0, a = 255; };

enum class KitPattern { Solid = 0, Stripes = 1, Hoops = 2, Sash = 3 };

struct KitDesign {
  Rgba primary{200, 20, 20, 255};
  Rgba secondary{255, 255, 255, 255};
  Rgba accent{20, 20, 20, 255};
  KitPattern pattern = KitPattern::Solid;
  bool crest = true;          // draws a crest placeholder disc on the chest (no text yet)
  int width = 512, height = 512;
};

struct RgbaImage {
  int width = 0, height = 0;
  std::vector<uint8_t> pixels;  // RGBA, row-major, top to bottom
  Rgba at(int x, int y) const;
};

RgbaImage renderKitFront(const KitDesign& d);
bool writePng(const std::string& path, const RgbaImage& img, std::string& err);
bool readPngHeader(const std::string& path, int& w, int& h, std::string& err);

} // namespace mss
