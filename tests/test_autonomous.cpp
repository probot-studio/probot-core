#include "test_harness.hpp"

#include <probot/core/lifecycle.hpp>
#include <probot/robot/autonomous.hpp>

#include <cstdio>
#include <cstring>
#include <string>

namespace {
  namespace pa = probot::autonomous;
  using probot::robot::Phase;
  using probot::robot::Status;

  int left_start = 0;
  int left_loop = 0;
  int right_start = 0;
  int right_loop = 0;
  int legacy_start = 0;
  int legacy_loop = 0;

  void leftStart() { ++left_start; }
  void leftLoop() { ++left_loop; }
  void rightStart() { ++right_start; }
  void rightLoop() { ++right_loop; }
  void legacyStart() { ++legacy_start; }
  void legacyLoop() { ++legacy_loop; }

  void resetCounters() {
    left_start = left_loop = right_start = right_loop = legacy_start = legacy_loop = 0;
  }

  // Two-routine catalog, "left" is the default.
  pa::Registry& leftRightCatalog() {
    auto& registry = pa::registry();
    registry.beginRegistration();
    EXPECT_TRUE(registry.addRoutine("left", "Soldan başla", leftStart, leftLoop, true));
    EXPECT_TRUE(registry.addRoutine("right", "Sağdan başla", rightStart, rightLoop));
    registry.finishRegistration();
    return registry;
  }

  std::string modesJson() {
    char json[pa::MODES_JSON_CAPACITY];
    EXPECT_TRUE(pa::buildModesJson(pa::snapshot(), json, sizeof(json)));
    return json;
  }

  bool contains(const std::string& haystack, const char* needle) {
    return haystack.find(needle) != std::string::npos;
  }
}

TEST_CASE(autonomous_save_failure_retry_and_reset_are_visible_to_clients){
  auto& r = leftRightCatalog();
  EXPECT_TRUE(r.select("right"));
  const auto failed = r.recordSave(false);
  EXPECT_TRUE(r.selectionState().unsaved && r.selectionState().revision == failed);
  EXPECT_TRUE(contains(modesJson(), "\"autoUnsaved\":true"));
  EXPECT_TRUE(r.select("right"));
  EXPECT_TRUE(r.recordSave(true) > failed);
  EXPECT_TRUE(!r.snapshot().unsaved);
  EXPECT_TRUE(contains(modesJson(), "\"autoUnsaved\":false"));
  r.recordSave(false);
  leftRightCatalog();
  EXPECT_TRUE(!r.selectionState().unsaved && r.snapshot().revision == 0);
}

TEST_CASE(autonomous_registry_register_select_and_dispatch){
  auto& registry = leftRightCatalog();
  auto snap = registry.snapshot();
  EXPECT_TRUE(snap.count == 2);
  EXPECT_TRUE(strcmp(snap.selectedId(), "left") == 0);
  EXPECT_TRUE(snap.activeId() == nullptr);
  EXPECT_TRUE(!registry.select("missing"));
  EXPECT_TRUE(registry.select("right"));
  EXPECT_TRUE(registry.beginRun("right") == pa::RunCheck::OK);
  EXPECT_TRUE(strcmp(registry.snapshot().activeId(), "right") == 0);

  resetCounters();
  registry.dispatchStart(legacyStart);
  registry.dispatchLoop(legacyLoop);
  registry.dispatchLoop(legacyLoop);
  EXPECT_TRUE(left_start == 0 && left_loop == 0);
  EXPECT_TRUE(right_start == 1 && right_loop == 2);
  EXPECT_TRUE(legacy_start == 0 && legacy_loop == 0);
}

TEST_CASE(autonomous_selection_after_start_does_not_swap_the_running_routine){
  auto& registry = leftRightCatalog();
  EXPECT_TRUE(registry.beginRun("left") == pa::RunCheck::OK);
  EXPECT_TRUE(registry.select("right"));
  resetCounters();
  registry.dispatchLoop(legacyLoop);
  EXPECT_TRUE(left_loop == 1 && right_loop == 0);
}

