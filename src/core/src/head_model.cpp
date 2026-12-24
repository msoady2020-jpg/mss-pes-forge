#include "mss/head_model.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace mss {

void HeadParams::clamp() {
  auto c = [](double& v) { v = std::clamp(v, kMin, kMax); };
  c(headWidth); c(headHeight); c(headDepth); c(jawWidth); c(chinLength); c(noseLength); c(noseWidth);
  c(eyeSize); c(eyeSpacing); c(eyeHeight); c(browHeight); c(earSize); c(mouthWidth); c(lipThickness);
}

void Mesh::computeBounds() {
  if (vertices.empty()) return;
  boundsMin = boundsMax = vertices[0];
  for (auto& v : vertices)
    for (int k = 0; k < 3; ++k) {
      boundsMin[k] = std::min(boundsMin[k], v[k]);
      boundsMax[k] = std::max(boundsMax[k], v[k]);
    }
}

static double gauss(double x, double y, double z, double cx, double cy, double cz, double sigma) {
  double d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy) + (z - cz) * (z - cz);
  return std::exp(-d2 / (2.0 * sigma * sigma));
}

Mesh generateHead(const HeadParams& in, int segments) {
  HeadParams p = in; p.clamp();
  if (segments < 8) segments = 8;
  const int rings = segments / 2, sectors = segments;
  Mesh m;
  for (int i = 0; i <= rings; ++i) {
    double theta = M_PI * i / rings;                       // 0 = top of head, pi = chin
    for (int j = 0; j <= sectors; ++j) {
      double phi = 2.0 * M_PI * j / sectors;                // around the head; +z is the face direction
      double x = std::sin(theta) * std::cos(phi);
      double y = std::cos(theta);
      double z = std::sin(theta) * std::sin(phi);
      // base proportions
      x *= 0.80 * p.headWidth;
      y *= 1.00 * p.headHeight;
      z *= 0.95 * p.headDepth;
      // jaw: lower half tapers according to jawWidth
      if (y < 0) {
        double t = std::clamp(-y / 0.9, 0.0, 1.0);
        x *= 1.0 + (p.jawWidth - 1.0) * t;
      }
      // chin
      y += -(p.chinLength - 1.0) * 0.25 * gauss(x, y, z, 0.0, -0.85 * p.headHeight, 0.45 * p.headDepth, 0.28);
      // nose: protrudes forward at centre
      double gNose = gauss(x, y, z, 0.0, 0.02, 0.95 * p.headDepth, 0.17);
      z += 0.28 * (p.noseLength - 1.0) * gNose + 0.10 * gNose;
      x *= 1.0 + (p.noseWidth - 1.0) * gNose * 0.6;
      // eyes: sockets, size and spacing
      for (int side : {-1, 1}) {
        double ex = side * 0.36 * p.eyeSpacing * p.headWidth;
        double gEye = gauss(x, y, z, ex, 0.22, 0.78 * p.headDepth, 0.15);
        z -= 0.10 * p.eyeSize * gEye;
        y += (p.eyeHeight - 1.0) * 0.08 * gEye;
        double gBrow = gauss(x, y, z, ex, 0.40 * p.headHeight, 0.82 * p.headDepth, 0.13);
        z += 0.05 * (p.browHeight - 1.0) * gBrow + 0.03 * gBrow;
        y += (p.browHeight - 1.0) * 0.06 * gBrow;
        // ears: side bumps
        double gEar = gauss(x, y, z, side * 0.80 * p.headWidth, 0.0, 0.0, 0.22);
        x += side * 0.12 * (p.earSize - 1.0) * gEar;
      }
      // mouth: width and lip thickness
      double gMouth = gauss(x, y, z, 0.0, -0.40, 0.84 * p.headDepth, 0.18);
      x *= 1.0 + (p.mouthWidth - 1.0) * gMouth * 0.7;
      z += 0.07 * (p.lipThickness - 1.0) * gMouth;
      m.vertices.push_back({static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)});
    }
  }
  for (int i = 0; i < rings; ++i)
    for (int j = 0; j < sectors; ++j) {
      int a = i * (sectors + 1) + j, b = a + sectors + 1;
      m.triangles.push_back({a, b, a + 1});
      m.triangles.push_back({a + 1, b, b + 1});
    }
  m.computeBounds();
  return m;
}

bool writeObj(const Mesh& m, const std::string& path, std::string& err) {
  std::ofstream o(path);
  if (!o) { err = "cannot write " + path; return false; }
  o << "# MSS PES FORGE head mesh (procedural)\n";
  for (auto& v : m.vertices) o << "v " << v[0] << ' ' << v[1] << ' ' << v[2] << '\n';
  for (auto& t : m.triangles) o << "f " << t[0] + 1 << ' ' << t[1] + 1 << ' ' << t[2] + 1 << '\n';
  return static_cast<bool>(o);
}

bool readObj(const std::string& path, Mesh& out, std::string& err) {
  std::ifstream f(path);
  if (!f) { err = "cannot open " + path; return false; }
  out = Mesh{};
  std::string line;
  while (std::getline(f, line)) {
    std::istringstream ss(line);
    std::string tag; ss >> tag;
    if (tag == "v") {
      std::array<float, 3> v{}; ss >> v[0] >> v[1] >> v[2];
      if (!ss.fail()) out.vertices.push_back(v);
    } else if (tag == "f") {
      std::vector<int> idx; std::string tok;
      while (ss >> tok) {
        int k = std::atoi(tok.c_str());
        if (k < 0) k = static_cast<int>(out.vertices.size()) + k + 1;   // negative = relative
        if (k < 1 || k > static_cast<int>(out.vertices.size())) { err = "face index out of range"; return false; }
        idx.push_back(k - 1);
      }
      for (size_t i = 1; i + 1 < idx.size(); ++i) out.triangles.push_back({idx[0], idx[i], idx[i + 1]});
    }
  }
  if (out.vertices.empty()) { err = "no vertices in " + path; return false; }
  out.computeBounds();
  return true;
}

} // namespace mss
