#include "studio_pages.h"
#include "mss/util.h"
#include "mss/face_match.h"
#include <QColorDialog>
#include <QDateTime>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QVBoxLayout>

// ======================= LandmarkCanvas =======================
LandmarkCanvas::LandmarkCanvas(QWidget* parent) : QWidget(parent) {
  setMinimumSize(420, 320);
  setMouseTracking(false);
}

void LandmarkCanvas::setImage(const QImage& img) {
  img_ = img;
  points_.clear();
  update();
}

QRectF LandmarkCanvas::imageRect() const {
  if (img_.isNull()) return QRectF();
  QSizeF s = QSizeF(img_.size()).scaled(QSizeF(size()), Qt::KeepAspectRatio);
  return QRectF(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), s);
}

void LandmarkCanvas::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.fillRect(rect(), QColor("#0f1214"));
  if (img_.isNull()) {
    p.setPen(QColor("#6f7880"));
    p.drawText(rect(), Qt::AlignCenter, QStringLiteral("—"));
    return;
  }
  QRectF r = imageRect();
  p.drawImage(r, img_);
  p.setPen(QPen(QColor("#7fd1cb"), 2));
  p.setBrush(Qt::NoBrush);
  for (size_t i = 0; i < points_.size(); ++i) {
    QPointF c(r.left() + points_[i].x / img_.width() * r.width(),
              r.top() + points_[i].y / img_.height() * r.height());
    p.drawEllipse(c, 6, 6);
    p.drawText(c + QPointF(8, -6), QString::number(i + 1));
  }
}

void LandmarkCanvas::mousePressEvent(QMouseEvent* e) {
  if (img_.isNull()) return;
  QRectF r = imageRect();
  if (!r.contains(e->position())) return;
  mss::Point2 p;
  p.x = (e->position().x() - r.left()) / r.width() * img_.width();
  p.y = (e->position().y() - r.top()) / r.height() * img_.height();
  emit pointAdded(p);
}

// ======================= Face AI Studio =======================
const char* FaceAiStudioPage::stepName(size_t i) {
  static const char* names[] = {"left eye (centre)", "right eye (centre)", "nose tip", "mouth centre",
                                "chin bottom", "forehead top", "left face edge", "right face edge"};
  return i < 8 ? names[i] : "done";
}

FaceAiStudioPage::FaceAiStudioPage(AppContext& ctx, QWidget* parent) : PageBase(ctx, parent) {
  QVBoxLayout* root = makeRoot(ctx_.t("استوديو الوجوه الذكي", "Face AI Studio"),
    ctx_.t("حدد ٨ نقاط يدويًا على صورة اللاعب (عين يسار، عين يمين، طرف الأنف، منتصف الفم، الذنب، أعلى الجبهة، حافة الوجه يسار ويمين). "
           "البرنامج يحسب نسب الرأس من النقاط ويعرض ثقة منخفضة. لا يعيد بناء الوجه بدقة من صورة واحدة، والتعديل النهائي عليك في محرر الوجه.",
           "Place 8 points on the photo by hand. The app estimates head proportions from them and reports low confidence. "
           "It does not rebuild the exact face from one photo; you correct the result in the Face 3D Editor."));
  auto* bar = new QHBoxLayout();
  auto* bOpen = new QPushButton(ctx_.t("فتح صورة…", "Open photo…"), this);
  auto* bUndo = new QPushButton(ctx_.t("تراجع", "Undo"), this);
  auto* bReset = new QPushButton(ctx_.t("إعادة", "Reset"), this);
  auto* bEst = new QPushButton(ctx_.t("حساب النسب", "Estimate proportions"), this);
  bEst->setObjectName(QStringLiteral("primary"));
  auto* bMatch = new QPushButton(ctx_.t("مطابقة مع الصورة", "Match to photo"), this);
  bar->addWidget(bOpen); bar->addWidget(bUndo); bar->addWidget(bReset); bar->addWidget(bEst); bar->addWidget(bMatch); bar->addStretch();
  connect(bMatch, &QPushButton::clicked, this, &FaceAiStudioPage::matchNow);
  root->addLayout(bar);
  connect(bOpen, &QPushButton::clicked, this, &FaceAiStudioPage::openPhoto);
  connect(bUndo, &QPushButton::clicked, this, &FaceAiStudioPage::undo);
  connect(bReset, &QPushButton::clicked, this, &FaceAiStudioPage::reset);
  connect(bEst, &QPushButton::clicked, this, &FaceAiStudioPage::estimate);

  step_ = new QLabel(this);
  step_->setObjectName(QStringLiteral("section"));
  root->addWidget(step_);

  canvas_ = new LandmarkCanvas(this);
  connect(canvas_, &LandmarkCanvas::pointAdded, this, &FaceAiStudioPage::onPoint);
  root->addWidget(card(canvas_), 1);

  result_ = new QLabel(this);
  result_->setWordWrap(true);
  result_->setObjectName(QStringLiteral("muted"));
  root->addWidget(result_);
  reset();
}

