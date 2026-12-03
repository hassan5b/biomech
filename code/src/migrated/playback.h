#pragma once

#include "text_braille.h"

#include <stddef.h>
#include <stdint.h>

#if BRAILLE_WEB_VERSION == 2
#include "transition.h"
#endif

namespace Playback {
constexpr size_t QUEUE_LIMIT = 512;
constexpr size_t INPUT_BYTE_LIMIT = QUEUE_LIMIT * 4;
constexpr uint16_t DWELL_MIN_MS = 300;
constexpr uint16_t DWELL_MAX_MS = 3000;

enum class State { Idle, Playing, Paused, Stepping, Stopped, Finished, Error };

struct Result {
  Result(const char *message = nullptr, size_t position = 0, size_t cells = 0)
      : message(message), position(position), cells(cells) {}
  const char *message;
  size_t position;
  size_t cells;
  explicit operator bool() const { return message == nullptr; }
};

struct Snapshot {
  State state = State::Idle;
  size_t index = 0;
  size_t total = 0;
  uint16_t character = 0;
  TextBraille::Kind cellKind = TextBraille::Kind::Text;
  uint8_t dots = 0;
  bool dotsKnown = false;
  uint16_t dwellMs = 800;
  const char *error = nullptr;
  uint32_t revision = 0;
#if BRAILLE_WEB_VERSION == 2
  Transition::Mode mode = Transition::Mode::Direct;
  uint16_t intervalMs = 120;
  TextBraille::Cell target;
#endif
};

const Snapshot &snapshot();
const char *stateName(State state);
Result validate(const char *text, size_t length);
Result queue(const char *text, size_t length);
Result play();
Result pause();
Result resume();
Result stop();
Result clear();
Result next();
#if BRAILLE_WEB_VERSION == 2
Result setTiming(uint16_t dwellMs, Transition::Mode mode, uint16_t intervalMs);
#else
Result setTiming(uint16_t dwellMs);
#endif
Result manual(const char *text, size_t length);
Result manualCell(uint8_t dots);
void controlLost();
void serialOverride(uint16_t character);
void poll();
} // namespace Playback
