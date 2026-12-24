#pragma once
#include "mss/models.h"
#include <string>
#include <vector>
namespace mss {

// Team Builder core: ADD NEW vs REPLACE EXISTING, ID collision checks,
// and a replacement mapping that never assumes links are interchangeable.
enum class TeamAddMode { AddNew, ReplaceExisting };

struct PlayerMapping {            // old player -> new player (user-defined rule)
  int64_t oldPlayerId = 0;
  int64_t newPlayerId = 0;
  std::string rule;               // "shirt_number" | "manual" | "position"
};

struct TeamPlan {
  TeamAddMode mode = TeamAddMode::AddNew;
  Team team;                      // the team to write
  int64_t replaceTeamId = 0;      // only for ReplaceExisting
  std::vector<PlayerMapping> mappings;
  std::vector<std::string> conflicts;  // filled by analyze()
  std::vector<std::string> notes;
};

// Full JSON snapshot of a team (used before REPLACE so the old team can be restored).
std::string teamSnapshotJson(const Team& t);

class TeamBuilder {
public:
  // Smallest free team ID in [1, 0xFFFF] not used by any team in project.
  static int64_t nextFreeTeamId(const Project& project, int64_t from = 1000);
  // Analyze a plan: ID collisions, squad size, mapping sanity. Does NOT modify project.
  static std::vector<std::string> analyze(const Project& project, const TeamPlan& plan);
  // Shirt-number mapping: pairs old and new players sharing the same shirt number.
  static std::vector<PlayerMapping> mapByShirtNumber(const Team& oldTeam, const Team& newTeam);
  // Apply plan to a project. Returns false (and leaves project untouched) when analyze() has conflicts.
  // Old team snapshot is stored in `replacedSnapshot` so the caller can persist it for restore.
  static bool apply(Project& project, const TeamPlan& plan, Team& replacedSnapshot,
                    std::vector<std::string>& errors);
};

// Restores a team from the snapshot taken before a REPLACE. Only the slot with the same ID is touched.
bool restoreTeam(Project& project, const Team& snapshot, std::vector<std::string>& errors);

} // namespace mss
