#include "gl_viewer.h"
#include <QMouseEvent>
#include <QWheelEvent>
#include <QOpenGLContext>
#include <algorithm>
#include <cmath>

#ifndef GL_LINE
#define GL_LINE 0x1B01
#endif

MeshViewer::MeshViewer(QWidget* parent) : QOpenGLWidget(parent) {
  setMinimumSize(260, 260);
}

void MeshViewer::setMesh(const mss::Mesh& m) {
  mesh_ = m;
  centre_[0] = (mesh_.boundsMin[0] + mesh_.boundsMax[0]) / 2;
  centre_[1] = (mesh_.boundsMin[1] + mesh_.boundsMax[1]) / 2;
  centre_[2] = (mesh_.boundsMin[2] + mesh_.boundsMax[2]) / 2;
  float ext = 0;
  for (int k = 0; k < 3; ++k) ext = std::max(ext, mesh_.boundsMax[k] - mesh_.boundsMin[k]);
  scale_ = ext > 0 ? 1.6f / ext : 1.0f;
  update();
}

void MeshViewer::initializeGL() {
  initializeOpenGLFunctions();
  glClearColor(0.05f, 0.06f, 0.07f, 1.0f);      // very dark graphite background
  glEnable(GL_DEPTH_TEST);
  glEnable(GL_LIGHTING);
  glEnable(GL_LIGHT0);
  glEnable(GL_NORMALIZE);
  GLfloat lightPos[4] = {0.4f, 0.9f, 0.8f, 0.0f};
  GLfloat diffuse[4] = {0.85f, 0.85f, 0.85f, 1.0f};
  GLfloat ambient[4] = {0.22f, 0.24f, 0.26f, 1.0f};
  glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
  glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
  glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
}

void MeshViewer::resizeGL(int w, int h) {
  glViewport(0, 0, w, h);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  double aspect = h > 0 ? double(w) / h : 1.0;
  double s = 1.2;
  glOrtho(-s * aspect, s * aspect, -s, s, -10, 10);
  glMatrixMode(GL_MODELVIEW);
}

void MeshViewer::paintGL() {
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glScalef(zoom_, zoom_, zoom_);
  glRotatef(rotX_, 1, 0, 0);
  glRotatef(rotY_, 0, 1, 0);
  glScalef(scale_, scale_, scale_);
  glTranslatef(-centre_[0], -centre_[1], -centre_[2]);
  if (mesh_.triangles.empty()) return;

  glPolygonMode(GL_FRONT_AND_BACK, wire_ ? GL_LINE : GL_FILL);
  glColor3f(0.84f, 0.72f, 0.64f);                 // neutral skin tone
  glBegin(GL_TRIANGLES);
  for (auto& t : mesh_.triangles) {
    const auto& a = mesh_.vertices[t[0]];
    const auto& b = mesh_.vertices[t[1]];
    const auto& c = mesh_.vertices[t[2]];
    float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
    float vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    float len = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (len > 0) glNormal3f(nx / len, ny / len, nz / len);
    glVertex3f(a[0], a[1], a[2]);
    glVertex3f(b[0], b[1], b[2]);
    glVertex3f(c[0], c[1], c[2]);
  }
  glEnd();
  glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

void MeshViewer::mousePressEvent(QMouseEvent* e) { lastPos_ = e->position().toPoint(); }

void MeshViewer::mouseMoveEvent(QMouseEvent* e) {
  QPoint d = e->position().toPoint() - lastPos_;
  lastPos_ = e->position().toPoint();
  if (e->buttons() & Qt::LeftButton) {
    rotY_ += d.x() * 0.5f;
    rotX_ += d.y() * 0.5f;
    update();
  }
}

void MeshViewer::wheelEvent(QWheelEvent* e) {
  zoom_ = std::clamp(zoom_ * (e->angleDelta().y() > 0 ? 1.1f : 0.9f), 0.3f, 4.0f);
  update();
}
