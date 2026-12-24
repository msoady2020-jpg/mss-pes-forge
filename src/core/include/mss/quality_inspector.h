#pragma once
#include "mss/models.h"
#include <string>
#include <vector>
namespace mss {

struct QualityIssue {
  std::string severity;  // error | warning | info
  std::string message;
};

// Pre-export checks: missing faces/kits/emblems, duplicate IDs, empty squads...
class QualityInspector {
public:
  std::vector<QualityIssue> inspectProject(const Project& project) const;
  bool hasErrors(const std::vector<QualityIssue>& issues) const;
};

} // namespace mss
