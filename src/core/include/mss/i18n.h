#pragma once
#include <string>
namespace mss {

// Bilingual UI strings (Arabic default, English). RTL is derived from language.
class Translator {
public:
  void setLanguage(const std::string& lang);   // "ar" | "en"
  std::string language() const { return lang_; }
  bool isRtl() const { return lang_ == "ar"; }
  std::string tr(const std::string& key) const; // falls back to key itself
private:
  std::string lang_ = "ar";
};

} // namespace mss
