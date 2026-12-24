#include "mss/cpk.h"
#include "mss/crilayla.h"
#include "mss/cri_utf.h"
#include "mss/util.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace mss::cri {
namespace {

constexpr uint64_t kAlign = 0x800;   // CPK blocks are 2048-byte aligned
constexpr uint64_t kMaxLoad = 1ull << 31;  // refuse to load a single entry bigger than this

bool readAt(const std::string& path, uint64_t off, size_t n, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  f.seekg(static_cast<std::streamoff>(off));
  out.assign(n, 0);
  f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(n));
  out.resize(static_cast<size_t>(f.gcount()));
  return !out.empty() || n == 0;
}

uint64_t uintOf(const UtfTable& t, size_t row, const char* col) { return t.getU64(row, col); }

// The TOC's FileOffset values are either absolute or relative to one of the archive's anchor
// offsets; CPK writers in the wild differ. CriPakTools adds min(ContentOffset, min(TocOffset,0x800))
// and kamikat's cpktools adds min(ContentOffset, TocOffset). Instead of picking one and being wrong
// on other files, score every candidate against the entries themselves: an offset that lands inside
// the file scores, and a compressed entry whose stored bytes start with "CRILAYLA" scores much more.
uint64_t detectOffsetBase(const std::string& path, uint64_t archiveSize, uint64_t contentOffset,
                          uint64_t tocOffset, const std::vector<CpkEntry>& entries) {
  std::vector<uint64_t> candidates{0};
  auto addCandidate = [&candidates](uint64_t v) {
    if (v == 0) return;
    if (std::find(candidates.begin(), candidates.end(), v) == candidates.end()) candidates.push_back(v);
  };
  addCandidate(contentOffset);
  addCandidate(tocOffset);
  addCandidate(std::min<uint64_t>(tocOffset, kAlign));
  if (contentOffset && tocOffset) addCandidate(std::min(contentOffset, tocOffset));

  const size_t sample = std::min<size_t>(entries.size(), 128);
  std::ifstream f(path, std::ios::binary);
  if (!f || sample == 0) return 0;

  long bestScore = 0;
  uint64_t bestBase = 0;
  for (uint64_t base : candidates) {
    long score = 0;
    for (size_t i = 0; i < sample; ++i) {
      const CpkEntry& e = entries[i];
      const uint64_t abs = base + e.offset;
      if (abs > archiveSize || e.fileSize > archiveSize - abs) { score -= 4; continue; }
      score += 2;
      if (e.compressed() && e.fileSize >= 8) {
        char magic[8] = {0};
        f.clear();
        f.seekg(static_cast<std::streamoff>(abs));
        f.read(magic, 8);
        if (f.gcount() == 8 && std::memcmp(magic, "CRILAYLA", 8) == 0) score += 4;
        else score -= 2;
      }
    }
    if (score > bestScore) { bestScore = score; bestBase = base; }
  }
  return bestScore > 0 ? bestBase : 0;
}

std::string csvField(const std::string& s) {
  if (s.find_first_of(",\"\n\r") == std::string::npos) return s;
  std::string o = "\"";
  for (char c : s) {
    if (c == '"') o += "\"\"";
    else o += c;
  }
  o += '"';
  return o;
}

} // namespace

std::string CpkEntry::displayName() const {
  if (!name.empty()) return name;
  char buf[32];
  std::snprintf(buf, sizeof(buf), "#%08X", id);
  return buf;
}

bool CpkArchive::looksLikeCpk(const std::string& path) {
  std::vector<uint8_t> h;
  return readAt(path, 0, 4, h) && h.size() == 4 && std::memcmp(h.data(), "CPK ", 4) == 0;
}

bool CpkArchive::entryInBounds(const CpkEntry& e) const {
  return e.offset <= archiveSize_ && e.fileSize <= archiveSize_ - e.offset;
}