TEST_CASE(autonomous_start_gate_reports_why_it_refused){
  auto& registry = leftRightCatalog();
  // The page must send the id it shows; a missing or stale one is refused.
  EXPECT_TRUE(registry.beginRun(nullptr) == pa::RunCheck::MISMATCH);
  EXPECT_TRUE(registry.beginRun("") == pa::RunCheck::MISMATCH);
  EXPECT_TRUE(registry.beginRun("right") == pa::RunCheck::MISMATCH);
  EXPECT_TRUE(registry.snapshot().activeId() == nullptr);

  // No default and nothing selected yet.
  registry.beginRegistration();
  EXPECT_TRUE(registry.addRoutine("left", "Left", leftStart, leftLoop));
  EXPECT_TRUE(registry.addRoutine("right", "Right", rightStart, rightLoop));
  registry.finishRegistration();
  EXPECT_TRUE(registry.snapshot().selected == -1);
  EXPECT_TRUE(registry.beginRun("left") == pa::RunCheck::NO_SELECTION);
  EXPECT_TRUE(registry.select("left"));
  EXPECT_TRUE(registry.beginRun("left") == pa::RunCheck::OK);
}

TEST_CASE(autonomous_end_run_clears_the_active_routine){
  auto& registry = leftRightCatalog();
  EXPECT_TRUE(registry.beginRun("left") == pa::RunCheck::OK);
  registry.endRun();
  EXPECT_TRUE(registry.snapshot().activeId() == nullptr);
  resetCounters();
  // With a catalog in use nothing runs without a latched routine: neither a
  // stale routine nor the sketch's own autonomous hooks.
  registry.dispatchStart(legacyStart);
  registry.dispatchLoop(legacyLoop);
  EXPECT_TRUE(left_start == 0 && left_loop == 0 && right_start == 0 && right_loop == 0);
  EXPECT_TRUE(legacy_start == 0 && legacy_loop == 0);
  EXPECT_TRUE(contains(modesJson(), "\"active\":null"));
}

TEST_CASE(autonomous_refused_start_clears_a_previous_latch){
  auto& registry = leftRightCatalog();
  EXPECT_TRUE(registry.beginRun("left") == pa::RunCheck::OK);
  EXPECT_TRUE(registry.beginRun("right") == pa::RunCheck::MISMATCH);
  EXPECT_TRUE(registry.snapshot().activeId() == nullptr);
}

TEST_CASE(autonomous_restore_selection_keeps_default_for_unknown_ids){
  auto& registry = leftRightCatalog();
  EXPECT_TRUE(registry.restoreSelection("right"));
  EXPECT_TRUE(strcmp(registry.snapshot().selectedId(), "right") == 0);

  // A stored id from a different sketch, or a corrupt value, keeps the default.
  leftRightCatalog();
  EXPECT_TRUE(!registry.restoreSelection("gone"));
  EXPECT_TRUE(!registry.restoreSelection("bad id"));
  EXPECT_TRUE(!registry.restoreSelection(nullptr));
  EXPECT_TRUE(strcmp(registry.snapshot().selectedId(), "left") == 0);
}

TEST_CASE(autonomous_registration_error_blocks_selection_restore_and_start){
  auto& registry = pa::registry();
  registry.beginRegistration();
  EXPECT_TRUE(registry.addRoutine("left", "Left", leftStart, leftLoop, true));
  EXPECT_TRUE(!registry.addRoutine("left", "Again", rightStart, rightLoop));
  EXPECT_TRUE(registry.addRoutine("right", "Right", rightStart, rightLoop));
  registry.finishRegistration();

  EXPECT_TRUE(registry.inUse());
  EXPECT_TRUE(registry.registrationError());
  EXPECT_TRUE(!registry.select("right"));
  EXPECT_TRUE(!registry.restoreSelection("right"));
  EXPECT_TRUE(registry.beginRun("left") == pa::RunCheck::CATALOG_ERROR);
  resetCounters();
  registry.dispatchStart(legacyStart);
  registry.dispatchLoop(legacyLoop);
  EXPECT_TRUE(left_start == 0 && left_loop == 0 && legacy_start == 0 && legacy_loop == 0);
}

