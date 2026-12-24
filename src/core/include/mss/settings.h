#pragma once
#include <string>
namespace mss {

// Performance modes tuned for weak hardware (Pentium G322 / 8GB DDR3 / HDD / no dGPU).
enum class PerformanceMode { LowResource, Balanced, Quality };

struct PerformanceProfile {
  PerformanceMode mode = PerformanceMode::Balanced;
  int  previewWidthPx   = 960;   // 3D preview render target width
  int  meshSegments     = 48;    // parametric mesh resolution
  int  maxWorkerThreads = 1;     // keep UI responsive on 2-core CPUs
  int  batchChunkSize   = 5;     // items per chunk in batch jobs (pause/resume friendly)
  bool enable3DPreview  = true;
  bool wireframePreview = false;
  int  textureMaxSize   = 1024;  // cap generated textures
};

PerformanceProfile profileFor(PerformanceMode mode);
std::string toString(PerformanceMode mode);
PerformanceMode fromString(const std::string& s, PerformanceMode fallback = PerformanceMode::Balanced);

// Persistent app settings (stored next to the project DB as JSON).
struct AppSettings {
  PerformanceMode performance = PerformanceMode::Balanced;
  std::string language = "ar";        // "ar" | "en"
  std::string gamePath;               // PES 2017 install folder
  std::string blenderPath;            // blender.exe (optional)
  std::string onnxModelPath;          // face landmark .onnx (optional)
  std::string pythonPath;             // python for face bridge (optional)
  std::string lastProjectId;
  bool autoBackupBeforeInstall = true;
};

bool saveSettings(const std::string& path, const AppSettings& s);
bool loadSettings(const std::string& path, AppSettings& out);

} // namespace mss
