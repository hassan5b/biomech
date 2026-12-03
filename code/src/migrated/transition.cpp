#include "transition.h"
#include "motion.h"

#include <Arduino.h>
#include <string.h>

namespace Transition {
namespace {
constexpr uint8_t FORWARD[] = {1, 4, 2, 5, 3, 6};
constexpr size_t DOT_COUNT = sizeof(FORWARD);
static_assert(DOT_COUNT == Config::CHANNEL_COUNT, "Sweep must cover every configured dot");

uint8_t remainingDots = 0;
uint8_t targetDots = 0;
Mode sweepMode = Mode::Forward;
uint16_t interval = 0;
size_t nextDot = 0;
uint32_t nextWrite = 0;

uint8_t channelForDot(uint8_t dot) {
  for (uint8_t channel = 0; channel < Config::CHANNEL_COUNT; ++channel) {
    if (Config::SERVOS[channel].dot == dot) return 1u << channel;
  }
  return 0;
}
} // namespace

const char *name(Mode mode) {
  switch (mode) {
    case Mode::Forward: return "forward";
    case Mode::Reverse: return "reverse";
    case Mode::Direct: return "direct";
  }
  return "direct";
}

bool parseMode(const char *text, Mode &mode) {
  for (const auto value : {Mode::Direct, Mode::Forward, Mode::Reverse}) {
    if (strcmp(text, name(value)) == 0) {
      mode = value;
      return true;
    }
  }
  return false;
}

void begin(uint8_t previous, uint8_t target, Mode mode, uint16_t intervalMs) {
  remainingDots = previous ^ target;
  targetDots = target;
  sweepMode = mode;
  interval = intervalMs;
  nextDot = 0;
  nextWrite = millis();
}

Step poll() {
  if (static_cast<int32_t>(millis() - nextWrite) < 0) return Step::Pending;
  if (remainingDots == 0) return Step::Complete;
  while (nextDot < DOT_COUNT) {
    const size_t index = sweepMode == Mode::Reverse ? DOT_COUNT - 1 - nextDot : nextDot;
    ++nextDot;
    const uint8_t dot = FORWARD[index];
    const uint8_t bit = 1u << (dot - 1);
    if (!(remainingDots & bit)) continue;
    if (!Motion::positions(channelForDot(dot), targetDots, false)) return Step::Failed;
    remainingDots &= ~bit;
    nextWrite = millis() + interval;
    return Step::Pending;
  }
  return Step::Failed;
}

void defer(uint32_t elapsedMs) { nextWrite += elapsedMs; }
} // namespace Transition
