#include "mss/asset_library.h"
#include "mss/util.h"
#include <sqlite3.h>
namespace mss {

AssetLibrary::AssetLibrary(const std::string& dbPath) : dbPath_(dbPath) {}
AssetLibrary::~AssetLibrary() { close(); }

bool AssetLibrary::open() {
  if (db_) return true;
  sqlite3* db = nullptr;
  if (sqlite3_open(dbPath_.c_str(), &db) != SQLITE_OK) { if (db) sqlite3_close(db); return false; }
  db_ = db;
  char* err = nullptr;
  sqlite3_exec(db,
    "CREATE TABLE IF NOT EXISTS assets(id TEXT PRIMARY KEY, type TEXT, name TEXT, path TEXT, tags TEXT, created_at TEXT);",
    nullptr, nullptr, &err);
  if (err) sqlite3_free(err);
  return true;
}
void AssetLibrary::close() { if (db_) { sqlite3_close(static_cast<sqlite3*>(db_)); db_ = nullptr; } }

bool AssetLibrary::addAsset(const Asset& a) {
  if (!open()) return false;
  sqlite3_stmt* st = nullptr;
  sqlite3_prepare_v2(static_cast<sqlite3*>(db_),
    "INSERT OR REPLACE INTO assets(id,type,name,path,tags,created_at) VALUES(?,?,?,?,?,?)", -1, &st, nullptr);
  sqlite3_bind_text(st,1,a.id.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,2,a.type.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,3,a.name.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,4,a.path.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,5,a.tags.c_str(),-1,SQLITE_TRANSIENT);
  sqlite3_bind_text(st,6,a.createdAt.c_str(),-1,SQLITE_TRANSIENT);
  int rc = sqlite3_step(st); sqlite3_finalize(st);
  return rc == SQLITE_DONE;
}
bool AssetLibrary::removeAsset(const std::string& id) {
  if (!open()) return false;
  sqlite3_stmt* st = nullptr;
  sqlite3_prepare_v2(static_cast<sqlite3*>(db_), "DELETE FROM assets WHERE id=?", -1, &st, nullptr);
  sqlite3_bind_text(st,1,id.c_str(),-1,SQLITE_TRANSIENT);
  int rc = sqlite3_step(st); sqlite3_finalize(st);
  return rc == SQLITE_DONE;
}
static Asset rowToAsset(sqlite3_stmt* st) {
  Asset a;
  auto c = [&](int i){ const unsigned char* t = sqlite3_column_text(st,i); return t ? std::string(reinterpret_cast<const char*>(t)) : std::string(); };
  a.id = c(0); a.type = c(1); a.name = c(2); a.path = c(3); a.tags = c(4); a.createdAt = c(5);
  return a;
}
std::vector<Asset> AssetLibrary::search(const std::string& type, const std::string& query) const {
  std::vector<Asset> out;
  if (!db_) return out;
  // Parameterised query: user text is never concatenated into SQL.
  std::string sql = "SELECT id,type,name,path,tags,created_at FROM assets WHERE (?1 = '' OR type = ?1) "
                    "AND (?2 = '' OR name LIKE '%' || ?2 || '%' OR tags LIKE '%' || ?2 || '%') ORDER BY created_at DESC";
  sqlite3_stmt* st = nullptr;
  if (sqlite3_prepare_v2(static_cast<sqlite3*>(db_), sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return out;
  sqlite3_bind_text(st, 1, type.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(st, 2, query.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(st) == SQLITE_ROW) out.push_back(rowToAsset(st));
  sqlite3_finalize(st);
  return out;
}
std::vector<Asset> AssetLibrary::listAll() const { return search("", ""); }
} // namespace mss