bool CpkArchive::open(const std::string& path, std::string& err) {
  path_ = path;
  entries_.clear();
  offsetBase_ = 0;
  contentOffset_ = 0;
  archiveSize_ = 0;
  std::error_code ec;
  if (!fs::exists(path, ec)) { err = "file not found: " + path; return false; }
  archiveSize_ = static_cast<uint64_t>(fs::file_size(path, ec));
  if (ec) { err = "cannot read file size: " + path; return false; }
  if (archiveSize_ < 0x20) { err = "file too small to be a CPK archive (" + std::to_string(archiveSize_) + " bytes)"; return false; }

  std::vector<uint8_t> head;
  size_t headLen = static_cast<size_t>(std::min<uint64_t>(archiveSize_, 0x10000));
  if (!readAt(path, 0, headLen, head) || head.size() < 0x10) { err = "cannot read the CPK header"; return false; }
  if (std::memcmp(head.data(), "CPK ", 4) != 0) { err = "not a CPK archive (missing 'CPK ' magic)"; return false; }
  uint32_t encFlag = readLE32(&head[4]);
  if (encFlag != 0) { err = "encrypted CPK is not supported"; return false; }

  // header table at 0x10
  UtfTable hdr;
  std::string herr;
  if (!UtfTable::parse(head, 0x10, hdr, herr)) {
    // A large header table can reach past the first window; retry once with a bigger one.
    if (headLen < archiveSize_ && headLen < (1u << 20)) {
      size_t bigger = static_cast<size_t>(std::min<uint64_t>(archiveSize_, 1u << 20));
      std::vector<uint8_t> head2;
      if (readAt(path, 0, bigger, head2) && UtfTable::parse(head2, 0x10, hdr, herr)) {
        head.swap(head2);
      } else {
        err = "CPK header: " + herr;
        return false;
      }
    } else {
      err = "CPK header: " + herr;
      return false;
    }
  }
  if (hdr.rowCount() < 1) { err = "CPK header table is empty"; return false; }
  contentOffset_ = hdr.getU64(0, "ContentOffset");
  uint64_t tocOffset = hdr.getU64(0, "TocOffset");
  uint64_t tocSize = hdr.getU64(0, "TocSize");
  if (tocOffset == 0 || tocOffset == 0xFFFFFFFFFFFFFFFFull) {
    err = "CPK has no TOC (ITOC-only or unsupported layout)";
    return false;
  }
  if (tocOffset >= archiveSize_) { err = "TOC offset " + std::to_string(tocOffset) + " is outside the file"; return false; }

  // TOC packet: 16-byte packet header then @UTF. TocSize counts the packet header in some writers
  // and only the table in others, so read a little more than either reading needs.
  uint64_t want = std::max<uint64_t>(tocSize, 0x10) + 0x10 + 0x100;
  uint64_t avail = archiveSize_ - tocOffset;
  std::vector<uint8_t> tocBuf;
  if (!readAt(path, tocOffset, static_cast<size_t>(std::min<uint64_t>(want, avail)), tocBuf) || tocBuf.size() < 0x18)
    { err = "cannot read the TOC"; return false; }
  if (std::memcmp(tocBuf.data(), "TOC ", 4) != 0) { err = "TOC packet magic mismatch"; return false; }
  UtfTable toc;
  if (!UtfTable::parse(tocBuf, 0x10, toc, err)) { err = "CPK TOC: " + err; return false; }

  std::vector<CpkEntry> parsed;
  parsed.reserve(toc.rowCount());
  for (size_t r = 0; r < toc.rowCount(); ++r) {
    CpkEntry e;
    e.id = toc.hasColumn("ID") ? static_cast<uint32_t>(uintOf(toc, r, "ID")) : 0;
    e.dirId = toc.hasColumn("DirID") ? static_cast<uint32_t>(uintOf(toc, r, "DirID")) : 0;
    e.dir = toc.getStr(r, "DirName");
    e.name = toc.getStr(r, "FileName");
    e.fileSize = uintOf(toc, r, "FileSize");
    e.extractSize = toc.hasColumn("ExtractSize") ? uintOf(toc, r, "ExtractSize") : e.fileSize;
    e.offset = uintOf(toc, r, "FileOffset");   // raw value, resolved below
    parsed.push_back(std::move(e));
  }

  // Older layouts store FileOffset relative to ContentOffset; detect which base this file uses.
  uint64_t base = detectOffsetBase(path, archiveSize_, contentOffset_, tocOffset, parsed);
  offsetBase_ = base;
  for (auto& e : parsed) {
    if (base) e.offset += base;
    if (e.offset > archiveSize_) { /* kept as-is; entryInBounds() reports it */ }
  }
  entries_ = std::move(parsed);
  return true;
}

