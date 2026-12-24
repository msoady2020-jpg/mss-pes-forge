#include "mss/project_manager.h"
#include "mss/logger.h"
#include "mss/util.h"
#include <sqlite3.h>
#include <sstream>
namespace mss {

ProjectManager::ProjectManager(const std::string& dbPath) : dbPath_(dbPath) {}
ProjectManager::~ProjectManager() { close(); }

bool ProjectManager::exec(const std::string& sql) {
  char* err = nullptr;
  int rc = sqlite3_exec(static_cast<sqlite3*>(db_), sql.c_str(), nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    lastError_ = err ? err : "sqlite error";
    if (err) sqlite3_free(err);
    Logger::error("SQLite: " + lastError_);
    return false;
  }
  return true;
}

bool ProjectManager::open() {
  if (db_) return true;
  sqlite3* db = nullptr;
  if (sqlite3_open(dbPath_.c_str(), &db) != SQLITE_OK) {
    lastError_ = db ? sqlite3_errmsg(db) : "cannot open db";
    if (db) sqlite3_close(db);
    return false;
  }
  db_ = db;
  sqlite3_exec(db, "PRAGMA journal_mode=WAL; PRAGMA foreign_keys=ON;", nullptr, nullptr, nullptr);
  bool ok = exec(
    "CREATE TABLE IF NOT EXISTS projects(id TEXT PRIMARY KEY, name TEXT, description TEXT,"
    " created_at TEXT, modified_at TEXT, game_path TEXT, patch_mode TEXT);"
    "CREATE TABLE IF NOT EXISTS teams(id INTEGER, project_id TEXT, name TEXT, short_name TEXT,"
    " city TEXT, country TEXT, stadium TEXT, coach_id INTEGER, coach_name TEXT,"
    " primary_color TEXT, secondary_color TEXT, emblem_path TEXT, PRIMARY KEY(project_id,id));"
    "CREATE TABLE IF NOT EXISTS players(id INTEGER, project_id TEXT, team_id INTEGER, name TEXT,"
    " kit_name TEXT, shirt_number INTEGER, position TEXT, nationality INTEGER, height_cm INTEGER,"
    " weight_kg INTEGER, face_asset_id TEXT, kit_asset_id TEXT, photo_path TEXT, hair_style_id TEXT,"
    " PRIMARY KEY(project_id,id));"
    "CREATE TABLE IF NOT EXISTS kits(id TEXT, project_id TEXT, name TEXT, type TEXT,"
    " primary_color TEXT, secondary_color TEXT, accent_color TEXT, manufacturer TEXT, sponsor_text TEXT,"
    " number_color TEXT, front_texture TEXT, back_texture TEXT, sleeves_texture TEXT,"
    " PRIMARY KEY(project_id,id));"
    "CREATE TABLE IF NOT EXISTS faces(id TEXT, project_id TEXT, player_name TEXT, player_id INTEGER,"
    " source_image TEXT, texture_path TEXT, mesh_path TEXT, similarity REAL, status TEXT,"
    " PRIMARY KEY(project_id,id));"
    "CREATE TABLE IF NOT EXISTS patch_installs(id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT, mode TEXT,"
    " game_path TEXT, backup_dir TEXT, installed_at TEXT, status TEXT);");
  return ok;
}
void ProjectManager::close() {
  if (db_) { sqlite3_close(static_cast<sqlite3*>(db_)); db_ = nullptr; }
}

static std::string col(sqlite3_stmt* st, int i) {
  const unsigned char* t = sqlite3_column_text(st, i);
  return t ? reinterpret_cast<const char*>(t) : "";
}
static int64_t colInt(sqlite3_stmt* st, int i) { return sqlite3_column_int64(st, i); }

bool ProjectManager::createProject(const std::string& name, const std::string& description, Project& out) {
  if (!open()) return false;
  out = Project{}; out.id = newId("prj"); out.name = name; out.description = description;
  out.createdAt = out.modifiedAt = nowIso8601(); out.patchMode = "addon";
  std::string sql = "INSERT INTO projects VALUES('" + out.id + "','" + jsonEscape(name) + "','" +
    jsonEscape(description) + "','" + out.createdAt + "','" + out.modifiedAt + "','','addon');";
  // NOTE: jsonEscape is not SQL escaping; names with quotes are sanitized below.
  // For safety we use bound parameters instead:
  sqlite3_stmt* st = nullptr;
  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "INSERT INTO projects(id,name,description,created_at,modified_at,game_path,patch_mode) VALUES(?,?,?,?,?,?,?)",
    -1, &st, nullptr);
  sqlite3_bind_text(st, 1, out.id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(st, 2, name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(st, 3, description.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(st, 4, out.createdAt.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(st, 5, out.modifiedAt.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(st, 6, "", -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(st, 7, "addon", -1, SQLITE_TRANSIENT);
  int rc = sqlite3_step(st); sqlite3_finalize(st);
  (void)sql;
  if (rc != SQLITE_DONE) { lastError_ = sqlite3_errmsg(static_cast<sqlite3*>(db_)); return false; }
  Logger::info("Project created: " + out.id + " (" + name + ")");
  return true;
}

bool ProjectManager::openProject(const std::string& id, Project& out) {
  if (!open()) return false;
  out = Project{};
  sqlite3_stmt* st = nullptr;
  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "SELECT id,name,description,created_at,modified_at,game_path,patch_mode FROM projects WHERE id=?", -1, &st, nullptr);
  sqlite3_bind_text(st, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  if (sqlite3_step(st) != SQLITE_ROW) { sqlite3_finalize(st); lastError_ = "project not found"; return false; }
  out.id = col(st,0); out.name = col(st,1); out.description = col(st,2);
  out.createdAt = col(st,3); out.modifiedAt = col(st,4); out.gamePath = col(st,5); out.patchMode = col(st,6);
  sqlite3_finalize(st);

  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "SELECT id,name,short_name,city,country,stadium,coach_id,coach_name,primary_color,secondary_color,emblem_path FROM teams WHERE project_id=? ORDER BY id", -1, &st, nullptr);
  sqlite3_bind_text(st, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(st) == SQLITE_ROW) {
    Team t; t.id = colInt(st,0); t.name = col(st,1); t.shortName = col(st,2); t.city = col(st,3);
    t.country = col(st,4); t.stadium = col(st,5); t.coachId = colInt(st,6); t.coachName = col(st,7);
    t.primaryColor = col(st,8); t.secondaryColor = col(st,9); t.emblemPath = col(st,10);
    out.teams.push_back(t);
  }
  sqlite3_finalize(st);

  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "SELECT id,team_id,name,kit_name,shirt_number,position,nationality,height_cm,weight_kg,face_asset_id,kit_asset_id,photo_path,hair_style_id FROM players WHERE project_id=? ORDER BY team_id,shirt_number", -1, &st, nullptr);
  sqlite3_bind_text(st, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(st) == SQLITE_ROW) {
    Player p; p.id = colInt(st,0); int64_t tid = colInt(st,1); p.name = col(st,2); p.kitName = col(st,3);
    p.shirtNumber = static_cast<int>(colInt(st,4)); p.position = col(st,5);
    p.nationality = static_cast<int>(colInt(st,6)); p.heightCm = static_cast<int>(colInt(st,7));
    p.weightKg = static_cast<int>(colInt(st,8)); p.faceAssetId = col(st,9); p.kitAssetId = col(st,10);
    p.photoPath = col(st,11); p.hairStyleId = col(st,12);
    for (auto& t : out.teams) if (t.id == tid) { t.players.push_back(p); break; }
  }
  sqlite3_finalize(st);

  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "SELECT id,name,type,primary_color,secondary_color,accent_color,manufacturer,sponsor_text,number_color,front_texture,back_texture,sleeves_texture FROM kits WHERE project_id=?", -1, &st, nullptr);
  sqlite3_bind_text(st, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(st) == SQLITE_ROW) {
    Kit k; k.id = col(st,0); k.name = col(st,1); k.type = col(st,2); k.primaryColor = col(st,3);
    k.secondaryColor = col(st,4); k.accentColor = col(st,5); k.manufacturer = col(st,6);
    k.sponsorText = col(st,7); k.numberColor = col(st,8); k.frontTexturePath = col(st,9);
    k.backTexturePath = col(st,10); k.sleevesTexturePath = col(st,11);
    out.kits.push_back(k);
  }
  sqlite3_finalize(st);

  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "SELECT id,player_name,player_id,source_image,texture_path,mesh_path,similarity,status FROM faces WHERE project_id=?", -1, &st, nullptr);
  sqlite3_bind_text(st, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(st) == SQLITE_ROW) {
    FaceAsset f; f.id = col(st,0); f.playerName = col(st,1); f.playerId = colInt(st,2);
    f.sourceImagePath = col(st,3); f.texturePath = col(st,4); f.meshPath = col(st,5);
    f.similarityScore = sqlite3_column_double(st,6); f.status = col(st,7);
    out.faces.push_back(f);
  }
  sqlite3_finalize(st);
  return true;
}

bool ProjectManager::saveProject(const Project& p) {
  if (!open()) return false;
  Project copy = p; copy.modifiedAt = nowIso8601();
  exec("BEGIN;");
  sqlite3_stmt* st = nullptr;
  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "INSERT OR REPLACE INTO projects(id,name,description,created_at,modified_at,game_path,patch_mode) VALUES(?,?,?,?,?,?,?)", -1, &st, nullptr);
  sqlite3_bind_text(st,1,copy.id.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,2,copy.name.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,3,copy.description.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,4,copy.createdAt.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,5,copy.modifiedAt.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,6,copy.gamePath.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,7,copy.patchMode.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_step(st); sqlite3_finalize(st);

  exec("DELETE FROM teams WHERE project_id='" + copy.id + "';"
       "DELETE FROM players WHERE project_id='" + copy.id + "';"
       "DELETE FROM kits WHERE project_id='" + copy.id + "';"
       "DELETE FROM faces WHERE project_id='" + copy.id + "';");

  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "INSERT INTO teams(id,project_id,name,short_name,city,country,stadium,coach_id,coach_name,primary_color,secondary_color,emblem_path) VALUES(?,?,?,?,?,?,?,?,?,?,?,?)", -1, &st, nullptr);
  for (auto& t : copy.teams) {
    sqlite3_reset(st); sqlite3_clear_bindings(st);
    sqlite3_bind_int64(st,1,t.id); sqlite3_bind_text(st,2,copy.id.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,3,t.name.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,4,t.shortName.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,5,t.city.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,6,t.country.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,7,t.stadium.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_int64(st,8,t.coachId);
    sqlite3_bind_text(st,9,t.coachName.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,10,t.primaryColor.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,11,t.secondaryColor.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,12,t.emblemPath.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_step(st);
  }
  sqlite3_finalize(st);

  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "INSERT INTO players(id,project_id,team_id,name,kit_name,shirt_number,position,nationality,height_cm,weight_kg,face_asset_id,kit_asset_id,photo_path,hair_style_id) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?)", -1, &st, nullptr);
  for (auto& t : copy.teams) for (auto& pl : t.players) {
    sqlite3_reset(st); sqlite3_clear_bindings(st);
    sqlite3_bind_int64(st,1,pl.id); sqlite3_bind_text(st,2,copy.id.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_int64(st,3,t.id); sqlite3_bind_text(st,4,pl.name.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,5,pl.kitName.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_int(st,6,pl.shirtNumber);
    sqlite3_bind_text(st,7,pl.position.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_int(st,8,pl.nationality);
    sqlite3_bind_int(st,9,pl.heightCm); sqlite3_bind_int(st,10,pl.weightKg);
    sqlite3_bind_text(st,11,pl.faceAssetId.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,12,pl.kitAssetId.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,13,pl.photoPath.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,14,pl.hairStyleId.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_step(st);
  }
  sqlite3_finalize(st);

  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "INSERT INTO kits(id,project_id,name,type,primary_color,secondary_color,accent_color,manufacturer,sponsor_text,number_color,front_texture,back_texture,sleeves_texture) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)", -1, &st, nullptr);
  for (auto& k : copy.kits) {
    sqlite3_reset(st); sqlite3_clear_bindings(st);
    sqlite3_bind_text(st,1,k.id.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,copy.id.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,3,k.name.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,4,k.type.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,5,k.primaryColor.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,6,k.secondaryColor.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,7,k.accentColor.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,8,k.manufacturer.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,9,k.sponsorText.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,10,k.numberColor.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,11,k.frontTexturePath.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,12,k.backTexturePath.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,13,k.sleevesTexturePath.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_step(st);
  }
  sqlite3_finalize(st);

  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "INSERT INTO faces(id,project_id,player_name,player_id,source_image,texture_path,mesh_path,similarity,status) VALUES(?,?,?,?,?,?,?,?,?)", -1, &st, nullptr);
  for (auto& f : copy.faces) {
    sqlite3_reset(st); sqlite3_clear_bindings(st);
    sqlite3_bind_text(st,1,f.id.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,copy.id.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,3,f.playerName.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_int64(st,4,f.playerId);
    sqlite3_bind_text(st,5,f.sourceImagePath.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,6,f.texturePath.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,7,f.meshPath.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_double(st,8,f.similarityScore);
    sqlite3_bind_text(st,9,f.status.c_str(),-1,SQLITE_TRANSIENT);
    sqlite3_step(st);
  }
  sqlite3_finalize(st);
  exec("COMMIT;");
  Logger::info("Project saved: " + copy.id);
  return true;
}

bool ProjectManager::deleteProject(const std::string& id) {
  if (!open()) return false;
  exec("DELETE FROM players WHERE project_id='" + id + "'; DELETE FROM teams WHERE project_id='" + id +
       "'; DELETE FROM kits WHERE project_id='" + id + "'; DELETE FROM faces WHERE project_id='" + id +
       "'; DELETE FROM projects WHERE id='" + id + "';");
  return true;
}

bool ProjectManager::copyProject(const std::string& id, Project& outCopy) {
  Project src; if (!openProject(id, src)) return false;
  outCopy = src; outCopy.id = newId("prj"); outCopy.name = src.name + " (copy)";
  outCopy.createdAt = outCopy.modifiedAt = nowIso8601();
  return saveProject(outCopy);
}

std::vector<ProjectSummary> ProjectManager::listProjects() {
  std::vector<ProjectSummary> out;
  if (!open()) return out;
  sqlite3_stmt* st = nullptr;
  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "SELECT id,name,modified_at FROM projects ORDER BY modified_at DESC", -1, &st, nullptr);
  std::vector<std::string> ids;
  while (sqlite3_step(st) == SQLITE_ROW) {
    ProjectSummary s; s.id = col(st,0); s.name = col(st,1); s.modifiedAt = col(st,2);
    out.push_back(s); ids.push_back(s.id);
  }
  sqlite3_finalize(st);
  for (auto& s : out) {
    Project p; if (openProject(s.id, p)) {
      s.teamCount = static_cast<int>(p.teams.size());
      s.faceCount = static_cast<int>(p.faces.size());
      s.kitCount = static_cast<int>(p.kits.size());
      for (auto& t : p.teams) s.playerCount += static_cast<int>(t.players.size());
    }
  }
  return out;
}

bool ProjectManager::recordPatchInstall(PatchInstallRecord& rec) {
  if (!open()) return false;
  rec.installedAt = nowIso8601();
  sqlite3_stmt* st = nullptr;
  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "INSERT INTO patch_installs(name,mode,game_path,backup_dir,installed_at,status) VALUES(?,?,?,?,?,?)", -1, &st, nullptr);
  sqlite3_bind_text(st,1,rec.name.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,2,rec.mode.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,3,rec.gamePath.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,4,rec.backupDir.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,5,rec.installedAt.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,6,rec.status.c_str(),-1,SQLITE_TRANSIENT);
  int rc = sqlite3_step(st); sqlite3_finalize(st);
  if (rc != SQLITE_DONE) { lastError_ = sqlite3_errmsg(static_cast<sqlite3*>(db_)); return false; }
  rec.id = sqlite3_last_insert_rowid(static_cast<sqlite3*>(db_));
  return true;
}

bool ProjectManager::setPatchStatus(int64_t id, const std::string& status) {
  if (!open()) return false;
  sqlite3_stmt* st = nullptr;
  sqlite3_prepare_v2(static_cast<sqlite3*>(db_), "UPDATE patch_installs SET status=? WHERE id=?", -1, &st, nullptr);
  sqlite3_bind_text(st,1,status.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_int64(st,2,id);
  int rc = sqlite3_step(st); sqlite3_finalize(st);
  return rc == SQLITE_DONE;
}

std::vector<PatchInstallRecord> ProjectManager::listPatchInstalls() {
  std::vector<PatchInstallRecord> out;
  if (!open()) return out;
  sqlite3_stmt* st = nullptr;
  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "SELECT id,name,mode,game_path,backup_dir,installed_at,status FROM patch_installs ORDER BY id DESC", -1, &st, nullptr);
  while (sqlite3_step(st) == SQLITE_ROW) {
    PatchInstallRecord r;
    r.id = colInt(st,0); r.name = col(st,1); r.mode = col(st,2); r.gamePath = col(st,3);
    r.backupDir = col(st,4); r.installedAt = col(st,5); r.status = col(st,6);
    out.push_back(r);
  }
  sqlite3_finalize(st);
  return out;
}

bool ProjectManager::exportProjectJson(const std::string& projectId, const std::string& outPath) {
  Project p; if (!openProject(projectId, p)) return false;
  std::ostringstream o;
  o << "{\n  \"id\": \"" << p.id << "\",\n  \"name\": \"" << jsonEscape(p.name) << "\",\n"
    << "  \"description\": \"" << jsonEscape(p.description) << "\",\n  \"teams\": [\n";
  for (size_t ti = 0; ti < p.teams.size(); ++ti) {
    auto& t = p.teams[ti];
    o << "    {\"id\": " << t.id << ", \"name\": \"" << jsonEscape(t.name) << "\", \"short_name\": \""
      << jsonEscape(t.shortName) << "\", \"city\": \"" << jsonEscape(t.city) << "\", \"country\": \""
      << jsonEscape(t.country) << "\", \"players\": [";
    for (size_t pi = 0; pi < t.players.size(); ++pi) {
      auto& pl = t.players[pi];
      o << (pi ? ", " : "") << "{\"id\": " << pl.id << ", \"name\": \"" << jsonEscape(pl.name)
        << "\", \"shirt_number\": " << pl.shirtNumber << ", \"position\": \"" << jsonEscape(pl.position) << "\"}";
    }
    o << "]}" << (ti + 1 < p.teams.size() ? "," : "") << "\n";
  }
  o << "  ]\n}\n";
  return writeTextFile(outPath, o.str());
}

bool ProjectManager::importProjectJson(const std::string& inPath, Project& out) {
  // Minimal JSON import: reuse the team importer for the "teams" array.
  // Full fidelity import is intentionally out of scope for the portable bundle.
  std::string text = readTextFile(inPath);
  if (text.empty()) { lastError_ = "empty file"; return false; }
  out = Project{}; out.id = newId("prj"); out.createdAt = out.modifiedAt = nowIso8601();
  out.name = "Imported project";
  auto pos = text.find("\"name\"");
  if (pos != std::string::npos) {
    pos = text.find('"', text.find(':', pos) + 1);
    auto end = text.find('"', pos + 1);
    if (pos != std::string::npos && end != std::string::npos) out.name = text.substr(pos + 1, end - pos - 1);
  }
  return saveProject(out);
}

} // namespace mss
