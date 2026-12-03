#include "motion.h"
#include "servo_driver.h"

#include <Arduino.h>

namespace {
using Config::CHANNEL_COUNT;
using Config::SERVOS;
using ServoDriver::Target;

bool driverReady = false;
bool untargetedOutputsDisabled = false;
Target lastCommand[CHANNEL_COUNT] = {};
Target pending[CHANNEL_COUNT] = {};
size_t next = 0;
size_t pendingCount = 0;
bool staggered = false;
uint32_t lastSendAt = 0;

bool clearToMove(uint8_t channels, bool needsEndpoints) {
  if (!driverReady) {
    Serial.println("Servo driver unavailable. Check status and reset the ESP32.");
    return false;
  }
  if (pendingCount != 0) {
    Serial.println("A staggered move is pending. Wait for it or send off.");
    return false;
  }
  for (uint8_t i = 0; i < CHANNEL_COUNT; ++i) {
    if (!(channels & (1u << i))) continue;
    const auto &servo = SERVOS[i];
    if (!Config::hasEndpoints(servo) && (needsEndpoints || !Config::endpointsUnset(servo))) {
      Serial.printf("Motion blocked. Configure valid raised and retracted positions for channel %u.\n", i);
      return false;
    }
  }
  return true;
}

bool startMove(bool stagger) {
  next = 0;
  staggered = stagger;
  return Motion::poll();
}
} // namespace

namespace Motion {
void begin() {
  uint16_t usedIds = 0;
  uint8_t usedDots = 0;
  for (const auto &servo : SERVOS) {
    if (servo.lobotId > 15 || servo.dot < 1 || servo.dot > CHANNEL_COUNT ||
        (usedIds & (1u << servo.lobotId)) || (usedDots & (1u << (servo.dot - 1)))) {
      Serial.println("Invalid servo configuration. Check LOBOT IDs and Braille dot assignments.");
      return;
    }
    usedIds |= 1u << servo.lobotId;
    usedDots |= 1u << (servo.dot - 1);
  }
  driverReady = ServoDriver::begin();
  untargetedOutputsDisabled = driverReady && !SERVO_DRIVER_LOBOT;
}

bool poll() {
  ServoDriver::poll();
  if (pendingCount == 0) return true;

  const uint32_t now = millis();
  if (staggered && next != 0 && now - lastSendAt < Config::STAGGER_MS) return true;

  const size_t count = staggered ? 1 : pendingCount;
  if (!ServoDriver::move(pending + next, count)) {
    for (size_t i = 0; i < count; ++i) lastCommand[pending[next + i].channel] = {};
    pendingCount = 0;
    Serial.println("Servo write failed. Remaining steps canceled. Check the link with probe.");
    return false;
  }
  lastSendAt = now;
  for (size_t i = 0; i < count; ++i) {
    const Target &target = pending[next + i];
    lastCommand[target.channel] = target;
    if (target.requestedAngle >= 0) {
      Serial.printf("Channel %u: %d deg (%u us)\n", target.channel, target.requestedAngle, target.pulseUs);
    } else {
      Serial.printf("Channel %u: target %u us\n", target.channel, target.pulseUs);
    }
  }
  next += count;
  if (next == pendingCount) pendingCount = 0;
  return true;
}

void angles(uint8_t channels, const int (&requested)[CHANNEL_COUNT]) {
  if (!clearToMove(channels, false)) return;
  for (uint8_t i = 0; i < CHANNEL_COUNT; ++i) {
    if (!(channels & (1u << i))) continue;
    const auto &servo = SERVOS[i];
    uint16_t pulse = Config::anglePulse(servo, requested[i]);
    if (!Config::endpointsUnset(servo)) {
      const uint16_t low = min(servo.retractedUs, servo.raisedUs);
      const uint16_t high = max(servo.retractedUs, servo.raisedUs);
      pulse = constrain(pulse, low, high);
    }
    pending[pendingCount++] = {i, pulse, requested[i]};
  }
  startMove(false);
}

bool positions(uint8_t channels, uint8_t raisedDots, bool stagger) {
  if (channels == 0 || !clearToMove(channels, true)) return false;
  for (uint8_t i = 0; i < CHANNEL_COUNT; ++i) {
    if (!(channels & (1u << i))) continue;
    const auto &servo = SERVOS[i];
    const bool raised = raisedDots & (1u << (servo.dot - 1));
    pending[pendingCount++] = {i, raised ? servo.raisedUs : servo.retractedUs, -1};
  }
  return startMove(stagger);
}

bool ready() { return driverReady; }

bool busy() { return pendingCount != 0; }

bool cell(uint8_t &raisedDots) {
  if (busy()) return false;
  raisedDots = 0;
  for (uint8_t channel = 0; channel < CHANNEL_COUNT; ++channel) {
    const auto &servo = SERVOS[channel];
    const uint16_t pulse = lastCommand[channel].pulseUs;
    if (!Config::hasEndpoints(servo)) return false;
    if (pulse == servo.raisedUs) {
      raisedDots |= 1u << (servo.dot - 1);
    } else if (pulse != servo.retractedUs) {
      return false;
    }
  }
  return true;
}

void off() {
  pendingCount = 0;
  if (!driverReady) {
    Serial.println("Servo driver unavailable. Switch off external servo power to release the servos.");
  } else if (!ServoDriver::disableOutputs()) {
    for (auto &target : lastCommand) target = {};
    Serial.println("Pending moves canceled. PWM may remain active. Switch off external servo power to release the servos.");
  } else {
    untargetedOutputsDisabled = true;
    for (auto &target : lastCommand) target = {};
    Serial.println("All six servo outputs disabled.");
  }
}

void status() {
  Serial.printf("%s: %s\n", ServoDriver::name(), driverReady ? "initialized" : "unavailable");
#if SERVO_DRIVER_LOBOT
  Serial.println("Use probe to verify the link. Movement and position are unconfirmed.");
#endif
  Serial.printf("Pending servo writes: %u\n", static_cast<unsigned>(pendingCount ? pendingCount - next : 0));
  for (uint8_t i = 0; i < CHANNEL_COUNT; ++i) {
    const Target &last = lastCommand[i];
    if (last.pulseUs == 0) {
      Serial.printf("Channel %u: %s", i, untargetedOutputsDisabled ? "off" : "no target sent");
    } else if (last.requestedAngle >= 0) {
      Serial.printf("Channel %u: last command %d deg (%u us)", i, last.requestedAngle, last.pulseUs);
    } else {
      Serial.printf("Channel %u: last target %u us", i, last.pulseUs);
    }
    if (!Config::hasEndpoints(SERVOS[i])) Serial.print(" [endpoints unset or invalid]");
    Serial.println();
  }
}

void probe() {
  if (driverReady) ServoDriver::probe();
  else Serial.println("Servo driver unavailable.");
}
} // namespace Motion
