// cpktool — a tiny standalone CPK utility. No Qt, no SQLite, no OpenGL: it exists so a user with a
// metered connection and no dev tools can open a patch CPK and get a file out of it.
//
//   cpktool list    <file.cpk>
//   cpktool extract <file.cpk> <entry-path-or-prefix> <outdir>
//   cpktool info    <file.cpk>
//
// Handles stored and CRILAYLA-compressed entries. Prints plain ASCII so it is readable in any console
// codepage; paths are handled as UTF-8 (on Windows the command line is read as wide characters and
// converted, so Arabic folder names work).
#include "mss/cpk.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

void usage() {
  std::printf(
      "cpktool - read PES CRIWARE CPK archives\n"
      "\n"
      "  cpktool list    <file.cpk>                           entries, sizes and offsets\n"
      "  cpktool extract <file.cpk> <path-or-prefix> <outdir> extract matching entries\n"
      "  cpktool info    <file.cpk>                           header details\n"
      "\n"
      "A prefix matches from the start of the entry path; a bare name matches that file name\n"
      "anywhere in the archive. Use \"\" as the filter to extract everything.\n");
}

std::string human(uint64_t n) {
  char b[64];
  if (n < 1024) std::snprintf(b, sizeof(b), "%llu B", static_cast<unsigned long long>(n));
  else if (n < 1024ull * 1024) std::snprintf(b, sizeof(b), "%.1f KB", double(n) / 1024.0);
  else if (n < 1024ull * 1024 * 1024) std::snprintf(b, sizeof(b), "%.1f MB", double(n) / (1024.0 * 1024.0));
  else std::snprintf(b, sizeof(b), "%.2f GB", double(n) / (1024.0 * 1024.0 * 1024.0));
  return b;
}

bool matches(const std::string& path, const std::string& filter) {
  if (filter.empty()) return true;
  if (path == filter) return true;
  if (path.size() >= filter.size() && path.compare(0, filter.size(), filter) == 0) return true;
  const size_t slash = path.find_last_of('/');
  const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  return name == filter;
}

int cmdList(const std::string& file) {
  mss::cri::CpkArchive ar;
  std::string err;
  if (!ar.open(file, err)) { std::printf("error: %s\n", err.c_str()); return 1; }
  std::printf("%s\n", file.c_str());
  std::printf("%zu entries, archive %s\n\n", ar.entries().size(), human(ar.archiveSize()).c_str());
  std::printf("%-5s %-12s %-12s %-10s %s\n", "#", "stored", "extracted", "offset", "path");
  for (size_t i = 0; i < ar.entries().size(); ++i) {
    const auto& e = ar.entries()[i];
    std::printf("%-5zu %-12s %-12s %-10llu %s%s\n", i + 1, human(e.fileSize).c_str(),
                human(e.extractSize).c_str(), static_cast<unsigned long long>(e.offset),
                e.fullPath().c_str(), e.compressed() ? "  [compressed]" : "");
  }
  if (!ar.offsetBase()) std::printf("\noffsets are absolute\n");
  else std::printf("\noffsets are relative, base %llu\n", static_cast<unsigned long long>(ar.offsetBase()));
  return 0;
}

int cmdInfo(const std::string& file) {
  mss::cri::CpkArchive ar;
  std::string err;
  if (!ar.open(file, err)) { std::printf("error: %s\n", err.c_str()); return 1; }
  size_t compressed = 0, outside = 0;
  uint64_t totalExtract = 0;
  for (const auto& e : ar.entries()) {
    if (e.compressed()) ++compressed;
    if (!ar.entryInBounds(e)) ++outside;
    totalExtract += e.extractSize;
  }
  std::printf("%s\n", file.c_str());
  std::printf("  archive size:   %s (%llu bytes)\n", human(ar.archiveSize()).c_str(),
              static_cast<unsigned long long>(ar.archiveSize()));
  std::printf("  entries:        %zu\n", ar.entries().size());
  std::printf("  compressed:     %zu (CRILAYLA)\n", compressed);
  std::printf("  stored:         %zu\n", ar.entries().size() - compressed);
  std::printf("  content offset: %llu\n", static_cast<unsigned long long>(ar.contentOffset()));
  std::printf("  offset base:    %llu (%s)\n", static_cast<unsigned long long>(ar.offsetBase()),
              ar.offsetBase() ? "relative" : "absolute");
  std::printf("  total unpacked: %s\n", human(totalExtract).c_str());
  if (outside) std::printf("  PROBLEM: %zu entries point outside the file\n", outside);
  return outside ? 1 : 0;
}

int cmdExtract(const std::string& file, const std::string& filter, const std::string& outDir) {
  mss::cri::CpkArchive ar;
  std::string err;
  if (!ar.open(file, err)) { std::printf("error: %s\n", err.c_str()); return 1; }
  std::error_code ec;
  fs::create_directories(outDir, ec);
  size_t ok = 0, failed = 0, skipped = 0;
  for (const auto& e : ar.entries()) {
    const std::string path = e.fullPath();
    if (!matches(path, filter)) { ++skipped; continue; }
    fs::path rel(path);
    if (rel.is_absolute()) rel = rel.relative_path();
    const std::string full = (fs::path(outDir) / rel).string();
    if (full.find("..") != std::string::npos) {
      std::printf("SKIP %s (path contains ..)\n", path.c_str());
      ++failed;
      continue;
    }
    if (ar.extractEntry(e, full, err)) {
      std::printf("OK   %s (%s)\n", path.c_str(), human(e.extractSize).c_str());
      ++ok;
    } else {
      std::printf("FAIL %s: %s\n", path.c_str(), err.c_str());
      ++failed;
    }
  }
  std::printf("\nextracted=%zu failed=%zu not matched=%zu\n", ok, failed, skipped);
  if (ok == 0 && failed == 0)
    std::printf("nothing matched \"%s\". Run: cpktool list %s\n", filter.c_str(), file.c_str());
  return failed ? 1 : 0;
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
  auto utf8 = [](const wchar_t* w) {
    if (!w) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n > 0 ? n - 1 : 0), '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
  };
  std::vector<std::string> a;
  for (int i = 1; i < argc; ++i) a.push_back(utf8(argv[i]));
#else
int main(int argc, char** argv) {
  std::vector<std::string> a;
  for (int i = 1; i < argc; ++i) a.push_back(argv[i]);
#endif
  if (a.empty() || a[0] == "-h" || a[0] == "--help") { usage(); return a.empty() ? 2 : 0; }
  const std::string cmd = a[0];
  if (cmd == "list" && a.size() == 2) return cmdList(a[1]);
  if (cmd == "info" && a.size() == 2) return cmdInfo(a[1]);
  if (cmd == "extract" && a.size() == 4) return cmdExtract(a[1], a[2], a[3]);
  usage();
  return 2;
}