bool CpkArchive::readStored(const CpkEntry& e, std::vector<uint8_t>& out, std::string& err) const {
  out.clear();
  if (e.fileSize > kMaxLoad) { err = "entry too large to load at once"; return false; }
  if (!entryInBounds(e)) {
    err = "entry data is outside the archive (offset " + std::to_string(e.offset) + ", size " +
          std::to_string(e.fileSize) + ", file " + std::to_string(archiveSize_) + " bytes)";
    return false;
  }
  std::ifstream f(path_, std::ios::binary);
  if (!f) { err = "cannot reopen archive"; return false; }
  f.seekg(static_cast<std::streamoff>(e.offset));
  out.assign(static_cast<size_t>(e.fileSize), 0);
  f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
  if (static_cast<uint64_t>(f.gcount()) != e.fileSize) { err = "entry data truncated"; return false; }
  return true;
}

bool CpkArchive::readEntry(const CpkEntry& e, std::vector<uint8_t>& out, std::string& err) const {
  std::vector<uint8_t> stored;
  if (!readStored(e, stored, err)) return false;
  const bool crilayla = crilaylaLooksCompressed(stored.data(), stored.size());
  if (!e.compressed() && !crilayla) { out = std::move(stored); return true; }
  // A compressed entry must carry the CRILAYLA magic; a bad block is an error, never raw bytes.
  uint64_t expected = e.compressed() ? e.extractSize : 0;
  std::string derr;
  if (!crilaylaDecompress(stored.data(), stored.size(), out, derr, expected)) {
    err = "entry '" + e.fullPath() + "': " + derr;
    return false;
  }
  return true;
}

bool CpkArchive::extractEntry(const CpkEntry& e, const std::string& destPath, std::string& err) const {
  std::vector<uint8_t> data;
  if (!readEntry(e, data, err)) return false;
  fs::path p(destPath);
  if (p.has_parent_path()) fs::create_directories(p.parent_path());
  std::ofstream o(destPath, std::ios::binary | std::ios::trunc);
  if (!o) { err = "cannot write " + destPath; return false; }
  o.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return static_cast<bool>(o);
}

// ---------------- TOC export ----------------

