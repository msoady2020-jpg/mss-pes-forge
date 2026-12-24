#pragma once
// Face Matching: compares the current 3D head proportions with the proportions measured from the
// user's photo landmarks. It lists differences and suggests a direction. It never edits the model itself.
#include "mss/face_estimate.h"
#include "mss/head_model.h"
#include <string>
#include <vector>

namespace mss {

struct FaceDifference {
  std::string parameter;     // e.g. "jawWidth"
  double modelValue = 1.0;
  double photoValue = 1.0;   // value estimated from the photo
  double delta = 0.0;        // photoValue - modelValue
  std::string suggestion;    // human-readable fix
};

struct FaceMatchReport {
  double confidence = 0.0;   // copied from the estimate; always low for one photo
  double tolerance = 0.08;   // differences below this are reported as "matches"
  std::vector<FaceDifference> differences;   // only parameters above tolerance
  std::vector<std::string> matched;          // parameters within tolerance
  std::vector<std::string> notes;
};

FaceMatchReport matchFaceToPhoto(const HeadParams& model, const FaceLandmarks& photo,
                                 double tolerance = 0.08);

} // namespace mss