void FaceAiStudioPage::refresh() {}

void FaceAiStudioPage::openPhoto() {
  QString f = QFileDialog::getOpenFileName(this, ctx_.t("اختر صورة اللاعب", "Choose player photo"), QString(),
                                           QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp)"));
  if (f.isEmpty()) return;
  QImage img(f);
  if (img.isNull()) { QMessageBox::warning(this, "MSS PES FORGE", ctx_.t("تعذر فتح الصورة.", "Cannot open the image.")); return; }
  canvas_->setImage(img);
  pts_.clear();
  reset();
  canvas_->setImage(img);
  step_->setText(ctx_.t("النقطة التالية: ", "Next point: ") + QString::fromUtf8(stepName(0)));
}

void FaceAiStudioPage::onPoint(mss::Point2 p) {
  if (pts_.size() >= 8) return;
  pts_.push_back(p);
  canvas_->setPoints(pts_);
  step_->setText(pts_.size() < 8
    ? ctx_.t("النقطة التالية: ", "Next point: ") + QString::fromUtf8(stepName(pts_.size()))
    : ctx_.t("تم تحديد كل النقاط — اضغط حساب النسب.", "All points placed — press Estimate."));
}

void FaceAiStudioPage::undo() {
  if (pts_.empty()) return;
  pts_.pop_back();
  canvas_->setPoints(pts_);
  step_->setText(ctx_.t("النقطة التالية: ", "Next point: ") + QString::fromUtf8(stepName(pts_.size())));
}

void FaceAiStudioPage::reset() {
  pts_.clear();
  canvas_->setPoints(pts_);
  step_->setText(ctx_.t("افتح صورة ثم حدد النقاط بالترتيب.", "Open a photo, then place the points in order."));
  result_->setText(QString());
}

mss::FaceLandmarks FaceAiStudioPage::landmarks() const {
  mss::FaceLandmarks lm;
  lm.leftEye = pts_[0]; lm.rightEye = pts_[1]; lm.noseTip = pts_[2]; lm.mouthCenter = pts_[3];
  lm.chin = pts_[4]; lm.foreheadTop = pts_[5]; lm.faceLeft = pts_[6]; lm.faceRight = pts_[7];
  return lm;
}

void FaceAiStudioPage::estimate() {
  if (pts_.size() < 8) {
    result_->setText(ctx_.t("حدد كل النقاط الثمانية أولًا.", "Place all 8 points first."));
    return;
  }
  mss::FaceEstimate est = mss::estimateHeadFromLandmarks(landmarks());
  if (est.confidence <= 0) { result_->setText(ctx_.t("النقاط غير صالحة.", "Invalid points.")); return; }
  ctx_.headParams = est.params;
  QString text = ctx_.t("الثقة: منخفضة (", "Confidence: low (") + QString::number(est.confidence, 'f', 2) + ")\n";
  for (auto& n : est.notes) text += "• " + q8(n) + "\n";
  text += ctx_.t("تم تطبيق القيم على محرر الوجه ثلاثي الأبعاد. افتحه وعدّل النتيجة يدويًا.",
                 "Values were sent to the Face 3D Editor. Open it and correct the result manually.");
  result_->setText(text);
}

