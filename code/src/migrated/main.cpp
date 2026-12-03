#include "braille.h"
#include "motion.h"
#include "servo_driver.h"

#if BRAILLE_WEB_VERSION
#include "playback.h"
#include "web_server.h"
#endif

#include <Arduino.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#if BRAILLE_DIAGNOSTICS
#include "diagnostics.h"
#endif

namespace {
char line[80];
size_t lineLength = 0;
bool discardLine = false;

void printHelp() {
  Serial.println("Commands (press Enter):");
  Serial.println("  <a-z> | blank                Display a letter or lower all dots");
  Serial.println("  <0..5> <0..180>              Set one channel angle");
  Serial.println("  all 90                       Set all six channel angles");
  Serial.println("  both 90 45                   Set channel 0 and channel 1 angles");
  Serial.println("  braille <a-z|blank> [stagger] Display one Braille cell");
  Serial.println("  dots <1-6 in any order|0>     Display chosen dots (e.g. dots 146) or blank");
  Serial.println("  off                          Cancel pending moves; release outputs on PCA9685");
  Serial.println("  status                       Show driver and last targets");
  Serial.println("  probe                        Check the servo controller link");
  Serial.println("  help                         Show commands");
#if BRAILLE_DIAGNOSTICS
  Diagnostics::printHelp();
#endif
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

void beforeSerialMove(uint16_t character = 0) {
#if BRAILLE_WEB_VERSION
  Playback::serialOverride(character);
#else
  (void)character;
#endif
}

void handleCommand(char *command) {
  char *tokens[3] = {};
  size_t count = 0;
  char *context = nullptr;
  for (char *token = strtok_r(command, " \t", &context); token;
       token = strtok_r(nullptr, " \t", &context)) {
    if (count == sizeof(tokens) / sizeof(tokens[0])) {
      Serial.println("Too many arguments. Type help.");
      return;
    }
    tokens[count++] = token;
  }
  if (count == 0) return;

  const char *verb = tokens[0];
  if (count == 1) {
    if (strcmp(verb, "help") == 0) return printHelp();
    if (strcmp(verb, "status") == 0) return Motion::status();
    if (strcmp(verb, "off") == 0) {
      beforeSerialMove();
      return Motion::off();
    }
    if (strcmp(verb, "probe") == 0) return Motion::probe();
  }

  int first = 0;
  int requested[Config::CHANNEL_COUNT] = {};
  if (count == 2 && verb[0] >= '0' && verb[0] <= '5' && verb[1] == '\0' &&
      parseAngle(tokens[1], first)) {
    const uint8_t channel = verb[0] - '0';
    requested[channel] = first;
    beforeSerialMove();
    return Motion::angles(1u << channel, requested);
  }
  if (count == 2 && strcmp(verb, "all") == 0 && parseAngle(tokens[1], first)) {
    for (auto &angle : requested) angle = first;
    beforeSerialMove();
    return Motion::angles(Config::ALL_CHANNELS, requested);
  }
  if (count == 3 && strcmp(verb, "both") == 0 &&
      parseAngle(tokens[1], requested[0]) && parseAngle(tokens[2], requested[1])) {
    beforeSerialMove();
    return Motion::angles(0x03, requested);
  }

  if (count == 2 && strcmp(verb, "dots") == 0) {
    uint8_t mask = 0;
    if (strcmp(tokens[1], "0") != 0) {
      for (const char *dot = tokens[1]; *dot; ++dot) {
        if (*dot < '1' || *dot > '6' || (mask & (1u << (*dot - '1')))) {
          Serial.println("Use each dot 1-6 at most once, or 0 for blank.");
          return;
        }
        mask |= 1u << (*dot - '1');
      }
    }
    beforeSerialMove(Braille::UNICODE_BASE + mask);
    Braille::print("raw", mask);
    Motion::positions(Config::ALL_CHANNELS, mask, false);
    return;
  }

  const bool stagger = count == 3 && strcmp(tokens[2], "stagger") == 0;
  const char *label = count == 1 ? verb : tokens[1];
  uint8_t dots = 0;
  if ((count == 1 || (strcmp(verb, "braille") == 0 && (count == 2 || stagger))) &&
      Braille::parse(label, dots)) {
    beforeSerialMove(strcmp(label, "blank") == 0 ? ' ' : label[0]);
    Braille::print(label, dots);
    Motion::positions(Config::ALL_CHANNELS, dots, stagger);
    return;
  }
#if BRAILLE_DIAGNOSTICS
  if (Diagnostics::command(tokens, count)) return;
#endif
  Serial.println("Invalid command. Type help.");
}

void readConsole() {
  for (size_t i = 0; i < 80 && Serial.available(); ++i) {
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
}
} // namespace

void setup() {
  Serial.begin(115200);
  Serial.printf("\nESP32 six-servo Braille console | %s\n", ServoDriver::name());
  Motion::begin();
  Motion::status();
  printHelp();
#if BRAILLE_WEB_VERSION
  LocalWeb::begin();
#endif
}

void loop() {
  readConsole();
  Motion::poll();
#if BRAILLE_WEB_VERSION
  LocalWeb::poll();
#endif
  delay(1);
}
