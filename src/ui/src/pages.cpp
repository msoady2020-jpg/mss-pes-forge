#include "pages.h"
#include "main_window.h"
#include "mss/cpk.h"
#include "mss/logger.h"
#include "mss/patch_package.h"
#include "mss/pes_database.h"
#include "mss/pes_scanner.h"
#include "mss/util.h"
#include <QCheckBox>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSplitter>
#include <QSpinBox>
#include <QTimer>

// ---------------- PageBase helpers ----------------
QVBoxLayout* PageBase::makeRoot(const QString& title, const QString& subtitle) {
  auto* outer = new QVBoxLayout(this);
  outer->setContentsMargins(28, 22, 28, 18);
  outer->setSpacing(12);
  auto* t = new QLabel(title, this);
  t->setObjectName(QStringLiteral("title"));
  outer->addWidget(t);
  if (!subtitle.isEmpty()) {
    auto* s = new QLabel(subtitle, this);
    s->setObjectName(QStringLiteral("muted"));
    s->setWordWrap(true);
    outer->addWidget(s);
  }
  return outer;
}

QLabel* PageBase::badge(bool implemented) {
  auto* b = new QLabel(implemented ? ctx_.t("منفذ", "Implemented") : ctx_.t("غير منفذ بعد", "Not implemented yet"), this);
  b->setObjectName(implemented ? QStringLiteral("badgeOk") : QStringLiteral("badgeTodo"));
  return b;
}

QWidget* PageBase::card(QWidget* inner) {
  auto* f = new QFrame(this);
  f->setObjectName(QStringLiteral("card"));
  auto* l = new QVBoxLayout(f);
  l->setContentsMargins(16, 14, 16, 14);
  l->addWidget(inner);
  return f;
}

QTableWidget* PageBase::table(const QStringList& headers) {
  auto* t = new QTableWidget(0, headers.size());
  t->setHorizontalHeaderLabels(headers);
  t->setSelectionBehavior(QAbstractItemView::SelectRows);
  t->setSelectionMode(QAbstractItemView::SingleSelection);
  t->setEditTriggers(QAbstractItemView::NoEditTriggers);
  t->setAlternatingRowColors(true);
  t->verticalHeader()->setVisible(false);
  t->horizontalHeader()->setStretchLastSection(true);
  t->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
  return t;
}

static QPushButton* btn(const QString& text, QWidget* parent, bool primary = false) {
  auto* b = new QPushButton(text, parent);
  if (primary) b->setObjectName(QStringLiteral("primary"));
  return b;
}

static void setCell(QTableWidget* t, int row, int col, const QString& text) {
  auto* it = new QTableWidgetItem(text);
  it->setTextAlignment(Qt::AlignVCenter | Qt::AlignLeft);
  t->setItem(row, col, it);
}

static void msg(QWidget* p, const QString& title, const QString& text) {
  QMessageBox::information(p, title, text);
}

// ======================= Dashboard =======================
DashboardPage::DashboardPage(AppContext& ctx, QWidget* parent) : PageBase(ctx, parent) {
  QVBoxLayout* root = makeRoot(ctx_.t("لوحة التحكم", "Dashboard"),
    ctx_.t("المشروعات الأخيرة والفرق والباتشات. كل بيانات هذه الصفحة تُقرأ من قاعدة بيانات SQLite المحلية.",
           "Recent projects, teams and patches. All data here is read from the local SQLite database."));

  auto* stats = new QHBoxLayout();
  auto makeStat = [&](QLabel*& value, const QString& caption) {
    auto* box = new QWidget(this);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    value = new QLabel("0", box);
    value->setObjectName(QStringLiteral("stat"));
    auto* c = new QLabel(caption, box);
    c->setObjectName(QStringLiteral("muted"));
    v->addWidget(value);
    v->addWidget(c);
    stats->addWidget(card(box), 1);
  };
  makeStat(statProjects_, ctx_.t("المشروعات", "Projects"));
  makeStat(statTeams_, ctx_.t("فرق المشروع الحالي", "Teams in current project"));
  makeStat(statPatches_, ctx_.t("الباتشات المثبتة", "Patch installs"));
  makeStat(statAssets_, ctx_.t("الأصول", "Assets"));
  root->addLayout(stats);

  currentLabel_ = new QLabel(this);
  currentLabel_->setObjectName(QStringLiteral("section"));
  root->addWidget(currentLabel_);

  auto* bar = new QHBoxLayout();
  auto* bNew = btn(ctx_.t("مشروع جديد", "New project"), this, true);
  auto* bOpen = btn(ctx_.t("فتح المحدد", "Open selected"), this);
  auto* bCopy = btn(ctx_.t("نسخ المحدد", "Copy selected"), this);
  auto* bDel = btn(ctx_.t("حذف المحدد", "Delete selected"), this);
  bar->addWidget(bNew); bar->addWidget(bOpen); bar->addWidget(bCopy); bar->addWidget(bDel); bar->addStretch();
  root->addLayout(bar);
  connect(bNew, &QPushButton::clicked, this, &DashboardPage::newProject);
  connect(bOpen, &QPushButton::clicked, this, &DashboardPage::openSelected);
  connect(bCopy, &QPushButton::clicked, this, &DashboardPage::copySelected);
  connect(bDel, &QPushButton::clicked, this, &DashboardPage::deleteSelected);

  projectsTable_ = table({ctx_.t("الاسم", "Name"), ctx_.t("آخر تعديل", "Modified"), ctx_.t("الفرق", "Teams"),
                          ctx_.t("اللاعبون", "Players"), ctx_.t("الوجوه", "Faces")});
  projectsTable_->setMinimumHeight(170);
  connect(projectsTable_, &QTableWidget::cellDoubleClicked, this, [this](int, int) { openSelected(); });
  root->addWidget(projectsTable_, 2);

  auto* lower = new QSplitter(Qt::Horizontal, this);
  teamsList_ = new QListWidget(lower);
  teamsList_->setObjectName(QStringLiteral("list"));
  patchesTable_ = table({ctx_.t("الباتش", "Patch"), ctx_.t("الوضع", "Mode"), ctx_.t("الحالة", "Status"),
                         ctx_.t("التاريخ", "Date")});
  lower->addWidget(card(teamsList_));
  lower->addWidget(patchesTable_);
  lower->setStretchFactor(1, 2);
  root->addWidget(lower, 2);
}

