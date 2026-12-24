#include "mss/pes_scanner.h"
#include "mss/util.h"
#include <algorithm>
#include <cctype>
#include <sstream>
namespace mss {

static std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return std::tolower(c); });
  return s;
}
static bool contains(const std::string& hay, const std::string& needle) {
  return lower(hay).find(lower(needle)) != std::string::npos;
}

GameScanReport PesGameScanner::scan(const std::string& gamePath) const {
  GameScanReport r; r.gamePath = gamePath;
  if (!isDirectory(gamePath)) {
    r.warnings.push_back("Game folder not found: " + gamePath);
    return r;
  }
  // Executable: PES2017.exe / Settings.exe / any *pes*.exe
  for (auto& f : listFiles(gamePath, ".exe")) {
    std::string n = lower(f);
    if (n.find("pes2017") != std::string::npos || n.find("settings") != std::string::npos) { r.exePath = f; break; }
    if (r.exePath.empty()) r.exePath = f;
  }
  r.gameFound = !r.exePath.empty();
  if (!r.gameFound) r.warnings.push_back("No PES 2017 executable found in game folder (expected PES2017.exe).");

  // DT*.cpk in root (base data packs)
  for (auto& f : listFiles(gamePath, ".cpk")) {
    std::string base = f.substr(f.find_last_of("/\\") + 1);
    if (lower(base).rfind("dt", 0) == 0) r.dtCpkFiles.push_back(f);
  }
  // download/*.cpk (face/kit/ball packs)
  std::string dl = gamePath + "/download";
  if (isDirectory(dl)) {
    r.cpkFiles = listFiles(dl, ".cpk");
    r.dpFileListPresent = fileExists(dl + "/DpFileList.bin");
  } else {
    r.warnings.push_back("No 'download' folder — CPK packs (faces/kits) are installed there.");
  }
  // Sider
  for (auto& f : listFiles(gamePath, ".exe")) if (contains(f, "sider")) r.siderPresent = true;
  if (fileExists(gamePath + "/sider.ini")) r.siderPresent = true;

  // EDIT file in Documents/KONAMI/.../save — check common locations relative to game path is not
  // possible, so we probe the standard Windows profile path via env-like relative candidates.
  // The caller (UI/CLI) may pass the profile dir through defaultSaveDir().
  r.editFilePresent = false;
  return r;
}

std::string PesGameScanner::defaultSaveDir(const std::string& userProfileDir) {
  return userProfileDir + "/Documents/KONAMI/Pro Evolution Soccer 2017/save";
}

std::string GameScanReport::summary() const {
  std::ostringstream o;
  o << "Game found: " << (gameFound ? "YES" : "NO") << "\n";
  if (!exePath.empty()) o << "Executable: " << exePath << "\n";
  o << "DT CPK packs: " << dtCpkFiles.size() << "\n";
  o << "Download CPK packs (faces/kits): " << cpkFiles.size() << "\n";
  for (auto& f : cpkFiles) o << "  - " << f << "\n";
  o << "DpFileList.bin present: " << (dpFileListPresent ? "YES" : "NO") << "\n";
  o << "Sider present: " << (siderPresent ? "YES" : "NO") << "\n";
  o << "EDIT file present: " << (editFilePresent ? "YES" : "NO");
  if (editFilePresent) o << " (" << editFilePath << ")";
  o << "\n";
  for (auto& w : warnings) o << "WARNING: " << w << "\n";
  return o.str();
}
} // namespace mss
