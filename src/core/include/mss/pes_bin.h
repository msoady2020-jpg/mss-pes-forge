#pragma once
// PES 2017 database ".bin" files: the ESYS container and the record layouts that were proven
// against the real common/etc/pesdb folder extracted from a retail PES 2017 install.
//
// Container (verified byte-exactly on every real file in the set):
//   0x00 u32 magic 0x57811000   (bytes 00 10 81 57)
//   0x04 "ESYS"
//   0x08 u32 stored size        == file size - 16
//   0x0C u32 uncompressed size
//   0x10 zlib stream            inflates to exactly the uncompressed size
// Some files in the same folder are NOT containers (TeamColor.bin, data_st_list.bin,
// StadiumEditParam.bin, Competition4.bin) and are stored raw. readBin() detects both cases from
// the bytes; it never assumes.
//
// Record layouts (stride + field offsets) are in the schema table below. Each offset there was
// proven from the data itself; see docs/PES_DB_AR.md for the evidence and for the list of things
// that could NOT be proven. Fields that were not proven are not named here and are not dumped.
//
// Write path: buildEsys() produces a container the game can load. The acceptance test is not byte
// identity with the original file, it is: the stream inflates to exactly the payload that went in,
// both size fields are correct, and a strict inflater consumes the stream to its last byte with
// nothing left over. All three are tested (testEsysWriterAcceptance, testPesEditRoundTrip).
// Our stream is smaller or larger than the game's for the same payload (the game's compressor is not
// stock zlib: zlib -6/-9 is 2-25% larger on these files). That is expected and harmless, because a
// zlib stream carries its own structure and any inflater accepts it; only the payload has to match.
#include <cstdint>
#include <string>
#include <vector>

namespace mss::pesbin {

// ---------------------------------------------------------------- container

constexpr uint32_t kEsysMagic = 0x57811000u;   // little-endian 00 10 81 57
constexpr size_t   kEsysHeaderSize = 16;

enum class Kind { Raw, Esys };

const char* kindName(Kind k);

struct ContainerInfo {
  Kind kind = Kind::Raw;
  uint64_t fileSize = 0;        // bytes on disk
  uint32_t storedSize = 0;      // header 0x08 for ESYS, fileSize for raw
  uint32_t declaredSize = 0;    // header 0x0C for ESYS, fileSize for raw
  uint32_t payloadSize = 0;     // bytes actually obtained (after inflate, or raw)
  uint32_t trailingBytes = 0;   // bytes left after the zlib stream ended (0 on every real file)
  bool inflateOk = false;       // payloadSize == declaredSize
  std::vector<std::string> problems;  // header lies / inflate failure, never silently ignored
};

struct BinFile {
  ContainerInfo info;
  std::vector<uint8_t> payload;  // inflated (ESYS) or file bytes (raw)
};

bool isEsys(const std::vector<uint8_t>& bytes);

// Reads a .bin file of either kind. Returns false only when the file cannot be read at all; a
// container whose header disagrees with its bytes still returns true with problems listed, so the
// caller can show what is wrong instead of a bare "cannot read".
bool readBin(const std::string& path, BinFile& out, std::string& err);

// Builds a complete ESYS file (16-byte header + zlib stream) around a payload.
std::vector<uint8_t> buildEsys(const std::vector<uint8_t>& payload, std::string* err = nullptr);

// Writes payload to path as an ESYS container. The payload round-trips byte-exactly through
// readBin(); the compressed bytes are not required to match any original file.
bool writeBin(const std::string& path, const std::vector<uint8_t>& payload, std::string& err);

// Writes a BinFile back keeping the kind it was read as: an ESYS file stays a container, a raw file
// stays raw. Never wraps a raw file (TeamColor.bin, data_st_list.bin) in a container.
bool writeBinFile(const std::string& path, const BinFile& bin, std::string& err);

// Human-readable report used by "mss_cli bin-info".
std::string describeBin(const std::string& path, const BinFile& bin);

// ---------------------------------------------------------------- records

enum class FieldType { U8, U16, U32, Text, Rgb };

struct Field {
  std::string name;    // proven name only; never a guess
  uint32_t offset = 0; // from the start of the record
  uint32_t width = 0;  // bytes
  FieldType type = FieldType::U8;
};

struct TableSchema {
  std::string table;              // logical table name, e.g. "Team"
  uint32_t stride = 0;            // proven record stride
  std::vector<Field> fields;      // proven fields only
};

struct Table {
  std::string fileName;
  std::string table;
  bool decoded = false;
  uint32_t stride = 0;
  uint32_t recordCount = 0;
  std::vector<Field> fields;
  std::vector<std::vector<std::string>> rows;  // one cell per field, already stringified
  std::vector<std::string> problems;
};

// Schema for a file name such as "Team.bin", "Team4.bin", "Player4.bin". Digits before ".bin" are
// stripped: the 1..6 variants carry the same layout (proven for Team4 and Player4). Returns nullptr
// for files whose layout was not proven.
const TableSchema* schemaFor(const std::string& fileName);

// Decodes bin.payload using the schema for fileName. Returns false when there is no proven schema
// or the payload cannot hold whole records; problems carry the reason. tableHint is used when the
// file name does not resolve (an edited copy saved under another name), e.g. "Team" or "Player".
bool decodeTable(const BinFile& bin, const std::string& fileName, Table& out, std::string& err,
                 const std::string& tableHint = std::string());

// {"file":..., "container":{...}, "table":..., "stride":..., "recordCount":..., "fields":[...],
//  "records":[{...}], "problems":[...]}
std::string tableToJson(const Table& table, const ContainerInfo& info);

// ---------------------------------------------------------------- editing

// Index of the first record whose named field equals value, or -1 when the field is unknown or no
// record matches. Used to select a record by id instead of by row number.
long findRecord(const Table& table, const std::string& fieldName, const std::string& value);

// Applies one field edit to a payload in place, using the proven layout for fileName.
// Refuses, with a message and without touching a byte, when: the file has no proven layout, the
// record index is out of range, the field is not a proven field, a text value does not fit the field
// width, or a numeric value does not parse or does not fit the field type. bytesChanged reports how
// many payload bytes actually changed value, so a no-op edit is visible as 0.
bool editField(std::vector<uint8_t>& payload, const std::string& fileName, uint32_t recordIndex,
               const std::string& fieldName, const std::string& value, uint32_t& bytesChanged,
               std::string& err, const std::string& tableHint = std::string());

} // namespace mss::pesbin