QString DashboardPage::selectedId() const {
  int r = projectsTable_->currentRow();
  if (r < 0) return QString();
  auto* it = projectsTable_->item(r, 0);
  return it ? it->data(Qt::UserRole).toString() : QString();
}

void DashboardPage::refresh() {
  auto list = ctx_.projects->listProjects();
  projectsTable_->setRowCount(0);
  for (auto& s : list) {
    int r = projectsTable_->rowCount();
    projectsTable_->insertRow(r);
    setCell(projectsTable_, r, 0, q8(s.name));
    projectsTable_->item(r, 0)->setData(Qt::UserRole, q8(s.id));
    setCell(projectsTable_, r, 1, q8(s.modifiedAt));
    setCell(projectsTable_, r, 2, QString::number(s.teamCount));
    setCell(projectsTable_, r, 3, QString::number(s.playerCount));
    setCell(projectsTable_, r, 4, QString::number(s.faceCount));
  }
  statProjects_->setText(QString::number(list.size()));
  statTeams_->setText(QString::number(ctx_.hasCurrent ? ctx_.current.teams.size() : 0));
  auto installs = ctx_.projects->listPatchInstalls();
  statPatches_->setText(QString::number(installs.size()));
  statAssets_->setText(QString::number(ctx_.assets->listAll().size()));

  currentLabel_->setText(ctx_.hasCurrent
    ? ctx_.t("المشروع الحالي: ", "Current project: ") + q8(ctx_.current.name)
    : ctx_.t("لا يوجد مشروع مفتوح — افتح مشروعًا من القائمة أو أنشئ واحدًا.", "No project open — open one from the list or create a new one."));

  teamsList_->clear();
  if (ctx_.hasCurrent) {
    for (auto& t : ctx_.current.teams) {
      teamsList_->addItem(q8(t.name) + QStringLiteral("  —  ") + QString::number(t.players.size()) +
                          ctx_.t(" لاعب", " players"));
    }
    if (ctx_.current.teams.empty()) teamsList_->addItem(ctx_.t("لا توجد فرق بعد", "No teams yet"));
  } else {
    teamsList_->addItem(ctx_.t("افتح مشروعًا لعرض فرقه", "Open a project to see its teams"));
  }

  patchesTable_->setRowCount(0);
  for (auto& r : installs) {
    int row = patchesTable_->rowCount();
    patchesTable_->insertRow(row);
    setCell(patchesTable_, row, 0, q8(r.name));
    setCell(patchesTable_, row, 1, q8(r.mode));
    setCell(patchesTable_, row, 2, q8(r.status));
    setCell(patchesTable_, row, 3, q8(r.installedAt));
  }
}

void DashboardPage::newProject() {
  bool ok = false;
  QString name = QInputDialog::getText(this, ctx_.t("مشروع جديد", "New project"),
    ctx_.t("اسم المشروع:", "Project name:"), QLineEdit::Normal, QString(), &ok);
  if (!ok || name.trimmed().isEmpty()) return;
  mss::Project p;
  if (!ctx_.projects->createProject(u8(name.trimmed()), "", p)) {
    msg(this, ctx_.t("خطأ", "Error"), q8(ctx_.projects->lastError()));
    return;
  }
  ctx_.current = p; ctx_.hasCurrent = true;
  ctx_.settings.lastProjectId = p.id; ctx_.saveSettings();
  refresh();
}

void DashboardPage::openSelected() {
  QString id = selectedId();
  if (id.isEmpty()) return;
  mss::Project p;
  if (!ctx_.projects->openProject(u8(id), p)) { msg(this, ctx_.t("خطأ", "Error"), q8(ctx_.projects->lastError())); return; }
  ctx_.current = p; ctx_.hasCurrent = true;
  ctx_.settings.lastProjectId = p.id; ctx_.saveSettings();
  refresh();
}

void DashboardPage::copySelected() {
  QString id = selectedId();
  if (id.isEmpty()) return;
  mss::Project c;
  if (!ctx_.projects->copyProject(u8(id), c)) { msg(this, ctx_.t("خطأ", "Error"), q8(ctx_.projects->lastError())); return; }
  refresh();
}

void DashboardPage::deleteSelected() {
  QString id = selectedId();
  if (id.isEmpty()) return;
  auto answer = QMessageBox::question(this, ctx_.t("حذف المشروع", "Delete project"),
    ctx_.t("هل تريد حذف المشروع المحدد من قاعدة البيانات؟ (لا يحذف ملفات اللعبة)",
           "Delete the selected project from the database? (game files are not touched)"));
  if (answer != QMessageBox::Yes) return;
  ctx_.projects->deleteProject(u8(id));
  if (ctx_.hasCurrent && q8(ctx_.current.id) == id) { ctx_.hasCurrent = false; ctx_.current = mss::Project{}; }
  refresh();
}

