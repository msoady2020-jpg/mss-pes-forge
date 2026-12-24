#include "mss/pes_bin.h"
#include "mss/util.h"
#include "mss/zlib_util.h"

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace mss::pesbin {

const char* kindName(Kind k) { return k == Kind::Esys ? "ESYS" : "raw"; }

// ---------------------------------------------------------------- helpers

static uint32_t rd32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
static uint16_t rd16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

static bool readAll(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  std::streamoff n = f.tellg();
  if (n < 0) return false;
  f.seekg(0, std::ios::beg);
  out.resize(static_cast<size_t>(n));
  if (n > 0) f.read(reinterpret_cast<char*>(out.data()), n);
  return static_cast<bool>(f) || f.eof();
}

bool isEsys(const std::vector<uint8_t>& bytes) {
  if (bytes.size() < kEsysHeaderSize) return false;
  if (rd32(bytes.data()) != kEsysMagic) return false;
  return bytes[4] == 'E' && bytes[5] == 'S' && bytes[6] == 'Y' && bytes[7] == 'S';
}

// ---------------------------------------------------------------- read

bool readBin(const std::string& path, BinFile& out, std::string& err) {
  out = BinFile();
  std::vector<uint8_t> bytes;
  if (!readAll(path, bytes)) {
    err = "cannot read file: " + path;
    return false;
  }
  out.info.fileSize = bytes.size();

  if (!isEsys(bytes)) {
    // Stored raw. Files like TeamColor.bin and data_st_list.bin live in the same folder as the
    // containers, so this branch is normal, not an error.
    out.info.kind = Kind::Raw;
    out.info.storedSize = static_cast<uint32_t>(bytes.size());
    out.info.declaredSize = static_cast<uint32_t>(bytes.size());
    out.info.payloadSize = static_cast<uint32_t>(bytes.size());
    out.info.inflateOk = true;
    out.payload = std::move(bytes);
    return true;
  }

  out.info.kind = Kind::Esys;
  out.info.storedSize = rd32(bytes.data() + 8);
  out.info.declaredSize = rd32(bytes.data() + 0x0C);
  const size_t streamSize = bytes.size() - kEsysHeaderSize;
  if (out.info.storedSize != streamSize) {
    char b[160];
    std::snprintf(b, sizeof(b),
                  "header 0x08 says the stream is %u bytes but the file holds %zu after the 16-byte "
                  "header", out.info.storedSize, streamSize);
    out.info.problems.push_back(b);
  }
  std::vector<uint8_t> stream(bytes.begin() + kEsysHeaderSize, bytes.end());
  std::vector<uint8_t> payload;
  std::string zerr;
  size_t trailing = 0;
  if (!zlibInflateStrict(stream, payload, trailing, zerr)) {
    out.info.problems.push_back("zlib inflate failed: " + zerr);
    out.info.inflateOk = false;
    out.info.payloadSize = 0;
    return true;  // readable file, broken stream: the caller reports the problem
  }
  out.info.payloadSize = static_cast<uint32_t>(payload.size());
  out.info.trailingBytes = static_cast<uint32_t>(trailing);
  if (trailing != 0) {
    char b[160];
    std::snprintf(b, sizeof(b),
                  "the zlib stream ends %zu bytes before the end of the file; a loader that expects "
                  "the stream to fill the file may reject it", trailing);
    out.info.problems.push_back(b);
  }
  out.info.inflateOk = (payload.size() == out.info.declaredSize);
  if (!out.info.inflateOk) {
    char b[160];
    std::snprintf(b, sizeof(b), "header 0x0C says %u bytes but the stream inflates to %zu",
                  out.info.declaredSize, payload.size());
    out.info.problems.push_back(b);
  }
  out.payload = std::move(payload);
  return true;
}

// ---------------------------------------------------------------- write

std::vector<uint8_t> buildEsys(const std::vector<uint8_t>& payload, std::string* err) {
  std::vector<uint8_t> stream;
  std::string zerr;
  if (!zlibDeflate(payload, stream, zerr)) {
    if (err) *err = zerr;
    return {};
  }
  std::vector<uint8_t> out;
  out.reserve(kEsysHeaderSize + stream.size());
  const uint32_t magic = kEsysMagic;
  auto push32 = [&out](uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
  };
  push32(magic);
  out.push_back('E'); out.push_back('S'); out.push_back('Y'); out.push_back('S');
  push32(static_cast<uint32_t>(stream.size()));       // 0x08 stored size = file size - 16
  push32(static_cast<uint32_t>(payload.size()));      // 0x0C uncompressed size
  out.insert(out.end(), stream.begin(), stream.end());
  return out;
}

bool writeBin(const std::string& path, const std::vector<uint8_t>& payload, std::string& err) {
  std::string berr;
  std::vector<uint8_t> bytes = buildEsys(payload, &berr);
  if (bytes.empty() && !payload.empty()) {
    err = berr.empty() ? "zlib deflate failed" : berr;
    return false;
  }
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) { err = "cannot write file: " + path; return false; }
  if (!bytes.empty()) f.write(reinterpret_cast<const char*>(bytes.data()),
                              static_cast<std::streamsize>(bytes.size()));
  if (!f) { err = "write failed: " + path; return false; }
  return true;
}

