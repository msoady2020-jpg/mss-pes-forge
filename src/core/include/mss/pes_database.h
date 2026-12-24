#pragma once
#include "mss/models.h"
#include <cstdint>
#include <string>
#include <vector>
namespace mss {

// PES 2017 database handling — HONEST scope:
//  * EDIT00000000 is ENCRYPTED. We detect it and report that it must be
//    decrypted first (pesXcrypter -> data.dat). We never pretend to read it raw.
//  * DT10.cpk contains binary .bin tables (Player.bin, Team.bin,
//    PlayerAssignment.bin, Coach.bin, Competition.bin...). We detect these
//    files and read their headers/counts when the layout is recognized.
//  * Team/player DATA exchange with the user is done via CSV/JSON import
//    (same approach as PES2017Editor), which is fully supported and tested.
struct PesDbInfo {
  std::string kind = "Unknown";   // "EDIT (encrypted)" | "BIN data table" | "SQLite" | "Unknown"
  std::string path;
  uint64_t fileSize = 0;
  int teamCount = -1;             // -1 = unknown
  int playerCount = -1;
  bool readable = false;
  std::vector<std::string> notes;
};

class PesDatabaseReader {
public:
  PesDbInfo inspect(const std::string& path) const;

  // CSV import: headers required. Players:
  //   id,name,kit_name,shirt_number,position,nationality,height_cm,weight_kg
  // Teams:
  //   id,name,short_name,city,country,stadium,coach_id,coach_name,primary_color,secondary_color
  bool importPlayersCsv(const std::string& path, std::vector<Player>& out,
                        std::vector<std::string>& errors) const;
  bool importTeamsCsv(const std::string& path, std::vector<Team>& out,
                      std::vector<std::string>& errors) const;
  // JSON import: {"teams":[{"name":...,"players":[{...}]}]}
  bool importTeamsJson(const std::string& path, std::vector<Team>& out,
                       std::vector<std::string>& errors) const;
};

// Validation used by Team Builder (duplicate IDs, squad size, shirt numbers...).
std::vector<std::string> validateTeam(const Team& team);
std::vector<std::string> validateProject(const Project& project);

} // namespace mss
