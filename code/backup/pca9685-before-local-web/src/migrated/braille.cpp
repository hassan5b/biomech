#include "braille.h"

#include <Arduino.h>
#include <string.h>

namespace Braille {
bool parse(const char *token, uint8_t &dots) {
  if (strcmp(token, "blank") == 0) {
    dots = 0;
    return true;
  }
  char letter = token[0];
  if (letter >= 'A' && letter <= 'Z') letter += 'a' - 'A';
  if (letter < 'a' || letter > 'z' || token[1] != '\0') return false;
  dots = LETTERS[letter - 'a'];
  return true;
}

void print(const char *label, uint8_t dots) {
  Serial.printf("%s dots:", label);
  if (dots == 0) Serial.print(" none");
  for (uint8_t dot = 1; dot <= 6; ++dot) {
    if (dots & (1u << (dot - 1))) Serial.printf(" %u", dot);
  }
  Serial.println();
}
} // namespace Braille
