#pragma once
#include "app_context.h"
#include <QMainWindow>
#include <QListWidget>
#include <QStackedWidget>
#include <QWidget>
#include <vector>

// Main window: sidebar with the ten required sections + stacked pages.
class MainWindow : public QMainWindow {
  Q_OBJECT
public:
  explicit MainWindow(AppContext& ctx, QWidget* parent = nullptr);
  void rebuild();                    // re-creates all pages (used after language change)
  int pageCount() const;
  void selectPage(int index);
  QWidget* pageAt(int index) const;

private:
  void buildUi();
  AppContext& ctx_;
  QListWidget* nav_ = nullptr;
  QStackedWidget* stack_ = nullptr;
};