// ---------------------------------------------------------------- report

std::string describeBin(const std::string& path, const BinFile& bin) {
  const ContainerInfo& i = bin.info;
  std::string s;
  char b[512];
  s += path + "\n";
  std::snprintf(b, sizeof(b), "  kind:          %s%s\n",
                kindName(i.kind), i.kind == Kind::Esys ? " container (00 10 81 57 + \"ESYS\")"
                                                       : " (no ESYS header, stored as-is)");
  s += b;
  std::snprintf(b, sizeof(b), "  file size:     %llu\n", static_cast<unsigned long long>(i.fileSize));
  s += b;
  if (i.kind == Kind::Esys) {
    std::snprintf(b, sizeof(b), "  stored size:   %u  (header 0x08, file size - 16 = %llu)\n",
                  i.storedSize, static_cast<unsigned long long>(i.fileSize - kEsysHeaderSize));
    s += b;
    std::snprintf(b, sizeof(b), "  declared size: %u  (header 0x0C)\n", i.declaredSize);
    s += b;
    std::snprintf(b, sizeof(b), "  inflated size: %u\n", i.payloadSize);
    s += b;
    std::snprintf(b, sizeof(b), "  inflate check: %s\n", i.inflateOk ? "OK" : "FAILED");
    s += b;
    std::snprintf(b, sizeof(b), "  stream tail:   %s\n",
                  i.trailingBytes ? (std::to_string(i.trailingBytes) + " unused bytes after the stream").c_str()
                                  : "stream ends exactly at end of file");
    s += b;
  } else {
    std::snprintf(b, sizeof(b), "  payload size:  %u\n", i.payloadSize);
    s += b;
  }
  for (const auto& p : i.problems) s += "  problem: " + p + "\n";
  return s;
}

// ---------------------------------------------------------------- schemas

// Width of a Text field is the distance to the next proven field in the same record (or to the end
// of the record for the last one). That is the largest width the data can support without reading
// into a field that is known to hold something else.
static Field txt(const char* name, uint32_t off, uint32_t w) {
  Field f; f.name = name; f.offset = off; f.width = w; f.type = FieldType::Text; return f;
}
static Field num(const char* name, uint32_t off, FieldType t) {
  Field f; f.name = name; f.offset = off; f.width = (t == FieldType::U32) ? 4u : (t == FieldType::U16 ? 2u : 1u);
  f.type = t; return f;
}
static Field rgb(const char* name, uint32_t off) {
  Field f; f.name = name; f.offset = off; f.width = 3; f.type = FieldType::Rgb; return f;
}

