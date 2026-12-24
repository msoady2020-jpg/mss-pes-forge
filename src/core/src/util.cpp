#include "mss/util.h"
#include <ctime>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
namespace fs = std::filesystem;
namespace mss {

std::string nowIso8601() {
  auto now = std::chrono::system_clock::now();
  std::time_t t = std::chrono::system_clock::to_time_t(now);
  char buf[32]; std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", std::localtime(&t));
  return buf;
}
std::string newId(const std::string& prefix) {
  auto now = std::chrono::system_clock::now();
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
  std::mt19937 rng(static_cast<unsigned>(ms ^ std::random_device{}()));
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%s_%lld_%04x", prefix.c_str(), static_cast<long long>(ms), rng() & 0xffff);
  return buf;
}
bool fileExists(const std::string& path) { std::error_code ec; return fs::exists(path, ec); }
bool isDirectory(const std::string& path) { std::error_code ec; return fs::is_directory(path, ec); }
bool ensureDirectory(const std::string& path) { std::error_code ec; fs::create_directories(path, ec); return !ec; }
bool copyFile(const std::string& src, const std::string& dst) {
  std::error_code ec;
  fs::path d(dst); if (d.has_parent_path()) fs::create_directories(d.parent_path(), ec);
  fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
  return !ec;
}
uint64_t fileSize(const std::string& path) { std::error_code ec; auto n = fs::file_size(path, ec); return ec ? 0 : n; }
std::vector<std::string> listFiles(const std::string& dir, const std::string& suffix) {
  std::vector<std::string> out; std::error_code ec;
  if (!fs::is_directory(dir, ec)) return out;
  for (auto& e : fs::directory_iterator(dir, ec)) {
    if (e.is_regular_file(ec)) {
      std::string p = e.path().string();
      if (suffix.empty() || (p.size() >= suffix.size() && p.compare(p.size()-suffix.size(), suffix.size(), suffix) == 0))
        out.push_back(p);
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}
std::string readTextFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary); if (!f) return "";
  std::ostringstream ss; ss << f.rdbuf(); return ss.str();
}
bool writeTextFile(const std::string& path, const std::string& content) {
  fs::path p(path); std::error_code ec;
  if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
  std::ofstream f(path, std::ios::binary | std::ios::trunc); if (!f) return false;
  f << content; return static_cast<bool>(f);
}
std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"); if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}
std::vector<std::string> splitCsvLine(const std::string& line) {
  std::vector<std::string> out; std::string cur; bool inQ = false;
  for (size_t i = 0; i < line.size(); ++i) {
    char c = line[i];
    if (inQ) {
      if (c == '"') { if (i + 1 < line.size() && line[i+1] == '"') { cur += '"'; ++i; } else inQ = false; }
      else cur += c;
    } else if (c == '"') inQ = true;
    else if (c == ',') { out.push_back(trim(cur)); cur.clear(); }
    else cur += c;
  }
  out.push_back(trim(cur));
  return out;
}
std::string jsonEscape(const std::string& s) {
  std::string o;
  for (char c : s) {
    switch (c) {
      case '"': o += "\\\""; break; case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break; case '\r': o += "\\r"; break; case '\t': o += "\\t"; break;
      default: if (static_cast<unsigned char>(c) < 0x20) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", c); o += b; } else o += c;
    }
  }
  return o;
}
} // namespace mss