// ======================= Team Builder =======================
TeamBuilderPage::TeamBuilderPage(AppContext& ctx, QWidget* parent) : PageBase(ctx, parent) {
  QVBoxLayout* root = makeRoot(ctx_.t("منشئ الفرق", "Team Builder"),
    ctx_.t("استيراد فرق ولاعبين من CSV أو JSON، ثم إضافة فريق جديد أو استبدال فريق موجود في المشروع. "
           "قبل الاستبدال تُحفظ لقطة كاملة من الفريق القديم.",
           "Import teams and players from CSV/JSON, then ADD a new team or REPLACE an existing one in the project. "
           "A full snapshot of the old team is saved before any replacement."));
  status_ = new QLabel(this);
  status_->setObjectName(QStringLiteral("muted"));
  root->addWidget(status_);

  auto* row1 = new QHBoxLayout();
  auto* bTeams = btn(ctx_.t("استيراد ملف الفرق (CSV/JSON)", "Import teams file (CSV/JSON)"), this);
  auto* bPlayers = btn(ctx_.t("استيراد لاعبي الفريق المحدد (CSV)", "Import players for selected team (CSV)"), this);
  row1->addWidget(bTeams); row1->addWidget(bPlayers); row1->addStretch();
  root->addLayout(row1);
  connect(bTeams, &QPushButton::clicked, this, &TeamBuilderPage::loadTeams);
  connect(bPlayers, &QPushButton::clicked, this, &TeamBuilderPage::loadPlayers);

  importedCombo_ = new QComboBox(this);
  connect(importedCombo_, &QComboBox::currentIndexChanged, this, [this](int) { fillPlayerTable(); planValid_ = false; });

  modeCombo_ = new QComboBox(this);
  modeCombo_->addItem(ctx_.t("إضافة فريق جديد (ADD NEW)", "ADD NEW team"), 0);
  modeCombo_->addItem(ctx_.t("استبدال فريق موجود (REPLACE EXISTING)", "REPLACE EXISTING team"), 1);
  replaceCombo_ = new QComboBox(this);
  autoId_ = new QCheckBox(ctx_.t("تعيين معرّف حر تلقائيًا عند الإضافة", "Assign a free team ID automatically on ADD"), this);
  autoId_->setChecked(true);
  connect(modeCombo_, &QComboBox::currentIndexChanged, this, [this](int i) {
    replaceCombo_->setEnabled(i == 1); planValid_ = false; });
  replaceCombo_->setEnabled(false);

  auto* form = new QGridLayout();
  form->addWidget(new QLabel(ctx_.t("الفريق المستورد:", "Imported team:"), this), 0, 0);
  form->addWidget(importedCombo_, 0, 1);
  form->addWidget(new QLabel(ctx_.t("طريقة الإضافة:", "Mode:"), this), 1, 0);
  form->addWidget(modeCombo_, 1, 1);
  form->addWidget(new QLabel(ctx_.t("الفريق المراد استبداله:", "Team to replace:"), this), 2, 0);
  form->addWidget(replaceCombo_, 2, 1);
  form->addWidget(autoId_, 3, 1);
  root->addLayout(form);

  players_ = table({ctx_.t("المعرّف", "ID"), ctx_.t("الاسم", "Name"), ctx_.t("الرقم", "No."), ctx_.t("المركز", "Position")});
  players_->setMinimumHeight(180);
  root->addWidget(players_, 1);

  issues_ = new QPlainTextEdit(this);
  issues_->setReadOnly(true);
  issues_->setMaximumHeight(120);
  root->addWidget(issues_);

  auto* row2 = new QHBoxLayout();
  auto* bCheck = btn(ctx_.t("فحص التعارضات", "Check conflicts"), this);
  applyBtn_ = btn(ctx_.t("تطبيق وحفظ في المشروع", "Apply and save to project"), this, true);
  row2->addWidget(bCheck); row2->addWidget(applyBtn_); row2->addStretch();
  root->addLayout(row2);
  connect(bCheck, &QPushButton::clicked, this, &TeamBuilderPage::check);
  connect(applyBtn_, &QPushButton::clicked, this, &TeamBuilderPage::apply);
}

mss::Team* TeamBuilderPage::staged() {
  int i = importedCombo_->currentIndex();
  if (i < 0 || i >= static_cast<int>(imported_.size())) return nullptr;
  return &imported_[static_cast<size_t>(i)];
}

void TeamBuilderPage::refresh() {
  if (ctx_.hasCurrent) status_->setText(ctx_.t("المشروع: ", "Project: ") + q8(ctx_.current.name) +
    ctx_.t("  —  الفرق الحالية: ", "  —  current teams: ") + QString::number(ctx_.current.teams.size()));
  else status_->setText(ctx_.t("افتح مشروعًا أولًا من لوحة التحكم.", "Open a project first from the Dashboard."));
  applyBtn_->setEnabled(ctx_.hasCurrent);
  refillReplace();
}

void TeamBuilderPage::refillImported() {
  int keep = importedCombo_->currentIndex();
  importedCombo_->blockSignals(true);
  importedCombo_->clear();
  for (auto& t : imported_) importedCombo_->addItem(q8(t.name) + QStringLiteral("  (") + QString::number(t.players.size()) + QStringLiteral(")"));
  if (keep >= 0 && keep < importedCombo_->count()) importedCombo_->setCurrentIndex(keep);
  importedCombo_->blockSignals(false);
  fillPlayerTable();
}

void TeamBuilderPage::refillReplace() {
  replaceCombo_->clear();
  if (ctx_.hasCurrent)
    for (auto& t : ctx_.current.teams) replaceCombo_->addItem(q8(t.name) + QStringLiteral("  [ID ") + QString::number(t.id) + QStringLiteral("]"), QVariant::fromValue<qlonglong>(t.id));
}

void TeamBuilderPage::fillPlayerTable() {
  players_->setRowCount(0);
  mss::Team* t = staged();
  if (!t) return;
  for (auto& p : t->players) {
    int r = players_->rowCount();
    players_->insertRow(r);
    setCell(players_, r, 0, QString::number(p.id));
    setCell(players_, r, 1, q8(p.name));
    setCell(players_, r, 2, QString::number(p.shirtNumber));
    setCell(players_, r, 3, q8(p.position));
  }
}

void TeamBuilderPage::loadTeams() {
  QString path = QFileDialog::getOpenFileName(this, ctx_.t("اختر ملف الفرق", "Choose teams file"), QString(),
    QStringLiteral("Teams (*.csv *.json)"));
  if (path.isEmpty()) return;
  mss::PesDatabaseReader rd;
  std::vector<mss::Team> teams; std::vector<std::string> errs;
  bool ok = path.endsWith(".json", Qt::CaseInsensitive)
              ? rd.importTeamsJson(u8(path), teams, errs)
              : rd.importTeamsCsv(u8(path), teams, errs);
  for (auto& t : teams) imported_.push_back(t);
  refillImported();
  QString text = ok ? ctx_.t("تم استيراد ", "Imported ") + QString::number(teams.size()) + ctx_.t(" فريق.", " team(s).")
                    : ctx_.t("فشل الاستيراد.", "Import failed.");
  for (auto& e : errs) text += "\n" + q8(e);
  issues_->setPlainText(text);
  planValid_ = false;
}

