#include "mss/cri_utf.h"
#include <cstring>
#include <map>

namespace mss::cri {

uint16_t readBE16(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }
uint32_t readBE32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
uint64_t readBE64(const uint8_t* p) { return (uint64_t(readBE32(p)) << 32) | readBE32(p + 4); }
uint32_t readLE32(const uint8_t* p) { return (uint32_t(p[3]) << 24) | (uint32_t(p[2]) << 16) | (uint32_t(p[1]) << 8) | p[0]; }
void appendBE32(std::vector<uint8_t>& v, uint32_t x) { for (int s = 24; s >= 0; s -= 8) v.push_back(uint8_t(x >> s)); }
void appendBE64(std::vector<uint8_t>& v, uint64_t x) { appendBE32(v, uint32_t(x >> 32)); appendBE32(v, uint32_t(x)); }
void appendLE32(std::vector<uint8_t>& v, uint32_t x) { for (int s = 0; s <= 24; s += 8) v.push_back(uint8_t(x >> s)); }

static size_t typeSize(uint8_t type) {
  switch (type & 0x0F) {
    case 0x00: case 0x01: return 1;
    case 0x02: case 0x03: return 2;
    case 0x04: case 0x05: return 4;
    case 0x06: case 0x07: return 8;
    case 0x08: return 4;
    case 0x0A: return 4;
    case 0x0B: return 8;
    default: return 0;
  }
}

static bool readCell(const uint8_t* p, size_t avail, uint8_t flags, const uint8_t* strBase, size_t strSize,
                     UtfCell& c, std::string& err) {
  uint8_t type = flags & 0x0F;
  size_t sz = typeSize(type);
  if (sz == 0) { err = "unknown UTF column type"; return false; }
  if (avail < sz) { err = "UTF value out of bounds"; return false; }
  // normalise signed/unsigned pairs (0x0N and 0x0N+1 share a width)
  if (type == 0x0A) c.type = UtfType::Str;
  else if (type == 0x0B) c.type = UtfType::Blob;
  else c.type = static_cast<UtfType>(type & 0x0E);
  c.present = true;
  switch (type & 0x0F) {
    case 0x00: case 0x01: c.u = p[0]; break;
    case 0x02: case 0x03: c.u = readBE16(p); break;
    case 0x04: case 0x05: c.u = readBE32(p); break;
    case 0x06: case 0x07: c.u = readBE64(p); break;
    case 0x08: { uint32_t b = readBE32(p); float f; std::memcpy(&f, &b, 4); c.f = f; break; }
    case 0x0A: {
      uint32_t off = readBE32(p);
      if (off >= strSize) { err = "UTF string offset out of range"; return false; }
      const char* s = reinterpret_cast<const char*>(strBase + off);
      size_t maxLen = strSize - off;
      size_t len = strnlen(s, maxLen);
      c.s.assign(s, len);
      break;
    }
    case 0x0B: c.u = readBE32(p); c.blobSize = readBE32(p + 4); break;
  }
  return true;
}

bool UtfTable::parse(const std::vector<uint8_t>& buf, size_t base, UtfTable& out, std::string& err) {
  out = UtfTable{};
  if (base + 8 + 24 > buf.size()) { err = "UTF header truncated"; return false; }
  if (std::memcmp(&buf[base], "@UTF", 4) != 0) { err = "missing @UTF magic"; return false; }
  uint32_t tableSize = readBE32(&buf[base + 4]);
  if (base + 8 + tableSize > buf.size()) { err = "UTF table exceeds buffer"; return false; }
  const uint8_t* t = &buf[base + 8];
  size_t T = tableSize;
  uint32_t rowsOff = readBE32(t + 0), strOff = readBE32(t + 4), dataOff = readBE32(t + 8);
  uint32_t nameOff = readBE32(t + 12);
  uint16_t numCols = readBE16(t + 16), rowLen = readBE16(t + 18);
  uint32_t numRows = readBE32(t + 20);
  if (strOff > T || rowsOff > T || dataOff > T) { err = "UTF section offset out of range"; return false; }
  const uint8_t* strBase = t + strOff;
  size_t strSize = T - strOff;
  (void)dataOff;

  struct Col { std::string name; uint8_t flags; UtfCell constant; };
  std::vector<Col> cols;
  size_t pos = 24;
  for (uint16_t i = 0; i < numCols; ++i) {
    if (pos + 5 > T) { err = "UTF schema truncated"; return false; }
    Col c; c.flags = t[pos];
    uint32_t nOff = readBE32(t + pos + 1);
    if (nOff >= strSize) { err = "UTF column name out of range"; return false; }
    c.name.assign(reinterpret_cast<const char*>(strBase + nOff), strnlen(reinterpret_cast<const char*>(strBase + nOff), strSize - nOff));
    pos += 5;
    uint8_t storage = c.flags & 0xF0;
    if (storage == 0x30) {
      std::string e;
      if (!readCell(t + pos, T - pos, c.flags, strBase, strSize, c.constant, e)) { err = e; return false; }
      pos += typeSize(c.flags);
    } else if (storage != 0x10 && storage != 0x50) { err = "unknown UTF storage flag"; return false; }
    cols.push_back(std::move(c));
  }
  if (nameOff < strSize) out.name_.assign(reinterpret_cast<const char*>(strBase + nameOff), strnlen(reinterpret_cast<const char*>(strBase + nameOff), strSize - nameOff));

  out.colNames_.clear();
  for (auto& c : cols) out.colNames_.push_back(c.name);
  if (numRows > (1u << 24)) { err = "UTF row count implausible"; return false; }
  out.rows_.assign(numRows, std::vector<UtfCell>(cols.size()));
  for (uint32_t r = 0; r < numRows; ++r) {
    size_t rowStart = rowsOff + static_cast<size_t>(r) * rowLen;
    size_t p = rowStart;
    for (size_t ci = 0; ci < cols.size(); ++ci) {
      auto& c = cols[ci];
      uint8_t storage = c.flags & 0xF0;
      if (storage == 0x50) {
        if (p > T) { err = "UTF row out of range"; return false; }
        std::string e;
        if (!readCell(t + p, T - p, c.flags, strBase, strSize, out.rows_[r][ci], e)) { err = e; return false; }
        p += typeSize(c.flags);
      } else if (storage == 0x30) {
        out.rows_[r][ci] = c.constant;
      } else {
        out.rows_[r][ci] = UtfCell{};
      }
    }
  }
  return true;
}

int UtfTable::colIndex(const std::string& col) const {
  for (size_t i = 0; i < colNames_.size(); ++i) if (colNames_[i] == col) return static_cast<int>(i);
  return -1;
}
bool UtfTable::hasColumn(const std::string& col) const { return colIndex(col) >= 0; }
const UtfCell* UtfTable::cell(size_t row, const std::string& col) const {
  int ci = colIndex(col);
  if (ci < 0 || row >= rows_.size()) return nullptr;
  return &rows_[row][static_cast<size_t>(ci)];
}
uint64_t UtfTable::getU64(size_t row, const std::string& col) const {
  auto* c = cell(row, col); return (c && c->present) ? c->u : 0;
}
std::string UtfTable::getStr(size_t row, const std::string& col) const {
  auto* c = cell(row, col); return (c && c->present) ? c->s : std::string();
}

// ---------------- writer ----------------
namespace {
struct StrPool {
  std::vector<uint8_t> bytes{0};                 // offset 0 = empty string
  std::map<std::string, uint32_t> index{{"", 0}};
  uint32_t add(const std::string& s) {
    auto it = index.find(s);
    if (it != index.end()) return it->second;
    uint32_t off = static_cast<uint32_t>(bytes.size());
    bytes.insert(bytes.end(), s.begin(), s.end());
    bytes.push_back(0);
    index[s] = off;
    return off;
  }
};
size_t sizeOf(UtfType t) { return t == UtfType::Str ? 4 : (t == UtfType::U64 ? 8 : (t == UtfType::U16 ? 2 : 4)); }
}

std::vector<uint8_t> buildUtfTable(const std::string& tableName, const std::vector<UtfColumnDef>& cols,
                                   const std::vector<std::vector<UtfValue>>& rows) {
  StrPool pool;
  uint32_t nameOff = pool.add(tableName);
  std::vector<uint32_t> colNameOff;
  size_t rowLen = 0;
  for (auto& c : cols) { colNameOff.push_back(pool.add(c.name)); rowLen += sizeOf(c.type); }

  std::vector<uint8_t> schema;
  for (size_t i = 0; i < cols.size(); ++i) {
    schema.push_back(static_cast<uint8_t>(0x50 | (static_cast<uint8_t>(cols[i].type) & 0x0F)));
    appendBE32(schema, colNameOff[i]);
  }
  std::vector<uint8_t> rowData;
  for (auto& row : rows) {
    for (size_t i = 0; i < cols.size(); ++i) {
      const UtfValue& v = row[i];
      switch (cols[i].type) {
        case UtfType::Str: appendBE32(rowData, pool.add(v.s)); break;
        case UtfType::U64: appendBE64(rowData, v.u); break;
        case UtfType::U16: rowData.push_back(uint8_t(v.u >> 8)); rowData.push_back(uint8_t(v.u)); break;
        default: appendBE32(rowData, static_cast<uint32_t>(v.u)); break;
      }
    }
  }
  // table body (after the 8-byte "@UTF"+size header)
  std::vector<uint8_t> body;
  uint32_t rowsOff = 24 + static_cast<uint32_t>(schema.size());
  uint32_t strOff = rowsOff + static_cast<uint32_t>(rowData.size());
  uint32_t dataOff = strOff + static_cast<uint32_t>(pool.bytes.size());
  appendBE32(body, rowsOff);
  appendBE32(body, strOff);
  appendBE32(body, dataOff);
  appendBE32(body, nameOff);
  body.push_back(uint8_t(cols.size() >> 8)); body.push_back(uint8_t(cols.size()));
  body.push_back(uint8_t(rowLen >> 8)); body.push_back(uint8_t(rowLen));
  appendBE32(body, static_cast<uint32_t>(rows.size()));
  body.insert(body.end(), schema.begin(), schema.end());
  body.insert(body.end(), rowData.begin(), rowData.end());
  body.insert(body.end(), pool.bytes.begin(), pool.bytes.end());

  std::vector<uint8_t> out{'@', 'U', 'T', 'F'};
  appendBE32(out, static_cast<uint32_t>(body.size()));
  out.insert(out.end(), body.begin(), body.end());
  return out;
}

} // namespace mss::cri
