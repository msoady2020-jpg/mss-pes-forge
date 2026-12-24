#pragma once
#include "mss/models.h"
#include <cstdint>
#include <string>
#include <vector>
namespace mss {

// SQLite-backed project store. One DB file per user profile:
//   <dataDir>/mss_forge.db  with tables: projects, teams, players, kits, faces
// One row per patch/addon installation (used by Patch Manager + Dashboard).
struct PatchInstallRecord {
  int64_t id = 0;
  std::string name, mode, gamePath, backupDir, installedAt, status = "installed";
};

class ProjectManager {
public:
  explicit ProjectManager(const std::string& dbPath);
  ~ProjectManager();

  bool open();                       // creates schema if needed
  void close();
  std::string lastError() const { return lastError_; }

  bool createProject(const std::string& name, const std::string& description, Project& out);
  bool openProject(const std::string& id, Project& out);
  bool saveProject(const Project& p);            // full replace of teams/players/kits/faces
  bool deleteProject(const std::string& id);
  bool copyProject(const std::string& id, Project& outCopy);
  std::vector<ProjectSummary> listProjects();

  // Patch install registry
  bool recordPatchInstall(PatchInstallRecord& rec);
  bool setPatchStatus(int64_t id, const std::string& status);
  std::vector<PatchInstallRecord> listPatchInstalls();

  // JSON export/import (portable project bundle, without binary assets)
  bool exportProjectJson(const std::string& projectId, const std::string& outPath);
  bool importProjectJson(const std::string& inPath, Project& out);

private:
  std::string dbPath_;
  std::string lastError_;
  void* db_ = nullptr;               // sqlite3*
  bool exec(const std::string& sql);
};

} // namespace mss