// Team.bin / Team4.bin — stride 1400, proven on 501 and 32 records.
static const TableSchema kTeam = {
  "Team", 1400,
  {
    num("id", 0x08, FieldType::U32),
    txt("displayName", 0x0EA, 70),
    txt("dbKey", 0x28E, 24),
    txt("code", 0x2EC, 10),
    txt("shortCode", 0x4E0, 80),
    // Per-language name slots. Only the script is provable, not the language: 0x0A4 is Greek and
    // 0x49A is Cyrillic by their character ranges, the rest are Latin script. Filled in the 81
    // country records only.
    txt("localizedName_0x05E", 0x05E, 70),
    txt("localizedName_0x0A4", 0x0A4, 70),
    txt("localizedName_0x176", 0x176, 70),
    txt("localizedName_0x1BC", 0x1BC, 70),
    txt("localizedName_0x202", 0x202, 70),
    txt("localizedName_0x248", 0x248, 70),
    txt("localizedName_0x2A6", 0x2A6, 70),
    txt("localizedName_0x2F6", 0x2F6, 140),
    txt("localizedName_0x382", 0x382, 140),
    txt("localizedName_0x40E", 0x40E, 70),
    txt("localizedName_0x454", 0x454, 70),
    txt("localizedName_0x49A", 0x49A, 70),
    txt("localizedName_0x530", 0x530, 72),
  }
};

// Player.bin / Player4.bin — stride 192, proven on 12333 and 948 records.
static const TableSchema kPlayer = {
  "Player", 192,
  {
    num("id", 0x08, FieldType::U32),
    txt("nameJapanese", 0x34, 46),
    txt("nameShort", 0x62, 46),
    txt("nameFull", 0x90, 46),
  }
};

// PlayerAssignment.bin — stride 16, proven on 12603 records; playerId/teamId are foreign keys into
// Player.bin and Team.bin (every value is a member of those id sets).
static const TableSchema kPlayerAssignment = {
  "PlayerAssignment", 16,
  {
    num("rowIndex", 0x00, FieldType::U32),
    num("playerId", 0x04, FieldType::U32),
    num("teamId", 0x08, FieldType::U32),
  }
};

// Coach.bin — stride 108, proven on 501 records.
static const TableSchema kCoach = {
  "Coach", 108,
  {
    num("id", 0x00, FieldType::U32),
    txt("nameJapanese", 0x10, 46),
    txt("nameLatin", 0x3E, 46),
  }
};

// Country.bin — stride 1348, proven on 220 records. No id field could be proven.
static const TableSchema kCountry = {
  "Country", 1348,
  {
    txt("nameJapanese", 0x04E, 70),
    txt("localizedName_0x094", 0x094, 70),
    txt("localizedName_0x0DA", 0x0DA, 70),
    txt("localizedName_0x120", 0x120, 70),
    txt("localizedName_0x166", 0x166, 70),
    txt("localizedName_0x1AC", 0x1AC, 70),
    txt("localizedName_0x1F2", 0x1F2, 70),
    txt("localizedName_0x238", 0x238, 70),
    txt("localizedName_0x27E", 0x27E, 70),
    txt("code", 0x2C4, 10),
    txt("localizedName_0x2CE", 0x2CE, 140),
    txt("localizedName_0x35A", 0x35A, 140),
    txt("localizedName_0x3E6", 0x3E6, 70),
    txt("localizedName_0x42C", 0x42C, 70),   // Greek script
    txt("localizedName_0x472", 0x472, 70),   // Cyrillic script
    txt("localizedName_0x4B8", 0x4B8, 140),
  }
};

// Competition.bin — stride 32, proven on 61 records.
static const TableSchema kCompetition = {
  "Competition", 32,
  { txt("key", 0x04, 28) }
};

// CompetitionRegulation.bin — stride 148, proven on 153 records.
static const TableSchema kCompetitionRegulation = {
  "CompetitionRegulation", 148,
  {
    num("id", 0x02, FieldType::U16),
    txt("competitionKey", 0x10, 32),
    txt("name", 0x30, 100),
  }
};

// Ball.bin — stride 140, proven on 38 records.
static const TableSchema kBall = {
  "Ball", 140,
  {
    num("index", 0x00, FieldType::U16),
    num("id", 0x02, FieldType::U16),
    txt("name", 0x04, 136),
  }
};

// TeamColor.bin — raw (no ESYS header), stride 16, proven on 516 records.
static const TableSchema kTeamColor = {
  "TeamColor", 16,
  {
    num("teamId", 0x00, FieldType::U16),
    num("colourCount", 0x02, FieldType::U16),
    rgb("colour0", 0x04),
    rgb("colour1", 0x07),
    rgb("colour2", 0x0A),
    rgb("colour3", 0x0D),
  }
};