void TeamBuilderPage::loadPlayers() {
  mss::Team* t = staged();
  if (!t) { msg(this, ctx_.t("تنبيه", "Notice"), ctx_.t("استورد فريقًا أولًا.", "Import a team first.")); return; }
  QString path = QFileDialog::getOpenFileName(this, ctx_.t("اختر ملف اللاعبين", "Choose players file"), QString(),
    QStringLiteral("Players (*.csv)"));
  if (path.isEmpty()) return;
  mss::PesDatabaseReader rd;
  std::vector<mss::Player> players; std::vector<std::string> errs;
  bool ok = rd.importPlayersCsv(u8(path), players, errs);
  if (ok) t->players = players;
  fillPlayerTable();
  refillImported();
  QString text = ok ? ctx_.t("تم تحميل ", "Loaded ") + QString::number(players.size()) + ctx_.t(" لاعب.", " player(s).")
                    : ctx_.t("فشل قراءة اللاعبين.", "Could not read players.");
  for (auto& e : errs) text += "\n" + q8(e);
  issues_->setPlainText(text);
  planValid_ = false;
}

void TeamBuilderPage::check() {
  mss::Team* t = staged();
  if (!t) { issues_->setPlainText(ctx_.t("لا يوجد فريق مستورد.", "No imported team.")); planValid_ = false; return; }
  if (!ctx_.hasCurrent) { issues_->setPlainText(ctx_.t("افتح مشروعًا أولًا.", "Open a project first.")); planValid_ = false; return; }
  plan_ = mss::TeamPlan{};
  plan_.team = *t;
  plan_.mode = modeCombo_->currentData().toInt() == 1 ? mss::TeamAddMode::ReplaceExisting : mss::TeamAddMode::AddNew;
  if (plan_.mode == mss::TeamAddMode::AddNew) {
    if (autoId_->isChecked()) plan_.team.id = mss::TeamBuilder::nextFreeTeamId(ctx_.current);
  } else {
    plan_.replaceTeamId = replaceCombo_->currentData().toLongLong();
    for (auto& old : ctx_.current.teams)
      if (old.id == plan_.replaceTeamId) {
        plan_.mappings = mss::TeamBuilder::mapByShirtNumber(old, plan_.team);
        plan_.team.id = old.id;   // keep the slot ID the game table refers to
      }
  }
  auto conflicts = mss::TeamBuilder::analyze(ctx_.current, plan_);
  QStringList lines;
  if (conflicts.empty()) lines << ctx_.t("✔ لا توجد تعارضات.", "✔ No conflicts found.");
  for (auto& c : conflicts) lines << "✖ " + q8(c);
  if (plan_.mode == mss::TeamAddMode::ReplaceExisting)
    lines << ctx_.t("ربط اللاعبين بالقميص: ", "Shirt-number player mapping: ") + QString::number(plan_.mappings.size()) +
             ctx_.t(" لاعب — راجع الربط قبل التطبيق.", " player(s) — review before applying.");
  for (auto& p : plan_.team.players)
    if (p.id > 0 && p.id < 1048576)
      lines << ctx_.t("تنبيه: معرّف اللاعب ", "Note: player ID ") + QString::number(p.id) +
               ctx_.t(" أقل من 1048576؛ قد يتعارض مع لاعبي القاعدة الأصلية.",
                      " is below 1048576; it may clash with base-database players.");
  issues_->setPlainText(lines.join("\n"));
  planValid_ = conflicts.empty();
}

void TeamBuilderPage::apply() {
  check();
  if (!planValid_) return;
  if (plan_.mode == mss::TeamAddMode::ReplaceExisting) {
    // Snapshot the old team first so it can be restored.
    for (auto& old : ctx_.current.teams)
      if (old.id == plan_.replaceTeamId) {
        QString dir = ctx_.dataDir + "/snapshots";
        QDir().mkpath(dir);
        QString file = dir + QStringLiteral("/team_%1_%2.json").arg(old.id).arg(QDateTime::currentSecsSinceEpoch());
        if (!mss::writeTextFile(u8(file), mss::teamSnapshotJson(old))) {
          msg(this, ctx_.t("خطأ", "Error"), ctx_.t("تعذر حفظ لقطة الفريق القديم؛ أُلغي الاستبدال.", "Could not save the old team snapshot; replacement cancelled."));
          return;
        }
      }
  }
  mss::Team snapshot;
  std::vector<std::string> errs;
  if (!mss::TeamBuilder::apply(ctx_.current, plan_, snapshot, errs)) {
    issues_->setPlainText(q8(errs.empty() ? std::string("apply failed") : errs.front()));
    return;
  }
  if (!ctx_.projects->saveProject(ctx_.current)) {
    msg(this, ctx_.t("خطأ", "Error"), q8(ctx_.projects->lastError()));
    return;
  }
  issues_->setPlainText(ctx_.t("تمت الإضافة/الاستبدال وحفظ المشروع.", "Team added/replaced and project saved."));
  planValid_ = false;
  refresh();
}

