// Select either routine on the Driver Station. No motor hardware required.
#define PROBOT_WIFI_AP_SSID "Probot-Context"
#define PROBOT_WIFI_AP_PASSWORD "robot1234"
#define PROBOT_WIFI_AP_CHANNEL 6
#include <probot.h>

void score(probot::AutoContext& run) {
  if (run.firstLoop()) probot::println("Score started");
  if (run.elapsedMs() >= 1000) {
    // Stop physical outputs here if they must turn off immediately.
    run.finish();
    return;
  }
  // Do one short, non-blocking step here.
}

void park(probot::AutoContext& run) {
  if (run.firstLoop()) probot::println("Park started");
  if (run.elapsedMs() >= 2000) run.finish();
}

void autonomousConfigure() {
  probot::AutoChooser::add("score", "Score first", score, true);
  probot::AutoChooser::add("Park", park);
}

void autonomousLoop() {}  // Required by Core, replaced by the selected routine.
void autonomousStop() {
  // Always stop all physical outputs here, including manual and timed stops.
  probot::println("Stopped");
}
void teleopLoop() {}
void teleopStop() {}
