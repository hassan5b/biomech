#pragma once

#include <stddef.h>
#include <stdint.h>

namespace TextBraille {
enum class Kind : uint8_t { Text, Raw, Capital, CapitalEnd, Number, Grade1 };

struct Cell {
  Cell(uint16_t character = 0, uint8_t dots = 0, Kind kind = Kind::Text)
      : character(character), dots(dots), kind(kind) {}
  uint16_t character;
  uint8_t dots;
  Kind kind;
};

enum class Error { None, Unsupported, EightDotPattern, InvalidUtf8, TooManyCells };

struct Encoding {
  size_t cells;
  size_t position; // One-based input character, including a single position for CRLF.
  Error error;
};

Encoding encode(const char *text, size_t length, Cell *output, size_t capacity);
Cell rawCell(uint8_t dots);
const char *kindName(Kind kind);
size_t writeUtf8(uint16_t character, char (&label)[4]);
} // namespace TextBraille
