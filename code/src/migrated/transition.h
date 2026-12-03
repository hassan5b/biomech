#pragma once

#include <stdint.h>

namespace Transition {
constexpr uint16_t INTERVAL_MIN_MS = 20;
constexpr uint16_t INTERVAL_MAX_MS = 1000;
enum class Mode { Direct, Forward, Reverse };
enum class Step { Pending, Complete, Failed };

const char *name(Mode mode);
bool parseMode(const char *text, Mode &mode);
void begin(uint8_t previous, uint8_t target, Mode mode, uint16_t intervalMs);
Step poll();
void defer(uint32_t elapsedMs);
} // namespace Transition
