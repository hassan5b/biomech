#include "playback.h"
#include "braille.h"
#include "motion.h"

#include <Arduino.h>
#include <string.h>

namespace Playback {
namespace {
enum class Phase { None, Apply, Sweep, Dwell };

TextBraille::Cell queueCells[QUEUE_LIMIT];
Snapshot current;
Phase phase = Phase::None;
uint32_t deadline = 0;
uint32_t pausedAt = 0;
uint16_t cellDwellMs = 0;
TextBraille::Cell pendingManual;
uint16_t serialLabel = 0;

void changed() { ++current.revision; }

bool active() {
  return current.state == State::Playing || current.state == State::Stepping;
}

Result canMove() {
  if (!Motion::ready()) return {"PCA9685 unavailable. Check wiring and reset."};
  if (Motion::busy()) return {"A serial staggered move is in progress."};
  return {};
}

bool parseLegacyCell(char character, uint8_t &dots) {
  const char label[] = {character, '\0'};
  return Braille::parse(character == ' ' ? "blank" : label, dots);
}

void printCell(const TextBraille::Cell &cell) {
  char label[4];
  TextBraille::writeUtf8(cell.character, label);
  const char *description = label;
  if (cell.character == ' ') description = "blank";
  else if (cell.kind != TextBraille::Kind::Text) description = TextBraille::kindName(cell.kind);
  Braille::print(description, cell.dots);
}

uint16_t lower(uint16_t character) {
  if (character >= 'A' && character <= 'Z') return character + ('a' - 'A');
  return character;
}

void syncDots() {
  uint8_t dots;
  const bool known = Motion::cell(dots);
  if (known != current.dotsKnown || (known && dots != current.dots)) {
    current.dotsKnown = known;
    if (known) current.dots = dots;
    changed();
  }
}

void cancel(State state) {
  phase = Phase::None;
  pendingManual = {};
#if BRAILLE_WEB_VERSION == 2
  current.target = {};
#endif
  current.error = nullptr;
  current.state = state;
  changed();
}

void schedule(size_t index) {
  current.index = index;
  phase = Phase::Apply;
#if BRAILLE_WEB_VERSION == 2
  current.target = {};
#endif
  changed();
}

void failMove() {
  cancel(State::Error);
  current.character = 0;
  current.error = "Servo write failed. Check the PCA9685 link with serial probe.";
}

void showCell(const TextBraille::Cell &cell) {
  printCell(cell);
  current.character = cell.character;
  current.cellKind = cell.kind;
  changed();
}

bool applyCell(const TextBraille::Cell &cell) {
  const bool written = Motion::positions(Config::ALL_CHANNELS, cell.dots, false);
  syncDots();
  if (!written) {
    failMove();
    return false;
  }
  showCell(cell);
  return true;
}

void startDwell() {
  phase = Phase::Dwell;
  deadline = millis() + cellDwellMs;
  if (current.state == State::Stepping) pause();
}

void startCell() {
  const auto &cell = queueCells[current.index - 1];
  cellDwellMs = current.dwellMs;
#if BRAILLE_WEB_VERSION == 2
  if (current.mode != Transition::Mode::Direct && current.dotsKnown) {
    Transition::begin(current.dots, cell.dots, current.mode, current.intervalMs);
    phase = Phase::Sweep;
    current.target = cell;
    current.character = 0;
    changed();
    return;
  }
#endif
  if (applyCell(cell)) startDwell();
}

Result scheduleManual(const TextBraille::Cell &cell) {
  const auto result = canMove();
  if (!result) return result;
  cancel(State::Stopped);
  current.index = 0;
  pendingManual = cell;
  return {};
}
} // namespace

const Snapshot &snapshot() { return current; }

const char *stateName(State state) {
  switch (state) {
    case State::Idle: return "idle";
    case State::Playing: return "playing";
    case State::Paused: return "paused";
    case State::Stepping: return "stepping";
    case State::Stopped: return "stopped";
    case State::Finished: return "finished";
    case State::Error: return "error";
  }
  return "error";
}

Result validate(const char *text, size_t length) {
  if (length > INPUT_BYTE_LIMIT) return {"Text exceeds the input byte limit."};
  const auto result = TextBraille::encode(text, length, nullptr, QUEUE_LIMIT);
  switch (result.error) {
    case TextBraille::Error::None: return {nullptr, 0, result.cells};
    case TextBraille::Error::TooManyCells: return {"Text exceeds the Braille cell limit.", result.position};
    case TextBraille::Error::InvalidUtf8: return {"Invalid UTF-8.", result.position};
    case TextBraille::Error::EightDotPattern: return {"This pattern uses dot 7 or 8. The display has dots 1 through 6.", result.position};
    case TextBraille::Error::Unsupported: return {"Character has no text mapping. Use a six-dot Braille pattern to enter the desired cells.", result.position};
  }
  return {"Could not encode text."};
}

Result queue(const char *text, size_t length) {
  if (active() || current.state == State::Paused) return {"Stop or clear playback before replacing the queue."};
  if (length == 0) return {"Enter text to queue."};
  const auto result = validate(text, length);
  if (!result) return result;
  TextBraille::encode(text, length, queueCells, QUEUE_LIMIT);
  cancel(State::Idle);
  current.index = 0;
  current.total = result.cells;
  return result;
}

Result play() {
  if (current.total == 0) return {"Queue text before starting."};
  if (active() || current.state == State::Paused) return {"Use Resume to continue paused playback."};
  const auto result = canMove();
  if (!result) return result;
  cancel(State::Playing);
  schedule(1);
  return {};
}

Result pause() {
  if (!active()) return {"Playback is not running."};
  pausedAt = millis();
  current.state = State::Paused;
  changed();
  return {};
}

Result resume() {
  if (current.state != State::Paused) return {"Playback is not paused."};
  const auto result = canMove();
  if (!result) return result;
  const uint32_t elapsed = millis() - pausedAt;
#if BRAILLE_WEB_VERSION == 2
  if (phase == Phase::Sweep) Transition::defer(elapsed);
#endif
  if (phase == Phase::Dwell) deadline += elapsed;
  current.state = State::Playing;
  changed();
  return {};
}

Result stop() {
  cancel(State::Stopped);
  return {};
}

Result clear() {
  cancel(State::Idle);
  current.index = 0;
  current.total = 0;
  return {};
}

Result next() {
  if (current.index >= current.total) return {"There is no next Braille cell."};
  const auto result = canMove();
  if (!result) return result;
  if (current.state != State::Playing) current.state = State::Stepping;
  pendingManual = {};
  current.error = nullptr;
  schedule(current.index + 1);
  return {};
}

#if BRAILLE_WEB_VERSION == 2
Result setTiming(uint16_t dwellMs, Transition::Mode mode, uint16_t intervalMs) {
#else
Result setTiming(uint16_t dwellMs) {
#endif
  if (dwellMs < DWELL_MIN_MS || dwellMs > DWELL_MAX_MS) return {"Dwell time is out of range."};
#if BRAILLE_WEB_VERSION == 2
  if (intervalMs < Transition::INTERVAL_MIN_MS || intervalMs > Transition::INTERVAL_MAX_MS) {
    return {"Transition interval is out of range."};
  }
  current.mode = mode;
  current.intervalMs = intervalMs;
#endif
  current.dwellMs = dwellMs;
  changed();
  return {};
}

Result manual(const char *text, size_t length) {
  if (length == 5 && memcmp(text, "blank", 5) == 0) {
    return scheduleManual({' ', 0});
  }
  uint8_t dots = 0;
  if (length != 1 || !parseLegacyCell(text[0], dots)) return {"Select one letter or blank.", 1};
  return scheduleManual({lower(text[0]), dots});
}

Result manualCell(uint8_t dots) {
  if (dots > Braille::ALL_DOTS) return {"Use a six-dot mask from 0 to 63."};
  return scheduleManual(TextBraille::rawCell(dots));
}

void controlLost() {
  if (active()) pause();
  pendingManual = {};
}

void serialOverride(uint16_t character) {
  cancel(State::Stopped);
  current.index = 0;
  current.character = 0;
  serialLabel = lower(character);
}

void poll() {
  syncDots();
  if (serialLabel && !Motion::busy()) {
    const bool raw = serialLabel >= Braille::UNICODE_BASE &&
                     serialLabel <= Braille::UNICODE_BASE + Braille::ALL_DOTS;
    uint8_t expected = 0;
    const bool recognized = raw || (serialLabel <= 0x7F && parseLegacyCell(serialLabel, expected));
    if (raw) expected = serialLabel - Braille::UNICODE_BASE;
    if (current.dotsKnown && recognized && current.dots == expected) {
      current.character = serialLabel;
      current.cellKind = raw ? TextBraille::Kind::Raw : TextBraille::Kind::Text;
      changed();
    }
    serialLabel = 0;
  }
  if (pendingManual.character) {
    const auto cell = pendingManual;
    pendingManual = {};
    applyCell(cell);
  }
  if (!active()) return;
  if (phase == Phase::Dwell) {
    if (static_cast<int32_t>(millis() - deadline) < 0) return;
    if (current.index == current.total) {
      cancel(State::Finished);
      return;
    }
    schedule(current.index + 1);
  }
  if (phase == Phase::Apply) startCell();
#if BRAILLE_WEB_VERSION == 2
  if (phase == Phase::Sweep) {
    const auto step = Transition::poll();
    syncDots();
    if (step == Transition::Step::Failed) failMove();
    if (step == Transition::Step::Complete) {
      if (!current.dotsKnown || current.dots != current.target.dots) {
        failMove();
        return;
      }
      showCell(current.target);
      current.target = {};
      startDwell();
    }
  }
#endif
}
} // namespace Playback