void FaceAiStudioPage::matchNow() {
  if (pts_.size() < 8) { result_->setText(ctx_.t("حدد كل النقاط الثمانية أولًا.", "Place all 8 points first.")); return; }
  mss::FaceMatchReport rep = mss::matchFaceToPhoto(ctx_.headParams, landmarks());
  QString text = ctx_.t("نتيجة المطابقة (الثقة منخفضة):\n", "Match result (low confidence):\n");
  if (rep.differences.empty()) {
    text += ctx_.t("لا توجد فروق أكبر من ", "No differences above ") + QString::number(rep.tolerance, 'f', 2) + ".";
  } else {
    for (auto& d : rep.differences) text += "• " + QString::fromStdString(d.parameter) + ": " + q8(d.suggestion) + "\n";
  }
  text += ctx_.t("\nتطابق ضمن الحد: ", "\nWithin tolerance: ") + QString::number(rep.matched.size()) + ctx_.t(" من 14 قيمة.", " of 14 values.");
  result_->setText(text);
}

// ======================= Face 3D Editor =======================
namespace {
struct ParamDef { double mss::HeadParams::*member; const char* ar; const char* en; };
const ParamDef kParams[] = {
  {&mss::HeadParams::headWidth, "عرض الرأس", "Head width"},
  {&mss::HeadParams::headHeight, "ارتفاع الرأس", "Head height"},
  {&mss::HeadParams::headDepth, "عمق الرأس", "Head depth"},
  {&mss::HeadParams::jawWidth, "عرض الفك", "Jaw width"},
  {&mss::HeadParams::chinLength, "طول الذقن", "Chin length"},
  {&mss::HeadParams::noseLength, "طول الأنف", "Nose length"},
  {&mss::HeadParams::noseWidth, "عرض الأنف", "Nose width"},
  {&mss::HeadParams::eyeSize, "حجم العين", "Eye size"},
  {&mss::HeadParams::eyeSpacing, "المسافة بين العينين", "Eye spacing"},
  {&mss::HeadParams::eyeHeight, "ارتفاع العينين", "Eye height"},
  {&mss::HeadParams::browHeight, "ارتفاع الحاجب", "Brow height"},
  {&mss::HeadParams::earSize, "حجم الأذن", "Ear size"},
  {&mss::HeadParams::mouthWidth, "عرض الفم", "Mouth width"},
  {&mss::HeadParams::lipThickness, "سمك الشفاه", "Lip thickness"},
};
constexpr int kParamCount = sizeof(kParams) / sizeof(kParams[0]);
}

Face3DEditorPage::Face3DEditorPage(AppContext& ctx, QWidget* parent) : PageBase(ctx, parent) {
  QVBoxLayout* root = makeRoot(ctx_.t("محرر الوجه ثلاثي الأبعاد", "Face 3D Editor"),
    ctx_.t("مجسم رأس حقيقي (شبكة مثلثات) يُعدَّل بالمنزلقات ويُدار بالماوس. اسحب للتدوير، وعجلة الماوس للتقريب. "
           "هذا نموذج إجرائي قابل للتعديل، وليس نسخة دقيقة من لاعب بعينه.",
           "A real triangle mesh of a head, edited with sliders and rotated with the mouse. Drag to rotate, wheel to zoom. "
           "This is an editable procedural model, not an exact copy of a specific player."));
  auto* body = new QHBoxLayout();
  auto* grid = new QGridLayout();
  for (int i = 0; i < kParamCount; ++i) {
    auto* lbl = new QLabel(ctx_.ar() ? kParams[i].ar : kParams[i].en, this);
    auto* sl = new QSlider(Qt::Horizontal, this);
    sl->setRange(int(mss::HeadParams::kMin * 100), int(mss::HeadParams::kMax * 100));
    auto* val = new QLabel(this);
    val->setMinimumWidth(44);
    grid->addWidget(lbl, i, 0);
    grid->addWidget(sl, i, 1);
    grid->addWidget(val, i, 2);
    sliders_.push_back(sl);
    values_.push_back(val);
    connect(sl, &QSlider::valueChanged, this, [this, i](int v) {
      values_[i]->setText(QString::number(v / 100.0, 'f', 2));
      ctx_.headParams.*(kParams[i].member) = v / 100.0;
      regenerate();
    });
  }
  auto* left = new QVBoxLayout();
  left->addLayout(grid);
  auto* bar = new QHBoxLayout();
  auto* bReset = new QPushButton(ctx_.t("إعادة الضبط", "Reset values"), this);
  auto* bExport = new QPushButton(ctx_.t("تصدير OBJ", "Export OBJ"), this);
  bExport->setObjectName(QStringLiteral("primary"));
  auto* wire = new QCheckBox(ctx_.t("عرض السلكي", "Wireframe"), this);
  bar->addWidget(bReset); bar->addWidget(bExport); bar->addWidget(wire); bar->addStretch();
  left->addLayout(bar);
  stats_ = new QLabel(this);
  stats_->setObjectName(QStringLiteral("muted"));
  left->addWidget(stats_);
  left->addStretch();
  body->addLayout(left, 1);

  viewer_ = new MeshViewer(this);
  body->addWidget(card(viewer_), 1);
  root->addLayout(body, 1);

  connect(bReset, &QPushButton::clicked, this, &Face3DEditorPage::reset);
  connect(bExport, &QPushButton::clicked, this, &Face3DEditorPage::exportObj);
  connect(wire, &QCheckBox::toggled, viewer_, &MeshViewer::setWireframe);
}