// ======================= Patch Forge =======================
PatchForgePage::PatchForgePage(AppContext& ctx, QWidget* parent) : PageBase(ctx, parent) {
  QVBoxLayout* root = makeRoot(ctx_.t("صانع الباتشات", "Patch Forge"),
    ctx_.t("يحوّل مجلد ملفات إلى ملف CPK غير مضغوط، أو إلى حزمة إضافة (manifest + SHA-256) قابلة للتثبيت بنسخ احتياطي.",
           "Turns a folder of files into an uncompressed CPK, or into an add-on package (manifest + SHA-256) ready to install with backup."));
  auto* f = new QGridLayout();
  folder_ = new QLineEdit(this);
  output_ = new QLineEdit(ctx_.dataDir + "/out/mss_addon.cpk", this);
  packageName_ = new QLineEdit(ctx_.t("إضافة تجريبية", "Test addon"), this);
  auto* bFolder = btn(ctx_.t("اختيار المجلد", "Choose folder"), this);
  auto* bOut = btn(ctx_.t("مكان الحفظ", "Output file"), this);
  f->addWidget(new QLabel(ctx_.t("مجلد الملفات:", "Source folder:"), this), 0, 0);
  f->addWidget(folder_, 0, 1); f->addWidget(bFolder, 0, 2);
  f->addWidget(new QLabel(ctx_.t("ملف CPK الناتج:", "Output CPK:"), this), 1, 0);
  f->addWidget(output_, 1, 1); f->addWidget(bOut, 1, 2);
  f->addWidget(new QLabel(ctx_.t("اسم الحزمة:", "Package name:"), this), 2, 0);
  f->addWidget(packageName_, 2, 1);
  root->addLayout(f);
  connect(bFolder, &QPushButton::clicked, this, &PatchForgePage::pickFolder);
  connect(bOut, &QPushButton::clicked, this, &PatchForgePage::pickOutput);

  files_ = new QListWidget(this);
  files_->setObjectName(QStringLiteral("list"));
  root->addWidget(files_, 1);

  auto* bar = new QHBoxLayout();
  auto* bCpk = btn(ctx_.t("بناء ملف CPK", "Build CPK"), this, true);
  auto* bPkg = btn(ctx_.t("إنشاء حزمة إضافة", "Create add-on package"), this);
  bar->addWidget(bCpk); bar->addWidget(bPkg); bar->addStretch();
  root->addLayout(bar);
  connect(bCpk, &QPushButton::clicked, this, &PatchForgePage::buildCpk);
  connect(bPkg, &QPushButton::clicked, this, &PatchForgePage::buildPackage);

  log_ = new QPlainTextEdit(this);
  log_->setReadOnly(true);
  log_->setMaximumHeight(150);
  root->addWidget(log_);
  auto* note = new QLabel(ctx_.t("تنبيه: لا يُحمَّل ملف CPK جديد داخل اللعبة قبل تحديث DpFileList.bin، وهذه الخطوة لم تُؤتمت بعد. "
                                 "جرّب دائمًا على نسخة منفصلة من اللعبة.",
                                 "Note: a new CPK is not loaded by the game until DpFileList.bin is regenerated — not automated yet. "
                                 "Always test on a separate copy of the game."), this);
  note->setWordWrap(true);
  note->setObjectName(QStringLiteral("muted"));
  root->addWidget(note);
}

void PatchForgePage::refresh() {}

void PatchForgePage::pickFolder() {
  QString d = QFileDialog::getExistingDirectory(this, ctx_.t("مجلد الملفات", "Source folder"), folder_->text());
  if (d.isEmpty()) return;
  folder_->setText(d);
  files_->clear();
  QDirIterator it(d, QDir::Files, QDirIterator::Subdirectories);
  while (it.hasNext()) {
    it.next();
    files_->addItem(QDir(d).relativeFilePath(it.filePath()).replace('\\', '/'));
  }
  log_->setPlainText(ctx_.t("عدد الملفات: ", "Files: ") + QString::number(files_->count()));
}

void PatchForgePage::pickOutput() {
  QString f = QFileDialog::getSaveFileName(this, ctx_.t("حفظ CPK", "Save CPK"), output_->text(), QStringLiteral("CPK (*.cpk)"));
  if (!f.isEmpty()) output_->setText(f);
}

void PatchForgePage::buildCpk() {
  if (folder_->text().isEmpty() || files_->count() == 0) { log_->setPlainText(ctx_.t("اختر مجلدًا يحتوي ملفات.", "Choose a folder with files.")); return; }
  std::vector<mss::cri::CpkInputFile> in;
  for (int i = 0; i < files_->count(); ++i) {
    QString rel = files_->item(i)->text();
    in.push_back({u8(rel), u8(folder_->text() + "/" + rel)});
  }
  std::string err;
  if (!mss::cri::writeCpk(u8(output_->text()), in, err)) { log_->setPlainText(q8(err)); return; }
  // read back to verify the container we just wrote
  mss::cri::CpkArchive ar;
  if (!ar.open(u8(output_->text()), err)) { log_->setPlainText(ctx_.t("فشل التحقق من CPK: ", "CPK verification failed: ") + q8(err)); return; }
  log_->setPlainText(ctx_.t("تم بناء CPK وقراءته للتحقق: ", "CPK built and read back: ") + QString::number(ar.entries().size()) +
                     ctx_.t(" ملف → ", " file(s) → ") + output_->text());
}

void PatchForgePage::buildPackage() {
  if (folder_->text().isEmpty()) { log_->setPlainText(ctx_.t("اختر مجلدًا أولًا.", "Choose a folder first.")); return; }
  mss::PatchPackage pkg; std::string err;
  if (!pkg.buildFromDirectory(u8(folder_->text()), u8(packageName_->text()), "addon", err)) { log_->setPlainText(q8(err)); return; }
  QString dest = ctx_.dataDir + "/packages/" + QString::fromStdString(pkg.id);
  if (!pkg.saveManifest(u8(dest))) { log_->setPlainText(ctx_.t("تعذر كتابة manifest.json", "Cannot write manifest.json")); return; }
  int copied = 0;
  for (auto& f : pkg.files)
    if (mss::copyFile(u8(folder_->text() + "/" + q8(f.relativePath)), u8(dest + "/" + q8(f.relativePath)))) ++copied;
  log_->setPlainText(ctx_.t("تم إنشاء الحزمة مع manifest وSHA-256: ", "Package created with manifest and SHA-256: ") +
                     dest + QStringLiteral("\n") + QString::number(copied) + ctx_.t(" ملف منسوخ.", " file(s) copied."));
}

