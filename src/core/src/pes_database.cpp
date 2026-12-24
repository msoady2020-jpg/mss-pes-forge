#include "mss/pes_database.h"
#include <cctype>
#include "mss/logger.h"
#include "mss/util.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>
namespace mss {

static std::string lowerStr(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return std::tolower(c); });
  return s;
}
static std::string baseName(const std::string& p) {
  auto pos = p.find_last_of("/\\");
  return pos == std::string::npos ? p : p.substr(pos + 1);
}

PesDbInfo PesDatabaseReader::inspect(const std::string& path) const {
  PesDbInfo info; info.path = path; info.fileSize = fileSize(path);
  std::string base = lowerStr(baseName(path));
  std::ifstream f(path, std::ios::binary);
  std::string header;
  if (f) { char buf[16] = {}; f.read(buf, 16); header.assign(buf, static_cast<size_t>(f.gcount())); }

  if (base == "edit00000000" || base.rfind("edit", 0) == 0) {
    info.kind = "EDIT (encrypted)";
    info.readable = false;
    info.notes.push_back("PES 2017 option/edit file is encrypted. Decrypt it first with pesXcrypter (produces data.dat), then edit the decrypted copy.");
    info.notes.push_back("MSS PES FORGE never modifies the encrypted file directly — always work on a backup/decrypted copy.");
    return info;
  }
  if (base == "player.bin" || base == "team.bin" || base == "playerassignment.bin" ||
      base == "coach.bin" || base == "competition.bin" || base == "playerappearance.bin") {
    info.kind = "BIN data table";
    info.readable = true;
    info.notes.push_back("Binary PES data table extracted from DT CPK. Header detected; full record decoding follows the public PES 2017 edit-file layout.");
    // Some .bin tables store a record count near the header; report size as a sanity signal.
    info.notes.push_back("File size: " + std::to_string(info.fileSize) + " bytes.");
    return info;
  }
  if (header.rfind("SQLite format 3", 0) == 0) {
    info.kind = "SQLite";
    info.readable = true;
    info.notes.push_back("SQLite database — can be opened with the built-in SQLite engine.");
    return info;
  }
  if (header.rfind("PK", 0) == 0) {
    info.kind = "ZIP/CPK-like archive";
    info.notes.push_back("Archive container detected. Extract with a CPK tool before reading inner .bin tables.");
    return info;
  }
  info.kind = "Unknown";
  info.notes.push_back("Unrecognized format. MSS PES FORGE will not modify unknown files without inspection.");
  return info;
}

// ---------- CSV import ----------
static std::vector<std::vector<std::string>> readCsv(const std::string& path) {
  std::vector<std::vector<std::string>> rows;
  std::ifstream f(path);
  if (!f) return rows;
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (trim(line).empty()) continue;
    rows.push_back(splitCsvLine(line));
  }
  return rows;
}
static int colIndex(const std::vector<std::string>& header, const std::string& name) {
  for (size_t i = 0; i < header.size(); ++i) if (lowerStr(trim(header[i])) == name) return static_cast<int>(i);
  return -1;
}
static std::string cell(const std::vector<std::string>& row, int idx) {
  return (idx >= 0 && idx < static_cast<int>(row.size())) ? trim(row[idx]) : "";
}
static int64_t toInt(const std::string& s, int64_t dflt = 0) {
  try { return std::stoll(s); } catch (...) { return dflt; }
}