void Face3DEditorPage::syncSliders() {
  for (int i = 0; i < kParamCount; ++i) {
    double v = ctx_.headParams.*(kParams[i].member);
    sliders_[i]->blockSignals(true);
    sliders_[i]->setValue(int(std::lround(v * 100)));
    sliders_[i]->blockSignals(false);
    values_[i]->setText(QString::number(v, 'f', 2));
  }
}

void Face3DEditorPage::regenerate() {
  // quality follows the performance mode: fewer segments on weak machines
  int segments = ctx_.settings.performance == mss::PerformanceMode::LowResource ? 32
               : ctx_.settings.performance == mss::PerformanceMode::Quality ? 96 : 48;
  mss::Mesh m = mss::generateHead(ctx_.headParams, segments);
  viewer_->setMesh(m);
  stats_->setText(QString::number(viewer_->vertexCount()) + ctx_.t(" رأس، ", " vertices, ") +
                  QString::number(viewer_->triangleCount()) + ctx_.t(" مثلث", " triangles"));
}

void Face3DEditorPage::refresh() {
  syncSliders();
  regenerate();
}

void Face3DEditorPage::exportObj() {
  QString dir = ctx_.dataDir + "/models";
  QDir().mkpath(dir);
  QString file = dir + QStringLiteral("/head_%1.obj").arg(QDateTime::currentSecsSinceEpoch());
  int segments = ctx_.settings.performance == mss::PerformanceMode::LowResource ? 32
               : ctx_.settings.performance == mss::PerformanceMode::Quality ? 96 : 48;
  mss::Mesh m = mss::generateHead(ctx_.headParams, segments);
  std::string err;
  if (!mss::writeObj(m, u8(file), err)) { QMessageBox::warning(this, "MSS PES FORGE", q8(err)); return; }
  stats_->setText(ctx_.t("تم التصدير: ", "Exported: ") + file);
}

void Face3DEditorPage::reset() {
  ctx_.headParams = mss::HeadParams{};
  refresh();
}