// data_st_list.bin — raw, 16 little-endian u32 stadium ids.
static const TableSchema kStadiumList = {
  "StadiumIdList", 4,
  { num("stadiumId", 0x00, FieldType::U32) }
};

static std::string baseName(const std::string& path) {
  size_t slash = path.find_last_of("/\\");
  std::string n = (slash == std::string::npos) ? path : path.substr(slash + 1);
  if (n.size() > 4 && n.compare(n.size() - 4, 4, ".bin") == 0) n = n.substr(0, n.size() - 4);
  while (!n.empty() && n.back() >= '0' && n.back() <= '9') n.pop_back();
  return n;
}

const TableSchema* schemaFor(const std::string& fileName) {
  const std::string n = baseName(fileName);
  if (n == "Team") return &kTeam;
  if (n == "Player") return &kPlayer;
  if (n == "PlayerAssignment") return &kPlayerAssignment;
  if (n == "Coach") return &kCoach;
  if (n == "Country") return &kCountry;
  if (n == "Competition") return &kCompetition;
  if (n == "CompetitionRegulation") return &kCompetitionRegulation;
  if (n == "Ball") return &kBall;
  if (n == "TeamColor") return &kTeamColor;
  if (n == "data_st_list") return &kStadiumList;
  return nullptr;
}

// ---------------------------------------------------------------- decode

static std::string textCell(const uint8_t* rec, const Field& f) {
  const uint8_t* p = rec + f.offset;
  size_t len = 0;
  while (len < f.width && p[len] != 0) ++len;
  std::string s(reinterpret_cast<const char*>(p), len);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
  return s;
}

static std::string numCell(const uint8_t* rec, const Field& f) {
  const uint8_t* p = rec + f.offset;
  uint32_t v = 0;
  if (f.type == FieldType::U8) v = p[0];
  else if (f.type == FieldType::U16) v = rd16(p);
  else v = rd32(p);
  return std::to_string(v);
}

static std::string rgbCell(const uint8_t* rec, const Field& f) {
  const uint8_t* p = rec + f.offset;
  char b[16];
  std::snprintf(b, sizeof(b), "#%02X%02X%02X", p[0], p[1], p[2]);
  return b;
}

bool decodeTable(const BinFile& bin, const std::string& fileName, Table& out, std::string& err,
                 const std::string& tableHint) {
  out = Table();
  out.fileName = fileName;
  const TableSchema* schema = schemaFor(fileName);
  if (!schema && !tableHint.empty()) schema = schemaFor(tableHint);
  if (!schema) {
    err = "no proven record layout for " + baseName(fileName) +
          " (see docs/PES_DB_AR.md: not every file in pesdb has been decoded; "
          "pass --table <Team|Player|...> to say which layout to use)";
    out.problems.push_back(err);
    return false;
  }
  out.table = schema->table;
  out.stride = schema->stride;
  out.fields = schema->fields;
  const size_t size = bin.payload.size();
  if (size < schema->stride) {
    err = fileName + ": payload is " + std::to_string(size) + " bytes, smaller than one " +
          std::to_string(schema->stride) + "-byte record";
    out.problems.push_back(err);
    return false;
  }
  const size_t count = size / schema->stride;
  const size_t rest = size % schema->stride;
  if (rest != 0) {
    out.problems.push_back(fileName + ": payload " + std::to_string(size) +
                           " is not a multiple of the proven stride " +
                           std::to_string(schema->stride) + " (remainder " +
                           std::to_string(rest) + "); decoding " + std::to_string(count) +
                           " whole records and ignoring the tail");
  }
  out.recordCount = static_cast<uint32_t>(count);
  out.rows.reserve(count);
  for (size_t r = 0; r < count; ++r) {
    const uint8_t* rec = bin.payload.data() + r * schema->stride;
    std::vector<std::string> row;
    row.reserve(schema->fields.size());
    for (const Field& f : schema->fields) {
      if (f.offset + f.width > schema->stride) {
        out.problems.push_back("field " + f.name + " runs past the end of the record");
        row.push_back(std::string());
        continue;
      }
      switch (f.type) {
        case FieldType::Text: row.push_back(textCell(rec, f)); break;
        case FieldType::Rgb:  row.push_back(rgbCell(rec, f)); break;
        default:              row.push_back(numCell(rec, f)); break;
      }
    }
    out.rows.push_back(std::move(row));
  }
  out.decoded = true;
  return true;
}

