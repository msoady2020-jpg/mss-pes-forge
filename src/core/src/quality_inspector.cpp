#include "mss/quality_inspector.h"
#include "mss/pes_database.h"
#include "mss/util.h"
namespace mss {

std::vector<QualityIssue> QualityInspector::inspectProject(const Project& project) const {
  std::vector<QualityIssue> out;
  auto add = [&](const std::string& sev, const std::string& msg) { out.push_back({sev, msg}); };

  if (project.teams.empty()) add("warning", "Project has no teams yet.");
  for (auto& t : project.teams) {
    if (t.players.empty()) add("warning", "Team '" + t.name + "' has no players.");
    if (t.emblemPath.empty()) add("warning", "Team '" + t.name + "' has no emblem.");
    else if (!fileExists(t.emblemPath)) add("error", "Team '" + t.name + "' emblem file missing: " + t.emblemPath);
    if (t.kitAssetIds.empty()) add("warning", "Team '" + t.name + "' has no kits assigned.");
    for (auto& p : t.players) {
      if (p.faceAssetId.empty()) add("info", "Player '" + p.name + "' has no custom face (uses default).");
      if (!p.photoPath.empty() && !fileExists(p.photoPath))
        add("error", "Player '" + p.name + "' photo missing: " + p.photoPath);
    }
  }
  for (auto& f : project.faces) {
    if (f.sourceImagePath.empty()) add("error", "Face '" + f.playerName + "' has no source image.");
    else if (!fileExists(f.sourceImagePath)) add("error", "Face '" + f.playerName + "' source image missing.");
    if (f.texturePath.empty()) add("warning", "Face '" + f.playerName + "' texture not generated yet.");
    else if (!fileExists(f.texturePath)) add("error", "Face '" + f.playerName + "' texture file missing.");
    if (f.meshPath.empty()) add("warning", "Face '" + f.playerName + "' 3D mesh not generated yet.");
    if (f.similarityScore > 0 && f.similarityScore < 0.5)
      add("warning", "Face '" + f.playerName + "' similarity is low (" + std::to_string(f.similarityScore) + ") — manual correction recommended.");
  }
  for (auto& k : project.kits) {
    if (k.frontTexturePath.empty() && k.backTexturePath.empty())
      add("warning", "Kit '" + k.name + "' has no generated textures yet.");
  }
  for (auto& v : validateProject(project)) add("error", v);
  return out;
}
bool QualityInspector::hasErrors(const std::vector<QualityIssue>& issues) const {
  for (auto& i : issues) if (i.severity == "error") return true;
  return false;
}
} // namespace mss