// ======================= Kit Designer =======================
KitDesignerPage::KitDesignerPage(AppContext& ctx, QWidget* parent) : PageBase(ctx, parent) {
  QVBoxLayout* root = makeRoot(ctx_.t("مصمم الأطقم", "Kit Designer"),
    ctx_.t("ألوان وأنماط الطقم الأمامي وتوليد خامة PNG بحجم قابل للتغيير. الأرقام والشعارات النصية والصور المرفوعة وخرائط UV لم تُنفذ بعد.",
           "Colours and patterns for the front of a shirt, exported as a PNG texture. Numbers, text logos, uploaded artwork and UV mapping are not implemented yet."));
  auto* g = new QGridLayout();
  preset_ = new QComboBox(this);
  preset_->addItem(ctx_.t("اختر قالبًا", "Choose a preset"));
  preset_->addItem(ctx_.t("الأساسي (أحمر/أبيض)", "Home (red/white)"));
  preset_->addItem(ctx_.t("الخارجي (أبيض/أسود)", "Away (white/black)"));
  preset_->addItem(ctx_.t("الثالث (أسود/أصفر)", "Third (black/yellow)"));
  preset_->addItem(ctx_.t("حارس المرمى (أخضر/أسود)", "Goalkeeper (green/black)"));
  pattern_ = new QComboBox(this);
  pattern_->addItem(ctx_.t("سادة", "Solid"), 0);
  pattern_->addItem(ctx_.t("خطوط رأسية", "Vertical stripes"), 1);
  pattern_->addItem(ctx_.t("أشرطة أفقية", "Hoops"), 2);
  pattern_->addItem(ctx_.t("شريط قطري", "Sash"), 3);
  crest_ = new QCheckBox(ctx_.t("إظهار مكان الشعار", "Show crest position"), this);
  crest_->setChecked(true);
  pBtn_ = new QPushButton(ctx_.t("اللون الأساسي", "Primary"), this);
  sBtn_ = new QPushButton(ctx_.t("اللون الثانوي", "Secondary"), this);
  aBtn_ = new QPushButton(ctx_.t("لون التفاصيل", "Accent"), this);
  g->addWidget(new QLabel(ctx_.t("قالب:", "Preset:"), this), 0, 0); g->addWidget(preset_, 0, 1);
  g->addWidget(new QLabel(ctx_.t("النمط:", "Pattern:"), this), 1, 0); g->addWidget(pattern_, 1, 1);
  g->addWidget(pBtn_, 2, 0); g->addWidget(sBtn_, 2, 1); g->addWidget(aBtn_, 2, 2);
  g->addWidget(crest_, 3, 1);
  root->addLayout(g);

  auto* bar = new QHBoxLayout();
  auto* bRender = new QPushButton(ctx_.t("معاينة", "Preview"), this);
  auto* bSave = new QPushButton(ctx_.t("حفظ PNG", "Save PNG"), this);
  bSave->setObjectName(QStringLiteral("primary"));
  bar->addWidget(bRender); bar->addWidget(bSave); bar->addStretch();
  root->addLayout(bar);

  preview_ = new QLabel(this);
  preview_->setAlignment(Qt::AlignCenter);
  preview_->setMinimumSize(360, 360);
  root->addWidget(card(preview_), 1);
  status_ = new QLabel(this);
  status_->setObjectName(QStringLiteral("muted"));
  root->addWidget(status_);

  connect(preset_, &QComboBox::currentIndexChanged, this, [this](int i) { if (i > 0) applyPreset(i - 1); });
  connect(pattern_, &QComboBox::currentIndexChanged, this, [this](int) { render(); });
  connect(crest_, &QCheckBox::toggled, this, [this](bool) { render(); });
  connect(pBtn_, &QPushButton::clicked, this, [this] { pick(design_.primary, pBtn_); });
  connect(sBtn_, &QPushButton::clicked, this, [this] { pick(design_.secondary, sBtn_); });
  connect(aBtn_, &QPushButton::clicked, this, [this] { pick(design_.accent, aBtn_); });
  connect(bRender, &QPushButton::clicked, this, [this] { render(); });
  connect(bSave, &QPushButton::clicked, this, [this] { save(); });
  applyPreset(0);
}

void KitDesignerPage::refresh() { render(); }

void KitDesignerPage::paintSwatch(QPushButton* b, const mss::Rgba& c) {
  b->setStyleSheet(QStringLiteral("background: rgb(%1,%2,%3); border: 1px solid #3a4248; color: %4;")
                   .arg(c.r).arg(c.g).arg(c.b)
                   .arg((c.r + c.g + c.b) / 3 > 128 ? "#101214" : "#f2f4f5"));
}

void KitDesignerPage::applyPreset(int idx) {
  switch (idx) {
    case 0: design_.primary = {200, 20, 20, 255}; design_.secondary = {255, 255, 255, 255}; design_.accent = {20, 20, 20, 255}; break;
    case 1: design_.primary = {245, 245, 245, 255}; design_.secondary = {20, 20, 20, 255}; design_.accent = {20, 20, 20, 255}; break;
    case 2: design_.primary = {20, 20, 20, 255}; design_.secondary = {240, 200, 40, 255}; design_.accent = {240, 200, 40, 255}; break;
    case 3: design_.primary = {20, 140, 70, 255}; design_.secondary = {20, 20, 20, 255}; design_.accent = {230, 230, 230, 255}; break;
  }
  paintSwatch(pBtn_, design_.primary);
  paintSwatch(sBtn_, design_.secondary);
  paintSwatch(aBtn_, design_.accent);
  render();
}

