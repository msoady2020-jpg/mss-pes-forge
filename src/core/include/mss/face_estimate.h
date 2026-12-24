#pragma once
// Rough, honest estimate of head proportions from user-placed landmarks on ONE photo.
// Only proportions are estimated (ratios). Depth, texture and exact identity are NOT recovered.
// The result is a starting point that the user must correct in the 3D editor.
#include "mss/head_model.h"
#include <string>
#include <vector>

namespace mss {

struct Point2 { double x = 0, y = 0; };

struct FaceLandmarks {
  Point2 leftEye, rightEye, noseTip, mouthCenter, chin, foreheadTop, faceLeft, faceRight;
};

struct FaceEstimate {
  HeadParams params;
  double confidence = 0.3;           // always low for a single photo
  std::vector<std::string> notes;    // which values were estimated and which were left default
};

FaceEstimate estimateHeadFromLandmarks(const FaceLandmarks& lm);

} // namespace mss