// ---------------------------------------------------------------- write back / edit

bool writeBinFile(const std::string& path, const BinFile& bin, std::string& err) {
  if (bin.info.kind == Kind::Raw) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) { err = "cannot write file: " + path; return false; }
    if (!bin.payload.empty())
      f.write(reinterpret_cast<const char*>(bin.payload.data()),
              static_cast<std::streamsize>(bin.payload.size()));
    if (!f) { err = "write failed: " + path; return false; }
    return true;
  }
  return writeBin(path, bin.payload, err);
}

long findRecord(const Table& table, const std::string& fieldName, const std::string& value) {
  size_t idx = table.fields.size();
  for (size_t i = 0; i < table.fields.size(); ++i)
    if (table.fields[i].name == fieldName) idx = i;
  if (idx == table.fields.size()) return -1;
  for (size_t r = 0; r < table.rows.size(); ++r)
    if (table.rows[r][idx] == value) return static_cast<long>(r);
  return -1;
}

static bool parseUnsigned(const std::string& s, unsigned long long max, unsigned long long& out) {
  if (s.empty()) return false;
  for (char c : s) if (c < '0' || c > '9') return false;
  errno = 0;
  char* end = nullptr;
  unsigned long long v = std::strtoull(s.c_str(), &end, 10);
  if (errno != 0 || end == s.c_str() || *end != '\0' || v > max) return false;
  out = v;
  return true;
}

bool editField(std::vector<uint8_t>& payload, const std::string& fileName, uint32_t recordIndex,
               const std::string& fieldName, const std::string& value, uint32_t& bytesChanged,
               std::string& err, const std::string& tableHint) {
  bytesChanged = 0;
  const TableSchema* schema = schemaFor(fileName);
  if (!schema && !tableHint.empty()) schema = schemaFor(tableHint);
  if (!schema) {
    err = "no proven record layout for " + baseName(fileName) + ", so nothing here knows which "
          "bytes a field edit would have to touch";
    return false;
  }
  const Field* field = nullptr;
  for (const Field& f : schema->fields) if (f.name == fieldName) field = &f;
  if (!field) {
    err = baseName(fileName) + " has no proven field named '" + fieldName + "'";
    return false;
  }
  const size_t need = (static_cast<size_t>(recordIndex) + 1) * schema->stride;
  if (need > payload.size()) {
    err = "record " + std::to_string(recordIndex) + " is out of range: the payload holds " +
          std::to_string(payload.size() / schema->stride) + " records of " +
          std::to_string(schema->stride) + " bytes";
    return false;
  }
  uint8_t* base = payload.data() + static_cast<size_t>(recordIndex) * schema->stride;
  uint8_t* p = base + field->offset;

  if (field->type == FieldType::Text) {
    if (value.size() > field->width) {
      err = "value is " + std::to_string(value.size()) + " bytes but field '" + field->name +
            "' holds at most " + std::to_string(field->width);
      return false;
    }
    for (uint32_t i = 0; i < field->width; ++i) {
      const uint8_t want = (i < value.size()) ? static_cast<uint8_t>(value[i]) : 0;
      if (p[i] != want) { p[i] = want; ++bytesChanged; }
    }
    return true;
  }
  if (field->type == FieldType::Rgb) {
    if (value.size() != 7 || value[0] != '#') {
      err = "colour field '" + field->name + "' takes #RRGGBB, got '" + value + "'";
      return false;
    }
    for (int i = 0; i < 3; ++i) {
      const std::string hex = value.substr(1 + i * 2, 2);
      unsigned v = 0;
      for (char c : hex) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) {
          err = "colour field '" + field->name + "' takes #RRGGBB, got '" + value + "'";
          return false;
        }
        v = v * 16 + static_cast<unsigned>(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
      }
      const uint8_t want = static_cast<uint8_t>(v);
      if (p[i] != want) { p[i] = want; ++bytesChanged; }
    }
    return true;
  }
  unsigned long long max = field->type == FieldType::U8 ? 0xFFu
                          : field->type == FieldType::U16 ? 0xFFFFu : 0xFFFFFFFFull;
  unsigned long long v = 0;
  if (!parseUnsigned(value, max, v)) {
    err = "field '" + field->name + "' is numeric and takes a whole number 0.." + std::to_string(max) +
          ", got '" + value + "'";
    return false;
  }
  const uint32_t width = field->width;
  for (uint32_t i = 0; i < width; ++i) {
    const uint8_t want = static_cast<uint8_t>((v >> (8 * i)) & 0xFF);
    if (p[i] != want) { p[i] = want; ++bytesChanged; }
  }
  return true;
}

