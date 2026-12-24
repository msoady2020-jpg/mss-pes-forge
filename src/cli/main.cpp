// mss_cli — headless tool for scanning, validating, packaging and installing.
// Usage:
//   mss_cli scan <gamePath>
//   mss_cli inspect <file>
//   mss_cli import-teams <teams.csv|teams.json>
//   mss_cli validate-project <db> <projectId>
//   mss_cli project-create <db> <name>
//   mss_cli project-list <db>
//   mss_cli build-addon <payloadDir> <packageDir> <name>
//   mss_cli verify-addon <packageDir>
//   mss_cli install-addon <packageDir> <gamePath> <backupDir>
//   mss_cli restore-addon <backupDir> <gamePath>
//   mss_cli cpk-toc <archive.cpk> [--json <out.json>] [--csv <out.csv>]   (table of contents)
//   mss_cli cpk-list <archive.cpk>
//   mss_cli cpk-extract <archive.cpk> <pathFilter> <outDir>              (CRILAYLA entries included)
//   mss_cli bin-info <file.bin>...                                       (ESYS container check + decoded table)
//   mss_cli db-dump --file <file.bin> --out <out.json>                   (proven fields only)
//   mss_cli db-edit --file <in.bin> --out <out.bin> --match <field>=<value> --field <name> --value <text>
#include "mss/cpk.h"
#include "mss/pes_bin.h"
#include "mss/logger.h"
#include "mss/zlib_util.h"
#include "mss/patch_package.h"
#include "mss/pes_database.h"
#include "mss/pes_scanner.h"
#include "mss/project_manager.h"
#include "mss/util.h"
#include <cstdio>
#include <iostream>
#include <cstdlib>
#include <string>
#include <vector>
using namespace mss;

static int usage() {
  std::cerr << "MSS PES FORGE CLI. See header of src/cli/main.cpp for commands.\n";
  return 2;
}

