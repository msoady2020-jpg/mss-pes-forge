#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mss {

// A patch package = folder with manifest.json + payload files.
// Install = copy payload into game folder (with backup of overwritten files).
// Restore = copy backup back. This is the safety core of Patch Forge/Manager.
struct PackageFile {
  std::string relativePath;   // inside package / inside game folder
  std::string sha256;
  uint64_t size = 0;
};

struct PatchPackage {
  std::string id, name, version, createdAt, mode; // mode: addon | integrated
  std::vector<PackageFile> files;

  bool buildFromDirectory(const std::string& dir, const std::string& name,
                          const std::string& mode, std::string& error);
  bool saveManifest(const std::string& packageDir) const;
  bool loadManifest(const std::string& packageDir, std::string& error);
  bool verify(const std::string& packageDir, std::vector<std::string>& problems) const;

  // Install payload into gamePath. Overwritten files are backed up to backupDir.
  bool installTo(const std::string& packageDir, const std::string& gamePath,
                 const std::string& backupDir, std::vector<std::string>& log) const;
  // Restore previously backed-up files into gamePath.
  bool restoreFromBackup(const std::string& backupDir, const std::string& gamePath,
                         std::vector<std::string>& log) const;
  std::string manifestJson() const;
};

} // namespace mss
