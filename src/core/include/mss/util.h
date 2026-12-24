#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mss {

std::string sha256File(const std::string& path);   // hex digest, "" on error
std::string sha256String(const std::string& data);
std::string nowIso8601();
std::string newId(const std::string& prefix);      // e.g. "prj_20261224_143022_ab12"
bool fileExists(const std::string& path);
bool isDirectory(const std::string& path);
bool ensureDirectory(const std::string& path);
bool copyFile(const std::string& src, const std::string& dst);
uint64_t fileSize(const std::string& path);
std::vector<std::string> listFiles(const std::string& dir, const std::string& suffix = "");
std::string readTextFile(const std::string& path);
bool writeTextFile(const std::string& path, const std::string& content);
std::string trim(const std::string& s);
std::vector<std::string> splitCsvLine(const std::string& line); // handles quoted fields
std::string jsonEscape(const std::string& s);

} // namespace mss
