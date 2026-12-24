# MSS PES FORGE — Build Status (checkpoint 2)

Legend: ✅ implemented and tested | 🧪 partly implemented / tested only on fixtures | ⏳ not started

## Environment
- Qt 6.8.3 installed locally via aqtinstall (user space, no root). OpenGL dev headers from Debian packages unpacked into `~/sysdeps` (no root).
- Build: `mss_core`, `mss_cli`, `mss_tests` (111 checks pass), `mss_forge` (Qt6 Widgets UI, builds and runs offscreen).
- Real game files: NOT available here. Nothing has been verified against a real PES 2017 install yet.

## Core
| Feature | Status | Notes |
|---|---|---|
| Models, projects (SQLite CRUD, copy, delete, JSON export) | ✅ | tested |
| Team CSV/JSON import, validation (IDs, shirts, squad ≤32) | ✅ | tested |
| ADD NEW / REPLACE team with ID conflict detection and snapshot JSON | ✅ | tested |
| Task queue with pause/resume/cancel | ✅ | tested |
| SHA-256, patch manifest, verify, install with backup, restore (removes added files) | ✅ | tested |
| Patch install registry (SQLite) | ✅ | tested |
| Asset library (parameterised search, SQL-injection test) | ✅ | tested |
| Settings, performance profiles, i18n strings | 🧪 | round trip tested |
| zlib inflate/deflate | ✅ | tested round trip |
| CRI @UTF table reader + writer | 🧪 | round-trip tests only; no real CPK file available to validate |
| CPK reader (TOC, extract, compressed entries) | 🧪 | round-trip only; CRILAYLA entries are decompressed now, still no real PES 2017 file |
| CPK writer (uncompressed, optional CRILAYLA compression) | 🧪 | game acceptance NOT verified |
| CRILAYLA decompression | 🧪 | implemented (`src/core/src/crilayla.cpp`) and tested on fixtures, cross-decoded with CriPakTools and kamikat/cpktools; NOT verified on a real game file |
| Scanner (exe, DT*.cpk, download/*.cpk, DpFileList, Sider) | 🧪 | fixture folder only |
| EDIT file: detect encrypted | 🧪 | decryption not implemented |
| ESYS .bin container (read + write) | ✅ | 16 real containers verified; writer acceptance test: our stream inflates to exactly the payload, both size fields correct, a strict inflater consumes it with 0 trailing bytes. The stream is not byte-identical to the game and does not need to be |
| Field editing + container rebuild (Team.bin, Player.bin) | ✅ | `db-edit`: one field in one record, written back and re-read; test proves 0 bytes changed outside the edited field and every other record identical. Not yet verified by booting the game |
| Team.bin / Player.bin record decoding | ✅ | stride + fields proven on the real common/etc/pesdb folder: Team 1400 x 501, Player 192 x 12333, PlayerAssignment 16 x 12603 (every playerId/teamId is a member of the Player/Team id sets). Also Coach, Country, Competition, CompetitionRegulation, Ball, TeamColor, data_st_list. See docs/PES_DB_AR.md |
| Other pesdb files (Tactics, Stadium, Derby, Boots, Glove, ...) | ⏳ | container reads fine, record layouts not proven |
| DpFileList.bin generation | ⏳ | |
| Quality inspector | 🧪 | duplicate and missing-file checks |

## Qt6 UI (src/ui)
| Section | Status |
|---|---|
| Dashboard (projects, teams, patches, stats; open/new/copy/delete) | ✅ UI built, rendered; logic partly tested through core |
| Team Builder (import, ADD/REPLACE, conflicts, apply + save) | 🧪 UI built, core tested |
| Patch Forge (folder → CPK, folder → add-on package) | 🧪 |
| Patch Manager (scan, CPK inspect, install with backup, restore) | 🧪 |
| Asset Library | 🧪 |
| Settings (language, performance, paths) | 🧪 |
| Face AI Studio, Face 3D Editor, Kit Designer, Player 3D Lab | ⏳ shown as "not implemented", with the blocker listed |
| Arabic RTL layout (sidebar moves right), English | ✅ checked by screenshots (docs/screenshots) |
| Windows build (MSVC/vcpkg) | ⏳ not built here; Linux build only |

## Known limits
- File paths go through std::ifstream as UTF-8; on Windows non-ASCII paths need wide-path support (TODO).
- Fonts were checked only in offscreen mode on Linux.

## Next steps
1. Get a legitimate PES 2017 copy, test CPK reader on real DT10.cpk / download/*.cpk.
2. Decode Team.bin/Player.bin records against real files, with fixtures.
3. DpFileList generation and conflict detection on real folders.
4. Face AI (ONNX + OpenCV) and 3D preview (OpenGL) after the core features are verified.

## Checkpoint: UI sections wired (verified in this sandbox)
- Core tests: 137 checks, 0 failed (head model, face estimate, kit texture/PNG included).
- `mss_forge` now BUILDS and LINKS (Qt6 Widgets + OpenGLWidgets found via `/home/user/qt/6.8.3/gcc_64`).
- `--shots` renders 10 sections without duplicated pages (section_00..09).
- Face 3D Editor: 14 sliders bound to real HeadParams; mesh regenerated on change; OBJ export. Screenshot shows controls; 3D view NOT verified here (no OpenGL context in sandbox).
- Face AI Studio: manual 8-point landmark placement on a photo -> estimate (low confidence, notes). Not screenshot-verified.
- Kit Designer: presets, pattern, colours, PNG save. Screenshot verified.
- Player 3D Lab: OBJ import + studio head view. Not screenshot-verified; FBX/GLB/rigging NOT implemented.
- NOT done: Face matching, batch faces, kit photo analysis, UV mapping, numbers/sponsors/fonts, team_builder ADD vs REPLACE tests, Patch Forge/Manager testing, Asset Library checks, Arabic guides, DT10 proof (needs the user's game copy), ZIP regeneration, demo/ cleanup.
- Note: `src/ui/CMakeLists.txt` was rewritten in this checkpoint; its previous content was not reviewed before overwrite.

## Update (latest)
- Core tests: 165 checks, 0 failed. Added: team add/replace modes test (duplicate IDs, bad mappings, ghost target, restore), face match test.
- New core: `restoreTeam`, team analysis checks for duplicate player IDs and mapping sanity; `face_match.h/.cpp` (photo vs model differences with suggestions).
- UI: Face AI Studio has "Match to photo". `mss_forge` builds and runs offscreen (`--shots`, 10 pages).
- Removed `demo/` and `build_tests_tmp/` (tests did not depend on them). ZIP regenerated at /home/user/MSS_PES_FORGE.zip (build dirs excluded).
- Added docs/USER_GUIDE_AR.md (only documents implemented features).
- STILL NOT DONE: FBX/GLB import, rigging/animation, UV kit analysis, batch faces, ONNX/OpenCV AI, Patch Forge/Manager end-to-end tests, Asset Library tests, install/troubleshooting/team guides, feature report, DT10/EDIT/Team.bin proof (needs user's game copy), 3D viewer visual check (no OpenGL in sandbox).

## Update — CPK reader: CRILAYLA + TOC dump (checkpoint 3)
- Core tests: **277 checks, 0 failed** (was 165). No existing check was removed or weakened.
- New `mss::cri::crilaylaDecompress` / `crilaylaCompress` (no new dependency). Bit layout follows
  CriPakTools (`LibCPK/CPK.cs`, `DecompressCRILAYLA`/`get_next_bits`) and kamikat/cpktools
  (`cpk/crilayla.py`), which agree on: "CRILAYLA", u32 uncompressed body size, u32 compressed
  stream size, bit stream read backwards MSB-first, 0x100 prefix stored after the stream, output
  reversed. A third implementation I found (shenron-re, Rust) disagrees on the flag polarity and
  uses only a 2-bit length code; it does not match the other two, so it was not followed.
- `CpkArchive::readEntry` decompresses CRILAYLA entries and checks the result against `ExtractSize`;
  `readStored` gives the raw stored bytes. `CpkEntry` now carries `id` and `dirId` from the TOC.
- TOC `FileOffset` base (absolute vs. relative to ContentOffset / TocOffset) is detected from the
  entries instead of assumed; the chosen base is reported by `cpk-toc` (`offsetBase`).
- New CLI: `mss_cli cpk-toc <archive.cpk> [--json <out.json>] [--csv <out.csv>]` — per entry id,
  dirId, dirName, fileName, offset, fileSize, extractSize, compressed. Works on compressed archives;
  unreadable files give a one-line error, never a crash. `cpk-extract` now reports the extracted
  (decompressed) size.
- New doc: `docs/CPK_READER_AR.md` (Arabic) with the exact command for a real DT10.cpk.
- STILL UNVERIFIED: no real PES 2017 archive was available. Everything above is proven on fixtures
  and by cross-decoding 46 payloads with two independent reference implementations. Also not
  supported: CPKs whose TOC only has `DirID` + a `Dirs` table (directory names would come out empty),
  encrypted CPKs, ITOC/ETOC-only layouts.