TEST_CASE(autonomous_registry_records_the_first_error_and_its_id){
  struct Case { const char* id; const char* label; bool hooks; bool isDefault; const char* code; };
  const Case cases[] = {
    {"Bad ID", "Label", true, false, "invalid_id"},
    {"ThisIdIsTooLong1", "Label", true, false, "invalid_id"},
    {"Kırmızı", "Label", true, false, "invalid_id"},
    {"ok", "", true, false, "invalid_label"},
    {"ok", "Two\nlines", true, false, "invalid_label"},
    {"ok", "Label", false, false, "missing_callback"},
    {"left", "Duplicate", true, false, "duplicate_id"},
    {"other", "Second default", true, true, "multiple_defaults"},
  };
  for (const Case& c : cases) {
    auto& registry = pa::registry();
    registry.beginRegistration();
    EXPECT_TRUE(registry.addRoutine("left", "Left", leftStart, leftLoop, true));
    EXPECT_TRUE(!registry.addRoutine(c.id, c.label, c.hooks ? rightStart : nullptr, rightLoop, c.isDefault));
    // A later, different mistake does not overwrite the first one.
    EXPECT_TRUE(!registry.addRoutine("x y", "Label", rightStart, rightLoop));
    registry.finishRegistration();

    const std::string json = modesJson();
    const std::string expected = std::string("\"error\":{\"code\":\"") + c.code + "\",\"id\":\"" + c.id + "\"}";
    EXPECT_TRUE(contains(json, "\"registrationError\":true"));
    EXPECT_TRUE(contains(json, expected.c_str()));
  }
}

TEST_CASE(autonomous_registry_rejects_the_ninth_routine){
  auto& registry = pa::registry();
  registry.beginRegistration();
  char id[pa::MAX_ID_LENGTH + 1];
  for (size_t i = 0; i < pa::MAX_ROUTINES; ++i) {
    snprintf(id, sizeof(id), "mode-%u", static_cast<unsigned>(i));
    EXPECT_TRUE(registry.addRoutine(id, "Routine", leftStart, leftLoop, i == 0));
  }
  EXPECT_TRUE(!registry.addRoutine("overflow", "Overflow", leftStart, leftLoop));
  registry.finishRegistration();
  EXPECT_TRUE(registry.snapshot().count == pa::MAX_ROUTINES);
  EXPECT_TRUE(contains(modesJson(), "{\"code\":\"too_many_routines\",\"id\":\"overflow\"}"));
}

TEST_CASE(autonomous_error_id_is_sanitized_and_cut_on_a_utf8_boundary){
  auto& registry = pa::registry();
  // 30 ASCII bytes, then a two-byte 'ş' that would straddle the 31-byte limit.
  std::string longId(30, 'a');
  longId += "\xC5\x9F" "tail";
  registry.beginRegistration();
  EXPECT_TRUE(!registry.addRoutine(longId.c_str(), "Label", leftStart, leftLoop));
  registry.finishRegistration();
  EXPECT_TRUE(strcmp(registry.snapshot().errorId, std::string(30, 'a').c_str()) == 0);

  registry.beginRegistration();
  EXPECT_TRUE(!registry.addRoutine("a\tb\"c", "Label", leftStart, leftLoop));
  registry.finishRegistration();
  EXPECT_TRUE(strcmp(registry.snapshot().errorId, "a?b\"c") == 0);
  EXPECT_TRUE(contains(modesJson(), "\"id\":\"a?b\\\"c\""));

  registry.beginRegistration();
  EXPECT_TRUE(!registry.addRoutine(nullptr, "Label", leftStart, leftLoop));
  registry.finishRegistration();
  EXPECT_TRUE(contains(modesJson(), "{\"code\":\"invalid_id\",\"id\":\"\"}"));
}

