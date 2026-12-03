#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef SERVO_DRIVER_LOBOT
#define SERVO_DRIVER_LOBOT 0
#endif

namespace Config {
constexpr size_t CHANNEL_COUNT = 6;
constexpr uint8_t ALL_CHANNELS = (1u << CHANNEL_COUNT) - 1;
constexpr uint16_t MIN_PULSE_US = 600;
constexpr uint16_t MAX_PULSE_US = 2400;
constexpr uint16_t LOBOT_MOVE_MS = 0;
constexpr uint32_t STAGGER_MS = 120;

struct Servo {
  uint8_t lobotId;
  uint8_t dot;
  int zeroOffsetDeg;
  uint16_t retractedUs;
  uint16_t raisedUs;
};

constexpr uint16_t pulseForAngle(int angle) {
  return MIN_PULSE_US +
         ((angle < 0 ? 0 : (angle > 180 ? 180 : angle)) *
              (MAX_PULSE_US - MIN_PULSE_US) + 90) / 180;
}

// Index is the serial command channel and the PCA9685 output label.
#if SERVO_DRIVER_LOBOT
// Leave both endpoints at zero to use the original angle commands for bench testing.
constexpr Servo SERVOS[CHANNEL_COUNT] = {
    // LOBOT ID, Braille dot, legacy zero offset, retracted, raised
    {1, 1,  7, 0, 0},
    {2, 2, 35, 0, 0},
    {3, 3,  0, 0, 0},
    {4, 4, 60, 0, 0},
    {5, 5, 40, 0, 0},
    {6, 6, 10, 0, 0},
};
#else
constexpr Servo pca9685Servo(uint8_t id, uint8_t dot, int offset, int downAngle) {
  return {id, dot, offset, pulseForAngle(downAngle + offset), pulseForAngle(offset)};
}

constexpr Servo SERVOS[CHANNEL_COUNT] = {
    // LOBOT ID, Braille dot, zero offset, down angle. Raised is commanded at 0 degrees.
    pca9685Servo(1, 6,  5, 35),
    pca9685Servo(2, 4,  0, 35),
    pca9685Servo(3, 5, 30, 35),
    pca9685Servo(4, 1,  5, 35),
    pca9685Servo(5, 3, 50, 55),
    pca9685Servo(6, 2, 30, 50),
};
#endif

inline bool hasEndpoints(const Servo &servo) {
  return servo.retractedUs >= MIN_PULSE_US && servo.retractedUs <= MAX_PULSE_US &&
         servo.raisedUs >= MIN_PULSE_US && servo.raisedUs <= MAX_PULSE_US &&
         servo.retractedUs != servo.raisedUs;
}

inline bool endpointsUnset(const Servo &servo) {
  return servo.retractedUs == 0 && servo.raisedUs == 0;
}

inline uint16_t anglePulse(const Servo &servo, int requestedAngle) {
  return pulseForAngle(requestedAngle + servo.zeroOffsetDeg);
}
} // namespace Config
