#include "servo_driver.h"

#include <Arduino.h>

#if SERVO_DRIVER_LOBOT
#include "lobot_protocol.h"
#include <driver/gpio.h>

namespace {
using namespace LobotProtocol;
HardwareSerial &controller = Serial2;
constexpr uint32_t PROBE_TIMEOUT_MS = 500;
constexpr uint32_t FRAME_GAP_MS = 50;
static_assert(Config::LOBOT_MOVE_MS <= MAX_MOVE_MS, "Invalid LSC-16 movement duration");
static_assert(Config::MIN_PULSE_US >= 500 && Config::MAX_PULSE_US <= 2500,
              "Pulse range must fit the LSC-16 PWM protocol");
static_assert(LOBOT_TX_GPIO >= 0 && GPIO_IS_VALID_OUTPUT_GPIO(LOBOT_TX_GPIO) &&
                  LOBOT_RX_GPIO >= 0 && GPIO_IS_VALID_GPIO(LOBOT_RX_GPIO) &&
                  LOBOT_TX_GPIO != LOBOT_RX_GPIO &&
                  LOBOT_TX_GPIO != 1 && LOBOT_TX_GPIO != 3 &&
                  LOBOT_RX_GPIO != 1 && LOBOT_RX_GPIO != 3,
              "Choose valid separate UART2 pins outside the USB serial console");

bool probePending = false;
uint32_t probeStarted = 0;
uint32_t lastByteAt = 0;
uint8_t reply[7] = {};
size_t received = 0;

bool writePacket(const uint8_t *packet, size_t size) {
  return controller.availableForWrite() >= static_cast<int>(size) &&
         controller.write(packet, size) == size;
}

void handleReply() {
  switch (reply[3]) {
    case BATTERY:
      if (reply[2] != 4) {
        Serial.println("Malformed LSC-16 battery reply.");
      } else if (probePending) {
        probePending = false;
        Serial.printf("LSC-16 responded. Reported supply: %u mV\n", readWord(reply + 4));
      }
      break;
    case 0x06:
    case 0x08:
      if (reply[2] == 5) {
        Serial.printf("LSC-16 action group %u %s externally. Check attached mechanism.\n",
                      reply[4], reply[3] == 0x06 ? "started" : "completed");
      }
      break;
    case 0x07:
      if (reply[2] == 2) Serial.println("LSC-16 action group stopped.");
      break;
    default:
      Serial.printf("Unexpected LSC-16 reply command 0x%02X.\n", reply[3]);
  }
}

void readByte(uint8_t value) {
  if (received < 2 && value != HEADER) {
    received = 0;
    return;
  }
  if (received == 2 && (value < 2 || value > sizeof(reply) - 2)) {
    if (value != HEADER) {
      received = 0;
      Serial.println("Invalid LSC-16 reply length.");
    }
    return;
  }
  reply[received++] = value;
  if (received >= 4 && received == static_cast<size_t>(reply[2]) + 2) {
    handleReply();
    received = 0;
  }
}
} // namespace

namespace ServoDriver {
const char *name() { return "LOBOT / Hiwonder LSC-16 (UART2)"; }

bool begin() {
  controller.begin(BAUD, SERIAL_8N1, LOBOT_RX_GPIO, LOBOT_TX_GPIO);
  return static_cast<bool>(controller);
}

bool move(const Target *targets, size_t count) {
  uint8_t packet[MAX_MOVE_SIZE] = {HEADER, HEADER, static_cast<uint8_t>(5 + 3 * count),
                                  MOVE, static_cast<uint8_t>(count)};
  writeWord(packet + 5, Config::LOBOT_MOVE_MS);
  for (size_t i = 0; i < count; ++i) {
    uint8_t *entry = packet + 7 + 3 * i;
    entry[0] = Config::SERVOS[targets[i].channel].lobotId;
    writeWord(entry + 1, targets[i].pulseUs);
  }
  return writePacket(packet, 7 + 3 * count);
}

bool disableOutputs() { return false; }

void probe() {
  const uint8_t request[] = {HEADER, HEADER, 2, BATTERY};
  if (probePending) {
    Serial.println("A link probe is already pending.");
  } else if (!writePacket(request, sizeof(request))) {
    Serial.println("UART could not send the probe. Try again when idle.");
  } else {
    probePending = true;
    probeStarted = millis();
  }
}

void poll() {
  if (!controller) return;
  const uint32_t now = millis();
  if (received && now - lastByteAt >= FRAME_GAP_MS) {
    received = 0;
    Serial.println("Incomplete LSC-16 reply.");
  }
  // Bound work per pass so a noisy port cannot starve the console or scheduler.
  for (size_t i = 0; i < 64 && controller.available(); ++i) {
    lastByteAt = now;
    readByte(static_cast<uint8_t>(controller.read()));
  }
  if (probePending && now - probeStarted >= PROBE_TIMEOUT_MS) {
    probePending = false;
    received = 0;
    Serial.println("LSC-16 probe timed out. Check board power, TX/RX, ground and logic levels.");
  }
}
} // namespace ServoDriver

#else
#include <Adafruit_PWMServoDriver.h>
#include <Wire.h>

namespace {
constexpr int SDA_PIN = 21;
constexpr int SCL_PIN = 22;
constexpr uint8_t PCA_ADDRESS = 0x40;
Adafruit_PWMServoDriver pwm(PCA_ADDRESS);
}

namespace ServoDriver {
const char *name() { return "PCA9685 (I2C)"; }

bool begin() {
  if (!Wire.begin(SDA_PIN, SCL_PIN)) return false;
  Wire.setTimeOut(50);
  if (!pwm.begin() || !disableOutputs()) return false;
  pwm.setPWMFreq(50);
  return true;
}

bool move(const Target *targets, size_t count) {
  Wire.beginTransmission(PCA_ADDRESS);
  if (Wire.endTransmission() != 0) return false;
  for (size_t i = 0; i < count; ++i) {
    pwm.writeMicroseconds(targets[i].channel, targets[i].pulseUs);
  }
  return true;
}

bool disableOutputs() {
  bool disabled = true;
  for (uint8_t channel = 0; channel < 16; ++channel) {
    if (pwm.setPWM(channel, 0, 4096) != 0) disabled = false;
  }
  return disabled;
}

void probe() {
  Wire.beginTransmission(PCA_ADDRESS);
  Serial.println(Wire.endTransmission() == 0 ? "PCA9685 acknowledged at 0x40."
                                              : "PCA9685 did not acknowledge at 0x40.");
}

void poll() {}
} // namespace ServoDriver
#endif
