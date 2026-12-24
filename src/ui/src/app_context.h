#pragma once
#include "mss/asset_library.h"
#include "mss/head_model.h"
#include "mss/models.h"
#include "mss/project_manager.h"
#include "mss/settings.h"
#include <QString>
#include <functional>
#include <memory>

// Shared application state: data folder, settings, databases and the open project.
struct AppContext {
  QString dataDir;
  mss::AppSettings settings;
  std::unique_ptr<mss::ProjectManager> projects;
  std::unique_ptr<mss::AssetLibrary> assets;
  mss::HeadParams headParams;        // shared between Face AI Studio, Face 3D Editor and Player 3D Lab
  mss::Project current;
  bool hasCurrent = false;
  std::function<void()> onLanguageChanged;

  bool ar() const { return settings.language != "en"; }
  // Bilingual text helper: Arabic when language is "ar", otherwise English.
  QString t(const char* arText, const char* enText) const {
    return QString::fromUtf8(ar() ? arText : enText);
  }
  QString settingsPath() const { return dataDir + "/settings.json"; }
  void saveSettings() { mss::saveSettings(settingsPath().toUtf8().toStdString(), settings); }
};

inline std::string u8(const QString& s) { return s.toUtf8().toStdString(); }
inline QString q8(const std::string& s) { return QString::fromUtf8(s.data(), static_cast<int>(s.size())); }
