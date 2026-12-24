#pragma once
#include "pages.h"
#include "gl_viewer.h"
#include "mss/face_estimate.h"
#include "mss/kit_texture.h"
#include <QImage>
#include <QLabel>
#include <QSlider>

// Photo canvas for placing landmarks by hand (user decides every point; nothing is detected automatically).
class LandmarkCanvas : public QWidget {
  Q_OBJECT
public:
  explicit LandmarkCanvas(QWidget* parent = nullptr);
  void setImage(const QImage& img);
  void setPoints(const std::vector<mss::Point2>& pts) { points_ = pts; update(); }
signals:
  void pointAdded(mss::Point2 p);
protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent* e) override;
private:
  QImage img_;
  std::vector<mss::Point2> points_;
  QRectF imageRect() const;
};

// ---- Face AI Studio: photo + manual landmarks -> proportion estimate (user corrects in the 3D editor)
class FaceAiStudioPage : public PageBase {
  Q_OBJECT
public:
  FaceAiStudioPage(AppContext& ctx, QWidget* parent);
  void refresh() override;
private:
  LandmarkCanvas* canvas_;
  QLabel* step_;
  QLabel* result_;
  std::vector<mss::Point2> pts_;
  void openPhoto();
  void undo();
  void reset();
  void estimate();
  void matchNow();
  mss::FaceLandmarks landmarks() const;
  void onPoint(mss::Point2 p);
  static const char* stepName(size_t i);
};

// ---- Face 3D Editor: real parametric head with sliders for each feature
class Face3DEditorPage : public PageBase {
  Q_OBJECT
public:
  Face3DEditorPage(AppContext& ctx, QWidget* parent);
  void refresh() override;
private:
  MeshViewer* viewer_;
  QLabel* stats_;
  std::vector<QSlider*> sliders_;
  std::vector<QLabel*> values_;
  void regenerate();
  void syncSliders();
  void exportObj();
  void reset();
};

// ---- Kit Designer: colours, patterns, presets for home/away/third/goalkeeper; PNG texture export
class KitDesignerPage : public PageBase {
  Q_OBJECT
public:
  KitDesignerPage(AppContext& ctx, QWidget* parent);
  void refresh() override;
private:
  mss::KitDesign design_;
  QLabel* preview_;
  QLabel* status_;
  QComboBox* pattern_;
  QComboBox* preset_;
  QCheckBox* crest_;
  QPushButton *pBtn_, *sBtn_, *aBtn_;
  void pick(mss::Rgba& c, QPushButton* b);
  void applyPreset(int idx);
  void render();
  void save();
  void paintSwatch(QPushButton* b, const mss::Rgba& c);
};

// ---- Player 3D Lab: loads OBJ meshes into the real viewer. FBX/GLB, rigging and animation are not implemented.
class PlayerLabPage : public PageBase {
  Q_OBJECT
public:
  PlayerLabPage(AppContext& ctx, QWidget* parent);
  void refresh() override;
private:
  MeshViewer* viewer_;
  QLabel* info_;
  void importObj();
  void showProceduralHead();
};