TEST_CASE(autonomous_registry_name_overload_uses_the_id_as_label){
  auto& registry = pa::registry();
  registry.beginRegistration();
  EXPECT_TRUE(registry.addRoutine("LeftAuto", leftStart, leftLoop, true));
  EXPECT_TRUE(!registry.addRoutine("Sol Otonom", rightStart, rightLoop));
  registry.finishRegistration();
  const auto snap = registry.snapshot();
  EXPECT_TRUE(strcmp(snap.routines[0].id, "LeftAuto") == 0);
  EXPECT_TRUE(strcmp(snap.routines[0].label, "LeftAuto") == 0);
  EXPECT_TRUE(contains(modesJson(), "{\"code\":\"invalid_id\",\"id\":\"Sol Otonom\"}"));
}

TEST_CASE(autonomous_registry_uses_legacy_hooks_without_catalog){
  auto& registry = pa::registry();
  registry.beginRegistration();
  registry.finishRegistration();
  EXPECT_TRUE(!registry.inUse());
  EXPECT_TRUE(registry.beginRun(nullptr) == pa::RunCheck::NO_SELECTION);
  resetCounters();
  registry.dispatchStart(legacyStart);
  registry.dispatchLoop(legacyLoop);
  EXPECT_TRUE(legacy_start == 1 && legacy_loop == 1);
  EXPECT_TRUE(contains(modesJson(), "\"supported\":false"));
}

TEST_CASE(autonomous_failed_catalog_without_routines_does_not_fall_back_to_legacy_hooks){
  auto& registry = pa::registry();
  registry.beginRegistration();
  EXPECT_TRUE(!registry.addRoutine("bad id", "Label", leftStart, leftLoop));
  registry.finishRegistration();
  EXPECT_TRUE(registry.inUse());
  resetCounters();
  registry.dispatchStart(legacyStart);
  registry.dispatchLoop(legacyLoop);
  EXPECT_TRUE(legacy_start == 0 && legacy_loop == 0);
  EXPECT_TRUE(contains(modesJson(), "\"supported\":true"));
}

TEST_CASE(autonomous_modes_json_escapes_labels_and_reports_selection){
  auto& registry = pa::registry();
  registry.beginRegistration();
  EXPECT_TRUE(registry.addRoutine("left", "Sol \"A\"\\test başlangıç", leftStart, leftLoop, true));
  registry.finishRegistration();
  const std::string json = modesJson();
  EXPECT_TRUE(contains(json, "\"selected\":\"left\""));
  EXPECT_TRUE(contains(json, "\"active\":null"));
  EXPECT_TRUE(contains(json, "\"error\":null"));
  EXPECT_TRUE(contains(json, "Sol \\\"A\\\"\\\\test başlangıç"));
  EXPECT_TRUE(contains(json, "\"default\":true"));

  char tooSmall[8];
  EXPECT_TRUE(!pa::buildModesJson(pa::snapshot(), tooSmall, sizeof(tooSmall)));
}

TEST_CASE(autonomous_json_escape_handles_control_characters){
  char out[32];
  size_t used = 0;
  EXPECT_TRUE(pa::appendJsonString(out, sizeof(out), used, "a\nb\x01"));
  out[used] = '\0';
  EXPECT_TRUE(strcmp(out, "\"a\\u000ab\\u0001\"") == 0);
}

