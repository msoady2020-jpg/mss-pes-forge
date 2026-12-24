#pragma once
#include <QString>

// Dark Graphite theme: very dark background, one calm teal accent, no heavy gradients.
namespace theme {
inline QString stylesheet() {
  return QStringLiteral(R"QSS(
QWidget { background: #0d0f11; color: #d6dade; font-size: 13px; }
QMainWindow, QWidget#root { background: #0b0d0f; }
QWidget#sidebar { background: #101316; border-right: 1px solid #1d2226; }
QListWidget#nav { background: transparent; border: none; padding: 8px; outline: 0; }
QListWidget#nav::item { padding: 10px 12px; border-radius: 6px; color: #9aa3ab; }
QListWidget#nav::item:hover { background: #161a1e; color: #d6dade; }
QListWidget#nav::item:selected { background: #17302f; color: #7fd1cb; }
QLabel#title { font-size: 22px; color: #eef1f3; }
QLabel#section { font-size: 15px; color: #cfd5da; font-weight: 600; }
QLabel#muted { color: #7d868e; }
QLabel#badgeOk { color: #7fd1cb; background: #14292a; border-radius: 4px; padding: 2px 8px; }
QLabel#badgeTodo { color: #b59a6b; background: #2a2418; border-radius: 4px; padding: 2px 8px; }
QLabel#stat { font-size: 24px; color: #7fd1cb; }
QFrame#card { background: #13161a; border: 1px solid #1f2428; border-radius: 10px; }
QPushButton { background: #181c20; border: 1px solid #262c32; border-radius: 6px; padding: 7px 14px; color: #d6dade; }
QPushButton:hover { border-color: #4a9e99; color: #eef1f3; }
QPushButton:pressed { background: #10191a; }
QPushButton:disabled { color: #4b535a; border-color: #1f2428; }
QPushButton#primary { background: #1d4c4a; border-color: #2e7b76; color: #e6f5f4; }
QPushButton#primary:hover { background: #245e5b; }
QLineEdit, QPlainTextEdit, QTextEdit, QComboBox, QSpinBox { background: #0f1214; border: 1px solid #262c32; border-radius: 6px; padding: 6px; selection-background-color: #2e6f6b; }
QComboBox QAbstractItemView { background: #0f1214; border: 1px solid #262c32; selection-background-color: #17302f; }
QTableWidget, QListWidget#list { background: #0f1214; border: 1px solid #1f2428; border-radius: 6px; gridline-color: #1c2125; alternate-background-color: #12161a; }
QTableWidget::item:selected, QListWidget#list::item:selected { background: #17302f; color: #e2f3f2; }
QHeaderView::section { background: #13171b; border: none; border-bottom: 1px solid #1f2428; padding: 6px; color: #8c959d; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: #262c32; border-radius: 4px; min-height: 24px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
QStatusBar { background: #0a0c0e; color: #6f7880; border-top: 1px solid #1a1e22; }
QToolTip { background: #14181c; color: #d6dade; border: 1px solid #2a3137; }
)QSS");
}
}