// ======================= Patch Manager =======================
PatchManagerPage::PatchManagerPage(AppContext& ctx, QWidget* parent) : PageBase(ctx, parent) {
  QVBoxLayout* root = makeRoot(ctx_.t("مدير الباتشات", "Patch Manager"),
    ctx_.t("فحص مجلد اللعبة، فحص ملفات CPK، تثبيت حزمة إضافة مع نسخ احتياطي، واستعادة أي تثبيت سابق.",
           "Scan the game folder, inspect CPK files, install an add-on package with backup, and restore any previous install."));
  gameLabel_ = new QLabel(this);
  gameLabel_->setObjectName(QStringLiteral("section"));
  root->addWidget(gameLabel_);

  auto* bar = new QHBoxLayout();
  auto* bScan = btn(ctx_.t("فحص مجلد اللعبة", "Scan game folder"), this);
  auto* bCpk = btn(ctx_.t("فحص ملف CPK…", "Inspect CPK…"), this);
  auto* bInstall = btn(ctx_.t("تثبيت حزمة إضافة…", "Install add-on package…"), this, true);
  auto* bRestore = btn(ctx_.t("استعادة المحدد", "Restore selected"), this);
  bar->addWidget(bScan); bar->addWidget(bCpk); bar->addWidget(bInstall); bar->addWidget(bRestore); bar->addStretch();
  root->addLayout(bar);
  connect(bScan, &QPushButton::clicked, this, &PatchManagerPage::scanGame);
  connect(bCpk, &QPushButton::clicked, this, &PatchManagerPage::inspectCpk);
  connect(bInstall, &QPushButton::clicked, this, &PatchManagerPage::installAddon);
  connect(bRestore, &QPushButton::clicked, this, &PatchManagerPage::restoreSelected);

  log_ = new QPlainTextEdit(this);
  log_->setReadOnly(true);
  log_->setMaximumHeight(140);
  root->addWidget(log_);

  cpkInfo_ = new QLabel(this);
  cpkInfo_->setObjectName(QStringLiteral("muted"));
  root->addWidget(cpkInfo_);
  cpkTable_ = table({ctx_.t("المسار داخل الأرشيف", "Path in archive"), ctx_.t("الحجم المخزَّن", "Stored size"),
                     ctx_.t("الحجم الأصلي", "Extracted size"), ctx_.t("مضغوط", "Compressed")});
  cpkTable_->setMinimumHeight(120);
  root->addWidget(cpkTable_, 1);

  root->addWidget(new QLabel(ctx_.t("سجل التثبيت", "Install history"), this));
  installs_ = table({ctx_.t("الحزمة", "Package"), ctx_.t("الوضع", "Mode"), ctx_.t("مسار اللعبة", "Game path"),
                     ctx_.t("التاريخ", "Date"), ctx_.t("الحالة", "Status")});
  installs_->setMinimumHeight(130);
  root->addWidget(installs_, 1);
}

void PatchManagerPage::refresh() {
  gameLabel_->setText(ctx_.t("مجلد اللعبة: ", "Game folder: ") +
                      (ctx_.settings.gamePath.empty() ? ctx_.t("غير محدد — اضبطه من الإعدادات", "not set — set it in Settings")
                                                     : q8(ctx_.settings.gamePath)));
  auto recs = ctx_.projects->listPatchInstalls();
  installs_->setRowCount(0);
  installIds_.clear();
  for (auto& r : recs) {
    int row = installs_->rowCount();
    installs_->insertRow(row);
    setCell(installs_, row, 0, q8(r.name));
    setCell(installs_, row, 1, q8(r.mode));
    setCell(installs_, row, 2, q8(r.gamePath));
    setCell(installs_, row, 3, q8(r.installedAt));
    setCell(installs_, row, 4, q8(r.status));
    installIds_.push_back(r.id);
  }
}

void PatchManagerPage::scanGame() {
  if (ctx_.settings.gamePath.empty()) { log_->setPlainText(ctx_.t("حدد مجلد اللعبة من الإعدادات أولًا.", "Set the game folder in Settings first.")); return; }
  mss::PesGameScanner sc;
  auto r = sc.scan(ctx_.settings.gamePath);
  log_->setPlainText(q8(r.summary()));
}

void PatchManagerPage::inspectCpk() {
  QString path = QFileDialog::getOpenFileName(this, ctx_.t("اختر ملف CPK", "Choose CPK file"), QString(), QStringLiteral("CPK (*.cpk)"));
  if (path.isEmpty()) return;
  mss::cri::CpkArchive ar; std::string err;
  cpkTable_->setRowCount(0);
  if (!ar.open(u8(path), err)) { cpkInfo_->setText(ctx_.t("تعذر فتح الملف: ", "Cannot open: ") + q8(err)); return; }
  for (auto& e : ar.entries()) {
    int r = cpkTable_->rowCount();
    cpkTable_->insertRow(r);
    setCell(cpkTable_, r, 0, q8(e.fullPath()));
    setCell(cpkTable_, r, 1, QString::number(e.fileSize));
    setCell(cpkTable_, r, 2, QString::number(e.extractSize));
    setCell(cpkTable_, r, 3, e.compressed() ? ctx_.t("نعم (غير مدعوم بعد)", "Yes (not supported yet)") : ctx_.t("لا", "No"));
  }
  cpkInfo_->setText(path + ctx_.t("  —  عدد الملفات: ", "  —  entries: ") + QString::number(ar.entries().size()));
}