std::string cpkTocToJson(const CpkArchive& ar) {
  std::string j = "{\n";
  j += "  \"file\": \"" + jsonEscape(ar.path()) + "\",\n";
  j += "  \"archiveSize\": " + std::to_string(ar.archiveSize()) + ",\n";
  j += "  \"contentOffset\": " + std::to_string(ar.contentOffset()) + ",\n";
  j += "  \"offsetBase\": " + std::to_string(ar.offsetBase()) + ",\n";
  size_t compressedCount = 0;
  for (auto& e : ar.entries()) if (e.compressed()) ++compressedCount;
  j += "  \"entryCount\": " + std::to_string(ar.entries().size()) + ",\n";
  j += "  \"compressedCount\": " + std::to_string(compressedCount) + ",\n";
  j += "  \"entries\": [";
  for (size_t i = 0; i < ar.entries().size(); ++i) {
    const CpkEntry& e = ar.entries()[i];
    j += i ? ",\n" : "\n";
    j += "    {\"index\": " + std::to_string(i);
    j += ", \"id\": " + std::to_string(e.id);
    j += ", \"dirId\": " + std::to_string(e.dirId);
    j += ", \"dirName\": \"" + jsonEscape(e.dir) + "\"";
    j += ", \"fileName\": \"" + jsonEscape(e.name) + "\"";
    j += ", \"path\": \"" + jsonEscape(e.fullPath()) + "\"";
    j += ", \"offset\": " + std::to_string(e.offset);
    j += ", \"fileSize\": " + std::to_string(e.fileSize);
    j += ", \"extractSize\": " + std::to_string(e.extractSize);
    j += ", \"compressed\": ";
    j += e.compressed() ? "true" : "false";
    j += ", \"inBounds\": ";
    j += ar.entryInBounds(e) ? "true" : "false";
    j += "}";
  }
  j += ar.entries().empty() ? "],\n" : "\n  ],\n";
  j += "  \"problems\": [";
  bool first = true;
  for (size_t i = 0; i < ar.entries().size(); ++i) {
    const CpkEntry& e = ar.entries()[i];
    if (ar.entryInBounds(e)) continue;
    j += first ? "\n" : ",\n";
    first = false;
    j += "    \"entry " + std::to_string(i) + " (" + jsonEscape(e.fullPath()) + ") data is outside the file\"";
  }
  j += first ? "]\n" : "\n  ]\n";
  j += "}\n";
  return j;
}

std::string cpkTocToCsv(const CpkArchive& ar) {
  std::string c = "index,id,dirId,dirName,fileName,offset,fileSize,extractSize,compressed\n";
  for (size_t i = 0; i < ar.entries().size(); ++i) {
    const CpkEntry& e = ar.entries()[i];
    c += std::to_string(i);
    c += "," + std::to_string(e.id);
    c += "," + std::to_string(e.dirId);
    c += "," + csvField(e.dir);
    c += "," + csvField(e.name);
    c += "," + std::to_string(e.offset);
    c += "," + std::to_string(e.fileSize);
    c += "," + std::to_string(e.extractSize);
    c += e.compressed() ? ",true\n" : ",false\n";
  }
  return c;
}

// ---------------- writer ----------------
static void padTo(std::vector<uint8_t>& v, uint64_t align) {
  while (v.size() % align) v.push_back(0);
}

static void appendPacketHeader(std::vector<uint8_t>& v, const char magic[4], uint32_t payloadSize) {
  v.insert(v.end(), magic, magic + 4);
  appendLE32(v, 0);            // encflag
  appendLE32(v, payloadSize); // packet size
  appendLE32(v, 0);            // reserved
}

bool writeCpk(const std::string& outCpkPath, const std::vector<CpkInputFile>& files, std::string& err) {
  return writeCpk(outCpkPath, files, CpkWriteOptions{}, err);
}

