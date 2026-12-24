#include "mss/i18n.h"
#include <map>
namespace mss {
namespace {
const std::map<std::string, std::pair<std::string,std::string>>& table() {
  static const std::map<std::string, std::pair<std::string,std::string>> T = {
    {"app.title",        {"MSS PES FORGE", "MSS PES FORGE"}},
    {"nav.dashboard",    {"لوحة التحكم", "Dashboard"}},
    {"nav.face_ai",      {"استوديو الوجوه الذكي", "Face AI Studio"}},
    {"nav.face_3d",      {"محرر الوجه ثلاثي الأبعاد", "Face 3D Editor"}},
    {"nav.kit",          {"مصمم الأطقم", "Kit Designer"}},
    {"nav.player_lab",   {"مختبر اللاعب ثلاثي الأبعاد", "Player 3D Lab"}},
    {"nav.team",         {"منشئ الفرق", "Team Builder"}},
    {"nav.patch_forge",  {"صانع الباتشات", "Patch Forge"}},
    {"nav.patch_manager",{"مدير الباتشات", "Patch Manager"}},
    {"nav.assets",       {"مكتبة الأصول", "Asset Library"}},
    {"nav.settings",     {"الإعدادات", "Settings"}},
    {"action.new_project", {"مشروع جديد", "New Project"}},
    {"action.save",      {"حفظ", "Save"}},
    {"action.open",      {"فتح", "Open"}},
    {"action.scan_game", {"فحص اللعبة", "Scan Game"}},
    {"action.build_patch", {"بناء الباتش", "Build Patch"}},
    {"action.install",   {"تثبيت", "Install"}},
    {"action.restore",   {"استعادة", "Restore"}},
    {"action.pause",     {"إيقاف مؤقت", "Pause"}},
    {"action.resume",    {"استكمال", "Resume"}},
    {"perf.low",         {"وضع الموارد المنخفضة", "Low Resource"}},
    {"perf.balanced",    {"وضع متوازن", "Balanced"}},
    {"perf.quality",     {"وضع الجودة", "Quality"}},
  };
  return T;
}
}
void Translator::setLanguage(const std::string& lang) { lang_ = (lang == "en") ? "en" : "ar"; }
std::string Translator::tr(const std::string& key) const {
  auto it = table().find(key);
  if (it == table().end()) return key;
  return (lang_ == "ar") ? it->second.first : it->second.second;
}
} // namespace mss