void PatchManagerPage::installAddon() {
  if (ctx_.settings.gamePath.empty() || !mss::isDirectory(ctx_.settings.gamePath)) {
    log_->setPlainText(ctx_.t("مجلد اللعبة غير صالح. اضبطه من الإعدادات.", "Game folder is invalid. Set it in Settings."));
    return;
  }
  QString pkgDir = QFileDialog::getExistingDirectory(this, ctx_.t("مجلد الحزمة (يحتوي manifest.json)", "Package folder (contains manifest.json)"));
  if (pkgDir.isEmpty()) return;
  mss::PatchPackage pkg; std::string err; std::vector<std::string> problems;
  if (!pkg.loadManifest(u8(pkgDir), err) || !pkg.verify(u8(pkgDir), problems)) {
    QString text = ctx_.t("الحزمة غير صالحة:\n", "Invalid package:\n") + q8(err);
    for (auto& p : problems) text += "\n" + q8(p);
    log_->setPlainText(text);
    return;
  }
  auto answer = QMessageBox::question(this, ctx_.t("تأكيد التثبيت", "Confirm install"),
    ctx_.t("سيتم نسخ ", "This will copy ") + QString::number(pkg.files.size()) +
    ctx_.t(" ملف إلى مجلد اللعبة بعد نسخ احتياطي للملفات التي ستُستبدل. هل تريد المتابعة؟",
           " file(s) into the game folder after backing up any file that will be overwritten. Continue?"));
  if (answer != QMessageBox::Yes) return;

  std::string backupDir = u8(ctx_.dataDir + "/backups/" + QString::number(QDateTime::currentSecsSinceEpoch()) + "_" + q8(pkg.name).replace(' ', '_'));
  std::vector<std::string> logLines;
  pkg.installTo(u8(pkgDir), ctx_.settings.gamePath, backupDir, logLines);
  mss::PatchInstallRecord rec;
  rec.name = pkg.name; rec.mode = pkg.mode.empty() ? "addon" : pkg.mode;
  rec.gamePath = ctx_.settings.gamePath; rec.backupDir = backupDir; rec.status = "installed";
  ctx_.projects->recordPatchInstall(rec);
  QString text;
  for (auto& l : logLines) text += q8(l) + "\n";
  log_->setPlainText(text + ctx_.t("تم التثبيت. يمكنك استعادة هذا التثبيت من السجل أدناه.", "Installed. You can restore this install from the history below."));
  refresh();
}

void PatchManagerPage::restoreSelected() {
  int row = installs_->currentRow();
  if (row < 0 || row >= static_cast<int>(installIds_.size())) { log_->setPlainText(ctx_.t("اختر تثبيتًا من السجل.", "Select an install from the history.")); return; }
  auto recs = ctx_.projects->listPatchInstalls();
  mss::PatchInstallRecord* target = nullptr;
  for (auto& r : recs) if (r.id == installIds_[static_cast<size_t>(row)]) target = &r;
  if (!target) return;
  mss::PatchPackage pkg; std::vector<std::string> logLines;
  bool ok = pkg.restoreFromBackup(target->backupDir, target->gamePath, logLines);
  QString text;
  for (auto& l : logLines) text += q8(l) + "\n";
  if (ok) ctx_.projects->setPatchStatus(target->id, "restored");
  log_->setPlainText(text + (ok ? ctx_.t("تمت الاستعادة.", "Restored.") : ctx_.t("فشلت الاستعادة.", "Restore failed.")));
  refresh();
}

// ======================= Asset Library =======================
AssetLibraryPage::AssetLibraryPage(AppContext& ctx, QWidget* parent) : PageBase(ctx, parent) {
  QVBoxLayout* root = makeRoot(ctx_.t("مكتبة الأصول", "Asset Library"),
    ctx_.t("فهرس قابل للبحث للوجوه والأطقم والشعارات والمجسمات والقوالب. يُخزَّن مسار الملف ولا يُنسخ.",
           "A searchable index of faces, kits, emblems, models and templates. Stores file paths (files are not copied)."));
  auto* bar = new QHBoxLayout();
  search_ = new QLineEdit(this);
  search_->setPlaceholderText(ctx_.t("بحث بالاسم أو الوسوم…", "Search by name or tag…"));
  typeFilter_ = new QComboBox(this);
  const QStringList types = {"", "face", "hair", "kit", "emblem", "model", "texture", "team_template"};
  for (auto& t : types) typeFilter_->addItem(t.isEmpty() ? ctx_.t("كل الأنواع", "All types") : t, t);
  bar->addWidget(search_, 1); bar->addWidget(typeFilter_);
  root->addLayout(bar);
  connect(search_, &QLineEdit::textChanged, this, [this] { refresh(); });
  connect(typeFilter_, &QComboBox::currentIndexChanged, this, [this] { refresh(); });

  auto* add = new QHBoxLayout();
  typeNew_ = new QComboBox(this);
  for (int i = 1; i < types.size(); ++i) typeNew_->addItem(types[i], types[i]);
  tags_ = new QLineEdit(this);
  tags_->setPlaceholderText(ctx_.t("وسوم مفصولة بفاصلة", "Comma-separated tags"));
  auto* bAdd = btn(ctx_.t("إضافة ملف…", "Add file…"), this, true);
  auto* bDel = btn(ctx_.t("إزالة المحدد", "Remove selected"), this);
  add->addWidget(typeNew_); add->addWidget(tags_, 1); add->addWidget(bAdd); add->addWidget(bDel);
  root->addLayout(add);
  connect(bAdd, &QPushButton::clicked, this, &AssetLibraryPage::addFile);
  connect(bDel, &QPushButton::clicked, this, &AssetLibraryPage::removeSelected);

  table_ = table({ctx_.t("الاسم", "Name"), ctx_.t("النوع", "Type"), ctx_.t("المسار", "Path"), ctx_.t("الوسوم", "Tags"), ctx_.t("التاريخ", "Created")});
  table_->setColumnHidden(0, false);
  root->addWidget(table_, 1);
}

void AssetLibraryPage::refresh() {
  auto list = ctx_.assets->search(u8(typeFilter_->currentData().toString()), u8(search_->text()));
  table_->setRowCount(0);
  for (auto& a : list) {
    int r = table_->rowCount();
    table_->insertRow(r);
    setCell(table_, r, 0, q8(a.name));
    table_->item(r, 0)->setData(Qt::UserRole, q8(a.id));
    setCell(table_, r, 1, q8(a.type));
    setCell(table_, r, 2, q8(a.path));
    setCell(table_, r, 3, q8(a.tags));
    setCell(table_, r, 4, q8(a.createdAt));
  }
}

