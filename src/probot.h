#pragma once
#include <Arduino.h>
#include <probot/version.hpp>

// [PB-E111] Arduino-ESP32 core older than 3.1.0 (ESP-IDF < 5.3): the library
//   uses wifi_ap_config_t::csa_count (IDF 5.3+). Update the core.
//   `#elif`, not `||`: with an undefined function-like ESP_ARDUINO_VERSION_VAL
//   the comparison is a preprocessor syntax error even when short-circuited.
//   Docs: probotstudio.com/docs/hatalar/#pb-e111
#if !defined(ESP_ARDUINO_VERSION) || !defined(ESP_ARDUINO_VERSION_VAL)
#error "[PB-E111] Arduino-ESP32 core 3.1.0 or newer is required (Boards Manager: esp32 by Espressif). Docs: probotstudio.com/docs/hatalar/#pb-e111"
#elif ESP_ARDUINO_VERSION < ESP_ARDUINO_VERSION_VAL(3, 1, 0)
#error "[PB-E111] Arduino-ESP32 core 3.1.0 or newer is required, found an older core. PlatformIO: use a platform that ships Arduino-ESP32 3.1+ (e.g. pioarduino). Docs: probotstudio.com/docs/hatalar/#pb-e111"
#endif

// FTC-style user OpMode hooks. The recurring loop and stop hooks are required:
// omitting any one produces a linker error. INIT-loop and START are advanced,
// optional hooks; an undefined weak declaration is bound to the empty default
// by the runtime. A sketch definition overrides it.
//
// [PB-E201] "undefined reference to `_Z10teleopLoopv'" (mangled name; also
//   autonomousLoop/autonomousStop/teleopStop): zorunlu bir hook sketch'te
//   tanımlanmamış.
//   Boş da olsa dördünü tanımlayın. Docs: probotstudio.com/docs/hatalar/#pb-e201
//   A stop hook may be empty only if that mode never drives an actuator;
//   otherwise it must stop the motors, or they keep running after STOP,
//   auto expiry, Driver Station timeout and emergency stop.
// [PB-E202] "redefinition of 'void setup()'" (or loop()): setup()/loop()
//   kütüphaneye aittir, sketch'te TANIMLANMAZ — hook'ları kullanın.
//   Docs: probotstudio.com/docs/hatalar/#pb-e202
void autonomousInit() __attribute__((weak));
void autonomousInitLoop() __attribute__((weak));
void autonomousStart() __attribute__((weak));
void autonomousLoop();
void autonomousStop();
void teleopInit() __attribute__((weak));
void teleopInitLoop() __attribute__((weak));
void teleopStart() __attribute__((weak));
void teleopLoop();
void teleopStop();
// Optional, runs once at boot before the Driver Station starts: register the
// autonomous routine catalog here (probot::autonomous::addRoutine).
void autonomousConfigure() __attribute__((weak));

// [PB-E106] "redefinition of `void robotInit()`" / "robotEnd()": these 0.3.x
//   hooks were removed in 0.4.0 and would silently never run. They are deleted
//   so an old sketch fails to compile. Move the code: setup into BOTH
//   teleopInit() and autonomousInit(), safe stop into BOTH teleopStop() and
//   autonomousStop() (e.g. a shared stopMotors()); an empty stop hook leaves
//   motors running after STOP, auto expiry, DS timeout and e-stop.
//   In 0.3 autonomousInit()/teleopInit() ran at START; since 0.4.0 they run
//   at INIT, before the robot may move. Keep only setup there (pinMode,
//   attach, reset state); move motor commands and start timestamps (millis())
//   into autonomousStart()/teleopStart().
//   Docs: probotstudio.com/docs/hatalar/#pb-e106
void robotInit() = delete; // [PB-E106] removed in 0.4.0: setup -> BOTH teleopInit() and autonomousInit() (run at INIT, must not move); motion and start timestamps -> *Start()
void robotEnd() = delete;  // [PB-E106] removed in 0.4.0: put this stop code in BOTH teleopStop() and autonomousStop()

// Core runtime
#include <probot/core/core_config.hpp>
#include <probot/core/wdt.hpp>
#include <probot/core/runtime.hpp>

// Driver station communication
#include <probot/io/gamepad.hpp>
#include <probot/io/joystick_api.hpp>
#include <probot/robot/autonomous.hpp>
#include <probot/devices/leds/builtin.hpp>
#include <probot/robot/state.hpp>
#include <probot/robot/system.hpp>
#include <probot/telemetry/telemetry.hpp>
