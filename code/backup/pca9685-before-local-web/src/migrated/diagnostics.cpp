#include "diagnostics.h"
#include "braille.h"
#include "motion.h"

#include <Arduino.h>
#include <string.h>

namespace Diagnostics {
void printHelp() {
  Serial.println("  raise|retract <0..5>           Move one channel to a named endpoint");
  Serial.println("  raise|retract all [stagger]    Move all six channels to named endpoints");
  Serial.println("  map [a-z|blank]                Print expected dots without movement");
  Serial.println("  calibration                   Show channel routing, zero pulses and endpoints");
}

bool command(char *const *tokens, size_t count) {
  const char *verb = tokens[0];
  if (count == 1 && strcmp(verb, "calibration") == 0) {
    for (uint8_t i = 0; i < Config::CHANNEL_COUNT; ++i) {
      const auto &servo = Config::SERVOS[i];
      Serial.printf("Channel %u / LOBOT ID %u / dot %u: zero %d deg (%u us), retracted %u us, raised %u us%s\n",
                    i, servo.lobotId, servo.dot, servo.zeroOffsetDeg, Config::anglePulse(servo, 0),
                    servo.retractedUs, servo.raisedUs,
                    Config::hasEndpoints(servo) ? "" : " [endpoints unset or invalid]");
    }
    return true;
  }
  if (strcmp(verb, "map") == 0) {
    uint8_t dots = 0;
    if (count == 1) {
      for (char letter = 'a'; letter <= 'z'; ++letter) {
        const char label[] = {letter, '\0'};
        Braille::print(label, Braille::LETTERS[letter - 'a']);
      }
      Braille::print("blank", 0);
    } else if (count == 2 && Braille::parse(tokens[1], dots)) {
      Braille::print(tokens[1], dots);
    } else {
      Serial.println("Use map [a-z|blank].");
    }
    return true;
  }
  const bool raise = strcmp(verb, "raise") == 0;
  if (!raise && strcmp(verb, "retract") != 0) return false;
  const uint8_t dots = raise ? Braille::ALL_DOTS : 0;
  if ((count == 2 || (count == 3 && strcmp(tokens[2], "stagger") == 0)) &&
      strcmp(tokens[1], "all") == 0) {
    Motion::positions(Config::ALL_CHANNELS, dots, count == 3);
  } else if (count == 2 && tokens[1][0] >= '0' && tokens[1][0] <= '5' && tokens[1][1] == '\0') {
    Motion::positions(1u << (tokens[1][0] - '0'), dots, false);
  } else {
    Serial.println("Use raise|retract <0..5> or raise|retract all [stagger].");
  }
  return true;
}
} // namespace Diagnostics