int main(int argc, char** argv) {
  Logger::setMinLevel(Logger::Level::Info);
  if (argc < 2) return usage();
  std::string cmd = argv[1];
  std::vector<std::string> a(argv + 2, argv + argc);

  if (cmd == "scan" && a.size() == 1) {
    PesGameScanner s; auto r = s.scan(a[0]);
    std::cout << r.summary();
    return r.gameFound ? 0 : 1;
  }
  if (cmd == "inspect" && a.size() == 1) {
    PesDatabaseReader rd; auto i = rd.inspect(a[0]);
    std::cout << "Kind: " << i.kind << "\nSize: " << i.fileSize << "\nReadable: " << (i.readable ? "yes" : "no") << "\n";
    for (auto& n : i.notes) std::cout << "  - " << n << "\n";
    return 0;
  }
  if (cmd == "import-teams" && a.size() == 1) {
    PesDatabaseReader rd; std::vector<Team> teams; std::vector<std::string> errs;
    bool ok = a[0].size() > 5 && a[0].substr(a[0].size() - 5) == ".json"
                ? rd.importTeamsJson(a[0], teams, errs) : rd.importTeamsCsv(a[0], teams, errs);
    for (auto& t : teams) {
      std::cout << "Team " << t.id << " " << t.name << " (" << t.players.size() << " players)\n";
      for (auto& i : validateTeam(t)) std::cout << "   ! " << i << "\n";
    }
    for (auto& e : errs) std::cout << "ERROR: " << e << "\n";
    return ok ? 0 : 1;
  }
  if (cmd == "project-create" && a.size() == 2) {
    ProjectManager pm(a[0]); Project p;
    if (!pm.createProject(a[1], "", p)) { std::cerr << pm.lastError() << "\n"; return 1; }
    std::cout << p.id << "\n"; return 0;
  }
  if (cmd == "project-list" && a.size() == 1) {
    ProjectManager pm(a[0]);
    for (auto& s : pm.listProjects()) std::cout << s.id << "\t" << s.name << "\t" << s.modifiedAt << "\n";
    return 0;
  }
  if (cmd == "validate-project" && a.size() == 2) {
    ProjectManager pm(a[0]); Project p;
    if (!pm.openProject(a[1], p)) { std::cerr << pm.lastError() << "\n"; return 1; }
    auto v = validateProject(p);
    for (auto& i : v) std::cout << "ERROR: " << i << "\n";
    std::cout << (v.empty() ? "OK" : "FAILED") << "\n";
    return v.empty() ? 0 : 1;
  }
  if (cmd == "build-addon" && a.size() == 3) {
    PatchPackage pkg; std::string err;
    if (!pkg.buildFromDirectory(a[0], a[2], "addon", err)) { std::cerr << err << "\n"; return 1; }
    if (!pkg.saveManifest(a[1])) { std::cerr << "cannot write manifest\n"; return 1; }
    // copy payload into package folder
    for (auto& f : pkg.files) copyFile(a[0] + "/" + f.relativePath, a[1] + "/" + f.relativePath);
    std::cout << "Built " << pkg.files.size() << " files -> " << a[1] << "\n";
    return 0;
  }
  if (cmd == "verify-addon" && a.size() == 1) {
    PatchPackage pkg; std::string err; std::vector<std::string> probs;
    if (!pkg.loadManifest(a[0], err) || !pkg.verify(a[0], probs)) {
      if (!err.empty()) std::cerr << err << "\n";
      for (auto& p : probs) std::cerr << p << "\n";
      return 1;
    }
    std::cout << "OK: " << pkg.files.size() << " files verified\n"; return 0;
  }
  if (cmd == "install-addon" && a.size() == 3) {
    PatchPackage pkg; std::string err; std::vector<std::string> probs, log;
    if (!pkg.loadManifest(a[0], err) || !pkg.verify(a[0], probs)) { std::cerr << "verify failed\n"; return 1; }
    pkg.installTo(a[0], a[1], a[2], log);
    for (auto& l : log) std::cout << l << "\n";
    return 0;
  }
  if (cmd == "restore-addon" && a.size() == 2) {
    PatchPackage pkg; std::vector<std::string> log;
    bool ok = pkg.restoreFromBackup(a[0], a[1], log);
    for (auto& l : log) std::cout << l << "\n";
    return ok ? 0 : 1;
  }
  if (cmd == "cpk-toc" && !a.empty()) {
    // cpk-toc <archive.cpk> [--json <out.json>] [--csv <out.csv>]
    const char* tocUsage = "usage: mss_cli cpk-toc <archive.cpk> [--json <out.json>] [--csv <out.csv>]\n";
    std::string file, jsonPath, csvPath;
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i] == "--json" && i + 1 < a.size()) jsonPath = a[++i];
      else if (a[i] == "--csv" && i + 1 < a.size()) csvPath = a[++i];
      else if (a[i] == "-h" || a[i] == "--help") { std::cout << tocUsage; return 0; }
      else if (!a[i].empty() && a[i][0] == '-') { std::cerr << "unknown option: " << a[i] << "\n" << tocUsage; return 2; }
      else if (file.empty()) file = a[i];
      else { std::cerr << "unexpected argument: " << a[i] << "\n" << tocUsage; return 2; }
    }
    if (file.empty()) { std::cerr << tocUsage; return 2; }
    mss::cri::CpkArchive ar;
    std::string err;
    if (!ar.open(file, err)) {
      std::cerr << "ERROR: cannot read CPK '" << file << "': " << err << "\n";
      return 1;
    }
    std::string json = mss::cri::cpkTocToJson(ar);
    std::string csv = mss::cri::cpkTocToCsv(ar);
    if (jsonPath.empty() && csvPath.empty()) { std::cout << json; return 0; }
    if (!jsonPath.empty() && !writeTextFile(jsonPath, json)) { std::cerr << "ERROR: cannot write " << jsonPath << "\n"; return 1; }
    if (!csvPath.empty() && !writeTextFile(csvPath, csv)) { std::cerr << "ERROR: cannot write " << csvPath << "\n"; return 1; }
    size_t compressedCount = 0, outOfBounds = 0;
    for (auto& e : ar.entries()) {
      if (e.compressed()) ++compressedCount;
      if (!ar.entryInBounds(e)) ++outOfBounds;
    }
    std::cout << "CPK: " << file << "\n"
              << "entries: " << ar.entries().size() << " (compressed: " << compressedCount << ")\n"
              << "offset base: " << ar.offsetBase()
              << (ar.offsetBase() ? " (TOC FileOffset values are relative to this)" : " (TOC FileOffset values are absolute)") << "\n";
    if (!jsonPath.empty()) std::cout << "JSON -> " << jsonPath << "\n";
    if (!csvPath.empty()) std::cout << "CSV  -> " << csvPath << "\n";
    if (outOfBounds) std::cout << "WARNING: " << outOfBounds << " entries point outside the file (see \"problems\" in the JSON)\n";
    return 0;
  }
  if (cmd == "cpk-list" && a.size() == 1) {
    mss::cri::CpkArchive ar; std::string err;
    if (!ar.open(a[0], err)) { std::cerr << "ERROR: " << err << "\n"; return 1; }
    std::cout << "Entries: " << ar.entries().size() << "\n";
    size_t i = 0;
    for (auto& e : ar.entries()) {
      std::cout << i++ << "\t" << e.fullPath() << "\tstored=" << e.fileSize << "\textracted=" << e.extractSize
                << "\toffset=" << e.offset << (e.compressed() ? "\tCOMPRESSED" : "") << "\n";
    }
    return 0;
  }
  if (cmd == "cpk-extract" && a.size() == 3) {
    // extracts every entry whose full path contains <match> (case-insensitive) into <outDir>
    mss::cri::CpkArchive ar; std::string err;
    if (!ar.open(a[0], err)) { std::cerr << "ERROR: " << err << "\n"; return 1; }
    std::string needle = a[1];
    for (auto& c : needle) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    int done = 0, failed = 0;
    for (auto& e : ar.entries()) {
      std::string low = e.fullPath();
      for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (low.find(needle) == std::string::npos) continue;
      std::string dest = a[2] + "/" + e.fullPath();
      if (ar.extractEntry(e, dest, err)) {
        ++done;
        std::cout << "OK   " << e.fullPath() << " (" << e.extractSize << " bytes"
                  << (e.compressed() ? ", stored compressed in " + std::to_string(e.fileSize) : std::string()) << ")\n";
      }
      else { ++failed; std::cout << "FAIL " << e.fullPath() << ": " << err << "\n"; }
    }
    std::cout << "extracted=" << done << " failed=" << failed << "\n";
    return failed ? 1 : 0;
  }
  if (cmd == "bin-info" && !a.empty()) {
    int bad = 0;
    for (size_t i = 0; i < a.size(); ++i) {
      mss::pesbin::BinFile bin;
      std::string err;
      if (!mss::pesbin::readBin(a[i], bin, err)) {
        std::cerr << "ERROR: " << err << "\n";
        ++bad;
        continue;
      }
      std::cout << mss::pesbin::describeBin(a[i], bin);
      mss::pesbin::Table table;
      std::string derr;
      if (mss::pesbin::decodeTable(bin, a[i], table, derr)) {
        std::cout << "  table:         " << table.table << " (stride " << table.stride << ", "
                  << table.recordCount << " records, " << table.fields.size() << " proven fields)\n";
        for (const auto& p : table.problems) std::cout << "  problem: " << p << "\n";
      } else {
        std::cout << "  table:         not decoded - " << derr << "\n";
      }
      if (!bin.info.inflateOk) ++bad;
      if (i + 1 < a.size()) std::cout << "\n";
    }
    return bad ? 1 : 0;
  }
  if (cmd == "db-dump" && !a.empty()) {
    const char* dumpUsage = "usage: mss_cli db-dump --file <file.bin> --out <out.json> [--table <name>]\n";
    std::string file, outPath, tableHint;
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i] == "--file" && i + 1 < a.size()) file = a[++i];
      else if (a[i] == "--out" && i + 1 < a.size()) outPath = a[++i];
      else if (a[i] == "--table" && i + 1 < a.size()) tableHint = a[++i];
      else if (a[i] == "-h" || a[i] == "--help") { std::cout << dumpUsage; return 0; }
      else if (!a[i].empty() && a[i][0] == '-') { std::cerr << "unknown option: " << a[i] << "\n" << dumpUsage; return 2; }
      else if (file.empty()) file = a[i];
      else if (outPath.empty()) outPath = a[i];
      else { std::cerr << "unexpected argument: " << a[i] << "\n" << dumpUsage; return 2; }
    }
    if (file.empty()) { std::cerr << dumpUsage; return 2; }
    mss::pesbin::BinFile bin;
    std::string err;
    if (!mss::pesbin::readBin(file, bin, err)) { std::cerr << "ERROR: " << err << "\n"; return 1; }
    mss::pesbin::Table table;
    if (!mss::pesbin::decodeTable(bin, file, table, err, tableHint)) { std::cerr << "ERROR: " << err << "\n"; return 1; }
    std::string json = mss::pesbin::tableToJson(table, bin.info);
    if (outPath.empty()) { std::cout << json; return 0; }
    if (!writeTextFile(outPath, json)) { std::cerr << "ERROR: cannot write " << outPath << "\n"; return 1; }
    std::cout << table.table << ": " << table.recordCount << " records, stride " << table.stride
              << ", " << table.fields.size() << " fields -> " << outPath << "\n";
    for (const auto& p : table.problems) std::cout << "problem: " << p << "\n";
    return 0;
  }
  if (cmd == "db-edit" && !a.empty()) {
    const char* editUsage =
        "usage: mss_cli db-edit --file <in.bin> --out <out.bin> "
        "(--record <index> | --match <field>=<value>) --field <name> --value <text> [--table <name>]\n";
    std::string file, outPath, match, fieldName, value, tableHint;
    long recordIndex = -1;
    bool haveValue = false;
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i] == "--file" && i + 1 < a.size()) file = a[++i];
      else if (a[i] == "--out" && i + 1 < a.size()) outPath = a[++i];
      else if (a[i] == "--record" && i + 1 < a.size()) recordIndex = std::stol(a[++i]);
      else if (a[i] == "--match" && i + 1 < a.size()) match = a[++i];
      else if (a[i] == "--field" && i + 1 < a.size()) fieldName = a[++i];
      else if (a[i] == "--value" && i + 1 < a.size()) { value = a[++i]; haveValue = true; }
      else if (a[i] == "--table" && i + 1 < a.size()) tableHint = a[++i];
      else if (a[i] == "-h" || a[i] == "--help") { std::cout << editUsage; return 0; }
      else { std::cerr << "unexpected argument: " << a[i] << "\n" << editUsage; return 2; }
    }
    if (file.empty() || fieldName.empty() || !haveValue || (recordIndex < 0 && match.empty())) {
      std::cerr << editUsage;
      return 2;
    }
    mss::pesbin::BinFile bin;
    std::string err;
    if (!mss::pesbin::readBin(file, bin, err)) { std::cerr << "ERROR: " << err << "\n"; return 1; }
    mss::pesbin::Table before;
    if (!mss::pesbin::decodeTable(bin, file, before, err, tableHint)) { std::cerr << "ERROR: " << err << "\n"; return 1; }

    if (!match.empty()) {
      const size_t eq = match.find('=');
      if (eq == std::string::npos) { std::cerr << "--match takes <field>=<value>\n" << editUsage; return 2; }
      const std::string mf = match.substr(0, eq), mv = match.substr(eq + 1);
      const long r = mss::pesbin::findRecord(before, mf, mv);
      if (r < 0) { std::cerr << "ERROR: no record with " << mf << "=" << mv << "\n"; return 1; }
      if (recordIndex >= 0 && r != recordIndex) {
        std::cerr << "ERROR: --record " << recordIndex << " and --match " << match
                  << " point at different records\n";
        return 1;
      }
      recordIndex = r;
    }
    if (recordIndex < 0 || static_cast<size_t>(recordIndex) >= before.recordCount) {
      std::cerr << "ERROR: record " << recordIndex << " is out of range (0.." << before.recordCount - 1 << ")\n";
      return 1;
    }
    size_t fidx = before.fields.size();
    for (size_t i = 0; i < before.fields.size(); ++i) if (before.fields[i].name == fieldName) fidx = i;
    if (fidx == before.fields.size()) { std::cerr << "ERROR: " << err << "\n"; return 1; }
    const mss::pesbin::Field fdef = before.fields[fidx];
    const std::string oldValue = before.rows[static_cast<size_t>(recordIndex)][fidx];

    uint32_t changed = 0;
    if (!mss::pesbin::editField(bin.payload, file, static_cast<uint32_t>(recordIndex), fieldName, value,
                                changed, err, tableHint)) {
      std::cerr << "ERROR: " << err << "\n";
      return 1;
    }
    if (!mss::pesbin::writeBinFile(outPath, bin, err)) { std::cerr << "ERROR: " << err << "\n"; return 1; }

    // read the written file back with the same reader and show what is in it now
    mss::pesbin::BinFile after;
    std::string rerr;
    if (!mss::pesbin::readBin(outPath, after, rerr)) { std::cerr << "ERROR: cannot re-read: " << rerr << "\n"; return 1; }
    mss::pesbin::Table afterTable;
    // the layout is chosen by the table name, so decode with the source file name
    const bool reDecoded = mss::pesbin::decodeTable(after, file, afterTable, rerr, tableHint);
    std::string newValue;
    if (reDecoded && static_cast<size_t>(recordIndex) < afterTable.recordCount &&
        fidx < afterTable.fields.size())
      newValue = afterTable.rows[static_cast<size_t>(recordIndex)][fidx];

    std::cout << "file:    " << file << "\n"
              << "         " << mss::pesbin::kindName(bin.info.kind) << ", payload " << bin.payload.size()
              << " bytes, " << before.recordCount << " records of " << before.stride << "\n";
    std::cout << "record:  " << recordIndex;
    for (size_t i = 0; i < before.fields.size(); ++i)
      if (before.fields[i].name == "id") std::cout << "  (id = " << before.rows[static_cast<size_t>(recordIndex)][i] << ")";
    std::cout << "\n";
    char off[128];
    std::snprintf(off, sizeof(off), "field:   %s @0x%X width %u\n", fdef.name.c_str(), fdef.offset, fdef.width);
    std::cout << off;
    std::cout << "before:  \"" << oldValue << "\"\n"
              << "after:   \"" << value << "\"\n"
              << "changed: " << changed << " payload bytes\n";
    std::cout << "wrote:   " << outPath << "  (" << after.info.fileSize << " bytes on disk, stored "
              << after.info.storedSize << ", declared " << after.info.declaredSize << ")\n";
    std::cout << "verify:  re-read with this project's reader: records=" << afterTable.recordCount
              << ", inflate=" << (after.info.inflateOk ? "OK" : "FAILED")
              << ", trailing=" << after.info.trailingBytes
              << ", " << fieldName << "=\"" << newValue << "\""
              << (newValue == value ? "  (matches)" : "  (MISMATCH)") << "\n";
    return (reDecoded && newValue == value) ? 0 : 1;
  }
  if (cmd == "unzlib" && a.size() == 2) {
    std::vector<uint8_t> in, out; std::string err;
    std::string raw = readTextFile(a[0]);
    in.assign(raw.begin(), raw.end());
    if (!zlibInflate(in, out, err)) {
      std::cerr << "ERROR: " << err << "\n";
      std::cerr << "first bytes:"; for (size_t i = 0; i < 16 && i < in.size(); ++i) std::cerr << ' ' << std::hex << int(in[i]);
      std::cerr << std::dec << "\n";
      return 1;
    }
    std::string o(out.begin(), out.end());
    if (!writeTextFile(a[1], o)) { std::cerr << "cannot write " << a[1] << "\n"; return 1; }
    std::cout << "unzlib OK: " << out.size() << " bytes -> " << a[1] << "\n";
    return 0;
  }
  if (cmd == "head-hex" && (a.size() == 1 || a.size() == 2)) {
    // prints the first N bytes (default 256) in hex: small text to paste back for format analysis
    std::string raw = readTextFile(a[0]);
    size_t n = a.size() == 2 ? static_cast<size_t>(std::stoul(a[1])) : 256;
    for (size_t i = 0; i < n && i < raw.size(); i += 16) {
      char line[16 * 3 + 16]; int p = std::snprintf(line, sizeof(line), "%08zx ", i);
      for (size_t j = i; j < i + 16 && j < raw.size(); ++j) p += std::snprintf(line + p, sizeof(line) - p, "%02x ", static_cast<unsigned char>(raw[j]));
      std::cout << line << "\n";
    }
    return 0;
  }
  return usage();
}