bool writeCpk(const std::string& outCpkPath, const std::vector<CpkInputFile>& files,
              const CpkWriteOptions& options, std::string& err) {
  // 1) read all payloads (keeps the writer simple; intended for addon-sized archives)
  struct Item {
    std::string dir, name;
    std::vector<uint8_t> data;    // original bytes
    std::vector<uint8_t> stored;  // bytes written into the archive (compressed or identical)
    uint64_t off = 0;
  };
  std::vector<Item> items;
  for (auto& f : files) {
    std::ifstream in(f.sourcePath, std::ios::binary);
    if (!in) { err = "cannot read " + f.sourcePath; return false; }
    Item it;
    auto pos = f.archivePath.find_last_of('/');
    it.dir = pos == std::string::npos ? "" : f.archivePath.substr(0, pos);
    it.name = pos == std::string::npos ? f.archivePath : f.archivePath.substr(pos + 1);
    it.data.assign(std::istreambuf_iterator<char>(in), {});
    it.stored = it.data;
    if (options.compress && it.data.size() >= kCrilaylaPrefixSize) {
      std::vector<uint8_t> packed;
      std::string cerr;
      if (crilaylaCompress(it.data.data(), it.data.size(), packed, cerr) && packed.size() < it.data.size())
        it.stored = std::move(packed);
    }
    items.push_back(std::move(it));
  }
  // 2) layout: header packet @0 (occupies one 2048 block), TOC @0x800, content after TOC
  std::vector<UtfColumnDef> tocCols{{"DirName", UtfType::Str}, {"FileName", UtfType::Str},
                                    {"FileOffset", UtfType::U64}, {"FileSize", UtfType::U64},
                                    {"ExtractSize", UtfType::U64}};
  const uint64_t tocOffset = kAlign;
  auto buildToc = [&](std::vector<std::vector<UtfValue>>& rows) {
    rows.clear();
    for (auto& it : items) {
      const uint64_t writtenOffset = options.relativeOffsets ? (it.off - tocOffset) : it.off;
      rows.push_back({UtfValue{0, it.dir}, UtfValue{0, it.name}, UtfValue{writtenOffset, ""},
                      UtfValue{it.stored.size(), ""}, UtfValue{it.data.size(), ""}});
    }
  };
  // TOC size depends on offsets only through fixed-width fields, so one dry-run is enough.
  std::vector<std::vector<UtfValue>> rows;
  buildToc(rows);
  auto tocUtf = buildUtfTable("CpkTocInfo", tocCols, rows);
  uint64_t tocBytes = 0x10 + tocUtf.size();
  uint64_t contentOffset = tocOffset + ((tocBytes + kAlign - 1) / kAlign) * kAlign;
  uint64_t cursor = contentOffset;
  for (auto& it : items) {
    it.off = cursor;
    cursor += it.stored.size();
    cursor = (cursor + kAlign - 1) / kAlign * kAlign;
  }
  uint64_t total = cursor;
  buildToc(rows);
  tocUtf = buildUtfTable("CpkTocInfo", tocCols, rows);

  std::vector<UtfColumnDef> hdrCols{{"ContentOffset", UtfType::U64}, {"ContentSize", UtfType::U64},
                                    {"TocOffset", UtfType::U64}, {"TocSize", UtfType::U64},
                                    {"Files", UtfType::U32}};
  std::vector<std::vector<UtfValue>> hdrRows{{UtfValue{contentOffset, ""}, UtfValue{total - contentOffset, ""},
                                              UtfValue{tocOffset, ""}, UtfValue{tocUtf.size() + 0x10, ""},
                                              UtfValue{items.size(), ""}}};
  auto hdrUtf = buildUtfTable("CpkHeader", hdrCols, hdrRows);

  std::vector<uint8_t> out;
  out.reserve(static_cast<size_t>(total));
  appendPacketHeader(out, "CPK ", static_cast<uint32_t>(hdrUtf.size()));
  out.insert(out.end(), hdrUtf.begin(), hdrUtf.end());
  padTo(out, kAlign);
  if (out.size() != tocOffset) { err = "internal layout error (header)"; return false; }
  appendPacketHeader(out, "TOC ", static_cast<uint32_t>(tocUtf.size()));
  out.insert(out.end(), tocUtf.begin(), tocUtf.end());
  padTo(out, kAlign);
  if (out.size() != contentOffset) { err = "internal layout error (toc)"; return false; }
  for (auto& it : items) {
    out.insert(out.end(), it.stored.begin(), it.stored.end());
    padTo(out, kAlign);
  }
  fs::path p(outCpkPath);
  if (p.has_parent_path()) fs::create_directories(p.parent_path());
  std::ofstream o(outCpkPath, std::ios::binary | std::ios::trunc);
  if (!o) { err = "cannot write " + outCpkPath; return false; }
  o.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
  return static_cast<bool>(o);
}

} // namespace mss::cri
