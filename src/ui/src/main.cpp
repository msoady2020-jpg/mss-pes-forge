// MSS PES FORGE — Qt6 desktop entry point.
// Options (mainly for automated UI checks):
//   --data-dir <dir>   use another data folder (default: per-user AppData)
//   --lang ar|en       override the saved language for this run
//   --shots <dir>      render every section to PNG and exit
#include "app_context.h"
#include "main_window.h"
#include "mss/logger.h"
#include "mss/settings.h"
#include <QApplication>
#include <QSurfaceFormat>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTimer>
#include <memory>

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QApplication::setApplicationName(QStringLiteral("MSS PES FORGE"));
  QApplication::setStyle(QStringLiteral("Fusion"));
  // OpenGL 2.1 compatibility profile: runs on Intel/Mesa/software renderers (no discrete GPU required).
  QSurfaceFormat fmt;
  fmt.setVersion(2, 1);
  fmt.setProfile(QSurfaceFormat::CompatibilityProfile);
  fmt.setDepthBufferSize(24);
  QSurfaceFormat::setDefaultFormat(fmt);

  QString dataDir, shotsDir, lang;
  for (int i = 1; i + 1 < argc; ++i) {
    QString a = QString::fromLocal8Bit(argv[i]);
    if (a == "--data-dir") dataDir = QString::fromLocal8Bit(argv[++i]);
    else if (a == "--shots") shotsDir = QString::fromLocal8Bit(argv[++i]);
    else if (a == "--lang") lang = QString::fromLocal8Bit(argv[++i]);
  }

  AppContext ctx;
  ctx.dataDir = dataDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : dataDir;
  QDir().mkpath(ctx.dataDir);
  mss::Logger::setLogFile(u8(ctx.dataDir + "/forge.log"));

  mss::loadSettings(u8(ctx.settingsPath()), ctx.settings);
  if (!lang.isEmpty()) ctx.settings.language = u8(lang);

  ctx.projects = std::make_unique<mss::ProjectManager>(u8(ctx.dataDir + "/mss_forge.db"));
  ctx.assets = std::make_unique<mss::AssetLibrary>(u8(ctx.dataDir + "/assets.db"));
  if (!ctx.projects->open() || !ctx.assets->open()) {
    QMessageBox::critical(nullptr, "MSS PES FORGE", "Cannot open database in " + ctx.dataDir + ":\n" +
                          q8(ctx.projects->lastError()));
    return 1;
  }
  // Re-open the last project if there was one (keeps the session across launches).
  if (!ctx.settings.lastProjectId.empty()) {
    mss::Project p;
    if (ctx.projects->openProject(ctx.settings.lastProjectId, p)) { ctx.current = p; ctx.hasCurrent = true; }
  }

  MainWindow w(ctx);
  w.resize(1280, 820);
  ctx.onLanguageChanged = [&w] { QTimer::singleShot(0, &w, [&w] { w.rebuild(); }); };
  w.show();

  if (!shotsDir.isEmpty()) {
    QDir().mkpath(shotsDir);
    for (int i = 0; i < w.pageCount(); ++i) {
      w.selectPage(i);
      for (int k = 0; k < 3; ++k) QApplication::processEvents();
      w.grab().save(shotsDir + QStringLiteral("/section_%1.png").arg(i, 2, 10, QChar('0')));
    }
    return 0;
  }
  return app.exec();
}
