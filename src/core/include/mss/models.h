#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mss {

// ---- Domain models (plain data, serialized to SQLite / JSON) ----

struct Player {
  int64_t id = 0;                    // PES player ID (>= 1048576 for created players)
  std::string name;
  std::string kitName;               // name printed on shirt back
  int shirtNumber = 10;
  std::string position = "CF";       // GK, LB, CB, RB, CDM, CM, CAM, LM, RM, LW, RW, CF...
  int nationality = 0;
  int heightCm = 180;
  int weightKg = 75;
  std::string faceAssetId;           // link to FaceAsset
  std::string kitAssetId;            // link to Kit
  std::string photoPath;
  std::string hairStyleId;
};

struct Team {
  int64_t id = 0;                    // PES team ID
  std::string name;
  std::string shortName;
  std::string city;
  std::string country;
  std::string stadium;
  int64_t coachId = 0;
  std::string coachName;
  std::string primaryColor   = "#1a1a1a";
  std::string secondaryColor = "#ffffff";
  std::string emblemPath;
  std::vector<Player> players;       // PES squads are 32 slots (Team-Player table)
  std::vector<std::string> kitAssetIds; // home / away / third / GK
};

struct Kit {
  std::string id;
  std::string name;
  std::string type = "home";         // home | away | third | gk
  std::string primaryColor   = "#cc0000";
  std::string secondaryColor = "#ffffff";
  std::string accentColor    = "#000000";
  std::string manufacturer;          // e.g. Nike/Adidas text/logo
  std::string sponsorText;
  std::string numberColor = "#ffffff";
  std::string frontTexturePath;
  std::string backTexturePath;
  std::string sleevesTexturePath;
};

struct FaceAsset {
  std::string id;
  std::string playerName;
  int64_t playerId = 0;
  std::string sourceImagePath;
  std::string texturePath;           // generated face texture (PNG/DDS-ready)
  std::string meshPath;              // generated head mesh (OBJ)
  double similarityScore = 0.0;      // 0..1 vs source photo (estimate, user-correctable)
  std::string status = "draft";      // draft | ready | exported
};

struct Project {
  std::string id;
  std::string name;
  std::string description;
  std::string createdAt;             // ISO-8601
  std::string modifiedAt;
  std::string gamePath;              // PES 2017 folder this project targets
  std::string patchMode = "addon";   // addon | integrated
  std::vector<Team> teams;
  std::vector<Kit> kits;
  std::vector<FaceAsset> faces;
};

struct ProjectSummary {
  std::string id, name, modifiedAt;
  int teamCount = 0, playerCount = 0, faceCount = 0, kitCount = 0;
};

} // namespace mss