void KitDesignerPage::pick(mss::Rgba& c, QPushButton* b) {
  QColor q = QColorDialog::getColor(QColor(c.r, c.g, c.b), this);
  if (!q.isValid()) return;
  c = mss::Rgba{uint8_t(q.red()), uint8_t(q.green()), uint8_t(q.blue()), 255};
  paintSwatch(b, c);
  render();
}

void KitDesignerPage::render() {
  design_.pattern = static_cast<mss::KitPattern>(pattern_->currentData().toInt());
  design_.crest = crest_->isChecked();
  mss::RgbaImage img = mss::renderKitFront(design_);
  QImage q(img.pixels.data(), img.width, img.height, QImage::Format_RGBA8888);
  preview_->setPixmap(QPixmap::fromImage(q.copy()).scaled(360, 360, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void KitDesignerPage::save() {
  QString dir = ctx_.dataDir + "/kits";
  QDir().mkpath(dir);
  QString file = dir + QStringLiteral("/kit_front_%1.png").arg(QDateTime::currentSecsSinceEpoch());
  std::string err;
  if (!mss::writePng(u8(file), mss::renderKitFront(design_), err)) { status_->setText(q8(err)); return; }
  status_->setText(ctx_.t("تم حفظ الخامة: ", "Texture saved: ") + file);
}

// ======================= Player 3D Lab =======================
PlayerLabPage::PlayerLabPage(AppContext& ctx, QWidget* parent) : PageBase(ctx, parent) {
  QVBoxLayout* root = makeRoot(ctx_.t("مختبر اللاعب ثلاثي الأبعاد", "Player 3D Lab"),
    ctx_.t("عارض مجسمات حقيقي: استيراد OBJ وعرضه وتدويره، أو عرض رأس الاستوديو الحالي. "
           "FBX وGLB والـ Rigging والـ Skeletal Animation لم تُنفذ بعد.",
           "A real mesh viewer: import OBJ and rotate it, or show the current studio head. "
           "FBX, GLB, rigging and skeletal animation are not implemented yet."));
  auto* bar = new QHBoxLayout();
  auto* bImport = new QPushButton(ctx_.t("استيراد OBJ…", "Import OBJ…"), this);
  bImport->setObjectName(QStringLiteral("primary"));
  auto* bHead = new QPushButton(ctx_.t("عرض رأس الاستوديو", "Show studio head"), this);
  bar->addWidget(bImport); bar->addWidget(bHead); bar->addStretch();
  root->addLayout(bar);
  connect(bImport, &QPushButton::clicked, this, &PlayerLabPage::importObj);
  connect(bHead, &QPushButton::clicked, this, &PlayerLabPage::showProceduralHead);
  viewer_ = new MeshViewer(this);
  root->addWidget(card(viewer_), 1);
  info_ = new QLabel(this);
  info_->setObjectName(QStringLiteral("muted"));
  info_->setWordWrap(true);
  root->addWidget(info_);
}

void PlayerLabPage::refresh() {}

void PlayerLabPage::importObj() {
  QString f = QFileDialog::getOpenFileName(this, ctx_.t("اختر ملف OBJ", "Choose OBJ file"), QString(),
                                           QStringLiteral("OBJ (*.obj)"));
  if (f.isEmpty()) return;
  mss::Mesh m; std::string err;
  if (!mss::readObj(u8(f), m, err)) { info_->setText(ctx_.t("تعذر القراءة: ", "Cannot read: ") + q8(err)); return; }
  viewer_->setMesh(m);
  info_->setText(QFileInfo(f).fileName() + "  —  " + QString::number(m.vertices.size()) + ctx_.t(" رأس، ", " vertices, ") +
                 QString::number(m.triangles.size()) + ctx_.t(" مثلث", " triangles") +
                 ctx_.t("\nالكسوة والأطقم على المجسم المستورد غير مدعومة بعد.", "\nKit/texture mapping on imported meshes is not supported yet."));
}

void PlayerLabPage::showProceduralHead() {
  int segments = ctx_.settings.performance == mss::PerformanceMode::LowResource ? 32 : 48;
  mss::Mesh m = mss::generateHead(ctx_.headParams, segments);
  viewer_->setMesh(m);
  info_->setText(ctx_.t("رأس إجرائي من محرر الوجه (", "Procedural head from the Face 3D Editor (") +
                 QString::number(m.triangles.size()) + ctx_.t(" مثلث).", " triangles)."));
}
