# MSS PES FORGE

Windows desktop tool (C++20, Qt6, CMake, SQLite) for PES 2017 face, kit, team and patch work.
See `STATUS.md` for what is real and what is not, `docs/RESEARCH.md` for community sources, and `docs/screenshots/` for UI renders.

## Build
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
    cmake --build build --config Release
    ctest --test-dir build -C Release

Targets: `mss_core`, `mss_cli`, `mss_tests`, `mss_forge` (Qt UI, built when Qt6 Widgets + OpenGLWidgets are found).
After building on Windows run `windeployqt build/src/ui/mss_forge.exe`.

## CLI
    mss_cli scan "C:\Games\PES 2017"
    mss_cli import-teams teams.csv
    mss_cli build-addon payload pkg "My Addon"
    mss_cli install-addon pkg "C:\Games\PES 2017copy" backup
    mss_cli restore-addon backup "C:\Games\PES 2017copy"

Always test on a COPY of the game first.
