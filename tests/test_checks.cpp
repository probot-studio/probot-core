#include "test_harness.hpp"
#include <probot/core/lifecycle.hpp>
#include <string>

namespace {
  namespace ck = probot::checks;
  namespace robot = probot::robot;
  namespace core = probot::core;
  using ck::State;
  using robot::OpMode;
  using robot::Phase;
  using robot::Status;
  using core::Stage;
  void (*reporter)() = nullptr;
  bool duringInit = true;
  bool afterInitLoop = false;
  bool observedInitLoop = false;
  void init() { duringInit = ck::detail::canStart(); }
  void initLoop() { afterInitLoop = true; }
  void pending() {
    observedInitLoop = afterInitLoop;
    ck::set("Camera", State::Pending);
    ck::set("Encoder", State::Warning, "Optional");
  }
  void ready() {
    ck::set("Camera", true);
    ck::set("Encoder", State::Warning, "Optional");
  }
  void blocked() { ck::set("Camera", false, "No data"); }
  void changed() { ck::detail::invalidate(); ck::set("Camera", true); }
  void evaluate(void (*hook)()) {
    ck::detail::evaluate(ck::detail::session(), OpMode::AUTO, hook);
  }
}
void reportChecksForTest() { if (reporter) reporter(); }

TEST_CASE(checks_first_result_blocks_start_then_follow_mode_and_stop) {
  core::PhaseMachine machine;
  robot::StateService rs;
  core::Hooks h{};
  h.autonomousInit = init;
  h.autonomousInitLoop = initLoop;
  h.autonomousStop = []{};
  rs.setControl(1, Status::INIT, OpMode::AUTO);
  evaluate(ready);
  reporter = pending;
  machine.step(h, {OpMode::AUTO, Stage::INIT}, rs, 1);
  reporter = nullptr;
  EXPECT_TRUE(!duringInit && observedInitLoop);
  EXPECT_TRUE(!ck::detail::commitStart(2, rs, Phase::AUTO_INIT));
  EXPECT_TRUE(rs.status() == Status::INIT);
  EXPECT_TRUE(core::canAcceptStop(rs.phase(), rs.status()));
  const auto firstSession = ck::detail::session();
  reporter = ready;
  machine.step(h, {OpMode::AUTO, Stage::INIT}, rs, 3);
  reporter = nullptr;
  EXPECT_TRUE(ck::detail::commitStart(4, rs, Phase::AUTO_INIT));
  EXPECT_TRUE(!ck::detail::commitStart(5, rs, Phase::AUTO_INIT));
  rs.setStatus(6, Status::STOP);
  machine.step(h, {OpMode::AUTO, Stage::STOPPED}, rs, 6);
  rs.setControl(7, Status::INIT, OpMode::TELEOP);
  reporter = [] { EXPECT_TRUE(ck::mode() == OpMode::TELEOP); blocked(); };
  machine.step(h, {OpMode::TELEOP, Stage::INIT}, rs, 7);
  reporter = nullptr;
  EXPECT_TRUE(ck::detail::session() != firstSession);
  EXPECT_TRUE(!ck::detail::canStart());
  EXPECT_TRUE(!ck::detail::commitStart(8, rs, Phase::TELEOP_INIT));
}

TEST_CASE(checks_stale_stop_stall_and_emergency_cannot_start) {
  robot::StateService rs;
  rs.setPhase(1, Phase::AUTO_INIT);
  rs.setControl(1, Status::INIT, OpMode::AUTO);
  evaluate(ready);
  evaluate(changed);
  EXPECT_TRUE(!ck::detail::canStart());
  EXPECT_TRUE(!ck::detail::snapshot().complete);
  evaluate(ready);
  rs.setDeadlineMiss(4, true);
  EXPECT_TRUE(!ck::detail::commitStart(5, rs, Phase::AUTO_INIT));
  rs.setDeadlineMiss(6, false);
  robot::g_estop_requested = 1;
  bool emergencyAccepted = ck::detail::commitStart(7, rs, Phase::AUTO_INIT);
  robot::g_estop_requested = 0;
  EXPECT_TRUE(!emergencyAccepted);
  rs.setStatus(8, Status::STOP);
  EXPECT_TRUE(!ck::detail::commitStart(9, rs, Phase::AUTO_INIT));
  EXPECT_TRUE(rs.status() == Status::STOP);
}

TEST_CASE(checks_invalid_inputs_block_and_new_report_recovers) {
  EXPECT_TRUE(!ck::set("Outside", true));
  evaluate([]{ ck::set("  ", true); });
  EXPECT_TRUE(!ck::detail::canStart());
  evaluate([]{ ck::set("X", true); ck::set("X", false); });
  EXPECT_TRUE(!ck::detail::canStart());
  evaluate([]{ ck::set("X", false, "line\nbreak"); });
  EXPECT_TRUE(ck::detail::snapshot().report.invalid);
  evaluate([]{ ck::set("123456789012345678901234", true); });
  EXPECT_TRUE(!ck::detail::canStart());
  evaluate([]{
    for (int i = 0; i < 9; ++i) {
      char name[] = {char('A' + i), 0};
      ck::set(name, true);
    }
  });
  EXPECT_TRUE(!ck::detail::canStart());
  evaluate([]{});
  EXPECT_TRUE(ck::detail::canStart());
}

TEST_CASE(checks_json_escapes_worst_case_and_hides_invalidated_results) {
  evaluate([]{
    for (int i = 0; i < 8; ++i) {
      std::string name(23, '"');
      name[i] = '\\';
      EXPECT_TRUE(ck::set(name.c_str(), State::Warning, std::string(47, '\\').c_str()));
    }
  });
  char data[ck::detail::JSON_CAPACITY];
  auto view = ck::detail::snapshot();
  EXPECT_TRUE(!ck::detail::toJson(view, data, sizeof(data) - 1));
  EXPECT_TRUE(ck::detail::toJson(view, data, sizeof(data)));
  std::string json(data);
  EXPECT_TRUE(json.find("\\\"") != std::string::npos);
  EXPECT_TRUE(json.find("\\\\") != std::string::npos);
  EXPECT_TRUE(json.find("\"ready\":true") != std::string::npos);
  EXPECT_TRUE(json.substr(json.size() - 3) == "]]}");
  ck::detail::invalidate();
  EXPECT_TRUE(ck::detail::toJson(ck::detail::snapshot(), data, sizeof(data)));
  EXPECT_TRUE(std::string(data).find("\"ready\":false,\"items\":[]") != std::string::npos);
}
