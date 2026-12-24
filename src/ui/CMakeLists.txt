# Qt6 desktop UI (native Windows widgets + OpenGL viewer; no Electron/WebView).
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets OpenGLWidgets)
find_package(OpenGL REQUIRED)
qt_add_executable(mss_forge WIN32
  src/main.cpp
  src/app_context.h
  src/theme.h
  src/main_window.h src/main_window.cpp
  src/pages.h src/pages.cpp
  src/gl_viewer.h src/gl_viewer.cpp
  src/studio_pages.h src/studio_pages.cpp
)
target_link_libraries(mss_forge PRIVATE mss_core Qt6::Widgets Qt6::OpenGLWidgets OpenGL::GL)
target_compile_features(mss_forge PRIVATE cxx_std_20)
