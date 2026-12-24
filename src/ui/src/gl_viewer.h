#pragma once
// OpenGL mesh viewer: real triangles, lighting, drag-to-rotate, wheel zoom.
// Uses fixed-function OpenGL 2.1 so it runs on machines without a discrete GPU (Intel/Mesa/software).
#include "mss/head_model.h"
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QPoint>
#include <QMouseEvent>
#include <QWheelEvent>
#include <vector>

class MeshViewer : public QOpenGLWidget, protected QOpenGLFunctions {
  Q_OBJECT
public:
  explicit MeshViewer(QWidget* parent = nullptr);
  void setMesh(const mss::Mesh& m);
  void setWireframe(bool on) { wire_ = on; update(); }
  void resetView() { rotX_ = -15; rotY_ = 20; zoom_ = 1.0; update(); }
  bool hasMesh() const { return !mesh_.vertices.empty(); }
  int vertexCount() const { return static_cast<int>(mesh_.vertices.size()); }
  int triangleCount() const { return static_cast<int>(mesh_.triangles.size()); }

protected:
  void initializeGL() override;
  void resizeGL(int w, int h) override;
  void paintGL() override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void wheelEvent(QWheelEvent* e) override;

private:
  mss::Mesh mesh_;
  bool wire_ = false;
  float rotX_ = -15, rotY_ = 20, zoom_ = 1.0f;
  QPoint lastPos_;
  float centre_[3] = {0, 0, 0};
  float scale_ = 1.0f;
};
