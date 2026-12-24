#pragma once
// CRIWARE CPK archive reader/writer (the container used by PES 2017 DT*.cpk and download/*.cpk).
//
// Read path: header "CPK " -> @UTF header table -> "TOC " -> @UTF file table (ID, DirID, DirName,
//            FileName, FileSize, ExtractSize, FileOffset). Only the tables are read up front; file
//            data is read on demand. CRILAYLA-compressed entries are decompressed on extraction
//            (see mss/crilayla.h).
// Write path: produces a CPK with a TOC, either storing entries as they are or CRILAYLA-compressing
//             them. Verified by round-trip tests in this project, NOT by loading it in the game —
//             always test on a copy of the game first.
//
// Known limits (reported as errors, never silently ignored):
//   * Encrypted CPKs (encflag) are rejected.
//   * CPKs whose TOC lives only in an ITOC/ETOC/GTOC table (no "TOC " packet) are rejected.
//   * TOC rows without a FileName column are readable (they are listed by ID), but they cannot be
//     extracted to a file whose name we would have to invent.
//   * The TOC's FileOffset values are read as absolute, or relative to ContentOffset / TocOffset /
//     min(ContentOffset, TocOffset) — the base is detected from the entries themselves and reported
//     through offsetBase(). Nothing here has been checked against a real PES 2017 archive yet.
#include <cstdint>
#include <string>
#include <vector>

namespace mss::cri {

struct CpkEntry {
  uint32_t id = 0;          // TOC "ID" column (0 when absent)
  uint32_t dirId = 0;       // TOC "DirID" column (0 when absent)
  std::string dir;          // DirName (may be empty)
  std::string name;         // FileName (may be empty when the archive has no file names)
  uint64_t offset = 0;      // absolute offset of the stored data in the .cpk file
  uint64_t fileSize = 0;    // stored size (compressed size for CRILAYLA entries)
  uint64_t extractSize = 0; // size after decompression
  bool compressed() const { return extractSize > fileSize; }
  // Name to show when the archive stores no file name for this entry.
  std::string displayName() const;
  std::string fullPath() const { return dir.empty() ? displayName() : dir + "/" + displayName(); }
};

class CpkArchive {
public:
  bool open(const std::string& path, std::string& err);
  const std::string& path() const { return path_; }
  const std::vector<CpkEntry>& entries() const { return entries_; }
  uint64_t archiveSize() const { return archiveSize_; }
  uint64_t contentOffset() const { return contentOffset_; }
  // Base added to the TOC FileOffset values (0 = the offsets are absolute).
  uint64_t offsetBase() const { return offsetBase_; }
  // True when the entry's stored bytes lie inside the file.
  bool entryInBounds(const CpkEntry& e) const;
  // Reads the stored (still compressed) bytes of an entry.
  bool readStored(const CpkEntry& e, std::vector<uint8_t>& out, std::string& err) const;
  // Reads the real bytes of an entry: CRILAYLA entries are decompressed, the rest are copied.
  bool readEntry(const CpkEntry& e, std::vector<uint8_t>& out, std::string& err) const;
  bool extractEntry(const CpkEntry& e, const std::string& destPath, std::string& err) const;
  static bool looksLikeCpk(const std::string& path);

private:
  std::string path_;
  uint64_t archiveSize_ = 0;
  uint64_t contentOffset_ = 0;
  uint64_t offsetBase_ = 0;
  std::vector<CpkEntry> entries_;
};

struct CpkInputFile { std::string archivePath; std::string sourcePath; };

struct CpkWriteOptions {
  // Store entries CRILAYLA-compressed when that makes them smaller (needs >= 0x100 bytes each).
  bool compress = false;
  // Write TOC FileOffset values relative to TocOffset instead of absolute. Real CPK writers do this;
  // it exists so the reader's offset detection can be tested against that layout.
  bool relativeOffsets = false;
};

// Builds a CPK from files on disk. archivePath uses '/' separators.
bool writeCpk(const std::string& outCpkPath, const std::vector<CpkInputFile>& files, std::string& err);
bool writeCpk(const std::string& outCpkPath, const std::vector<CpkInputFile>& files,
              const CpkWriteOptions& options, std::string& err);

// Table of contents as JSON / CSV, for the "cpk-toc" CLI command and for diagnostics.
std::string cpkTocToJson(const CpkArchive& archive);
std::string cpkTocToCsv(const CpkArchive& archive);

} // namespace mss::cri
