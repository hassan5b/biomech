#pragma once

#include "config.h"

namespace ServoDriver {
struct Target {
  uint8_t channel;
  uint16_t pulseUs;
  int requestedAngle; // -1 for a named Braille position.
};

const char *name();
bool begin();
bool move(const Target *targets, size_t count);
bool disableOutputs();
void probe();
void poll();
} // namespace ServoDriver