TEST_CASE(autonomous_worst_case_catalog_fits_the_modes_json_capacity){
  // Every label and the error id made of characters that need escaping.
  const std::string label(pa::MAX_LABEL_LENGTH, '"');
  auto& registry = pa::registry();
  registry.beginRegistration();
  char id[pa::MAX_ID_LENGTH + 1];
  for (size_t i = 0; i < pa::MAX_ROUTINES; ++i) {
    snprintf(id, sizeof(id), "%0*u", static_cast<int>(pa::MAX_ID_LENGTH), static_cast<unsigned>(i));
    EXPECT_TRUE(registry.addRoutine(id, label.c_str(), leftStart, leftLoop, i == 0));
  }
  const std::string badId(pa::MAX_LABEL_LENGTH, '\\');
  EXPECT_TRUE(!registry.addRoutine(badId.c_str(), "x", leftStart, leftLoop));
  registry.finishRegistration();
  EXPECT_TRUE(registry.beginRun(nullptr) == pa::RunCheck::CATALOG_ERROR);
  char json[pa::MODES_JSON_CAPACITY];
  EXPECT_TRUE(pa::buildModesJson(pa::snapshot(), json, sizeof(json)));
}

TEST_CASE(autonomous_selection_is_accepted_only_outside_a_run){
  using probot::core::canAcceptAutoSelect;
  EXPECT_TRUE(canAcceptAutoSelect(Phase::STOPPED, Status::STOP));
  EXPECT_TRUE(canAcceptAutoSelect(Phase::TRANSITION, Status::STOP));
  EXPECT_TRUE(canAcceptAutoSelect(Phase::AUTO_INIT, Status::INIT));
  EXPECT_TRUE(canAcceptAutoSelect(Phase::TELEOP_INIT, Status::INIT));
  // START accepted but not yet observed by the user task: the run is committed.
  EXPECT_TRUE(!canAcceptAutoSelect(Phase::AUTO_INIT, Status::START));
  EXPECT_TRUE(!canAcceptAutoSelect(Phase::AUTO_RUN, Status::START));
  EXPECT_TRUE(!canAcceptAutoSelect(Phase::TELEOP_RUN, Status::START));
  // A STOP request still pending while the run phase is visible.
  EXPECT_TRUE(!canAcceptAutoSelect(Phase::AUTO_RUN, Status::STOP));
}

TEST_CASE(autonomous_registration_outside_configure_is_refused_without_side_effects){
  auto& registry = leftRightCatalog();
  EXPECT_TRUE(registry.select("right"));
  EXPECT_TRUE(!registry.registrationOpen());
  // e.g. a sketch that registers in autonomousInit(): refused, catalog intact
  EXPECT_TRUE(!registry.addRoutine("late", "Geç kayıt", leftStart, leftLoop));
  EXPECT_TRUE(!registry.addRoutine("right", "Aynı id", leftStart, leftLoop));
  auto snap = registry.snapshot();
  EXPECT_TRUE(snap.count == 2);
  EXPECT_TRUE(snap.error == pa::RegistrationError::NONE);
  EXPECT_TRUE(strcmp(snap.selectedId(), "right") == 0);
  EXPECT_TRUE(registry.beginRun("right") == pa::RunCheck::OK);
  registry.endRun();
}

namespace {
  int sketch_auto_stop = 0;
  void noHook() {}
  void sketchAutoStop() { ++sketch_auto_stop; }
  // The same glue runtime.hpp installs as the autonomous start/loop/stop hooks.
  void glueStart() { pa::runStartHook(legacyStart); }
  void glueLoop() { pa::runLoopHook(legacyLoop); }
  void glueStop() { pa::runStopHook(sketchAutoStop); }

  probot::core::Hooks glueHooks() {
    return probot::core::Hooks{ noHook, noHook, glueStart, glueLoop, glueStop,
                                noHook, noHook, noHook, noHook, noHook };
  }
}

