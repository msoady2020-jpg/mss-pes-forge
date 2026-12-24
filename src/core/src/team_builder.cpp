#include "mss/team_builder.h"
#include "mss/pes_database.h"
#include "mss/util.h"
#include <set>
#include <sstream>
namespace mss {

std::string teamSnapshotJson(const Team& t) {
  std::ostringstream o;
  o << "{\n  \"id\": " << t.id << ",\n  \"name\": \"" << jsonEscape(t.name) << "\",\n"
    << "  \"short_name\": \"" << jsonEscape(t.shortName) << "\",\n  \"city\": \"" << jsonEscape(t.city) << "\",\n"
    << "  \"country\": \"" << jsonEscape(t.country) << "\",\n  \"stadium\": \"" << jsonEscape(t.stadium) << "\",\n"
    << "  \"primary_color\": \"" << jsonEscape(t.primaryColor) << "\",\n  \"secondary_color\": \"" << jsonEscape(t.secondaryColor) << "\",\n"
    << "  \"players\": [\n";
  for (size_t i = 0; i < t.players.size(); ++i) {
    const auto& p = t.players[i];
    o << "    {\"id\": " << p.id << ", \"name\": \"" << jsonEscape(p.name) << "\", \"shirt_number\": " << p.shirtNumber
      << ", \"position\": \"" << jsonEscape(p.position) << "\"}" << (i + 1 < t.players.size() ? "," : "") << "\n";
  }
  o << "  ]\n}\n";
  return o.str();
}

int64_t TeamBuilder::nextFreeTeamId(const Project& project, int64_t from) {
  std::set<int64_t> used;
  for (auto& t : project.teams) used.insert(t.id);
  int64_t id = from;
  while (used.count(id)) ++id;
  return id;
}

std::vector<std::string> TeamBuilder::analyze(const Project& project, const TeamPlan& plan) {
  std::vector<std::string> c;
  for (auto& i : validateTeam(plan.team)) c.push_back(i);
  std::set<int64_t> otherTeamIds, otherPlayerIds;
  for (auto& t : project.teams) {
    if (plan.mode == TeamAddMode::ReplaceExisting && t.id == plan.replaceTeamId) continue;
    otherTeamIds.insert(t.id);
    for (auto& p : t.players) otherPlayerIds.insert(p.id);
  }
  if (plan.mode == TeamAddMode::AddNew) {
    if (otherTeamIds.count(plan.team.id)) c.push_back("Team ID " + std::to_string(plan.team.id) + " already exists.");
  } else {
    bool found = false;
    for (auto& t : project.teams) if (t.id == plan.replaceTeamId) found = true;
    if (!found) c.push_back("Team to replace (ID " + std::to_string(plan.replaceTeamId) + ") not found in project.");
  }
  for (auto& p : plan.team.players)
    if (otherPlayerIds.count(p.id)) c.push_back("Player ID " + std::to_string(p.id) + " (" + p.name + ") already used by another team.");
  // Mappings must reference a player in the old team and a player in the new team.
  // Duplicate player IDs inside the team being written would corrupt the game table.
  {
    std::set<int64_t> seen;
    for (auto& p : plan.team.players)
      if (!seen.insert(p.id).second) c.push_back("Duplicate player ID " + std::to_string(p.id) + " inside the new team.");
  }
  if (plan.mode == TeamAddMode::ReplaceExisting) {
    std::set<int64_t> newIds, oldIds;
    for (auto& p : plan.team.players) newIds.insert(p.id);
    for (auto& t : project.teams)
      if (t.id == plan.replaceTeamId) for (auto& p : t.players) oldIds.insert(p.id);
    std::set<int64_t> usedNew;
    for (auto& m : plan.mappings) {
      if (!newIds.count(m.newPlayerId)) c.push_back("Mapping points to unknown new player " + std::to_string(m.newPlayerId));
      if (!oldIds.count(m.oldPlayerId)) c.push_back("Mapping starts from player " + std::to_string(m.oldPlayerId) + " who is not in the team being replaced.");
      if (!usedNew.insert(m.newPlayerId).second) c.push_back("New player " + std::to_string(m.newPlayerId) + " is mapped twice.");
    }
  }
  return c;
}

std::vector<PlayerMapping> TeamBuilder::mapByShirtNumber(const Team& oldTeam, const Team& newTeam) {
  std::vector<PlayerMapping> out;
  for (auto& o : oldTeam.players)
    for (auto& n : newTeam.players)
      if (o.shirtNumber == n.shirtNumber) { out.push_back({o.id, n.id, "shirt_number"}); break; }
  return out;
}

bool restoreTeam(Project& project, const Team& snapshot, std::vector<std::string>& errors) {
  for (auto& t : project.teams) {
    if (t.id == snapshot.id) { t = snapshot; errors.clear(); return true; }
  }
  errors.push_back("Team ID " + std::to_string(snapshot.id) + " is not in the project; restore as a new team instead.");
  return false;
}

bool TeamBuilder::apply(Project& project, const TeamPlan& plan, Team& replacedSnapshot,
                        std::vector<std::string>& errors) {
  errors = analyze(project, plan);
  if (!errors.empty()) return false;
  if (plan.mode == TeamAddMode::AddNew) {
    project.teams.push_back(plan.team);
  } else {
    for (auto& t : project.teams) {
      if (t.id == plan.replaceTeamId) {
        replacedSnapshot = t;          // kept so the old team can be restored
        t = plan.team;
        t.id = plan.replaceTeamId;     // keep the slot ID the game table refers to
        return true;
      }
    }
    errors.push_back("replace target vanished");
    return false;
  }
  return true;
}
} // namespace mss
