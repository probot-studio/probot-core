// L298NDrive - Two-motor tank drive with an L298N driver.
//
// Each motor uses three pins: EN (speed, PWM) and two IN pins (direction).
// Left stick Y -> left motor (OUT1/OUT2), right stick Y -> right motor
// (OUT3/OUT4).
//
// Wiring:
// - Remove the ENA and ENB jumpers on the L298N, otherwise the motors always
//   run at full speed and PWM has no effect.
// - Connect the ESP32 GND to the L298N GND (common ground).
// - Never connect the L298N 5V output to the ESP32 3V3 pin.
// If a motor turns the wrong way, flip its *_INVERTED flag below (true/false)
// and upload again; no rewiring needed.

#define PROBOT_WIFI_AP_SSID     "Probot"
#define PROBOT_WIFI_AP_PASSWORD "Probot1234"
#define PROBOT_WIFI_AP_CHANNEL  1

#if defined(CONFIG_IDF_TARGET_ESP32)
// Classic ESP32 DevKit (30 pin). The default status LED pin (3) is the USB
// serial RX line on this chip, so move it to a free pin.
#define NEOPIXEL_PIN 4
#endif

#include <probot.h>

// Change the pins to match your board.
#if defined(CONFIG_IDF_TARGET_ESP32)
// One row on the EN side of the DevKit, in L298N terminal order. Avoids the
// boot strapping pins (0, 2, 5, 12, 15), flash (6-11), USB serial (1, 3) and
// GPIO14, which toggles during boot.
#define LEFT_EN    32   // ENA
#define LEFT_IN1   33   // IN1
#define LEFT_IN2   25   // IN2
#define RIGHT_IN1  26   // IN3
#define RIGHT_IN2  27   // IN4
#define RIGHT_EN   13   // ENB
#else
// ESP32-S3
#define LEFT_EN     5   // ENA
#define LEFT_IN1    6   // IN1
#define LEFT_IN2    7   // IN2
#define RIGHT_IN1  15   // IN3
#define RIGHT_IN2  16   // IN4
#define RIGHT_EN    8   // ENB
#endif

// Set to true if a motor turns the wrong way.
#define LEFT_INVERTED  false
#define RIGHT_INVERTED true

void setMotor(uint8_t enPin, uint8_t in1Pin, uint8_t in2Pin, float power, bool inverted) {
  if (inverted) power = -power;
  int duty = (int)(fabsf(power) * 255.0f);
  if (duty > 255) duty = 255;
  if (power > 0.02f) {
    digitalWrite(in1Pin, HIGH); digitalWrite(in2Pin, LOW);
    analogWrite(enPin, duty);
  } else if (power < -0.02f) {
    digitalWrite(in1Pin, LOW);  digitalWrite(in2Pin, HIGH);
    analogWrite(enPin, duty);
  } else {
    // Both IN pins LOW and EN off: the motor coasts to a stop.
    analogWrite(enPin, 0);
    digitalWrite(in1Pin, LOW);  digitalWrite(in2Pin, LOW);
  }
}

void stopMotors() {
  setMotor(LEFT_EN,  LEFT_IN1,  LEFT_IN2,  0, false);
  setMotor(RIGHT_EN, RIGHT_IN1, RIGHT_IN2, 0, false);
}

void initDrive() {
  pinMode(LEFT_EN, OUTPUT);
  pinMode(LEFT_IN1, OUTPUT);
  pinMode(LEFT_IN2, OUTPUT);
  pinMode(RIGHT_EN, OUTPUT);
  pinMode(RIGHT_IN1, OUTPUT);
  pinMode(RIGHT_IN2, OUTPUT);
  stopMotors();
}

void teleopInit() { initDrive(); }

void teleopLoop() {
  auto js = probot::io::joystick_api::makeDefault();

  // When the connection drops the library zeroes the axes, so the motors stop.
  setMotor(LEFT_EN,  LEFT_IN1,  LEFT_IN2,  js.getLeftY(),  LEFT_INVERTED);
  setMotor(RIGHT_EN, RIGHT_IN1, RIGHT_IN2, js.getRightY(), RIGHT_INVERTED);

  delay(20);
}

void teleopStop() {
  stopMotors();   // safe state on every exit from TeleOp
}

// Autonomous: drive forward for 2 seconds, then stop. The loop must return
// quickly, so it tracks time instead of calling delay(2000).
uint32_t autoStartTime = 0;

void autonomousInit() {
  // The robot must not move during INIT: only preparation happens here.
  initDrive();
}

void autonomousStart() {
  autoStartTime = millis();
  setMotor(LEFT_EN,  LEFT_IN1,  LEFT_IN2,  0.4f, LEFT_INVERTED);
  setMotor(RIGHT_EN, RIGHT_IN1, RIGHT_IN2, 0.4f, RIGHT_INVERTED);
}

void autonomousLoop() {
  if (millis() - autoStartTime >= 2000) {
    stopMotors();
  }
  delay(20);
}

void autonomousStop() {
  stopMotors();   // end of the run, Stop, input timeout and E-stop share this safe exit
}
