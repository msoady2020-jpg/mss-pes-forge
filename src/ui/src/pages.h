#pragma once
#include "app_context.h"
#include <QWidget>
#include <QLabel>
#include <QVBoxLayout>
#include <QTableWidget>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <vector>
#include "mss/team_builder.h"

class MainWindow;

// Base for every section. refresh() is called whenever the section becomes visible.
class PageBase : public QWidget {
  Q_OBJECT
public:
  PageBase(AppContext& ctx, QWidget* parent) : QWidget(parent), ctx_(ctx) {}
  virtual void refresh() {}
protected:
  AppContext& ctx_;
  QVBoxLayout* makeRoot(const QString& title, const QString& subtitle);
  QLabel* badge(bool implemented);
  QWidget* card(QWidget* inner);
  static QTableWidget* table(const QStringList& headers);
};

// ---- real sections ----
class DashboardPage : public PageBase {
  Q_OBJECT
public:
  DashboardPage(AppContext& ctx, QWidget* parent);
  void refresh() override;
private:
  QLabel *statProjects_, *statTeams_, *statPatches_, *statAssets_;
  QTableWidget* projectsTable_;
  QTableWidget* patchesTable_;
  QListWidget* teamsList_;
  QLabel* currentLabel_;
  void openSelected();
  void newProject();
  void copySelected();
  void deleteSelected();
  QString selectedId() const;
};

class TeamBuilderPage : public PageBase {
  Q_OBJECT
public:
  TeamBuilderPage(AppContext& ctx, QWidget* parent);
  void refresh() override;
private:
  QLabel* status_;
  QComboBox* importedCombo_;
  QComboBox* modeCombo_;
  QComboBox* replaceCombo_;
  QCheckBox* autoId_;
  QTableWidget* players_;
  QPlainTextEdit* issues_;
  QPushButton* applyBtn_;
  std::vector<mss::Team> imported_;
  mss::TeamPlan plan_;
  bool planValid_ = false;
  mss::Team* staged();
  void loadTeams();
  void loadPlayers();
  void refillImported();
  void refillReplace();
  void fillPlayerTable();
  void check();
  void apply();
};

class PatchForgePage : public PageBase {
  Q_OBJECT
public:
  PatchForgePage(AppContext& ctx, QWidget* parent);
  void refresh() override;
private:
  QLineEdit *folder_, *output_, *packageName_;
  QListWidget* files_;
  QPlainTextEdit* log_;
  void pickFolder();
  void pickOutput();
  void buildCpk();
  void buildPackage();
};

class PatchManagerPage : public PageBase {
  Q_OBJECT
public:
  PatchManagerPage(AppContext& ctx, QWidget* parent);
  void refresh() override;
private:
  QLabel* gameLabel_;
  QPlainTextEdit* log_;
  QTableWidget* cpkTable_;
  QLabel* cpkInfo_;
  QTableWidget* installs_;
  void scanGame();
  void inspectCpk();
  void installAddon();
  void restoreSelected();
  std::vector<int64_t> installIds_;
};

class AssetLibraryPage : public PageBase {
  Q_OBJECT
public:
  AssetLibraryPage(AppContext& ctx, QWidget* parent);
  void refresh() override;
private:
  QLineEdit *search_, *tags_;
  QComboBox *typeFilter_, *typeNew_;
  QTableWidget* table_;
  void addFile();
  void removeSelected();
};

class SettingsPage : public PageBase {
  Q_OBJECT
public:
  SettingsPage(AppContext& ctx, MainWindow* mw, QWidget* parent);
private:
  QComboBox *language_, *perf_;
  QLineEdit *gamePath_, *blender_, *python_;
  QCheckBox* backup_;
  QLabel* info_;
  MainWindow* mw_;
  void browseGame();
  void save();
};