// ---------------------------------------------------------------- json

std::string tableToJson(const Table& table, const ContainerInfo& info) {
  std::string j;
  j.reserve(256 + table.rows.size() * 96);
  j += "{\n";
  j += "  \"file\": \"" + jsonEscape(table.fileName) + "\",\n";
  j += "  \"container\": {\n";
  j += "    \"kind\": \"" + std::string(kindName(info.kind)) + "\",\n";
  j += "    \"fileSize\": " + std::to_string(info.fileSize) + ",\n";
  j += "    \"storedSize\": " + std::to_string(info.storedSize) + ",\n";
  j += "    \"declaredSize\": " + std::to_string(info.declaredSize) + ",\n";
  j += "    \"payloadSize\": " + std::to_string(info.payloadSize) + ",\n";
  j += "    \"trailingBytes\": " + std::to_string(info.trailingBytes) + ",\n";
  j += std::string("    \"inflateOk\": ") + (info.inflateOk ? "true" : "false") + ",\n";
  j += "    \"problems\": [";
  for (size_t i = 0; i < info.problems.size(); ++i) {
    j += (i ? ", " : "") + std::string("\"") + jsonEscape(info.problems[i]) + "\"";
  }
  j += "]\n  },\n";
  j += "  \"table\": \"" + jsonEscape(table.table) + "\",\n";
  j += "  \"stride\": " + std::to_string(table.stride) + ",\n";
  j += "  \"recordCount\": " + std::to_string(table.recordCount) + ",\n";
  j += "  \"fields\": [\n";
  for (size_t i = 0; i < table.fields.size(); ++i) {
    const Field& f = table.fields[i];
    const char* t = f.type == FieldType::Text ? "text"
                   : f.type == FieldType::Rgb ? "rgb"
                   : f.type == FieldType::U32 ? "u32"
                   : f.type == FieldType::U16 ? "u16" : "u8";
    char b[256];
    std::snprintf(b, sizeof(b),
                  "    {\"name\": \"%s\", \"offset\": %u, \"width\": %u, \"type\": \"%s\"}%s\n",
                  jsonEscape(f.name).c_str(), f.offset, f.width, t,
                  (i + 1 < table.fields.size()) ? "," : "");
    j += b;
  }
  j += "  ],\n";
  j += "  \"records\": [\n";
  for (size_t r = 0; r < table.rows.size(); ++r) {
    j += "    {";
    for (size_t c = 0; c < table.fields.size(); ++c) {
      const Field& f = table.fields[c];
      const std::string& v = table.rows[r][c];
      j += (c ? ", " : "");
      j += "\"" + jsonEscape(f.name) + "\": ";
      const bool quoted = (f.type == FieldType::Text || f.type == FieldType::Rgb);
      if (quoted) j += "\"" + jsonEscape(v) + "\"";
      else j += (v.empty() ? "0" : v);
    }
    j += "}";
    if (r + 1 < table.rows.size()) j += ",";
    j += "\n";
  }
  j += "  ],\n";
  j += "  \"problems\": [";
  for (size_t i = 0; i < table.problems.size(); ++i) {
    j += (i ? ", " : "") + std::string("\"") + jsonEscape(table.problems[i]) + "\"";
  }
  j += "]\n}\n";
  return j;
}

} // namespace mss::pesbin
