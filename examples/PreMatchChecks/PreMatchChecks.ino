// Example with no actuators. Replace the sample timer with actual readiness.
#define PROBOT_WIFI_AP_SSID "Probot-Checks"
#define PROBOT_WIFI_AP_PASSWORD "robot1234"
#define PROBOT_WIFI_AP_CHANNEL 6
#include <probot.h>

unsigned long initAt = 0;
void autonomousInit() { initAt = millis(); }
void teleopInit() { initAt = millis(); }

void preMatchChecks() {
  using probot::checks::State;
  using probot::checks::set;
  const unsigned long elapsed = millis() - initAt;
  set("Program", State::Ready);
  if (probot::checks::mode() == probot::robot::OpMode::AUTO) {
    set("Demo", elapsed < 3000 ? State::Pending : State::Ready,
        elapsed < 3000 ? "3 saniyelik demo" : "");
  } else {
    set("Demo", elapsed >= 1500, "Demo kontrolu suruyor");
    set("TeleOp", State::Warning, "Ornek mod");
  }
}

void autonomousLoop() {}
void autonomousStop() {}
void teleopLoop() {}
void teleopStop() {}
