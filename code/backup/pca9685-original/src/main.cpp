#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

namespace {
constexpr int SDA_PIN = 21;
constexpr int SCL_PIN = 22;
constexpr uint8_t PCA_ADDRESS = 0x40;
constexpr uint16_t SERVO_FREQUENCY_HZ = 50;
// Wider starting range for SG90 travel calibration; actual endpoints vary.
// Approach endpoints gradually and narrow the range if a servo hits its stop.
constexpr uint16_t MIN_PULSE_US = 600;
constexpr uint16_t MAX_PULSE_US = 2400;
constexpr uint8_t CHANNELS[] = {0, 1, 2, 3, 4, 5}; // Actual PCA9685 labels.
constexpr size_t CHANNEL_COUNT = sizeof(CHANNELS) / sizeof(CHANNELS[0]);
constexpr int ZERO_ANGLE_OFFSETS[CHANNEL_COUNT] = {7, 35, 0, 60, 40, 10};

Adafruit_PWMServoDriver pwm(PCA_ADDRESS);
char line[80];
size_t lineLength = 0;
bool discardLine = false;
bool driverReady = false;
int commandedAngles[CHANNEL_COUNT] = {-1, -1, -1, -1, -1, -1}; // -1 means PWM is off.

void printHelp() {
  Serial.println("Commands (press Enter):");
  Serial.println("  <0..5> <0..180>  Set a channel angle (example: 5 90)");
  Serial.println("  all 90        Set all six channels to the same angle");
  Serial.println("  both 90 45    Set channel 0 and channel 1 angles");
  Serial.println("  off           Disable all six servo outputs");
  Serial.println("  status        Show last commanded angles");
  Serial.println("  help          Show commands");
}

bool parseAngle(const char *token, int &angle) {
  if (token == nullptr || *token == '\0') return false;
  char *end = nullptr;
  errno = 0;
  const long value = strtol(token, &end, 10);
  if (errno == ERANGE || *end != '\0' || value < 0 || value > 180) return false;
  angle = static_cast<int>(value);
  return true;
}

void moveServo(size_t index, int angle) {
  const int servoAngle = constrain(angle + ZERO_ANGLE_OFFSETS[index], 0, 180);
  const uint16_t pulse = MIN_PULSE_US +
      (static_cast<uint32_t>(servoAngle) * (MAX_PULSE_US - MIN_PULSE_US) + 90) / 180;
  pwm.writeMicroseconds(CHANNELS[index], pulse);
  commandedAngles[index] = angle;
  Serial.printf("Channel %u: %d deg (%u us)\n", CHANNELS[index], angle, pulse);
}

void printStatus() {
  Serial.printf("PCA9685: %s\n", driverReady ? "ready" : "not detected; check wiring and reset");
  for (size_t i = 0; i < CHANNEL_COUNT; ++i) {
    if (commandedAngles[i] < 0) Serial.printf("Channel %u: off\n", CHANNELS[i]);
    else Serial.printf("Channel %u: last command %d deg\n", CHANNELS[i], commandedAngles[i]);
  }
}

void handleCommand(char *command) {
  char *tokens[4] = {};
  size_t count = 0;
  char *context = nullptr;
  for (char *token = strtok_r(command, " \t", &context); token != nullptr;
       token = strtok_r(nullptr, " \t", &context)) {
    if (count == 4) {
      Serial.println("Too many arguments. Type help.");
      return;
    }
    tokens[count++] = token;
  }
  if (count == 0) return;
  if (count == 1 && strcmp(tokens[0], "help") == 0) {
    printHelp();
    return;
  }
  if (count == 1 && strcmp(tokens[0], "status") == 0) {
    printStatus();
    return;
  }
  if (!driverReady) {
    Serial.println("PCA9685 unavailable. Check wiring/address and reset the ESP32.");
    return;
  }
  if (count == 1 && strcmp(tokens[0], "off") == 0) {
    for (size_t i = 0; i < CHANNEL_COUNT; ++i) {
      pwm.setPWM(CHANNELS[i], 0, 4096);
      commandedAngles[i] = -1;
    }
    Serial.println("All six servo outputs disabled.");
    return;
  }
  int first = 0;
  int second = 0;
  if (count == 2 && tokens[0][0] >= '0' && tokens[0][0] <= '5'
      && tokens[0][1] == '\0'
      && parseAngle(tokens[1], first)) {
    moveServo(static_cast<size_t>(tokens[0][0] - '0'), first);
    return;
  }
  if (count == 2 && strcmp(tokens[0], "all") == 0 && parseAngle(tokens[1], first)) {
    for (size_t i = 0; i < CHANNEL_COUNT; ++i) moveServo(i, first);
    return;
  }
  if (count == 3 && strcmp(tokens[0], "both") == 0
      && parseAngle(tokens[1], first) && parseAngle(tokens[2], second)) {
    moveServo(0, first);
    moveServo(1, second);
    return;
  }
  Serial.println("Invalid command. Use <0..5> <0..180>, all <angle>, both <a1> <a2>, off, status, help.");
}
} // namespace

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nESP32 + PCA9685 six-servo tester");
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setTimeOut(50);
  driverReady = pwm.begin();
  if (driverReady) {
    // Clear all outputs, including any state left from an earlier ESP32 reset.
    for (uint8_t channel = 0; channel < 16; ++channel) {
      pwm.setPWM(channel, 0, 4096);
    }
    pwm.setPWMFreq(SERVO_FREQUENCY_HZ);
    Serial.println("PCA9685 ready at 0x40. Outputs off until commanded.");
  } else {
    Serial.println("PCA9685 not found at 0x40. Check wiring/address, then reset.");
  }
  printHelp();
}

void loop() {
  while (Serial.available() > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\r' || c == '\n') {
      if (discardLine) Serial.println("Command too long; discarded. Type help.");
      else {
        line[lineLength] = '\0';
        handleCommand(line);
      }
      lineLength = 0;
      discardLine = false;
    } else if (!discardLine) {
      if (c == '\b' || c == 127) {
        if (lineLength > 0) --lineLength;
      } else if (lineLength < sizeof(line) - 1) {
        line[lineLength++] = c;
      } else {
        discardLine = true;
      }
    }
  }
  delay(1);
}
