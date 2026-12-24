#pragma once
#include <string>
#include <vector>
namespace mss {

struct Asset {
  std::string id;
  std::string type;      // face | hair | kit | emblem | model | texture | team_template
  std::string name;
  std::string path;
  std::string tags;      // comma separated
  std::string createdAt;
};

// SQLite-backed reusable asset index (faces, kits, emblems, models...).
class AssetLibrary {
public:
  explicit AssetLibrary(const std::string& dbPath);
  ~AssetLibrary();
  bool open();
  void close();
  bool addAsset(const Asset& a);
  bool removeAsset(const std::string& id);
  std::vector<Asset> search(const std::string& type, const std::string& query) const;
  std::vector<Asset> listAll() const;
private:
  std::string dbPath_;
  void* db_ = nullptr;
};

} // namespace mss
