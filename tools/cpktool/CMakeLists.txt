# cpktool — standalone console CPK tool. Deliberately NOT linked against mss_core: the core pulls
# SQLite and Threads, and this has to ship as a small single file for a user on metered data.
find_package(ZLIB REQUIRED)

add_executable(cpktool main.cpp
  ${CMAKE_SOURCE_DIR}/src/core/src/cpk.cpp
  ${CMAKE_SOURCE_DIR}/src/core/src/cri_utf.cpp
  ${CMAKE_SOURCE_DIR}/src/core/src/crilayla.cpp
  ${CMAKE_SOURCE_DIR}/src/core/src/zlib_util.cpp
  ${CMAKE_SOURCE_DIR}/src/core/src/util.cpp
)
target_include_directories(cpktool PRIVATE ${CMAKE_SOURCE_DIR}/src/core/include)
target_link_libraries(cpktool PRIVATE ZLIB::ZLIB)
target_compile_features(cpktool PRIVATE cxx_std_20)
target_compile_definitions(cpktool PRIVATE _CRT_SECURE_NO_WARNINGS)

if(MSVC)
  # No /MT here on purpose: the vcpkg zlib on the CI runner is built /MD, and linking a /MT object
  # against it fails with LNK2038 RuntimeLibrary mismatch. Shipping cpktool.exe plus zlib1.dll is
  # smaller than the risk of a red build, and it is still well under a megabyte.
  target_compile_options(cpktool PRIVATE /utf-8 /permissive- /EHsc /O2)
  target_link_options(cpktool PRIVATE /OPT:REF /OPT:ICF)
else()
  target_compile_options(cpktool PRIVATE -O2)
  target_link_options(cpktool PRIVATE -s)
endif()
