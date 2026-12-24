#include "mss/face_match.h"
#include <cmath>
#include <cstdio>

namespace mss {

namespace {
struct Field { const char* name; double HeadParams::*member; const char* up; const char* down; };
const Field kFields[] = {
  {"headWidth",   &HeadParams::headWidth,   "increase head width", "decrease head width"},
  {"headHeight",  &HeadParams::headHeight,  "increase head height", "decrease head height"},
  {"headDepth",   &HeadParams::headDepth,   "increase head depth", "decrease head depth"},
  {"jawWidth",    &HeadParams::jawWidth,    "widen the jaw", "narrow the jaw"},
  {"chinLength",  &HeadParams::chinLength,  "lengthen the chin", "shorten the chin"},
  {"noseLength",  &HeadParams::noseLength,  "lengthen the nose", "shorten the nose"},
  {"noseWidth",   &HeadParams::noseWidth,   "widen the nose", "narrow the nose"},
  {"eyeSize",     &HeadParams::eyeSize,     "enlarge the eyes", "reduce the eyes"},
  {"eyeSpacing",  &HeadParams::eyeSpacing,  "move the eyes apart", "bring the eyes closer"},
  {"eyeHeight",   &HeadParams::eyeHeight,   "raise the eyes", "lower the eyes"},
  {"browHeight",  &HeadParams::browHeight,  "raise the brows", "lower the brows"},
  {"earSize",     &HeadParams::earSize,     "enlarge the ears", "reduce the ears"},
  {"mouthWidth",  &HeadParams::mouthWidth,  "widen the mouth", "narrow the mouth"},
  {"lipThickness",&HeadParams::lipThickness,"thicken the lips", "thin the lips"},
};
}

FaceMatchReport matchFaceToPhoto(const HeadParams& model, const FaceLandmarks& photo, double tolerance) {
  FaceMatchReport r;
  r.tolerance = tolerance;
  FaceEstimate est = estimateHeadFromLandmarks(photo);
  r.confidence = est.confidence;
  r.notes = est.notes;
  r.notes.push_back("Photo values are estimates from 8 hand-placed points; treat differences as hints, not ground truth.");
  for (const auto& f : kFields) {
    double m = model.*(f.member);
    double ph = est.params.*(f.member);
    double d = ph - m;
    if (std::fabs(d) <= tolerance) {
      r.matched.push_back(f.name);
      continue;
    }
    FaceDifference fd;
    fd.parameter = f.name;
    fd.modelValue = m;
    fd.photoValue = ph;
    fd.delta = d;
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s (model %.2f, photo %.2f)", d > 0 ? f.up : f.down, m, ph);
    fd.suggestion = buf;
    r.differences.push_back(fd);
  }
  return r;
}

} // namespace mss