void AssetLibraryPage::addFile() {
  QString path = QFileDialog::getOpenFileName(this, ctx_.t("اختر ملف الأصل", "Choose asset file"));
  if (path.isEmpty()) return;
  mss::Asset a;
  a.id = mss::newId("ast");
  a.type = u8(typeNew_->currentData().toString());
  a.name = u8(QFileInfo(path).completeBaseName());
  a.path = u8(path);
  a.tags = u8(tags_->text());
  a.createdAt = mss::nowIso8601();
  ctx_.assets->addAsset(a);
  refresh();
}

void AssetLibraryPage::removeSelected() {
  int r = table_->currentRow();
  if (r < 0) return;
  QString id = table_->item(r, 0)->data(Qt::UserRole).toString();
  ctx_.assets->removeAsset(u8(id));
  refresh();
}

// ======================= Settings =======================
SettingsPage::SettingsPage(AppContext& ctx, MainWindow* mw, QWidget* parent) : PageBase(ctx, parent), mw_(mw) {
  QVBoxLayout* root = makeRoot(ctx_.t("الإعدادات", "Settings"),
    ctx_.t("اللغة ووضع الأداء ومسارات الأدوات. وضع Low Resource مناسب لـ Pentium G322 وذاكرة 8GB بدون كارت شاشة منفصل.",
           "Language, performance mode and tool paths. Low Resource suits a Pentium G322 with 8 GB RAM and no discrete GPU."));
  auto* g = new QGridLayout();
  language_ = new QComboBox(this);
  language_->addItem("العربية (RTL)", "ar");
  language_->addItem("English", "en");
  language_->setCurrentIndex(ctx_.settings.language == "en" ? 1 : 0);

  perf_ = new QComboBox(this);
  perf_->addItem(ctx_.t("Low Resource — للأجهزة الضعيفة", "Low Resource — weak machines"), "low");
  perf_->addItem(ctx_.t("Balanced — متوازن", "Balanced"), "balanced");
  perf_->addItem(ctx_.t("Quality — جودة عالية", "Quality — high fidelity"), "quality");
  perf_->setCurrentIndex(perf_->findData(QString::fromStdString(mss::toString(ctx_.settings.performance))));

  gamePath_ = new QLineEdit(q8(ctx_.settings.gamePath), this);
  auto* bGame = btn(ctx_.t("استعراض…", "Browse…"), this);
  connect(bGame, &QPushButton::clicked, this, &SettingsPage::browseGame);
  blender_ = new QLineEdit(q8(ctx_.settings.blenderPath), this);
  python_ = new QLineEdit(q8(ctx_.settings.pythonPath), this);
  backup_ = new QCheckBox(ctx_.t("نسخ احتياطي تلقائي قبل كل تثبيت", "Automatic backup before every install"), this);
  backup_->setChecked(ctx_.settings.autoBackupBeforeInstall);

  int r = 0;
  g->addWidget(new QLabel(ctx_.t("اللغة:", "Language:"), this), r, 0); g->addWidget(language_, r++, 1);
  g->addWidget(new QLabel(ctx_.t("وضع الأداء:", "Performance:"), this), r, 0); g->addWidget(perf_, r++, 1);
  g->addWidget(new QLabel(ctx_.t("مجلد PES 2017:", "PES 2017 folder:"), this), r, 0);
  g->addWidget(gamePath_, r, 1); g->addWidget(bGame, r++, 2);
  g->addWidget(new QLabel(ctx_.t("مسار Blender (اختياري):", "Blender path (optional):"), this), r, 0); g->addWidget(blender_, r++, 1);
  g->addWidget(new QLabel(ctx_.t("مسار Python (اختياري):", "Python path (optional):"), this), r, 0); g->addWidget(python_, r++, 1);
  g->addWidget(backup_, r++, 1);
  root->addLayout(g);

  auto* bSave = btn(ctx_.t("حفظ الإعدادات", "Save settings"), this, true);
  root->addWidget(bSave, 0, Qt::AlignLeft);
  connect(bSave, &QPushButton::clicked, this, &SettingsPage::save);

  info_ = new QLabel(this);
  info_->setObjectName(QStringLiteral("muted"));
  info_->setWordWrap(true);
  info_->setText(ctx_.t("مجلد البيانات: ", "Data folder: ") + ctx_.dataDir +
                 ctx_.t("\nالتحديد الحالي للأداء: ", "\nCurrent profile: ") +
                 QString::number(mss::profileFor(ctx_.settings.performance).previewWidthPx) +
                 ctx_.t(" بكسل معاينة، ", " px preview, ") +
                 QString::number(mss::profileFor(ctx_.settings.performance).batchChunkSize) +
                 ctx_.t(" عناصر لكل دفعة، ", " items per batch chunk, ") +
                 QString::number(mss::profileFor(ctx_.settings.performance).maxWorkerThreads) +
                 ctx_.t(" خيط عمل.", " worker thread(s)."));
  root->addWidget(info_);
  root->addStretch();
}

void SettingsPage::browseGame() {
  QString d = QFileDialog::getExistingDirectory(this, ctx_.t("مجلد PES 2017", "PES 2017 folder"), gamePath_->text());
  if (!d.isEmpty()) gamePath_->setText(d);
}

void SettingsPage::save() {
  bool langChanged = (language_->currentData().toString() != QString::fromStdString(ctx_.settings.language));
  ctx_.settings.language = u8(language_->currentData().toString());
  ctx_.settings.performance = mss::fromString(u8(perf_->currentData().toString()));
  ctx_.settings.gamePath = u8(gamePath_->text().trimmed());
  ctx_.settings.blenderPath = u8(blender_->text().trimmed());
  ctx_.settings.pythonPath = u8(python_->text().trimmed());
  ctx_.settings.autoBackupBeforeInstall = backup_->isChecked();
  ctx_.saveSettings();
  if (langChanged && ctx_.onLanguageChanged) {
    ctx_.onLanguageChanged();   // deferred by the callback; rebuilds the UI safely
  } else {
    QMessageBox::information(this, ctx_.t("الإعدادات", "Settings"), ctx_.t("تم الحفظ.", "Saved."));
  }
}

