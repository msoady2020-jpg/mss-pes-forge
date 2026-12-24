// Minimal self-contained test runner (no external framework needed on weak/offline machines).
#include "mss/asset_library.h"
#include "mss/i18n.h"
#include "mss/logger.h"
#include "mss/patch_package.h"
#include "mss/pes_database.h"
#include "mss/pes_scanner.h"
#include "mss/project_manager.h"
#include "mss/quality_inspector.h"
#include "mss/settings.h"
#include "mss/task_queue.h"
#include "mss/team_builder.h"
#include "mss/util.h"
#include "mss/cpk.h"
#include "mss/cri_utf.h"
#include "mss/crilayla.h"
#include "mss/zlib_util.h"
#include "mss/head_model.h"
#include "mss/face_estimate.h"
#include "mss/face_match.h"
#include "mss/kit_texture.h"
#include "mss/pes_bin.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <set>
#include <filesystem>
#include <iostream>
#include <thread>
namespace fs = std::filesystem;
using namespace mss;

static int failures = 0, passes = 0;
#define CHECK(cond) do { if (cond) ++passes; else { ++failures; std::cerr << "  FAIL " << __FILE__ << ":" << __LINE__ << " " #cond "\n"; } } while (0)

static const std::string T = "build_tests_tmp";

static void testSha256() {
  CHECK(sha256String("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(sha256String("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(sha256String(std::string(1000, 'a')).size() == 64);
  // 56-byte boundary case (padding crosses block)
  CHECK(sha256String("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

static void testCsvAndValidation() {
  ensureDirectory(T);
  std::string csv = T + "/players.csv";
  writeTextFile(csv,
    "id,name,kit_name,shirt_number,position,nationality,height_cm,weight_kg\n"
    "1001,\"Doe, John\",DOE,9,CF,1,182,78\n"
    "1002,Ali Test,ALI,10,CAM,2,175,70\n"
    "1003,,EMPTY,11,LW,2,170,68\n");
  std::vector<Player> players; std::vector<std::string> errs;
  // teams CSV for a team import
  std::string tcsv = T + "/teams.csv";
  writeTextFile(tcsv, "id,name,short_name,city,country,primary_color,secondary_color\n"
                      "5001,Test FC,TFC,Berlin,DE,#112233,#ffffff\n");
  std::vector<Team> teams;
  PesDatabaseReader rd;
  CHECK(rd.importTeamsCsv(tcsv, teams, errs));
  CHECK(teams.size() == 1 && teams[0].name == "Test FC" && teams[0].city == "Berlin");
  // players CSV — quoted comma name survives, empty name row is skipped with error
  Team t = teams[0];
  CHECK(rd.importPlayersCsv(csv, players, errs));
  CHECK(players.size() == 2);
  CHECK(players[0].name == "Doe, John");
  CHECK(!errs.empty());
  t.players = players;
  CHECK(validateTeam(t).empty());
  // duplicate shirt number -> flagged
  t.players[1].shirtNumber = 9;
  CHECK(!validateTeam(t).empty());
  // squad > 32 -> flagged
  Team big; big.name = "Big";
  for (int i = 0; i < 33; ++i) { Player p; p.id = 2000 + i; p.name = "P" + std::to_string(i); p.shirtNumber = (i % 99) + 1; big.players.push_back(p); }
  bool squadFlag = false; for (auto& s : validateTeam(big)) if (s.find("32") != std::string::npos) squadFlag = true;
  CHECK(squadFlag);
}

static void testJsonImport() {
  std::string j = T + "/teams.json";
  writeTextFile(j,
    "{\"teams\":[{\"id\":7001,\"name\":\"Json FC\",\"city\":\"Cairo\",\"players\":["
    "{\"id\":3001,\"name\":\"Player One\",\"shirt_number\":7,\"position\":\"LW\"},"
    "{\"id\":3002,\"name\":\"Player Two\",\"shirt_number\":8,\"position\":\"CM\"}]}]}");
  std::vector<Team> teams; std::vector<std::string> errs;
  PesDatabaseReader rd;
  CHECK(rd.importTeamsJson(j, teams, errs));
  CHECK(teams.size() == 1 && teams[0].players.size() == 2);
  CHECK(teams[0].players[1].shirtNumber == 8);
}

static void testProjectCrud() {
  std::string db = T + "/proj.db";
  fs::remove(db);
  ProjectManager pm(db);
  Project p;
  CHECK(pm.createProject("Alpha \"quoted\" O'Neil", "desc", p));
  CHECK(!p.id.empty());
  Team t; t.id = 5001; t.name = "Test FC"; t.city = "Berlin";
  Player pl; pl.id = 1001; pl.name = "Doe, John"; pl.shirtNumber = 9; t.players.push_back(pl);
  p.teams.push_back(t);
  Kit k; k.id = "kit1"; k.name = "Home"; p.kits.push_back(k);
  FaceAsset f; f.id = "face1"; f.playerName = "Doe"; f.playerId = 1001; f.similarityScore = 0.42; p.faces.push_back(f);
  CHECK(pm.saveProject(p));
  Project q;
  CHECK(pm.openProject(p.id, q));
  CHECK(q.name == "Alpha \"quoted\" O'Neil");
  CHECK(q.teams.size() == 1 && q.teams[0].players.size() == 1);
  CHECK(q.teams[0].players[0].name == "Doe, John");
  CHECK(q.kits.size() == 1 && q.faces.size() == 1);
  CHECK(q.faces[0].similarityScore > 0.41 && q.faces[0].similarityScore < 0.43);
  // copy
  Project c;
  CHECK(pm.copyProject(p.id, c));
  CHECK(c.id != p.id);
  CHECK(pm.listProjects().size() == 2);
  // export / import
  std::string exp = T + "/exp.json";
  CHECK(pm.exportProjectJson(p.id, exp));
  CHECK(readTextFile(exp).find("Test FC") != std::string::npos);
  // delete
  CHECK(pm.deleteProject(c.id));
  CHECK(pm.listProjects().size() == 1);
  // quality inspection flags duplicates and missing files
  Project bad = q;
  bad.teams[0].players.push_back(pl);  // duplicate player ID & shirt number
  QualityInspector qi;
  CHECK(qi.hasErrors(qi.inspectProject(bad)));
  pm.close();
}

static void testTeamBuilderModes() {
  Project p; p.id = "modes";
  Team a; a.id = 5001; a.name = "Old FC";
  for (int i = 0; i < 3; ++i) { Player pl; pl.id = 100 + i; pl.name = "O" + std::to_string(i); pl.shirtNumber = 9 + i; a.players.push_back(pl); }
  Team b; b.id = 5002; b.name = "Other FC";
  Player bp; bp.id = 300; bp.name = "B"; bp.shirtNumber = 1; b.players.push_back(bp);
  p.teams = {a, b};

  // ADD NEW: a player ID that another team already uses must be refused
  Team dup; dup.id = TeamBuilder::nextFreeTeamId(p); dup.name = "Clash";
  Player cp; cp.id = 300; cp.name = "C"; cp.shirtNumber = 1; dup.players.push_back(cp);
  TeamPlan addClash; addClash.mode = TeamAddMode::AddNew; addClash.team = dup;
  Team snap; std::vector<std::string> errs;
  CHECK(!TeamBuilder::apply(p, addClash, snap, errs) && !errs.empty());
  CHECK(p.teams.size() == 2);

  // ADD NEW: duplicate IDs inside the same team are refused
  Team inner; inner.id = TeamBuilder::nextFreeTeamId(p); inner.name = "Inner";
  for (int i = 0; i < 2; ++i) { Player x; x.id = 800; x.name = "X"; x.shirtNumber = i + 1; inner.players.push_back(x); }
  TeamPlan addInner; addInner.mode = TeamAddMode::AddNew; addInner.team = inner;
  CHECK(!TeamBuilder::apply(p, addInner, snap, errs));
  CHECK(p.teams.size() == 2);

  // REPLACE: a mapping that starts from a player not in the old team is refused
  Team repl; repl.id = 0; repl.name = "Replacement";
  Player rp; rp.id = 700; rp.name = "R"; rp.shirtNumber = 9; repl.players.push_back(rp);
  TeamPlan badMap; badMap.mode = TeamAddMode::ReplaceExisting; badMap.replaceTeamId = 5001; badMap.team = repl;
  badMap.mappings.push_back({300, 700, "manual"});   // 300 belongs to team 5002, not 5001
  CHECK(!TeamBuilder::apply(p, badMap, snap, errs));
  CHECK(p.teams[0].name == "Old FC");

  // REPLACE a team that does not exist is refused
  TeamPlan ghost; ghost.mode = TeamAddMode::ReplaceExisting; ghost.replaceTeamId = 9999; ghost.team = repl;
  CHECK(!TeamBuilder::apply(p, ghost, snap, errs));

  // REPLACE with a valid mapping, then RESTORE brings back the old team exactly
  TeamPlan good; good.mode = TeamAddMode::ReplaceExisting; good.replaceTeamId = 5001; good.team = repl;
  good.mappings = TeamBuilder::mapByShirtNumber(a, repl);
  CHECK(good.mappings.size() == 1);
  CHECK(TeamBuilder::apply(p, good, snap, errs));
  CHECK(p.teams[0].name == "Replacement" && p.teams[1].name == "Other FC");   // other team untouched
  CHECK(restoreTeam(p, snap, errs));
  CHECK(p.teams[0].name == "Old FC" && p.teams[0].players.size() == 3);
  CHECK(p.teams[1].players.size() == 1);
  // restoring a team whose slot is gone is refused, nothing is added
  Team gone = snap; gone.id = 4242;
  CHECK(!restoreTeam(p, gone, errs) && p.teams.size() == 2);
}

static void testTeamBuilder() {
  Project p; p.id = "x";
  Team a; a.id = 5001; a.name = "Old FC";
  for (int i = 0; i < 3; ++i) { Player pl; pl.id = 100 + i; pl.name = "O" + std::to_string(i); pl.shirtNumber = 9 + i; a.players.push_back(pl); }
  p.teams.push_back(a);
  CHECK(TeamBuilder::nextFreeTeamId(p) == 1000);

  // ADD NEW with clashing ID -> conflict, project unchanged
  TeamPlan add; add.mode = TeamAddMode::AddNew; add.team = a; add.team.name = "Clone";
  Team snap; std::vector<std::string> errs;
  CHECK(!TeamBuilder::apply(p, add, snap, errs));
  CHECK(p.teams.size() == 1);

  // ADD NEW with free ID and unique players -> ok
  Team n; n.id = TeamBuilder::nextFreeTeamId(p); n.name = "New FC";
  for (int i = 0; i < 2; ++i) { Player pl; pl.id = 900 + i; pl.name = "N" + std::to_string(i); pl.shirtNumber = 1 + i; n.players.push_back(pl); }
  TeamPlan add2; add2.mode = TeamAddMode::AddNew; add2.team = n;
  CHECK(TeamBuilder::apply(p, add2, snap, errs));
  CHECK(p.teams.size() == 2);

  // REPLACE existing: keep slot id, snapshot old team
  Team repl; repl.id = 0; repl.name = "Replacement"; 
  Player rp; rp.id = 700; rp.name = "R"; rp.shirtNumber = 9; repl.players.push_back(rp);
  TeamPlan rep; rep.mode = TeamAddMode::ReplaceExisting; rep.replaceTeamId = 5001; rep.team = repl;
  rep.mappings = TeamBuilder::mapByShirtNumber(a, repl);
  CHECK(rep.mappings.size() == 1 && rep.mappings[0].oldPlayerId == 100);
  CHECK(TeamBuilder::apply(p, rep, snap, errs));
  CHECK(snap.name == "Old FC" && snap.players.size() == 3);
  CHECK(p.teams[0].id == 5001 && p.teams[0].name == "Replacement");
}

static void testTaskQueuePauseResume() {
  TaskQueue q;
  std::atomic<int> steps{0};
  Task t; t.id = "batch"; t.name = "batch"; t.totalSteps = 20;
  t.step = [&] { ++steps; std::this_thread::sleep_for(std::chrono::milliseconds(5)); return true; };
  q.enqueue(t);
  q.start();
  std::this_thread::sleep_for(std::chrono::milliseconds(40));
  q.pause();
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  int atPause = steps.load();
  std::this_thread::sleep_for(std::chrono::milliseconds(80));
  CHECK(steps.load() <= atPause + 1);      // no progress while paused
  q.resume();
  for (int i = 0; i < 400 && steps.load() < 20; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  CHECK(steps.load() == 20);
  // wait until the worker has recorded the finished task in history
  for (int i = 0; i < 300 && q.snapshot().empty(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  q.cancelAll();
  auto h = q.snapshot();
  CHECK(!h.empty() && h[0].status == "done");
}

static void testScannerAndInspect() {
  std::string g = T + "/fake_game";
  ensureDirectory(g + "/download");
  writeTextFile(g + "/PES2017.exe", "MZ");
  writeTextFile(g + "/DT10.cpk", "x");
  writeTextFile(g + "/download/face_a.cpk", "x");
  writeTextFile(g + "/download/DpFileList.bin", "x");
  PesGameScanner s; auto r = s.scan(g);
  CHECK(r.gameFound);
  CHECK(r.dtCpkFiles.size() == 1);
  CHECK(r.cpkFiles.size() == 1);
  CHECK(r.dpFileListPresent);
  CHECK(!r.siderPresent);
  auto missing = s.scan(T + "/nope");
  CHECK(!missing.gameFound && !missing.warnings.empty());

  PesDatabaseReader rd;
  writeTextFile(T + "/EDIT00000000", "ENCRYPTED");
  auto e = rd.inspect(T + "/EDIT00000000");
  CHECK(e.kind.find("encrypted") != std::string::npos && !e.readable);
  writeTextFile(T + "/Team.bin", "BIN");
  CHECK(rd.inspect(T + "/Team.bin").readable);
  writeTextFile(T + "/mystery.dat", "??");
  CHECK(rd.inspect(T + "/mystery.dat").kind == "Unknown");
}

static void testPatchInstallRestore() {
  // Build a fake game folder and a payload addon, install, verify, restore.
  std::string game = T + "/game_copy", payload = T + "/addon_payload";
  std::string pkgDir = T + "/addon_pkg", bak = T + "/addon_backup";
  fs::remove_all(game); fs::remove_all(payload); fs::remove_all(pkgDir); fs::remove_all(bak);
  ensureDirectory(game + "/download");
  writeTextFile(game + "/download/existing.cpk", "ORIGINAL-CONTENT");
  writeTextFile(game + "/PES2017.exe", "EXE");
  ensureDirectory(payload + "/download");
  writeTextFile(payload + "/download/existing.cpk", "ADDON-CONTENT");       // overwrites original
  writeTextFile(payload + "/download/mss_test_addon.dat", "NEW-FILE");      // new file

  PatchPackage pkg; std::string err;
  CHECK(pkg.buildFromDirectory(payload, "Test addon", "addon", err));
  CHECK(pkg.files.size() == 2);
  CHECK(pkg.saveManifest(pkgDir) && copyFile(payload + "/download/existing.cpk", pkgDir + "/download/existing.cpk")
        && copyFile(payload + "/download/mss_test_addon.dat", pkgDir + "/download/mss_test_addon.dat"));

  PatchPackage loaded;
  CHECK(loaded.loadManifest(pkgDir, err));
  std::vector<std::string> probs;
  CHECK(loaded.verify(pkgDir, probs));

  // Tamper check: modify packaged file -> verify must fail
  writeTextFile(pkgDir + "/download/mss_test_addon.dat", "TAMPERED");
  probs.clear();
  CHECK(!loaded.verify(pkgDir, probs) && !probs.empty());
  writeTextFile(pkgDir + "/download/mss_test_addon.dat", "NEW-FILE");

  std::vector<std::string> log;
  CHECK(loaded.installTo(pkgDir, game, bak, log));
  CHECK(readTextFile(game + "/download/existing.cpk") == "ADDON-CONTENT");
  CHECK(readTextFile(bak + "/download/existing.cpk") == "ORIGINAL-CONTENT");
  CHECK(fileExists(game + "/download/mss_test_addon.dat"));

  log.clear();
  CHECK(loaded.restoreFromBackup(bak, game, log));
  CHECK(readTextFile(game + "/download/existing.cpk") == "ORIGINAL-CONTENT");
  // newly added file must be removed again on restore
  CHECK(!fileExists(game + "/download/mss_test_addon.dat"));
}

static void testSettingsAndI18n() {
  AppSettings s; s.performance = PerformanceMode::LowResource; s.language = "en"; s.gamePath = "C:\\Games\\PES 2017";
  CHECK(saveSettings(T + "/settings.json", s));
  AppSettings r;
  CHECK(loadSettings(T + "/settings.json", r));
  CHECK(r.performance == PerformanceMode::LowResource && r.language == "en" && r.gamePath == s.gamePath);
  CHECK(profileFor(PerformanceMode::LowResource).previewWidthPx < profileFor(PerformanceMode::Quality).previewWidthPx);
  CHECK(profileFor(PerformanceMode::LowResource).maxWorkerThreads == 1);
  Translator tr; tr.setLanguage("ar");
  CHECK(tr.isRtl() && tr.tr("nav.dashboard") == "لوحة التحكم");
  tr.setLanguage("en");
  CHECK(!tr.isRtl() && tr.tr("nav.dashboard") == "Dashboard");
}


static void testUtfRoundTrip() {
  using namespace mss::cri;
  auto bytes = buildUtfTable("MyTable", {{"Id", UtfType::U32}, {"Big", UtfType::U64}, {"Name", UtfType::Str}},
    {{UtfValue{7, ""}, UtfValue{0x1122334455ull, ""}, UtfValue{0, "Hello CRI"}},
     {UtfValue{8, ""}, UtfValue{1, ""}, UtfValue{0, ""}}});
  UtfTable t; std::string err;
  CHECK(UtfTable::parse(bytes, 0, t, err));
  CHECK(err.empty());
  CHECK(t.name() == "MyTable");
  CHECK(t.rowCount() == 2);
  CHECK(t.getU64(0, "Id") == 7 && t.getU64(1, "Id") == 8);
  CHECK(t.getU64(0, "Big") == 0x1122334455ull);
  CHECK(t.getStr(0, "Name") == "Hello CRI" && t.getStr(1, "Name").empty());
  // corrupted magic / truncation must be rejected, not crash
  auto bad = bytes; bad[0] = 'X';
  CHECK(!UtfTable::parse(bad, 0, t, err));
  auto cut = std::vector<uint8_t>(bytes.begin(), bytes.begin() + 20);
  CHECK(!UtfTable::parse(cut, 0, t, err));
}

static void testCpkRoundTrip() {
  using namespace mss::cri;
  std::string src = T + "/cpk_src"; ensureDirectory(src);
  writeTextFile(src + "/a.bin", std::string(5000, 'A'));
  writeTextFile(src + "/b.txt", "small payload");
  std::string cpk = T + "/test_addon.cpk";
  std::string err;
  CHECK(writeCpk(cpk, {{"download/a.bin", src + "/a.bin"}, {"b.txt", src + "/b.txt"}}, err));
  CHECK(CpkArchive::looksLikeCpk(cpk));
  CpkArchive ar;
  CHECK(ar.open(cpk, err));
  CHECK(ar.entries().size() == 2);
  if (ar.entries().size() == 2) {
    CHECK(ar.entries()[0].fullPath() == "download/a.bin");
    CHECK(ar.entries()[0].fileSize == 5000 && ar.entries()[0].offset % 0x800 == 0);
    std::vector<uint8_t> data;
    CHECK(ar.readEntry(ar.entries()[0], data, err));
    CHECK(data.size() == 5000 && data[0] == 'A' && data[4999] == 'A');
    CHECK(ar.extractEntry(ar.entries()[1], T + "/cpk_out/b.txt", err));
    CHECK(readTextFile(T + "/cpk_out/b.txt") == "small payload");
  }
  // non-CPK file rejected
  CHECK(!CpkArchive::looksLikeCpk(src + "/b.txt"));
  CpkArchive bad;
  CHECK(!bad.open(src + "/b.txt", err));
  // an entry flagged compressed whose stored bytes are not a CRILAYLA block must be refused
  CpkEntry fake; fake.name = "x"; fake.fileSize = 10; fake.extractSize = 100; fake.offset = 0;
  std::vector<uint8_t> d;
  CHECK(!ar.readEntry(fake, d, err) && err.find("CRILAYLA") != std::string::npos);
}

static void testZlib() {
  std::vector<uint8_t> in(10000);
  for (size_t i = 0; i < in.size(); ++i) in[i] = uint8_t(i % 251);
  std::vector<uint8_t> z, back; std::string err;
  CHECK(mss::zlibDeflate(in, z, err));
  CHECK(z.size() < in.size());
  CHECK(mss::zlibInflate(z, back, err));
  CHECK(back == in);
  std::vector<uint8_t> junk{1,2,3,4,5}, o;
  CHECK(!mss::zlibInflate(junk, o, err));
}

static void testPatchRegistry() {
  std::string db = T + "/registry.db"; fs::remove(db);
  ProjectManager pm(db);
  PatchInstallRecord r; r.name = "Test addon"; r.mode = "addon"; r.gamePath = "C:/game"; r.backupDir = "bk";
  CHECK(pm.recordPatchInstall(r));
  CHECK(r.id > 0);
  CHECK(pm.setPatchStatus(r.id, "restored"));
  auto list = pm.listPatchInstalls();
  CHECK(list.size() == 1 && list[0].status == "restored" && list[0].name == "Test addon");
  Team tm; tm.id = 9; tm.name = "Snap \"FC\""; Player pl; pl.id = 1; pl.name = "A"; tm.players.push_back(pl);
  CHECK(teamSnapshotJson(tm).find("Snap \\\"FC\\\"") != std::string::npos);
}

static void testAssetSearchInjection() {
  std::string db = T + "/inj.db"; fs::remove(db);
  AssetLibrary lib(db);
  Asset a; a.id = "a1"; a.type = "face"; a.name = "Safe"; a.path = "p"; a.createdAt = nowIso8601();
  lib.addAsset(a);
  CHECK(lib.search("", "x' OR '1'='1").empty());   // injection text is only a literal
  CHECK(lib.search("", "Safe").size() == 1);
}


static void testFaceMatch() {
  // Photo landmarks that imply a wider jaw than the model: the match must list jawWidth.
  mss::FaceLandmarks lm;
  lm.leftEye = {100, 120}; lm.rightEye = {160, 120}; lm.noseTip = {130, 150}; lm.mouthCenter = {130, 180};
  lm.chin = {130, 220}; lm.foreheadTop = {130, 60}; lm.faceLeft = {60, 130}; lm.faceRight = {200, 130};
  mss::FaceEstimate est = mss::estimateHeadFromLandmarks(lm);
  mss::HeadParams model;                 // default model, all 1.0
  mss::FaceMatchReport rep = mss::matchFaceToPhoto(model, lm, 0.0001);
  CHECK(!rep.differences.empty());
  CHECK(rep.confidence <= 0.5);          // one photo never gives high confidence
  CHECK(!rep.notes.empty());
  bool sawFirst = false;
  for (auto& d : rep.differences) {
    CHECK(std::fabs(d.delta) > 0.0001);
    CHECK(!d.suggestion.empty());
    if (d.parameter == rep.differences[0].parameter) sawFirst = true;
  }
  CHECK(sawFirst);
  // Using the photo's own estimate as the model must give zero differences.
  mss::FaceMatchReport same = mss::matchFaceToPhoto(est.params, lm, 0.0001);
  CHECK(same.differences.empty());
  CHECK(same.matched.size() == 14);
}

static void testHeadModel() {
  HeadParams base; Mesh m0 = generateHead(base, 32);
  CHECK(!m0.vertices.empty() && !m0.triangles.empty());
  CHECK(m0.triangles.size() == size_t(16) * 32 * 2);
  // width control changes X extent; depth control changes Z extent
  HeadParams wide; wide.headWidth = 1.4; Mesh mw = generateHead(wide, 32);
  CHECK((mw.boundsMax[0] - mw.boundsMin[0]) > (m0.boundsMax[0] - m0.boundsMin[0]) * 1.2);
  HeadParams deep; deep.headDepth = 1.3; Mesh md = generateHead(deep, 32);
  CHECK((md.boundsMax[2] - md.boundsMin[2]) > (m0.boundsMax[2] - m0.boundsMin[2]) * 1.1);
  // nose length moves the nose tip forward
  HeadParams nose; nose.noseLength = 1.5; Mesh mn = generateHead(nose, 32);
  CHECK(mn.boundsMax[2] > m0.boundsMax[2] + 0.05);
  // out-of-range values are clamped, not trusted
  HeadParams crazy; crazy.headWidth = 50; crazy.clamp();
  CHECK(crazy.headWidth == HeadParams::kMax);
  // OBJ round trip
  std::string err; std::string obj = T + "/head.obj";
  CHECK(writeObj(m0, obj, err));
  Mesh back;
  CHECK(readObj(obj, back, err));
  CHECK(back.vertices.size() == m0.vertices.size() && back.triangles.size() == m0.triangles.size());
  CHECK(readObj(obj, back, err) && back.triangles[0] == m0.triangles[0]);
}

static void testFaceEstimate() {
  // landmarks built with reference proportions -> estimate close to 1.0
  FaceLandmarks lm;
  lm.faceLeft = {0, 50}; lm.faceRight = {75, 50};        // width 75
  lm.foreheadTop = {37.5, 0}; lm.chin = {37.5, 100};     // height 100 -> width/height 0.75
  lm.leftEye = {22.5 - 10.5, 35}; lm.rightEye = {22.5 + 10.5 + 21, 35}; // eye distance 42 (0.42*100? adjusted below)
  lm.rightEye = {lm.leftEye.x + 42, 35};
  lm.noseTip = {lm.leftEye.x + 21, 35 + 28};              // nose length 28 (0.28*100)
  lm.mouthCenter = {37.5, 70};                            // mouth->chin 30 (0.30*100)
  auto e = estimateHeadFromLandmarks(lm);
  CHECK(std::fabs(e.params.headWidth - 1.0) < 0.05);
  CHECK(std::fabs(e.params.noseLength - 1.0) < 0.05);
  CHECK(std::fabs(e.params.chinLength - 1.0) < 0.05);
  CHECK(e.confidence < 0.5 && !e.notes.empty());
  // degenerate input is refused
  FaceLandmarks bad{};
  CHECK(estimateHeadFromLandmarks(bad).confidence == 0);
}

static void testKitTexture() {
  KitDesign d; d.width = 64; d.height = 64; d.primary = {200, 0, 0, 255}; d.secondary = {255, 255, 255, 255};
  d.pattern = KitPattern::Stripes; d.crest = false;
  auto img = renderKitFront(d);
  CHECK(img.width == 64 && img.pixels.size() == 64 * 64 * 4);
  // stripes pattern must contain both primary and secondary colours on the body
  bool sawWhite = false, sawRed = false;
  for (int x = 0; x < 64; ++x) { auto c = img.at(x, 32); if (c.g == 255 && c.r == 255) sawWhite = true; if (c.r == 200 && c.g == 0) sawRed = true; }
  CHECK(sawWhite && sawRed);
  // sleeve pixel uses secondary colour
  CHECK(img.at(1, 5).g == 255);
  std::string err; std::string png = T + "/kit_front.png";
  CHECK(writePng(png, img, err));
  int w = 0, h = 0;
  CHECK(readPngHeader(png, w, h, err) && w == 64 && h == 64);
  // IDAT must inflate back to exactly h*(1+4w) bytes with filter byte 0 on each row
  std::string raw = readTextFile(png);
  auto idatPos = raw.find("IDAT");
  CHECK(idatPos != std::string::npos);
  if (idatPos != std::string::npos) {
    uint32_t len = (uint8_t(raw[idatPos-4]) << 24) | (uint8_t(raw[idatPos-3]) << 16) | (uint8_t(raw[idatPos-2]) << 8) | uint8_t(raw[idatPos-1]);
    std::vector<uint8_t> z(raw.begin() + idatPos + 4, raw.begin() + idatPos + 4 + len), out;
    CHECK(zlibInflate(z, out, err));
    CHECK(out.size() == size_t(64) * (1 + 64 * 4));
    CHECK(out[0] == 0);
  }
}

static void testAssetLibrary() {
  std::string db = T + "/assets.db"; fs::remove(db);
  AssetLibrary lib(db);
  Asset a; a.id = "a1"; a.type = "face"; a.name = "Messi-like test"; a.path = "x.png"; a.tags = "striker,left"; a.createdAt = nowIso8601();
  CHECK(lib.addAsset(a));
  CHECK(lib.search("face", "striker").size() == 1);
  CHECK(lib.search("kit", "").empty());
  CHECK(lib.removeAsset("a1"));
  CHECK(lib.listAll().empty());
}

// ---------------- CRILAYLA ----------------
// Compressed fixture: 704 bytes = a 0x100 prefix holding 0x00..0xFF, then 448 bytes of text and
// binary runs. The blob was produced by crilaylaCompress() and then decoded byte-for-byte by two
// independent reference implementations - CriPakTools' DecompressCRILAYLA() and kamikat/cpktools'
// cpk/crilayla.py - so the expected bytes below are not only this project's own output.
static const char* kCrilaylaFixtureHex =
  "4352494c41594c41c00100007a000000b0fe5f0442293205840c18316e801822250993205998040161260d1e3a75e494"
  "d1210718a74e9a316b408891f3e68e1b1066dee001a1a64e1b387340bcb153460e084641106cc2e8c90382cc9b332e40"
  "68fc7f00c2882163068d1a366ee0c801f17f00082080800174c2a461d3e28d991674d0946921e60d993c000102030405"
  "060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435"
  "363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162636465"
  "666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788898a8b8c8d8e8f909192939495"
  "969798999a9b9c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0c1c2c3c4c5"
  "c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfe0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5"
  "f6f7f8f9fafbfcfdfeff";

static std::vector<uint8_t> hexToBytes(const std::string& hex) {
  std::vector<uint8_t> out;
  for (size_t i = 0; i + 1 < hex.size(); i += 2)
    out.push_back(static_cast<uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
  return out;
}

static std::vector<uint8_t> crilaylaFixtureData() {
  std::vector<uint8_t> d;
  for (int i = 0; i < 256; ++i) d.push_back(static_cast<uint8_t>(i));
  std::string body;
  for (int i = 0; i < 4; ++i) body += "PES 2017 CRILAYLA fixture: the quick brown fox jumps over the lazy dog. ";
  for (int i = 0; i < 8; ++i) body += "0123456789";
  for (int i = 0; i < 16; ++i) { body += '\x00'; body += '\x01'; body += '\x02'; body += '\x03'; }
  body += "tail-of-the-body";
  d.insert(d.end(), body.begin(), body.end());
  return d;
}

static std::vector<uint8_t> pseudoRandom(size_t n, uint32_t seed) {
  std::vector<uint8_t> v(n);
  uint32_t x = seed;
  for (auto& b : v) { x = x * 1664525u + 1013904223u; b = static_cast<uint8_t>(x >> 24); }
  return v;
}

static bool writeBytes(const std::string& path, const std::vector<uint8_t>& data) {
  std::ofstream o(path, std::ios::binary | std::ios::trunc);
  if (!o) return false;
  o.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return static_cast<bool>(o);
}

static void testCrilaylaFixture() {
  using namespace mss::cri;
  std::vector<uint8_t> blob = hexToBytes(kCrilaylaFixtureHex);
  std::vector<uint8_t> expected = crilaylaFixtureData();
  CHECK(blob.size() == 394);
  CHECK(expected.size() == 704);
  CHECK(crilaylaLooksCompressed(blob.data(), blob.size()));
  // header: "CRILAYLA", uncompressed body size (without the 0x100 prefix), compressed stream size
  CHECK(std::memcmp(blob.data(), "CRILAYLA", 8) == 0);
  CHECK(readLE32(blob.data() + 8) == expected.size() - 0x100);
  CHECK(readLE32(blob.data() + 12) == blob.size() - 0x110);
  std::string err;
  std::vector<uint8_t> out;
  CHECK(crilaylaDecompress(blob.data(), blob.size(), out, err, expected.size()));
  CHECK(out == expected);                       // byte for byte
  CHECK(err.empty());
  // without an expected size it still decodes to the same bytes
  std::vector<uint8_t> out2;
  CHECK(crilaylaDecompress(blob.data(), blob.size(), out2, err) && out2 == expected);
  // a TOC size that disagrees with the block is an error, not silent acceptance
  std::vector<uint8_t> out3;
  CHECK(!crilaylaDecompress(blob.data(), blob.size(), out3, err, expected.size() + 1) && !err.empty());
}

static void testCrilaylaRoundTrip() {
  using namespace mss::cri;
  struct Case { const char* name; std::vector<uint8_t> data; bool shouldShrink; };
  std::vector<Case> cases;
  cases.push_back({"fixture", crilaylaFixtureData(), true});
  cases.push_back({"zeros 4096", std::vector<uint8_t>(4096, 0), true});
  cases.push_back({"run of A 5000", std::vector<uint8_t>(5000, 'A'), true});
  {
    std::vector<uint8_t> v(256 + 900);
    for (int i = 0; i < 256; ++i) v[i] = static_cast<uint8_t>(i);
    for (size_t i = 256; i < v.size(); ++i) v[i] = static_cast<uint8_t>("line of text with repeats\n"[i % 26]);
    cases.push_back({"repeating text", v, true});
  }
  cases.push_back({"exactly 0x100", std::vector<uint8_t>(256, 0x5A), false});   // empty body
  cases.push_back({"random 3000", pseudoRandom(3000, 1234), false});
  {
    // 3-byte period: the shortest back-reference distance the format can express
    std::vector<uint8_t> v(256 + 600);
    for (int i = 0; i < 256; ++i) v[i] = static_cast<uint8_t>(255 - i);
    for (size_t i = 256; i < v.size(); ++i) v[i] = static_cast<uint8_t>(i % 3);
    cases.push_back({"period 3", v, true});
  }

  for (auto& c : cases) {
    std::vector<uint8_t> blob, back;
    std::string err;
    CHECK(crilaylaCompress(c.data.data(), c.data.size(), blob, err));
    if (blob.empty()) continue;
    CHECK(std::memcmp(blob.data(), "CRILAYLA", 8) == 0);
    CHECK(readLE32(blob.data() + 8) == c.data.size() - 0x100);
    CHECK(readLE32(blob.data() + 12) == blob.size() - 0x110);
    CHECK(crilaylaDecompress(blob.data(), blob.size(), back, err, c.data.size()));
    if (back != c.data) std::cerr << "  round-trip mismatch: " << c.name << "\n";
    CHECK(back == c.data);
    if (c.shouldShrink) CHECK(blob.size() < c.data.size());
  }
  // inputs that cannot be compressed are refused, not mangled
  std::vector<uint8_t> small(100, 'x'), out;
  std::string err;
  CHECK(!crilaylaCompress(small.data(), small.size(), out, err) && !err.empty());
}

static void testCrilaylaRejectsBadInput() {
  using namespace mss::cri;
  std::vector<uint8_t> blob = hexToBytes(kCrilaylaFixtureHex);
  std::string err;
  std::vector<uint8_t> out;
  // wrong magic
  auto bad = blob; bad[0] = 'X';
  CHECK(!crilaylaDecompress(bad.data(), bad.size(), out, err) && err.find("CRILAYLA") != std::string::npos);
  // header only
  std::vector<uint8_t> tiny(blob.begin(), blob.begin() + 0x10);
  CHECK(!crilaylaDecompress(tiny.data(), tiny.size(), out, err));
  // truncated block: the prefix is no longer inside it
  std::vector<uint8_t> cut(blob.begin(), blob.begin() + static_cast<long>(blob.size()) - 0x40);
  CHECK(!crilaylaDecompress(cut.data(), cut.size(), out, err));
  // declared stream size beyond the block
  auto huge = blob;
  huge[12] = 0xFF; huge[13] = 0xFF; huge[14] = 0x00; huge[15] = 0x00;
  CHECK(!crilaylaDecompress(huge.data(), huge.size(), out, err));
  // a stream whose first token is a back-reference before any output exists:
  // bits are read from the last stream byte first, so 0x80 starts with a 1 bit
  std::vector<uint8_t> bogus;
  bogus.insert(bogus.end(), {'C','R','I','L','A','Y','L','A'});
  appendLE32(bogus, 4);        // uncompressed size
  appendLE32(bogus, 2);        // stream size
  bogus.push_back(0x00);
  bogus.push_back(0x80);
  bogus.insert(bogus.end(), 0x100, 0x00);   // prefix
  CHECK(!crilaylaDecompress(bogus.data(), bogus.size(), out, err) && !err.empty());
  // a body longer than the stream can produce
  std::vector<uint8_t> shortStream;
  shortStream.insert(shortStream.end(), {'C','R','I','L','A','Y','L','A'});
  appendLE32(shortStream, 64);
  appendLE32(shortStream, 2);
  shortStream.push_back(0x00);
  shortStream.push_back(0x00);
  shortStream.insert(shortStream.end(), 0x100, 0x00);
  CHECK(!crilaylaDecompress(shortStream.data(), shortStream.size(), out, err));
}

static void testCpkCompressedEntries() {
  using namespace mss::cri;
  std::string src = T + "/cpk_comp_src";
  fs::remove_all(src);
  ensureDirectory(src);
  std::vector<uint8_t> big = crilaylaFixtureData();
  std::vector<uint8_t> runs(4000, 0x41);
  std::vector<uint8_t> small{1,2,3,4,5,6,7,8,9,10};
  CHECK(writeBytes(src + "/big.bin", big));
  CHECK(writeBytes(src + "/runs.bin", runs));
  CHECK(writeBytes(src + "/small.bin", small));

  std::string cpk = T + "/test_compressed.cpk";
  std::string err;
  CpkWriteOptions opt; opt.compress = true;
  CHECK(writeCpk(cpk, {{"data/big.bin", src + "/big.bin"},
                       {"data/runs.bin", src + "/runs.bin"},
                       {"small.bin", src + "/small.bin"}}, opt, err));
  CpkArchive ar;
  CHECK(ar.open(cpk, err));
  CHECK(ar.entries().size() == 3);
  if (ar.entries().size() == 3) {
    const CpkEntry& e0 = ar.entries()[0];
    CHECK(e0.compressed());
    CHECK(e0.extractSize == big.size());
    CHECK(e0.fileSize < e0.extractSize);
    CHECK(e0.offset % 0x800 == 0);
    std::vector<uint8_t> stored, data;
    CHECK(ar.readStored(e0, stored, err));
    CHECK(crilaylaLooksCompressed(stored.data(), stored.size()));
    CHECK(ar.readEntry(e0, data, err));
    CHECK(data == big);
    CHECK(ar.entries()[1].compressed() && ar.entries()[1].extractSize == 4000);
    std::vector<uint8_t> data2;
    CHECK(ar.readEntry(ar.entries()[1], data2, err) && data2 == runs);
    // a 10-byte file stays uncompressed and still reads back exactly
    CHECK(!ar.entries()[2].compressed());
    std::vector<uint8_t> data3;
    CHECK(ar.readEntry(ar.entries()[2], data3, err) && data3 == small);
    // extraction writes the real (decompressed) bytes
    CHECK(ar.extractEntry(e0, T + "/cpk_comp_out/big.bin", err));
    CHECK(fileSize(T + "/cpk_comp_out/big.bin") == big.size());
  }
}

static void testCpkRelativeOffsets() {
  using namespace mss::cri;
  // Real CPK writers store TOC FileOffset values relative to the TOC, not absolute. The reader has to
  // detect that from the entries themselves, so build the same archive both ways and compare.
  std::string src = T + "/cpk_comp_src";
  std::vector<uint8_t> big = crilaylaFixtureData();
  std::string err;
  CpkWriteOptions opt; opt.compress = true; opt.relativeOffsets = true;
  std::string rel = T + "/test_relative.cpk";
  CHECK(writeCpk(rel, {{"data/big.bin", src + "/big.bin"}, {"data/runs.bin", src + "/runs.bin"}}, opt, err));
  CpkArchive relAr, absAr;
  CHECK(relAr.open(rel, err));
  CHECK(absAr.open(T + "/test_compressed.cpk", err));
  CHECK(relAr.offsetBase() != 0);                 // detected as relative
  CHECK(absAr.offsetBase() == 0);                 // detected as absolute
  CHECK(relAr.entries().size() == 2);
  if (relAr.entries().size() == 2 && absAr.entries().size() == 3) {
    CHECK(relAr.entries()[0].offset == absAr.entries()[0].offset);
    CHECK(relAr.entries()[1].offset == absAr.entries()[1].offset);
    CHECK(relAr.entries()[0].compressed());
    std::vector<uint8_t> data;
    CHECK(relAr.readEntry(relAr.entries()[0], data, err) && data == big);
  }
}

static void testCpkTocExport() {
  using namespace mss::cri;
  std::string cpk = T + "/test_compressed.cpk";
  CpkArchive ar;
  std::string err;
  if (!ar.open(cpk, err)) { CHECK(false); return; }
  std::string json = cpkTocToJson(ar);
  std::string csv = cpkTocToCsv(ar);
  CHECK(json.find("\"entryCount\": 3") != std::string::npos);
  CHECK(json.find("\"compressed\": true") != std::string::npos);
  CHECK(json.find("\"compressed\": false") != std::string::npos);
  CHECK(json.find("data/big.bin") != std::string::npos);
  CHECK(json.find("\"extractSize\": 704") != std::string::npos);
  CHECK(json.find("\"problems\": []") != std::string::npos);
  CHECK(csv.rfind("index,id,dirId,dirName,fileName,offset,fileSize,extractSize,compressed\n", 0) == 0);
  size_t lines = 0;
  for (char c : csv) if (c == '\n') ++lines;
  CHECK(lines == 4);                      // header + 3 entries
  CHECK(csv.find(",data,big.bin,") != std::string::npos);
  CHECK(csv.find(",true\n") != std::string::npos);
  // a directory or file name with a comma or a quote must not break the CSV
  std::string odd = T + "/cpk_odd_src";
  fs::remove_all(odd);
  ensureDirectory(odd);
  CHECK(writeBytes(odd + "/x.bin", std::vector<uint8_t>(300, 7)));
  std::string oddCpk = T + "/test_odd_names.cpk";
  CHECK(writeCpk(oddCpk, {{"dir,with comma/file \"quoted\".bin", odd + "/x.bin"}}, err));
  CpkArchive ar2;
  CHECK(ar2.open(oddCpk, err));
  std::string csv2 = cpkTocToCsv(ar2);
  CHECK(csv2.find("\"dir,with comma\"") != std::string::npos);
  CHECK(csv2.find("\"file \"\"quoted\"\".bin\"") != std::string::npos);
  // an unreadable file is an error with a message, not a crash
  CpkArchive bad;
  CHECK(!bad.open(T + "/nope.cpk", err) && err.find("not found") != std::string::npos);
  writeTextFile(T + "/not_a_cpk.cpk", "this is not a cpk at all");
  CHECK(!bad.open(T + "/not_a_cpk.cpk", err) && !err.empty());
}

// ---------------------------------------------------------------- PES .bin container + database

static uint32_t le32at(const std::vector<uint8_t>& b, size_t o) {
  return static_cast<uint32_t>(b[o]) | (static_cast<uint32_t>(b[o + 1]) << 8) |
         (static_cast<uint32_t>(b[o + 2]) << 16) | (static_cast<uint32_t>(b[o + 3]) << 24);
}
static void put32(std::vector<uint8_t>& b, size_t o, uint32_t v) {
  b[o] = static_cast<uint8_t>(v & 0xFF); b[o + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
  b[o + 2] = static_cast<uint8_t>((v >> 16) & 0xFF); b[o + 3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}
static void putText(std::vector<uint8_t>& b, size_t o, size_t width, const std::string& s) {
  for (size_t i = 0; i < width && i < s.size(); ++i) b[o + i] = static_cast<uint8_t>(s[i]);
}

static void testEsysContainer() {
  using namespace mss::pesbin;
  ensureDirectory(T);
  std::string err;
  std::vector<uint8_t> payload;
  for (int i = 0; i < 5000; ++i) payload.push_back(static_cast<uint8_t>((i * 37) & 0xFF));
  payload[0] = 0x00; payload[1] = 0x10; payload[2] = 0x81; payload[3] = 0x57;  // looks like a magic

  std::vector<uint8_t> file = buildEsys(payload, &err);
  CHECK(!file.empty());
  CHECK(file.size() > 16);
  CHECK(file[0] == 0x00 && file[1] == 0x10 && file[2] == 0x81 && file[3] == 0x57);
  CHECK(file[4] == 'E' && file[5] == 'S' && file[6] == 'Y' && file[7] == 'S');
  CHECK(isEsys(file));
  CHECK(le32at(file, 8) == file.size() - 16);       // 0x08 = stored size
  CHECK(le32at(file, 0x0C) == payload.size());      // 0x0C = uncompressed size
  CHECK(!isEsys(std::vector<uint8_t>(8, 0)));       // shorter than a header
  CHECK(!isEsys(std::vector<uint8_t>(64, 0x41)));   // no magic

  // write -> read: payload comes back byte for byte
  std::string p = T + "/esys_round.bin";
  CHECK(writeBin(p, payload, err));
  BinFile bin;
  CHECK(readBin(p, bin, err));
  CHECK(bin.info.kind == Kind::Esys);
  CHECK(bin.info.inflateOk);
  CHECK(bin.info.fileSize == file.size());
  CHECK(bin.info.storedSize == file.size() - 16);
  CHECK(bin.info.declaredSize == payload.size());
  CHECK(bin.info.payloadSize == payload.size());
  CHECK(bin.payload == payload);
  CHECK(bin.info.problems.empty());
  // a second rebuild of the read-back payload is byte-identical to the first build
  CHECK(buildEsys(bin.payload, &err) == file);

  // an empty payload still builds and reads back
  std::string ep = T + "/esys_empty.bin";
  CHECK(writeBin(ep, {}, err));
  BinFile eb;
  CHECK(readBin(ep, eb, err) && eb.info.kind == Kind::Esys && eb.payload.empty());

  // raw file: no ESYS header, so it must be taken as-is
  CHECK(writeBytes(T + "/esys_raw.bin", std::vector<uint8_t>(64, 0x52)));
  BinFile raw;
  CHECK(readBin(T + "/esys_raw.bin", raw, err));
  CHECK(raw.info.kind == Kind::Raw);
  CHECK(raw.info.payloadSize == 64 && raw.payload.size() == 64);
  CHECK(raw.info.inflateOk && raw.info.problems.empty());

  // raw file that starts with 00 10 81 57 but not "ESYS": still raw
  std::vector<uint8_t> almost(64, 0x00);
  almost[0] = 0x00; almost[1] = 0x10; almost[2] = 0x81; almost[3] = 0x57;
  CHECK(writeBytes(T + "/esys_almost.bin", almost));
  BinFile al;
  CHECK(readBin(T + "/esys_almost.bin", al, err));
  CHECK(al.info.kind == Kind::Raw);

  // a file shorter than the header is raw, not a crash
  CHECK(writeTextFile(T + "/esys_tiny.bin", "abc"));
  BinFile tiny;
  CHECK(readBin(T + "/esys_tiny.bin", tiny, err));
  CHECK(tiny.info.kind == Kind::Raw && tiny.payload.size() == 3);

  // header lies about the stored size: readable, but the lie is reported
  std::vector<uint8_t> badStored = file;
  put32(badStored, 8, static_cast<uint32_t>(badStored.size()));
  CHECK(writeBytes(T + "/esys_badstored.bin", badStored));
  BinFile bs;
  CHECK(readBin(T + "/esys_badstored.bin", bs, err));
  CHECK(bs.info.kind == Kind::Esys);
  CHECK(!bs.info.problems.empty());
  CHECK(bs.payload == payload);                      // the stream itself is still fine

  // header lies about the uncompressed size: inflateOk must be false
  std::vector<uint8_t> badDecl = file;
  put32(badDecl, 0x0C, static_cast<uint32_t>(payload.size() + 12345));
  CHECK(writeBytes(T + "/esys_baddecl.bin", badDecl));
  BinFile bd;
  CHECK(readBin(T + "/esys_baddecl.bin", bd, err));
  CHECK(bd.info.kind == Kind::Esys);
  CHECK(!bd.info.inflateOk);
  CHECK(!bd.info.problems.empty());

  // a truncated stream: readable file, broken stream, reported not thrown
  std::vector<uint8_t> cut(file.begin(), file.begin() + file.size() / 2);
  put32(cut, 8, static_cast<uint32_t>(cut.size() - 16));
  CHECK(writeBytes(T + "/esys_cut.bin", cut));
  BinFile cu;
  CHECK(readBin(T + "/esys_cut.bin", cu, err));
  CHECK(cu.info.kind == Kind::Esys);
  CHECK(!cu.info.inflateOk);
  CHECK(!cu.info.problems.empty());

  // a missing file is an error with a message
  BinFile none;
  CHECK(!readBin(T + "/esys_missing.bin", none, err) && !err.empty());
}

static void testPesDbLayouts() {
  using namespace mss::pesbin;
  ensureDirectory(T);
  std::string err;

  const TableSchema* team = schemaFor("Team.bin");
  CHECK(team != nullptr && team->stride == 1400 && team->table == "Team");
  const TableSchema* team4 = schemaFor("/games/pesdb/Team4.bin");
  CHECK(team4 != nullptr && team4->stride == 1400);      // variant 4 shares the Team layout
  const TableSchema* player = schemaFor("Player4.bin");
  CHECK(player != nullptr && player->stride == 192 && player->table == "Player");
  CHECK(schemaFor("TeamColor.bin") != nullptr && schemaFor("TeamColor.bin")->stride == 16);
  CHECK(schemaFor("data_st_list.bin") != nullptr && schemaFor("data_st_list.bin")->stride == 4);
  CHECK(schemaFor("Tactics.bin") == nullptr);            // not decoded yet: no invented layout
  CHECK(schemaFor("EDIT00000000") == nullptr);

  // one synthetic Team record: the decoder must read the proven offsets and nothing else
  std::vector<uint8_t> rec(1400, 0);
  put32(rec, 8, 5082);
  putText(rec, 0x0EA, 70, "NORTHERN IRELAND");
  putText(rec, 0x28E, 24, "NORTHERN_IRELAND");
  putText(rec, 0x2EC, 10, "NIR");
  putText(rec, 0x4E0, 80, "NOL");
  BinFile b; b.info.kind = Kind::Raw; b.payload = rec; b.info.payloadSize = 1400; b.info.fileSize = 1400;
  Table t;
  CHECK(decodeTable(b, "Team.bin", t, err));
  CHECK(t.recordCount == 1 && t.stride == 1400);
  if (t.recordCount == 1) {
    const auto& row = t.rows[0];
    CHECK(row.size() == t.fields.size());
    CHECK(row[0] == "5082");                 // id
    CHECK(row[1] == "NORTHERN IRELAND");     // displayName
    CHECK(row[2] == "NORTHERN_IRELAND");     // dbKey
    CHECK(row[3] == "NIR");                  // code
    CHECK(row[4] == "NOL");                  // shortCode
  }

  // one synthetic Player record with a UTF-8 name, a quote, and an empty slot
  std::vector<uint8_t> prect(192, 0);
  put32(prect, 8, 450);
  putText(prect, 0x34, 46, "\xe3\x82\xa8\xe3\x83\xa1\xe3\x83\xab\xe3\x82\xbd\xe3\x83\xb3");
  putText(prect, 0x62, 46, "EMERSON");
  putText(prect, 0x90, 46, "O\"BRIEN");
  BinFile pb; pb.info.kind = Kind::Raw; pb.payload = prect; pb.info.payloadSize = 192;
  pb.info.fileSize = 192; pb.info.inflateOk = true;
  Table pt;
  CHECK(decodeTable(pb, "Player.bin", pt, err));
  CHECK(pt.recordCount == 1);
  if (pt.recordCount == 1) {
    CHECK(pt.rows[0][0] == "450");
    CHECK(pt.rows[0][1] == "\xe3\x82\xa8\xe3\x83\xa1\xe3\x83\xab\xe3\x82\xbd\xe3\x83\xb3");
    CHECK(pt.rows[0][2] == "EMERSON");
    CHECK(pt.rows[0][3] == "O\"BRIEN");
  }
  // JSON keeps the UTF-8 bytes and escapes the quote; fields carry offset and width
  std::string json = tableToJson(pt, pb.info);
  CHECK(json.find("\"table\": \"Player\"") != std::string::npos);
  CHECK(json.find("\"stride\": 192") != std::string::npos);
  CHECK(json.find("O\\\"BRIEN") != std::string::npos);
  CHECK(json.find("\xe3\x82\xa8\xe3\x83\xa1") != std::string::npos);
  CHECK(json.find("{\"name\": \"nameJapanese\", \"offset\": 52, \"width\": 46, \"type\": \"text\"}") != std::string::npos);
  CHECK(json.find("\"inflateOk\": true") != std::string::npos);

  // TeamColor: 4 RGB triplets become #RRGGBB
  std::vector<uint8_t> tc(16, 0);
  tc[0] = 101; tc[1] = 0; tc[2] = 4; tc[3] = 0;
  tc[4] = 0xD2; tc[5] = 0x00; tc[6] = 0x03;
  tc[7] = 0xFF; tc[8] = 0xFF; tc[9] = 0xFF;
  tc[10] = 0x01; tc[11] = 0x02; tc[12] = 0x03;
  tc[13] = 0xAA; tc[14] = 0xBB; tc[15] = 0xCC;
  BinFile tcb; tcb.info.kind = Kind::Raw; tcb.payload = tc; tcb.info.payloadSize = 16; tcb.info.fileSize = 16;
  Table tct;
  CHECK(decodeTable(tcb, "TeamColor.bin", tct, err));
  CHECK(tct.recordCount == 1);
  if (tct.recordCount == 1) {
    CHECK(tct.rows[0][0] == "101" && tct.rows[0][1] == "4");
    CHECK(tct.rows[0][2] == "#D20003");
    CHECK(tct.rows[0][3] == "#FFFFFF");
    CHECK(tct.rows[0][4] == "#010203");
    CHECK(tct.rows[0][5] == "#AABBCC");
  }

  // a payload that is not a whole number of records decodes the whole ones and says so
  std::vector<uint8_t> odd = rec;
  odd.push_back(0x7F);
  BinFile ob; ob.info.kind = Kind::Raw; ob.payload = odd; ob.info.payloadSize = odd.size(); ob.info.fileSize = odd.size();
  Table ot;
  CHECK(decodeTable(ob, "Team.bin", ot, err));
  CHECK(ot.recordCount == 1);
  CHECK(!ot.problems.empty());

  // payload smaller than one record, and a file with no proven layout
  BinFile sb; sb.info.kind = Kind::Raw; sb.payload = std::vector<uint8_t>(10, 0);
  Table st;
  CHECK(!decodeTable(sb, "Team.bin", st, err) && !err.empty());
  CHECK(!decodeTable(b, "Tactics.bin", st, err) && err.find("no proven record layout") != std::string::npos);
}

// Runs only when MSS_PES_DB_DIR points at a real common/etc/pesdb folder. Every number checked here
// is the evidence recorded in docs/PES_DB_AR.md.
static void testPesRealFiles() {
  using namespace mss::pesbin;
  const char* envDir = std::getenv("MSS_PES_DB_DIR");
  if (!envDir) {
    std::cout << "  (real PES database checks skipped: set MSS_PES_DB_DIR to .../common/etc/pesdb)\n";
    return;
  }
  const std::string dir = envDir;
  auto load = [&](const std::string& name, BinFile& bin, Table& table) -> bool {
    std::string err;
    if (!readBin(dir + "/" + name, bin, err)) { std::cerr << "  " << err << "\n"; return false; }
    return decodeTable(bin, name, table, err);
  };
  auto col = [](const Table& t, const std::string& field) {
    std::vector<std::string> v;
    size_t idx = t.fields.size();
    for (size_t i = 0; i < t.fields.size(); ++i) if (t.fields[i].name == field) idx = i;
    if (idx == t.fields.size()) return v;
    for (const auto& r : t.rows) v.push_back(r[idx]);
    return v;
  };
  auto allUnique = [](const std::vector<std::string>& v) {
    std::vector<std::string> c = v; std::sort(c.begin(), c.end());
    return std::adjacent_find(c.begin(), c.end()) == c.end();
  };
  auto strictlyIncreasing = [](const std::vector<std::string>& v) {
    for (size_t i = 1; i < v.size(); ++i) if (std::stoull(v[i - 1]) >= std::stoull(v[i])) return false;
    return true;
  };
  auto allNumericInSet = [](const std::vector<std::string>& v, const std::vector<std::string>& set) {
    std::set<std::string> s(set.begin(), set.end());
    for (const auto& x : v) if (!s.count(x)) return false;
    return true;
  };

  // --- container: every real container inflates to exactly the size in its header
  const char* containers[] = {"Team.bin", "Team4.bin", "Player.bin", "Player4.bin", "PlayerAssignment.bin",
                              "Coach.bin", "Country.bin", "Competition.bin", "CompetitionRegulation.bin",
                              "Ball.bin", "Boots.bin", "Glove.bin", "Stadium.bin", "Derby.bin",
                              "Tactics.bin", "TacticsFormation.bin"};
  int containersOk = 0, containersTotal = 0;
  for (const char* name : containers) {
    BinFile bin;
    std::string err;
    if (!readBin(dir + "/" + name, bin, err)) continue;
    ++containersTotal;
    if (bin.info.kind == Kind::Esys && bin.info.inflateOk && bin.info.problems.empty()) ++containersOk;
    // rebuild -> read back: the payload must be identical, byte for byte
    std::vector<uint8_t> rebuilt = buildEsys(bin.payload, &err);
    std::string rp = T + "/rebuilt.bin";
    CHECK(writeBytes(rp, rebuilt));
    BinFile again;
    CHECK(readBin(rp, again, err));
    CHECK(again.payload == bin.payload);
  }
  std::cout << "  container inflate check: " << containersOk << "/" << containersTotal
            << " ESYS files inflated to their declared size\n";
  CHECK(containersTotal >= 16);
  CHECK(containersOk == containersTotal);

  // --- raw files in the same folder must be detected, not assumed
  BinFile color;
  std::string err;
  if (readBin(dir + "/TeamColor.bin", color, err) || readBin(dir + "/../TeamColor.bin", color, err)) {
    CHECK(color.info.kind == Kind::Raw);
    Table tct;
    CHECK(decodeTable(color, "TeamColor.bin", tct, err));
    CHECK(tct.recordCount == 516);
    auto ids = col(tct, "teamId");
    auto counts = col(tct, "colourCount");
    CHECK(ids.size() == 516);
    CHECK(std::set<std::string>(ids.begin(), ids.end()).size() == 514);
    CHECK(std::all_of(counts.begin(), counts.end(), [](const std::string& s) { return s == "4"; }));
  }
  BinFile stl;
  if (readBin(dir + "/data_st_list.bin", stl, err) || readBin(dir + "/../data_st_list.bin", stl, err)) {
    CHECK(stl.info.kind == Kind::Raw && stl.payload.size() == 64);
    Table stt;
    CHECK(decodeTable(stl, "data_st_list.bin", stt, err));
    CHECK(stt.recordCount == 16);
    auto ids = col(stt, "stadiumId");
    CHECK(ids.size() == 16 && ids[0] == "15" && ids[15] == "49");
  }

  // --- Team.bin
  BinFile teamBin; Table team;
  CHECK(load("Team.bin", teamBin, team));
  std::cout << "  Team.bin: stride " << team.stride << ", " << team.recordCount << " records\n";
  CHECK(team.stride == 1400 && team.recordCount == 501);
  auto teamIds = col(team, "id");
  auto teamNames = col(team, "displayName");
  auto teamKeys = col(team, "dbKey");
  CHECK(teamIds.size() == 501 && allUnique(teamIds) && strictlyIncreasing(teamIds));
  CHECK(teamIds.front() == "1" && teamIds.back() == "5082");
  CHECK(std::all_of(teamNames.begin(), teamNames.end(), [](const std::string& s) { return !s.empty(); }));
  size_t keysFilled = 0;
  for (const auto& k : teamKeys) if (!k.empty()) ++keysFilled;
  CHECK(keysFilled == 395);
  CHECK(teamNames[0] == "IRELAND");
  // the country records carry the per-language block, the club records do not
  auto loc = col(team, "localizedName_0x05E");
  size_t locFilled = 0;
  for (const auto& s : loc) if (!s.empty()) ++locFilled;
  CHECK(locFilled == 81);

  // --- Team4.bin shares the Team layout
  BinFile team4Bin; Table team4;
  CHECK(load("Team4.bin", team4Bin, team4));
  CHECK(team4.stride == 1400 && team4.recordCount == 32);
  auto team4Ids = col(team4, "id");
  CHECK(team4Ids.size() == 32 && allUnique(team4Ids) && strictlyIncreasing(team4Ids));
  // same id space as Team.bin (a subset of 1..5082), but a different set of teams
  CHECK(std::all_of(team4Ids.begin(), team4Ids.end(), [](const std::string& s) { return std::stoull(s) <= 5082; }));

  // --- Player.bin
  BinFile playerBin; Table player;
  CHECK(load("Player.bin", playerBin, player));
  std::cout << "  Player.bin: stride " << player.stride << ", " << player.recordCount << " records\n";
  CHECK(player.stride == 192 && player.recordCount == 12333);
  auto playerIds = col(player, "id");
  auto pJp = col(player, "nameJapanese");
  auto pShort = col(player, "nameShort");
  auto pFull = col(player, "nameFull");
  CHECK(playerIds.size() == 12333 && allUnique(playerIds) && strictlyIncreasing(playerIds));
  CHECK(playerIds.front() == "450" && playerIds.back() == "375484");
  CHECK(std::all_of(pJp.begin(), pJp.end(), [](const std::string& s) { return !s.empty(); }));
  CHECK(std::all_of(pShort.begin(), pShort.end(), [](const std::string& s) { return !s.empty(); }));
  CHECK(std::all_of(pFull.begin(), pFull.end(), [](const std::string& s) { return !s.empty(); }));
  size_t shortAscii = 0;
  for (const auto& s : pShort) if (std::all_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; })) ++shortAscii;
  CHECK(shortAscii == 12333);
  size_t jpNonAscii = 0;
  for (const auto& s : pJp) if (std::any_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) >= 0x80; })) ++jpNonAscii;
  CHECK(jpNonAscii == 12315);   // 18 of the 12333 Japanese slots hold an ASCII name
  CHECK(pShort[0] == "EMERSON" && pFull[0] == "EMERSON SHEIK");

  // --- Player4.bin: same 192-byte layout, its own id space
  BinFile player4Bin; Table player4;
  CHECK(load("Player4.bin", player4Bin, player4));
  CHECK(player4.stride == 192 && player4.recordCount == 948);
  auto p4ids = col(player4, "id");
  CHECK(allUnique(p4ids) && strictlyIncreasing(p4ids));

  // --- PlayerAssignment.bin: the cross-file proof that 0x08 is the id other files reference
  BinFile paBin; Table pa;
  CHECK(load("PlayerAssignment.bin", paBin, pa));
  std::cout << "  PlayerAssignment.bin: stride " << pa.stride << ", " << pa.recordCount << " records\n";
  CHECK(pa.stride == 16 && pa.recordCount == 12603);
  auto paRows = col(pa, "rowIndex");
  auto paPlayer = col(pa, "playerId");
  auto paTeam = col(pa, "teamId");
  CHECK(allUnique(paRows));
  CHECK(allNumericInSet(paPlayer, playerIds));   // 12603/12603 player ids exist in Player.bin
  CHECK(allNumericInSet(paTeam, teamIds));       // 12603/12603 team ids exist in Team.bin
  std::set<std::string> uniqPlayers(paPlayer.begin(), paPlayer.end());
  std::cout << "  player ids referenced by PlayerAssignment found in Player.bin: " << uniqPlayers.size()
            << " distinct\n";

  // --- Coach.bin
  BinFile coachBin; Table coach;
  CHECK(load("Coach.bin", coachBin, coach));
  CHECK(coach.stride == 108 && coach.recordCount == 501);
  auto coachIds = col(coach, "id");
  CHECK(coachIds.size() == 501 && allUnique(coachIds));
  auto coachNames = col(coach, "nameLatin");
  CHECK(std::all_of(coachNames.begin(), coachNames.end(), [](const std::string& s) { return !s.empty(); }));

  // --- Country.bin
  BinFile countryBin; Table country;
  CHECK(load("Country.bin", countryBin, country));
  CHECK(country.stride == 1348 && country.recordCount == 220);
  auto cCodes = col(country, "code");
  CHECK(std::all_of(cCodes.begin(), cCodes.end(), [](const std::string& s) { return !s.empty(); }));

  // --- Competition.bin / CompetitionRegulation.bin / Ball.bin
  BinFile compBin; Table comp;
  CHECK(load("Competition.bin", compBin, comp));
  CHECK(comp.stride == 32 && comp.recordCount == 61);
  auto compKeys = col(comp, "key");
  CHECK(allUnique(compKeys) && !compKeys.front().empty());
  BinFile crBin; Table cr;
  CHECK(load("CompetitionRegulation.bin", crBin, cr));
  CHECK(cr.stride == 148 && cr.recordCount == 153);
  auto crIds = col(cr, "id");
  CHECK(allUnique(crIds));
  BinFile ballBin; Table ball;
  CHECK(load("Ball.bin", ballBin, ball));
  CHECK(ball.stride == 140 && ball.recordCount == 38);
  auto ballNames = col(ball, "name");
  CHECK(ballNames.front() == "Classic");

  // --- db-dump writes a JSON file for a real table
  std::string dump = T + "/team_dump.json";
  CHECK(writeTextFile(dump, tableToJson(team, teamBin.info)));
  std::string json = readTextFile(dump);
  CHECK(json.rfind("{\n", 0) == 0);
  CHECK(json.find("\"recordCount\": 501") != std::string::npos);
  CHECK(json.find("\"REAL_MADRID\"") != std::string::npos);
  CHECK(json.find("\"kind\": \"ESYS\"") != std::string::npos);
}

static void testEsysWriterAcceptance() {
  using namespace mss::pesbin;
  ensureDirectory(T);
  std::string err;

  // The acceptance test for a rebuilt container is not byte identity with the game's file. It is:
  // the stream inflates to exactly the payload, both size fields are right, and a strict inflater
  // consumes the stream to its last byte with nothing left over.
  auto accept = [&](const std::vector<uint8_t>& payload, const char* label) {
    std::vector<uint8_t> file = buildEsys(payload, &err);
    CHECK(!file.empty() || payload.empty());
    if (file.size() < 16) return;
    CHECK(file[0] == 0x00 && file[1] == 0x10 && file[2] == 0x81 && file[3] == 0x57);
    CHECK(file[4] == 'E' && file[5] == 'S' && file[6] == 'Y' && file[7] == 'S');
    CHECK(le32at(file, 8) == file.size() - 16);
    CHECK(le32at(file, 0x0C) == payload.size());
    std::vector<uint8_t> stream(file.begin() + 16, file.end());
    std::vector<uint8_t> got;
    size_t trailing = 12345;
    std::string zerr;
    CHECK(zlibInflateStrict(stream, got, trailing, zerr));
    CHECK(got == payload);
    CHECK(trailing == 0);
    std::cout << "  " << label << ": payload " << payload.size() << " -> stream " << stream.size()
              << " bytes, strict inflate OK, 0 trailing\n";
  };
  accept({}, "empty");
  accept({0x42}, "1 byte");
  accept(std::vector<uint8_t>(1 << 20, 0xAA), "1 MiB of one value");
  std::vector<uint8_t> mixed(200000);
  uint32_t x = 12345;
  for (size_t i = 0; i < mixed.size(); ++i) {
    x = x * 1664525u + 1013904223u;
    mixed[i] = static_cast<uint8_t>((i % 97 == 0) ? 0 : (x >> 24));
  }
  accept(mixed, "200 KB mixed");

  // the strict check has teeth: one extra byte after the stream must be reported
  std::vector<uint8_t> file = buildEsys(mixed, &err);
  std::vector<uint8_t> stream(file.begin() + 16, file.end());
  std::vector<uint8_t> got;
  size_t trailing = 0;
  std::vector<uint8_t> padded = stream;
  padded.push_back(0x00);
  CHECK(zlibInflateStrict(padded, got, trailing, err));
  CHECK(trailing == 1);
  CHECK(got == mixed);
  // a truncated stream must fail
  std::vector<uint8_t> cut(stream.begin(), stream.begin() + stream.size() / 2);
  CHECK(!zlibInflateStrict(cut, got, trailing, err));

  // a rebuilt file on disk: reads back with the payload intact and no leftover bytes
  std::string p = T + "/accept.bin";
  CHECK(writeBin(p, mixed, err));
  BinFile bin;
  CHECK(readBin(p, bin, err));
  CHECK(bin.payload == mixed);
  CHECK(bin.info.trailingBytes == 0);
  CHECK(bin.info.inflateOk);
  CHECK(bin.info.problems.empty());

  // a container with junk after the stream is readable but reported, not silently accepted
  std::vector<uint8_t> junk = file;
  junk.push_back(0x7F);
  junk.push_back(0x7F);
  put32(junk, 8, static_cast<uint32_t>(junk.size() - 16));
  CHECK(writeBytes(T + "/accept_junk.bin", junk));
  BinFile jb;
  CHECK(readBin(T + "/accept_junk.bin", jb, err));
  CHECK(jb.info.trailingBytes == 2);
  CHECK(!jb.info.problems.empty());
  CHECK(jb.payload == mixed);
}

static bool rowsEqual(const mss::pesbin::Table& a, const mss::pesbin::Table& b, size_t skipRow,
                      size_t skipCol, std::string& why) {
  if (a.rows.size() != b.rows.size()) { why = "record count changed"; return false; }
  for (size_t r = 0; r < a.rows.size(); ++r)
    for (size_t c = 0; c < a.rows[r].size(); ++c) {
      if (r == skipRow && c == skipCol) continue;
      if (a.rows[r][c] != b.rows[r][c]) {
        why = "record " + std::to_string(r) + " field " + a.fields[c].name + " changed";
        return false;
      }
    }
  return true;
}

static void testPesEditRoundTrip() {
  using namespace mss::pesbin;
  ensureDirectory(T);
  std::string err;

  // --- synthetic: three Team records, edit the middle one, every other byte must survive
  std::vector<uint8_t> payload(1400 * 3, 0);
  for (size_t i = 0; i < payload.size(); ++i) payload[i] = static_cast<uint8_t>(i & 0xFF);
  for (int r = 0; r < 3; ++r) {
    put32(payload, r * 1400 + 8, static_cast<uint32_t>(r + 1));
    for (size_t i = 0; i < 70; ++i) payload[r * 1400 + 0xEA + i] = 0;  // clear the name slot
    putText(payload, r * 1400 + 0xEA, 70, "NAME" + std::to_string(r));
  }
  std::vector<uint8_t> original = payload;
  uint32_t changed = 0;
  CHECK(editField(payload, "Team.bin", 1, "displayName", "MSS MARKER", changed, err));
  CHECK(changed > 0);
  CHECK(payload.size() == original.size());
  bool outside = true;
  size_t changedBytes = 0;
  for (size_t i = 0; i < payload.size(); ++i) {
    if (payload[i] == original[i]) continue;
    ++changedBytes;
    const size_t start = 1400 + 0xEA, end = start + 70;
    if (i < start || i >= end) outside = false;
  }
  CHECK(outside);                      // no byte outside the edited field moved
  CHECK(changedBytes == changed);
  BinFile sb; sb.info.kind = Kind::Raw; sb.payload = payload; sb.info.payloadSize = payload.size();
  Table st;
  CHECK(decodeTable(sb, "Team.bin", st, err));
  CHECK(st.recordCount == 3);
  CHECK(st.rows[1][1] == "MSS MARKER");
  CHECK(st.rows[0][1] == "NAME0" && st.rows[2][1] == "NAME2");
  CHECK(st.rows[0][0] == "1" && st.rows[1][0] == "2" && st.rows[2][0] == "3");

  // refusals leave the payload untouched
  std::vector<uint8_t> snapshot = payload;
  CHECK(!editField(payload, "Team.bin", 1, "displayName", std::string(71, 'X'), changed, err));
  CHECK(!err.empty());
  CHECK(!editField(payload, "Team.bin", 9, "displayName", "X", changed, err));
  CHECK(!editField(payload, "Team.bin", 0, "noSuchField", "X", changed, err));
  CHECK(!editField(payload, "Tactics.bin", 0, "displayName", "X", changed, err));
  CHECK(payload == snapshot);
  // numeric and colour edits
  CHECK(editField(payload, "Team.bin", 2, "id", "77", changed, err));
  CHECK(changed == 1);
  CHECK(!editField(payload, "Team.bin", 2, "id", "abc", changed, err));
  CHECK(!editField(payload, "Team.bin", 2, "id", "4294967296", changed, err));
  std::vector<uint8_t> colour(16, 0);
  CHECK(editField(colour, "TeamColor.bin", 0, "colour1", "#112233", changed, err));
  CHECK(colour[7] == 0x11 && colour[8] == 0x22 && colour[9] == 0x33);
  CHECK(!editField(colour, "TeamColor.bin", 0, "colour1", "112233", changed, err));
  // findRecord
  CHECK(findRecord(st, "id", "3") == 2);
  CHECK(findRecord(st, "id", "999") == -1);
  CHECK(findRecord(st, "nope", "3") == -1);

  // --- real files: edit one field, write the container back, read it again
  const char* envDir = std::getenv("MSS_PES_DB_DIR");
  if (!envDir) {
    std::cout << "  (real-file edit checks skipped: set MSS_PES_DB_DIR)\n";
    return;
  }
  const std::string dir = envDir;
  struct Case { const char* file; const char* matchField; const char* matchValue; const char* field; const char* value; };
  const Case cases[] = {
    {"Team.bin", "id", "109", "displayName", "MSS MARKER"},
    {"Player.bin", "id", "450", "nameShort", "MARKER"},
  };
  for (const Case& c : cases) {
    const std::string path = dir + "/" + c.file;
    BinFile bin;
    if (!readBin(path, bin, err)) { CHECK(false); continue; }
    Table before;
    if (!decodeTable(bin, c.file, before, err)) { CHECK(false); continue; }
    const long r = findRecord(before, c.matchField, c.matchValue);
    CHECK(r >= 0);
    if (r < 0) continue;
    size_t fidx = before.fields.size();
    for (size_t i = 0; i < before.fields.size(); ++i) if (before.fields[i].name == c.field) fidx = i;
    CHECK(fidx < before.fields.size());
    if (fidx == before.fields.size()) continue;

    std::vector<uint8_t> originalPayload = bin.payload;
    uint32_t changedBytes = 0;
    CHECK(editField(bin.payload, c.file, static_cast<uint32_t>(r), c.field, c.value, changedBytes, err));
    CHECK(changedBytes > 0);
    CHECK(bin.payload.size() == originalPayload.size());

    // every byte that moved is inside the edited field of the edited record
    const size_t start = static_cast<size_t>(r) * before.stride + before.fields[fidx].offset;
    const size_t end = start + before.fields[fidx].width;
    size_t movedOutside = 0, movedInside = 0;
    for (size_t i = 0; i < bin.payload.size(); ++i) {
      if (bin.payload[i] == originalPayload[i]) continue;
      if (i >= start && i < end) ++movedInside; else ++movedOutside;
    }
    CHECK(movedOutside == 0);
    CHECK(movedInside == changedBytes);
    std::cout << "  " << c.file << ": edited record " << r << " field " << c.field
              << ", " << movedInside << " bytes moved, 0 outside the field\n";

    // write the container back and read it with the same reader
    const std::string out = T + std::string("/edited_") + c.file;
    CHECK(writeBinFile(out, bin, err));
    BinFile again;
    CHECK(readBin(out, again, err));
    CHECK(again.info.kind == Kind::Esys);
    CHECK(again.info.inflateOk);
    CHECK(again.info.trailingBytes == 0);
    CHECK(again.info.problems.empty());
    CHECK(again.payload == bin.payload);
    Table after;
    CHECK(decodeTable(again, c.file, after, err));
    CHECK(after.recordCount == before.recordCount);
    CHECK(after.stride == before.stride);
    CHECK(after.rows[static_cast<size_t>(r)][fidx] == c.value);
    std::string why;
    CHECK(rowsEqual(before, after, static_cast<size_t>(r), fidx, why));
    if (!why.empty()) std::cerr << "    " << why << "\n";
    // and the file size on disk is the container's own business, not the game's
    std::cout << "    wrote " << again.info.fileSize << " bytes (game file was " << bin.info.fileSize
              << "), payload still " << again.payload.size() << "\n";
  }
}

int main() {
  Logger::setMinLevel(Logger::Level::Warn);
  ensureDirectory(T);
  struct { const char* name; void (*fn)(); } tests[] = {
    {"sha256", testSha256}, {"csv+validation", testCsvAndValidation}, {"json import", testJsonImport},
    {"project crud", testProjectCrud}, {"team builder", testTeamBuilder}, {"team add/replace modes", testTeamBuilderModes},
    {"task queue pause/resume", testTaskQueuePauseResume}, {"scanner+inspect", testScannerAndInspect},
    {"patch install/restore", testPatchInstallRestore}, {"settings+i18n", testSettingsAndI18n},
    {"asset library", testAssetLibrary},
    {"utf table", testUtfRoundTrip}, {"patch registry", testPatchRegistry}, {"asset search safety", testAssetSearchInjection}, {"face match", testFaceMatch}, {"head model", testHeadModel}, {"face estimate", testFaceEstimate}, {"kit texture+png", testKitTexture}, {"cpk round trip", testCpkRoundTrip}, {"zlib", testZlib},
    {"crilayla fixture (byte exact)", testCrilaylaFixture}, {"crilayla round trip", testCrilaylaRoundTrip},
    {"crilayla rejects bad input", testCrilaylaRejectsBadInput},
    {"cpk compressed entries", testCpkCompressedEntries}, {"cpk relative offsets", testCpkRelativeOffsets},
    {"cpk toc export", testCpkTocExport},
    {"esys container read/write", testEsysContainer}, {"pes db layouts", testPesDbLayouts},
    {"pes real database files", testPesRealFiles},
    {"esys writer acceptance", testEsysWriterAcceptance}, {"pes field edit round trip", testPesEditRoundTrip},
  };
  for (auto& t : tests) {
    int before = failures;
    t.fn();
    std::cout << (failures == before ? "[PASS] " : "[FAIL] ") << t.name << "\n";
  }
  std::cout << passes << " checks passed, " << failures << " failed\n";
  return failures == 0 ? 0 : 1;
}
