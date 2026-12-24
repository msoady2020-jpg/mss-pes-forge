#include "mss/patch_package.h"
#include <cctype>
#include "mss/logger.h"
#include "mss/util.h"
#include <filesystem>
#include <sstream>
namespace fs = std::filesystem;
namespace mss {

static const char* kAddedListFile = "_mss_added_files.txt";

static std::string baseNameOf(const std::string& p) {
  auto pos = p.find_last_of("/\\");
  return pos == std::string::npos ? p : p.substr(pos + 1);
}
static std::string relPath(const std::string& base, const std::string& full) {
  if (full.rfind(base, 0) == 0) {
    std::string r = full.substr(base.size());
    while (!r.empty() && (r[0] == '/' || r[0] == '\\')) r.erase(r.begin());
    return r;
  }
  return full;
}

bool PatchPackage::buildFromDirectory(const std::string& dir, const std::string& name,
                                      const std::string& mode, std::string& error) {
  if (!isDirectory(dir)) { error = "Package source folder not found: " + dir; return false; }
  this->name = name; this->mode = mode;
  this->id = newId("pkg"); this->createdAt = nowIso8601(); this->version = "1.0.0";
  files.clear();
  // Recursive walk (payload may contain subfolders like download/, faces/...)
  std::error_code ec;
  for (auto& e : fs::recursive_directory_iterator(dir, ec)) {
    if (!e.is_regular_file(ec)) continue;
    std::string full = e.path().string();
    if (baseNameOf(full) == "manifest.json") continue;
    PackageFile pf; pf.relativePath = relPath(dir, full);
    pf.size = fileSize(full); pf.sha256 = sha256File(full);
    if (pf.sha256.empty()) { error = "Cannot hash file: " + full; return false; }
    files.push_back(pf);
  }
  if (files.empty()) { error = "No payload files found in: " + dir; return false; }
  Logger::info("Patch package built: " + name + " (" + std::to_string(files.size()) + " files)");
  return true;
}

std::string PatchPackage::manifestJson() const {
  std::ostringstream o;
  o << "{\n  \"id\": \"" << id << "\",\n  \"name\": \"" << jsonEscape(name) << "\",\n"
    << "  \"version\": \"" << version << "\",\n  \"created_at\": \"" << createdAt << "\",\n"
    << "  \"mode\": \"" << mode << "\",\n  \"files\": [\n";
  for (size_t i = 0; i < files.size(); ++i) {
    auto& f = files[i];
    o << "    {\"path\": \"" << jsonEscape(f.relativePath) << "\", \"sha256\": \"" << f.sha256
      << "\", \"size\": " << f.size << "}" << (i + 1 < files.size() ? "," : "") << "\n";
  }
  o << "  ]\n}\n";
  return o.str();
}
bool PatchPackage::saveManifest(const std::string& packageDir) const {
  return writeTextFile(packageDir + "/manifest.json", manifestJson());
}
bool PatchPackage::loadManifest(const std::string& packageDir, std::string& error) {
  std::string text = readTextFile(packageDir + "/manifest.json");
  if (text.empty()) { error = "manifest.json not found in " + packageDir; return false; }
  auto getStr = [&](const std::string& key) -> std::string {
    std::string pat = "\"" + key + "\"";
    auto pos = text.find(pat); if (pos == std::string::npos) return "";
    pos = text.find(':', pos); if (pos == std::string::npos) return "";
    pos = text.find('"', pos); if (pos == std::string::npos) return "";
    auto end = text.find('"', pos + 1); if (end == std::string::npos) return "";
    return text.substr(pos + 1, end - pos - 1);
  };
  id = getStr("id"); name = getStr("name"); version = getStr("version");
  createdAt = getStr("created_at"); mode = getStr("mode");
  files.clear();
  size_t cursor = 0;
  while (true) {
    size_t s = text.find('{', cursor); if (s == std::string::npos) break;
    size_t e = text.find('}', s); if (e == std::string::npos) break;
    std::string obj = text.substr(s, e - s + 1);
    if (obj.find("\"path\"") != std::string::npos) {
      PackageFile pf;
      auto gp = obj.find("\"path\""); gp = obj.find('"', obj.find(':', gp) + 1);
      auto ge = obj.find('"', gp + 1); pf.relativePath = obj.substr(gp + 1, ge - gp - 1);
      auto gs = obj.find("\"sha256\""); gs = obj.find('"', obj.find(':', gs) + 1);
      auto ge2 = obj.find('"', gs + 1); pf.sha256 = obj.substr(gs + 1, ge2 - gs - 1);
      auto gz = obj.find("\"size\""); if (gz != std::string::npos) {
        gz = obj.find(':', gz) + 1; while (gz < obj.size() && obj[gz] == ' ') ++gz;
        size_t ge3 = gz; while (ge3 < obj.size() && std::isdigit(static_cast<unsigned char>(obj[ge3]))) ++ge3;
        try { pf.size = std::stoull(obj.substr(gz, ge3 - gz)); } catch (...) {}
      }
      files.push_back(pf);
    }
    cursor = e + 1;
  }
  if (files.empty()) { error = "manifest.json contains no files"; return false; }
  return true;
}
bool PatchPackage::verify(const std::string& packageDir, std::vector<std::string>& problems) const {
  for (auto& f : files) {
    std::string full = packageDir + "/" + f.relativePath;
    if (!fileExists(full)) { problems.push_back("Missing file: " + f.relativePath); continue; }
    if (sha256File(full) != f.sha256) problems.push_back("Checksum mismatch: " + f.relativePath);
  }
  return problems.empty();
}
bool PatchPackage::installTo(const std::string& packageDir, const std::string& gamePath,
                             const std::string& backupDir, std::vector<std::string>& log) const {
  ensureDirectory(backupDir);
  std::vector<std::string> added;
  for (auto& f : files) {
    std::string src = packageDir + "/" + f.relativePath;
    std::string dst = gamePath + "/" + f.relativePath;
    if (!fileExists(src)) { log.push_back("SKIP missing: " + f.relativePath); continue; }
    if (fileExists(dst)) {
      std::string bak = backupDir + "/" + f.relativePath;
      if (copyFile(dst, bak)) log.push_back("BACKUP " + f.relativePath);
    } else {
      // File did not exist before: remember it so restore can remove it again.
      added.push_back(f.relativePath);
    }
    if (copyFile(src, dst)) log.push_back("INSTALL " + f.relativePath);
    else log.push_back("FAIL " + f.relativePath);
  }
  std::string listing;
  for (auto& a : added) listing += a + "\n";
  writeTextFile(backupDir + "/" + kAddedListFile, listing);
  Logger::info("Patch installed to " + gamePath + " (backup: " + backupDir + ")");
  return true;
}
bool PatchPackage::restoreFromBackup(const std::string& backupDir, const std::string& gamePath,
                                     std::vector<std::string>& log) const {
  if (!isDirectory(backupDir)) { log.push_back("No backup folder found: " + backupDir); return false; }
  // 1) remove files that the install ADDED (did not exist before)
  std::string listing = readTextFile(backupDir + "/" + kAddedListFile);
  std::istringstream ls(listing); std::string line;
  while (std::getline(ls, line)) {
    line = trim(line); if (line.empty()) continue;
    std::error_code rm;
    if (fs::remove(gamePath + "/" + line, rm)) log.push_back("REMOVE " + line);
  }
  // 2) put back the originals that were overwritten
  std::error_code ec;
  for (auto& e : fs::recursive_directory_iterator(backupDir, ec)) {
    if (!e.is_regular_file(ec)) continue;
    std::string full = e.path().string();
    std::string rel = relPath(backupDir, full);
    if (rel == kAddedListFile) continue;
    std::string dst = gamePath + "/" + rel;
    if (copyFile(full, dst)) log.push_back("RESTORE " + rel);
    else log.push_back("FAIL " + rel);
  }
  Logger::info("Backup restored to " + gamePath);
  return true;
}
} // namespace mss
