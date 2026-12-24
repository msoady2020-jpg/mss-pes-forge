#include "mss/face_estimate.h"
#include <cmath>

namespace mss {
namespace {
double dist(Point2 a, Point2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
double ratioTo(double value, double reference) { return reference > 0 ? value / reference : 1.0; }
}

// Average adult proportions used as reference (approximate, documented in STATUS.md).
// faceWidth/faceHeight ~0.75, eyeSpacing/faceWidth ~0.42, noseLength/faceHeight ~0.28, mouth->chin/faceHeight ~0.30.
FaceEstimate estimateHeadFromLandmarks(const FaceLandmarks& lm) {
  FaceEstimate r;
  double faceW = dist(lm.faceLeft, lm.faceRight);
  double faceH = dist(lm.foreheadTop, lm.chin);
  if (faceW < 1 || faceH < 1) { r.notes.push_back("landmarks are degenerate; no estimate"); r.confidence = 0; return r; }
  Point2 midEyes{(lm.leftEye.x + lm.rightEye.x) / 2, (lm.leftEye.y + lm.rightEye.y) / 2};
  double eyeDist = dist(lm.leftEye, lm.rightEye);
  double noseLen = dist(midEyes, lm.noseTip);
  double mouthToChin = dist(lm.mouthCenter, lm.chin);

  r.params.headWidth = ratioTo(faceW / faceH, 0.75 );
  r.params.eyeSpacing = ratioTo(eyeDist / faceW, 0.42);
  r.params.noseLength = ratioTo(noseLen / faceH, 0.28);
  r.params.chinLength = ratioTo(mouthToChin / faceH, 0.30);
  r.params.clamp();
  r.notes.push_back("estimated: headWidth, eyeSpacing, noseLength, chinLength (from landmark ratios)");
  r.notes.push_back("default (not estimated): headHeight, headDepth, jawWidth, noseWidth, eyeSize, eyeHeight, browHeight, earSize, mouthWidth, lipThickness");
  r.notes.push_back("single photo: depth and exact shape are not recovered; correct the values manually");
  return r;
}

} // namespace mss