TEST_CASE(autonomous_routine_runs_and_is_released_when_the_auto_period_expires){
  using probot::core::OpMode;
  using probot::core::Stage;
  resetCounters(); sketch_auto_stop = 0;
  auto& registry = leftRightCatalog();
  EXPECT_TRUE(registry.select("right"));
  probot::robot::StateService rs;
  probot::core::PhaseMachine m;
  probot::core::Supervisor sup;
  const auto h = glueHooks();

  rs.setControl(10, Status::STOP, OpMode::AUTO);
  m.step(h, sup.update(rs, 10, false), rs, 10);
  rs.setStatus(20, Status::INIT);
  m.step(h, sup.update(rs, 20, false), rs, 20);
  EXPECT_TRUE(registry.beginRun("right") == pa::RunCheck::OK); // DS START gate
  rs.setStatus(30, Status::START);
  m.step(h, sup.update(rs, 30, false), rs, 1000);
  m.step(h, sup.update(rs, 1020, false), rs, 1020);
  EXPECT_TRUE(rs.read().phase == Phase::AUTO_RUN);
  EXPECT_TRUE(right_start == 1 && right_loop >= 1);
  EXPECT_TRUE(left_start == 0 && legacy_start == 0 && legacy_loop == 0);
  EXPECT_TRUE(strcmp(registry.snapshot().activeId(), "right") == 0);

  rs.setAutoPeriodSeconds(40, 5);
  m.step(h, sup.update(rs, 7000, false), rs, 7000);
  EXPECT_TRUE(rs.read().phase == Phase::TRANSITION);
  EXPECT_TRUE(sketch_auto_stop == 1);
  EXPECT_TRUE(registry.snapshot().activeId() == nullptr);
}

TEST_CASE(autonomous_stop_during_init_releases_a_latched_routine){
  using probot::core::OpMode;
  using probot::core::Stage;
  resetCounters(); sketch_auto_stop = 0;
  auto& registry = leftRightCatalog();
  probot::robot::StateService rs;
  probot::core::PhaseMachine m;
  const auto h = glueHooks();

  m.step(h, {OpMode::AUTO, Stage::INIT}, rs, 10);
  EXPECT_TRUE(rs.read().phase == Phase::AUTO_INIT);
  // START accepted (routine latched), STOP arrives before the task enters RUN
  EXPECT_TRUE(registry.beginRun("left") == pa::RunCheck::OK);
  m.step(h, {OpMode::AUTO, Stage::STOPPED}, rs, 20);
  EXPECT_TRUE(rs.read().phase == Phase::STOPPED);
  EXPECT_TRUE(sketch_auto_stop == 1);
  EXPECT_TRUE(left_start == 0 && left_loop == 0);
  EXPECT_TRUE(registry.snapshot().activeId() == nullptr);
}

TEST_CASE(autonomous_selection_state_matches_the_snapshot){
  auto& registry = leftRightCatalog();
  EXPECT_TRUE(registry.select("right"));
  auto st = registry.selectionState();
  EXPECT_TRUE(st.inUse && !st.error);
  EXPECT_TRUE(strcmp(st.selectedId, "right") == 0);

  registry.beginRegistration();
  registry.finishRegistration();
  st = registry.selectionState();
  EXPECT_TRUE(!st.inUse && !st.error && st.selectedId[0] == '\0');

  registry.beginRegistration();
  EXPECT_TRUE(!registry.addRoutine("bad id", "x", leftStart, leftLoop));
  registry.finishRegistration();
  st = registry.selectionState();
  EXPECT_TRUE(st.inUse && st.error && st.selectedId[0] == '\0');
}

namespace {
  uint32_t contextNow;
  uint32_t contextElapsed;
  int contextCalls;
  bool contextFirst;
  probot::robot::StateService* contextState;
  void scoreRoutine(probot::AutoContext& run) {
    ++contextCalls;
    contextFirst = run.firstLoop();
    contextElapsed = run.elapsedMs();
    if (run.elapsedMs() >= 20) {
      run.finish();
      run.finish();  // Repeated completion is idempotent.
    }
  }
  void contextLoop() { pa::runLoopHook(legacyLoop, *contextState, contextNow); }
}

