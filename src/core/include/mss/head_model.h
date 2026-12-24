#pragma once
// Parametric 3D head: a UV sphere deformed by named feature controls.
// It is an EDITABLE PROCEDURAL MODEL, not a reconstruction of a specific person.
#include <array>
#include <string>
#include <vector>

namespace mss {

struct HeadParams {
  double headWidth = 1.0, headHeight = 1.0, headDepth = 1.0;
  double jawWidth = 1.0, chinLength = 1.0;
  double noseLength = 1.0, noseWidth = 1.0;
  double eyeSize = 1.0, eyeSpacing = 1.0, eyeHeight = 1.0, browHeight = 1.0;
  double earSize = 1.0;
  double mouthWidth = 1.0, lipThickness = 1.0;
  static constexpr double kMin = 0.6, kMax = 1.5;
  void clamp();
};

struct Mesh {
  std::vector<std::array<float, 3>> vertices;
  std::vector<std::array<int, 3>> triangles;
  std::array<float, 3> boundsMin{}, boundsMax{};
  void computeBounds();
};

Mesh generateHead(const HeadParams& p, int segments = 48);
bool writeObj(const Mesh& m, const std::string& path, std::string& err);
// Minimal OBJ reader (v / f lines, triangles and polygons fan-triangulated). Used by the Player 3D Lab.
bool readObj(const std::string& path, Mesh& out, std::string& err);

} // namespace mss