bool PesDatabaseReader::importPlayersCsv(const std::string& path, std::vector<Player>& out,
                                         std::vector<std::string>& errors) const {
  auto rows = readCsv(path);
  if (rows.empty()) { errors.push_back("CSV is empty or unreadable: " + path); return false; }
  auto& h = rows[0];
  int iId = colIndex(h, "id"), iName = colIndex(h, "name"), iKit = colIndex(h, "kit_name"),
      iNum = colIndex(h, "shirt_number"), iPos = colIndex(h, "position"),
      iNat = colIndex(h, "nationality"), iH = colIndex(h, "height_cm"), iW = colIndex(h, "weight_kg");
  if (iId < 0 || iName < 0) { errors.push_back("Players CSV must contain at least 'id' and 'name' columns."); return false; }
  for (size_t r = 1; r < rows.size(); ++r) {
    Player p;
    p.id = toInt(cell(rows[r], iId));
    p.name = cell(rows[r], iName);
    p.kitName = cell(rows[r], iKit);
    p.shirtNumber = static_cast<int>(toInt(cell(rows[r], iNum), 10));
    p.position = cell(rows[r], iPos); if (p.position.empty()) p.position = "CF";
    p.nationality = static_cast<int>(toInt(cell(rows[r], iNat)));
    p.heightCm = static_cast<int>(toInt(cell(rows[r], iH), 180));
    p.weightKg = static_cast<int>(toInt(cell(rows[r], iW), 75));
    if (p.name.empty()) { errors.push_back("Row " + std::to_string(r + 1) + ": empty player name, skipped."); continue; }
    out.push_back(p);
  }
  Logger::info("Imported " + std::to_string(out.size()) + " players from " + path);
  return true;
}

bool PesDatabaseReader::importTeamsCsv(const std::string& path, std::vector<Team>& out,
                                       std::vector<std::string>& errors) const {
  auto rows = readCsv(path);
  if (rows.empty()) { errors.push_back("CSV is empty or unreadable: " + path); return false; }
  auto& h = rows[0];
  int iId = colIndex(h, "id"), iName = colIndex(h, "name"), iShort = colIndex(h, "short_name"),
      iCity = colIndex(h, "city"), iCountry = colIndex(h, "country"), iStad = colIndex(h, "stadium"),
      iCoachId = colIndex(h, "coach_id"), iCoach = colIndex(h, "coach_name"),
      iPrim = colIndex(h, "primary_color"), iSec = colIndex(h, "secondary_color");
  if (iId < 0 || iName < 0) { errors.push_back("Teams CSV must contain at least 'id' and 'name' columns."); return false; }
  for (size_t r = 1; r < rows.size(); ++r) {
    Team t;
    t.id = toInt(cell(rows[r], iId));
    t.name = cell(rows[r], iName);
    t.shortName = cell(rows[r], iShort); t.city = cell(rows[r], iCity); t.country = cell(rows[r], iCountry);
    t.stadium = cell(rows[r], iStad); t.coachId = toInt(cell(rows[r], iCoachId));
    t.coachName = cell(rows[r], iCoach);
    t.primaryColor = cell(rows[r], iPrim); if (t.primaryColor.empty()) t.primaryColor = "#1a1a1a";
    t.secondaryColor = cell(rows[r], iSec); if (t.secondaryColor.empty()) t.secondaryColor = "#ffffff";
    if (t.name.empty()) { errors.push_back("Row " + std::to_string(r + 1) + ": empty team name, skipped."); continue; }
    out.push_back(t);
  }
  Logger::info("Imported " + std::to_string(out.size()) + " teams from " + path);
  return true;
}

// Very small JSON reader for the documented shape:
// {"teams":[{"id":1,"name":"...","players":[{"id":..,"name":"..","shirt_number":..,"position":".."}]}]}
// This is intentionally minimal — the canonical exchange format is CSV.
static std::string jsonGetString(const std::string& obj, const std::string& key) {
  std::string pat = "\"" + key + "\"";
  auto pos = obj.find(pat); if (pos == std::string::npos) return "";
  pos = obj.find(':', pos); if (pos == std::string::npos) return "";
  pos = obj.find('"', pos); if (pos == std::string::npos) return "";
  auto end = obj.find('"', pos + 1); if (end == std::string::npos) return "";
  return obj.substr(pos + 1, end - pos - 1);
}
static int64_t jsonGetInt(const std::string& obj, const std::string& key, int64_t dflt = 0) {
  std::string pat = "\"" + key + "\"";
  auto pos = obj.find(pat); if (pos == std::string::npos) return dflt;
  pos = obj.find(':', pos); if (pos == std::string::npos) return dflt;
  ++pos; while (pos < obj.size() && (obj[pos] == ' ' || obj[pos] == '\t')) ++pos;
  size_t end = pos; if (end < obj.size() && obj[end] == '-') ++end;
  while (end < obj.size() && std::isdigit(static_cast<unsigned char>(obj[end]))) ++end;
  try { return std::stoll(obj.substr(pos, end - pos)); } catch (...) { return dflt; }
}