TEST_CASE(autonomous_context_finishes_once_and_restarts_across_clock_wrap) {
  using probot::core::OpMode;
  using probot::core::Stage;
  auto& r = pa::registry();
  r.beginRegistration();
  EXPECT_TRUE(probot::AutoChooser::add("score", "Score first", scoreRoutine, true));
  EXPECT_TRUE(probot::AutoChooser::add("Park", scoreRoutine));
  EXPECT_TRUE(pa::addRoutine("legacy", leftStart, leftLoop));
  r.finishRegistration();
  EXPECT_TRUE(!probot::AutoChooser::add("late", scoreRoutine));
  EXPECT_TRUE(strcmp(probot::AutoChooser::selectedId(), "score") == 0);
  EXPECT_TRUE(probot::AutoChooser::activeId() == nullptr);
  probot::robot::StateService rs;
  contextState = &rs;
  probot::core::PhaseMachine machine;
  probot::core::Supervisor sup;
  auto hooks = glueHooks();
  hooks.autonomousLoop = contextLoop;
  resetCounters();
  sketch_auto_stop = contextCalls = 0;
  for (uint32_t started : {UINT32_MAX - 9u, 1000u}) {
    rs.setControl(started - 1, Status::INIT, OpMode::AUTO);
    machine.step(hooks, sup.update(rs, started - 1, false), rs, started - 1);
    EXPECT_TRUE(r.beginRun("score") == pa::RunCheck::OK);
    rs.setStatus(started, Status::START);
    contextNow = started;
    machine.step(hooks, sup.update(rs, started, false), rs, started);
    EXPECT_TRUE(contextFirst && contextElapsed == 0);
    EXPECT_TRUE(strcmp(probot::AutoChooser::activeId(), "score") == 0);
    EXPECT_TRUE(rs.status() == Status::START);
    contextNow = started + 20;
    machine.step(hooks, sup.update(rs, contextNow, false), rs, contextNow);
    EXPECT_TRUE(!contextFirst && contextElapsed == 20);
    EXPECT_TRUE(rs.status() == Status::STOP);
    const int before = contextCalls;
    machine.step(hooks, {OpMode::AUTO, Stage::RUN}, rs, contextNow + 1);
    EXPECT_TRUE(contextCalls == before);
    machine.step(hooks, sup.update(rs, contextNow + 2, false), rs, contextNow + 2);
    machine.step(hooks, sup.update(rs, contextNow + 3, false), rs, contextNow + 3);
    EXPECT_TRUE(probot::AutoChooser::activeId() == nullptr);
    EXPECT_TRUE(rs.phase() == Phase::STOPPED);
  }
  EXPECT_TRUE(contextCalls == 4 && sketch_auto_stop == 2);
  EXPECT_TRUE(legacy_start == 0 && legacy_loop == 0);
  EXPECT_TRUE(r.select("legacy") && r.beginRun("legacy") == pa::RunCheck::OK);
  glueStart();
  contextLoop();
  EXPECT_TRUE(left_start == 1 && left_loop == 1);
  r.endRun();
  contextState = nullptr;
}

TEST_CASE(autonomous_context_registration_shares_the_catalog_checks) {
  auto& r = pa::registry();
  r.beginRegistration();
  EXPECT_TRUE(!probot::AutoChooser::add("bad", nullptr));
  r.finishRegistration();
  EXPECT_TRUE(r.snapshot().error == pa::RegistrationError::MISSING_CALLBACK);
  EXPECT_TRUE(probot::AutoChooser::selectedId() == nullptr);
  r.beginRegistration();
  EXPECT_TRUE(pa::addRoutine("same", leftStart, leftLoop));
  EXPECT_TRUE(!probot::AutoChooser::add("same", scoreRoutine));
  r.finishRegistration();
  EXPECT_TRUE(r.snapshot().error == pa::RegistrationError::DUPLICATE_ID);
  r.beginRegistration();
  r.finishRegistration();
}
