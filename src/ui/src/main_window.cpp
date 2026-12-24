#include "main_window.h"
#include "pages.h"
#include "studio_pages.h"
#include "theme.h"
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QStatusBar>
#include <QVBoxLayout>

MainWindow::MainWindow(AppContext& ctx, QWidget* parent) : QMainWindow(parent), ctx_(ctx) {
  setWindowTitle(QStringLiteral("MSS PES FORGE"));
  buildUi();
}

int MainWindow::pageCount() const { return stack_ ? stack_->count() : 0; }
void MainWindow::selectPage(int index) { if (nav_) nav_->setCurrentRow(index); }
QWidget* MainWindow::pageAt(int index) const { return stack_ ? stack_->widget(index) : nullptr; }

void MainWindow::rebuild() {
  buildUi();
}

void MainWindow::buildUi() {
  // Note: rebuilding is triggered from a queued slot, never from inside a page's own handler.
  // Layout direction follows the language: Arabic = right-to-left (sidebar moves to the right).
  QApplication::setLayoutDirection(ctx_.ar() ? Qt::RightToLeft : Qt::LeftToRight);

  auto* root = new QWidget(this);
  root->setObjectName(QStringLiteral("root"));
  auto* h = new QHBoxLayout(root);
  h->setContentsMargins(0, 0, 0, 0);
  h->setSpacing(0);

  auto* side = new QWidget(root);
  side->setObjectName(QStringLiteral("sidebar"));
  side->setFixedWidth(230);
  auto* sv = new QVBoxLayout(side);
  sv->setContentsMargins(0, 18, 0, 10);
  auto* brand = new QLabel(QStringLiteral("MSS PES FORGE"), side);
  brand->setObjectName(QStringLiteral("section"));
  brand->setContentsMargins(20, 0, 20, 8);
  sv->addWidget(brand);

  nav_ = new QListWidget(side);
  nav_->setObjectName(QStringLiteral("nav"));
  nav_->setFocusPolicy(Qt::NoFocus);
  sv->addWidget(nav_, 1);

  stack_ = new QStackedWidget(root);

  struct Entry { QWidget* page; QString title; };
  std::vector<Entry> entries = {
    {new DashboardPage(ctx_, stack_),       ctx_.t("لوحة التحكم", "Dashboard")},
    {new FaceAiStudioPage(ctx_, stack_),    ctx_.t("استوديو الوجوه الذكي", "Face AI Studio")},
    {new Face3DEditorPage(ctx_, stack_),    ctx_.t("محرر الوجه ثلاثي الأبعاد", "Face 3D Editor")},
    {new KitDesignerPage(ctx_, stack_),     ctx_.t("مصمم الأطقم", "Kit Designer")},
    {new PlayerLabPage(ctx_, stack_),       ctx_.t("مختبر اللاعب ثلاثي الأبعاد", "Player 3D Lab")},
    {new TeamBuilderPage(ctx_, stack_),     ctx_.t("منشئ الفرق", "Team Builder")},
    {new PatchForgePage(ctx_, stack_),      ctx_.t("صانع الباتشات", "Patch Forge")},
    {new PatchManagerPage(ctx_, stack_),    ctx_.t("مدير الباتشات", "Patch Manager")},
    {new AssetLibraryPage(ctx_, stack_),    ctx_.t("مكتبة الأصول", "Asset Library")},
    {new SettingsPage(ctx_, this, stack_),  ctx_.t("الإعدادات", "Settings")},
  };
  for (auto& e : entries) {
    stack_->addWidget(e.page);
    auto* item = new QListWidgetItem(e.title, nav_);
    item->setSizeHint(QSize(200, 40));
  }
  nav_->setCurrentRow(0);
  QObject::connect(nav_, &QListWidget::currentRowChanged, stack_, &QStackedWidget::setCurrentIndex);
  QObject::connect(stack_, &QStackedWidget::currentChanged, this, [this](int i) {
    if (auto* p = dynamic_cast<PageBase*>(stack_->widget(i))) p->refresh();
  });

  h->addWidget(side);
  h->addWidget(stack_, 1);
  QWidget* old = centralWidget();
  setCentralWidget(root);
  if (old) old->deleteLater();
  setStyleSheet(theme::stylesheet());
  statusBar()->showMessage(ctx_.t("جاهز — الأداء: ", "Ready — performance: ") +
                           q8(mss::toString(ctx_.settings.performance)));
  if (auto* p = dynamic_cast<PageBase*>(stack_->widget(0))) p->refresh();
}