bool PesDatabaseReader::importTeamsJson(const std::string& path, std::vector<Team>& out,
                                        std::vector<std::string>& errors) const {
  std::string text = readTextFile(path);
  if (text.empty()) { errors.push_back("JSON file is empty or unreadable: " + path); return false; }
  // Split top-level team objects by scanning for "players" arrays.
  size_t cursor = 0;
  while (true) {
    size_t tStart = text.find('{', cursor);
    if (tStart == std::string::npos) break;
    // Find the matching end of this team object: locate its "players" array end, then closing brace.
    size_t pPos = text.find("\"players\"", tStart);
    if (pPos == std::string::npos) break;
    size_t arrStart = text.find('[', pPos);
    size_t arrEnd = text.find(']', arrStart);
    size_t objEnd = (arrEnd == std::string::npos) ? std::string::npos : text.find('}', arrEnd);
    if (objEnd == std::string::npos) break;
    std::string teamObj = text.substr(tStart, objEnd - tStart + 1);
    std::string playersPart = text.substr(arrStart, arrEnd - arrStart + 1);
    Team t;
    t.id = jsonGetInt(teamObj, "id");
    t.name = jsonGetString(teamObj, "name");
    t.shortName = jsonGetString(teamObj, "short_name");
    t.city = jsonGetString(teamObj, "city");
    t.country = jsonGetString(teamObj, "country");
    // players inside array
    size_t pc = 0;
    while (true) {
      size_t ps = playersPart.find('{', pc); if (ps == std::string::npos) break;
      size_t pe = playersPart.find('}', ps); if (pe == std::string::npos) break;
      std::string po = playersPart.substr(ps, pe - ps + 1);
      Player p; p.id = jsonGetInt(po, "id"); p.name = jsonGetString(po, "name");
      p.shirtNumber = static_cast<int>(jsonGetInt(po, "shirt_number", 10));
      p.position = jsonGetString(po, "position"); if (p.position.empty()) p.position = "CF";
      if (!p.name.empty()) t.players.push_back(p);
      pc = pe + 1;
    }
    if (!t.name.empty()) out.push_back(t);
    cursor = objEnd + 1;
    if (cursor >= text.size()) break;
  }
  if (out.empty()) { errors.push_back("No teams found in JSON. Expected shape: {\"teams\":[{...}]}"); return false; }
  Logger::info("Imported " + std::to_string(out.size()) + " teams (JSON) from " + path);
  return true;
}

// ---------- Validation ----------
std::vector<std::string> validateTeam(const Team& team) {
  std::vector<std::string> issues;
  if (team.name.empty()) issues.push_back("Team name is empty.");
  if (team.players.size() > 32) issues.push_back("Squad has more than 32 players (PES Team-Player table limit).");
  std::set<int64_t> ids; std::set<int> numbers;
  for (auto& p : team.players) {
    if (p.id == 0) issues.push_back("Player '" + p.name + "' has no ID.");
    if (!ids.insert(p.id).second) issues.push_back("Duplicate player ID: " + std::to_string(p.id));
    if (p.shirtNumber < 1 || p.shirtNumber > 99) issues.push_back("Player '" + p.name + "' shirt number out of range (1-99).");
    if (!numbers.insert(p.shirtNumber).second) issues.push_back("Duplicate shirt number: " + std::to_string(p.shirtNumber));
    if (p.heightCm < 140 || p.heightCm > 220) issues.push_back("Player '" + p.name + "' height out of plausible range.");
  }
  return issues;
}
std::vector<std::string> validateProject(const Project& project) {
  std::vector<std::string> issues;
  std::set<int64_t> teamIds, playerIds;
  for (auto& t : project.teams) {
    if (!teamIds.insert(t.id).second) issues.push_back("Duplicate team ID: " + std::to_string(t.id));
    for (auto& i : validateTeam(t)) issues.push_back("[" + t.name + "] " + i);
    for (auto& p : t.players)
      if (!playerIds.insert(p.id).second) issues.push_back("Player ID used in more than one team: " + std::to_string(p.id));
  }
  return issues;
}
} // namespace mss
