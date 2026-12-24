#include "mss/settings.h"
#include "mss/util.h"
#include <fstream>
#include <sstream>
namespace mss {

PerformanceProfile profileFor(PerformanceMode mode) {
  PerformanceProfile p; p.mode = mode;
  switch (mode) {
    case PerformanceMode::LowResource: // Pentium G322 / 8GB / HDD / no dGPU
      p.previewWidthPx = 640; p.meshSegments = 24; p.maxWorkerThreads = 1;
      p.batchChunkSize = 2; p.enable3DPreview = true; p.wireframePreview = true; p.textureMaxSize = 512;
      break;
    case PerformanceMode::Balanced:
      p.previewWidthPx = 960; p.meshSegments = 48; p.maxWorkerThreads = 1;
      p.batchChunkSize = 5; p.enable3DPreview = true; p.wireframePreview = false; p.textureMaxSize = 1024;
      break;
    case PerformanceMode::Quality:
      p.previewWidthPx = 1280; p.meshSegments = 96; p.maxWorkerThreads = 2;
      p.batchChunkSize = 10; p.enable3DPreview = true; p.wireframePreview = false; p.textureMaxSize = 2048;
      break;
  }
  return p;
}
std::string toString(PerformanceMode mode) {
  switch (mode) { case PerformanceMode::LowResource: return "low";
                  case PerformanceMode::Quality: return "quality"; default: return "balanced"; }
}
PerformanceMode fromString(const std::string& s, PerformanceMode fallback) {
  if (s == "low") return PerformanceMode::LowResource;
  if (s == "quality") return PerformanceMode::Quality;
  if (s == "balanced") return PerformanceMode::Balanced;
  return fallback;
}

static std::string getVal(const std::string& text, const std::string& key) {
  std::string pat = "\"" + key + "\"";
  auto pos = text.find(pat); if (pos == std::string::npos) return "";
  pos = text.find(':', pos); if (pos == std::string::npos) return "";
  pos = text.find('"', pos); if (pos == std::string::npos) return "";
  std::string out;
  for (size_t i = pos + 1; i < text.size(); ++i) {
    char c = text[i];
    if (c == '"') return out;
    if (c == '\\' && i + 1 < text.size()) {
      char n = text[++i];
      switch (n) {
        case 'n': out += '\n'; break; case 'r': out += '\r'; break; case 't': out += '\t'; break;
        default: out += n;   // \\ and \" map to themselves
      }
    } else out += c;
  }
  return out;
}

bool saveSettings(const std::string& path, const AppSettings& s) {
  std::ostringstream o;
  o << "{\n"
    << "  \"performance\": \"" << toString(s.performance) << "\",\n"
    << "  \"language\": \"" << s.language << "\",\n"
    << "  \"game_path\": \"" << jsonEscape(s.gamePath) << "\",\n"
    << "  \"blender_path\": \"" << jsonEscape(s.blenderPath) << "\",\n"
    << "  \"onnx_model_path\": \"" << jsonEscape(s.onnxModelPath) << "\",\n"
    << "  \"python_path\": \"" << jsonEscape(s.pythonPath) << "\",\n"
    << "  \"last_project_id\": \"" << jsonEscape(s.lastProjectId) << "\",\n"
    << "  \"auto_backup_before_install\": " << (s.autoBackupBeforeInstall ? "true" : "false") << "\n}\n";
  return writeTextFile(path, o.str());
}
bool loadSettings(const std::string& path, AppSettings& out) {
  std::string t = readTextFile(path);
  if (t.empty()) return false;
  out.performance = fromString(getVal(t, "performance"));
  std::string lang = getVal(t, "language"); if (!lang.empty()) out.language = lang;
  out.gamePath = getVal(t, "game_path");
  out.blenderPath = getVal(t, "blender_path");
  out.onnxModelPath = getVal(t, "onnx_model_path");
  out.pythonPath = getVal(t, "python_path");
  out.lastProjectId = getVal(t, "last_project_id");
  out.autoBackupBeforeInstall = (t.find("\"auto_backup_before_install\": false") == std::string::npos);
  return true;
}
} // namespace mss
