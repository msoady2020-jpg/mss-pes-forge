# mss_core — pure C++20 library. Only hard dependency: SQLite3 (+ Threads).
# OpenCV / ONNX Runtime are OPTIONAL and enabled only when explicitly requested,
# so the core builds and tests on weak machines and in CI without them.
add_library(mss_core STATIC
  src/logger.cpp
  src/settings.cpp
  src/sha256.cpp
  src/util.cpp
  src/project_manager.cpp
  src/task_queue.cpp
  src/pes_scanner.cpp
  src/pes_database.cpp
  src/team_builder.cpp
  src/patch_package.cpp
  src/quality_inspector.cpp
  src/asset_library.cpp
  src/i18n.cpp
  src/cri_utf.cpp
  src/crilayla.cpp
  src/cpk.cpp
  src/zlib_util.cpp
  src/pes_bin.cpp
  src/head_model.cpp
  src/face_estimate.cpp
  src/face_match.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/face_match.cpp
  src/kit_texture.cpp
)

target_include_directories(mss_core PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

find_package(ZLIB REQUIRED)
target_link_libraries(mss_core PUBLIC SQLite::SQLite3 Threads::Threads ZLIB::ZLIB)
target_compile_features(mss_core PUBLIC cxx_std_20)

if(MSS_WITH_OPENCV)
  find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs)
  target_link_libraries(mss_core PUBLIC ${OpenCV_LIBS})
  target_compile_definitions(mss_core PUBLIC MSS_HAS_OPENCV=1)
endif()

if(MSS_WITH_ONNX)
  find_package(onnxruntime CONFIG REQUIRED)
  target_link_libraries(mss_core PUBLIC onnxruntime::onnxruntime)
  target_compile_definitions(mss_core PUBLIC MSS_HAS_ONNX=1)
endif()
