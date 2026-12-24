#pragma once
// CRIWARE "@UTF" table reader/writer (used inside CPK archives).
// Layout (big endian, offsets relative to the byte after the 8-byte table header):
//   "@UTF" | u32 table_size | u32 rows_off | u32 strings_off | u32 data_off |
//   u32 name | u16 num_columns | u16 row_length | u32 num_rows | schema | rows | strings | data
// Column flags: high nibble = storage (0x10 none, 0x30 constant, 0x50 per-row),
//               low nibble  = type (0x00/01 u8, 02/03 u16, 04/05 u32, 06/07 u64, 08 float, 0A string, 0B blob).
#include <cstdint>
#include <string>
#include <vector>

namespace mss::cri {

enum class UtfType : uint8_t { U8 = 0x00, U16 = 0x02, U32 = 0x04, U64 = 0x06, F32 = 0x08, Str = 0x0A, Blob = 0x0B };

struct UtfCell {
  UtfType type = UtfType::U32;
  uint64_t u = 0;          // integer value (or blob offset)
  double f = 0.0;          // float value
  std::string s;           // string value
  uint32_t blobSize = 0;   // blob length
  bool present = false;    // false when storage = none/zero
};

class UtfTable {
public:
  // Parses a table starting at `base` in `buf`. `consumed` receives total bytes used.
  static bool parse(const std::vector<uint8_t>& buf, size_t base, UtfTable& out, std::string& err);

  const std::string& name() const { return name_; }
  size_t rowCount() const { return rows_.size(); }
  const std::vector<std::string>& columnNames() const { return colNames_; }
  bool hasColumn(const std::string& col) const;
  // Integer value of a cell (0 when absent or not an integer column).
  uint64_t getU64(size_t row, const std::string& col) const;
  std::string getStr(size_t row, const std::string& col) const;
  const UtfCell* cell(size_t row, const std::string& col) const;

private:
  std::string name_;
  std::vector<std::string> colNames_;
  std::vector<std::vector<UtfCell>> rows_;   // rows_[r][c]
  int colIndex(const std::string& col) const;
};

// Writer: single table, columns of U32/U64/Str, per-row storage.
struct UtfColumnDef { std::string name; UtfType type; };
struct UtfValue { uint64_t u = 0; std::string s; };
std::vector<uint8_t> buildUtfTable(const std::string& tableName,
                                   const std::vector<UtfColumnDef>& cols,
                                   const std::vector<std::vector<UtfValue>>& rows);

// Little helpers for binary packets.
uint16_t readBE16(const uint8_t* p);
uint32_t readBE32(const uint8_t* p);
uint64_t readBE64(const uint8_t* p);
uint32_t readLE32(const uint8_t* p);
void appendBE32(std::vector<uint8_t>& v, uint32_t x);
void appendBE64(std::vector<uint8_t>& v, uint64_t x);
void appendLE32(std::vector<uint8_t>& v, uint32_t x);

} // namespace mss::cri
