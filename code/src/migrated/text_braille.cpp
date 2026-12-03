#include "text_braille.h"
#include "braille.h"

namespace TextBraille {
namespace {
constexpr uint8_t mask(unsigned dots) {
  return dots ? (1u << (dots % 10 - 1)) | mask(dots / 10) : 0;
}

struct Sign {
  uint16_t character;
  unsigned dots[4];
};

// Print signs from the UEB Rulebook, sections 3 and 7 and Appendix 3.
// Each decimal group lists the raised dots in one cell.
constexpr Sign SIGNS[] = {
    {'!', {235}},           {'"', {6, 2356}},       {'#', {456, 1456}},
    {'$', {4, 234}},         {'%', {46, 356}},       {'&', {4, 12346}},
    {'\'', {3}},            {'(', {5, 126}},        {')', {5, 345}},
    {'*', {5, 35}},         {'+', {5, 235}},        {',', {2}},
    {'-', {36}},            {'.', {256}},           {'/', {456, 34}},
    {':', {25}},            {';', {23}},            {'<', {4, 126}},
    {'=', {5, 2356}},       {'>', {4, 345}},         {'?', {236}},
    {'@', {4, 1}},          {'[', {46, 126}},        {'\\', {456, 16}},
    {']', {46, 345}},       {'^', {4, 26}},         {'_', {46, 36}},
    {'\x60', {46, 16}},     {'{', {456, 126}},       {'|', {456, 1256}},
    {'}', {456, 345}},      {'~', {4, 35}},
    {0x00A2, {4, 14}},      {0x00A3, {4, 123}},     {0x00A5, {4, 13456}}, // ¢ £ ¥
    {0x00A9, {45, 14}},     {0x00AE, {45, 1235}},   {0x00B0, {45, 245}}, // © ® °
    {0x00D7, {5, 236}},     {0x00F7, {5, 34}},      {0x2013, {6, 36}}, // × ÷ –
    {0x2014, {5, 6, 36}},   {0x2018, {6, 236}},     {0x2019, {6, 356}}, // — ‘ ’
    {0x201C, {236}},        {0x201D, {356}},         {0x2022, {456, 256}}, // “ ” •
    {0x2026, {256, 256, 256}}, {0x20AC, {4, 15}},   {0x2122, {45, 2345}}, // … € ™
    {0x2212, {5, 36}},      {0x2260, {5, 2356, 4, 156}}, // − ≠
};

struct Accent {
  uint16_t lower;
  char base;
  unsigned rootDots;
};

// Common precomposed Latin letters use a dot-45 modifier plus its root.
constexpr Accent ACCENTS[] = {
    {0xE0, 'a', 16},    {0xE1, 'a', 34},    {0xE2, 'a', 146},
    {0xE3, 'a', 12456}, {0xE4, 'a', 25},    {0xE5, 'a', 1246},
    {0xE7, 'c', 12346}, {0xE8, 'e', 16},    {0xE9, 'e', 34},
    {0xEA, 'e', 146},   {0xEB, 'e', 25},    {0xEC, 'i', 16},
    {0xED, 'i', 34},    {0xEE, 'i', 146},   {0xEF, 'i', 25},
    {0xF1, 'n', 12456}, {0xF2, 'o', 16},    {0xF3, 'o', 34},
    {0xF4, 'o', 146},   {0xF5, 'o', 12456}, {0xF6, 'o', 25},
    {0xF9, 'u', 16},    {0xFA, 'u', 34},    {0xFB, 'u', 146},
    {0xFC, 'u', 25},    {0xFD, 'y', 34},    {0xFF, 'y', 25},
};

struct Letter {
  char base;
  unsigned modifier;
  bool upper;
};

Letter letterFor(uint32_t code) {
  if (code >= 'a' && code <= 'z') return {static_cast<char>(code), 0, false};
  if (code >= 'A' && code <= 'Z') return {static_cast<char>(code + 'a' - 'A'), 0, true};
  if (code >= 0xC0 && code <= 0xFF) {
    for (const auto &accent : ACCENTS) {
      if (code == accent.lower) return {accent.base, accent.rootDots, false};
      if (accent.lower != 0xFF && code == accent.lower - 0x20u) {
        return {accent.base, accent.rootDots, true};
      }
    }
  }
  if (code == 0x0178) return {'y', 25, true};
  return {};
}

// Invalid and overlong UTF-8 must never be mistaken for a supported symbol.
constexpr uint32_t INVALID = 0xFFFFFFFF;

uint32_t readUtf8(const char *text, size_t length, size_t &at) {
  if (at >= length) return INVALID;
  const uint8_t first = text[at++];
  if (first < 0x80) return first;
  if (first < 0xC2 || first >= 0xF5) return INVALID;
  const unsigned tail = first < 0xE0 ? 1 : (first < 0xF0 ? 2 : 3);
  if (tail > length - at) return INVALID;
  uint32_t value = first & (0x7F >> (tail + 1));
  for (unsigned i = 0; i < tail; ++i) {
    const uint8_t next = text[at++];
    if ((next & 0xC0) != 0x80) return INVALID;
    value = (value << 6) | (next & 0x3F);
  }
  if ((tail == 2 && value < 0x800) || (tail == 3 && value < 0x10000) ||
      (value >= 0xD800 && value <= 0xDFFF) || value > 0x10FFFF) return INVALID;
  return value;
}

bool digit(uint32_t code) { return code >= '0' && code <= '9'; }

bool blank(uint32_t code) {
  return code == ' ' || code == '\t' || code == '\r' || code == '\n' || code == 0x00A0;
}

struct Writer {
  Cell *output;
  size_t capacity;
  size_t count;

  void add(Cell cell) {
    if (output && count < capacity) output[count] = cell;
    ++count;
  }

  void sign(uint16_t character, unsigned dots, Kind kind = Kind::Text) {
    add({character, mask(dots), kind});
  }
};
} // namespace

Cell rawCell(uint8_t dots) { return {static_cast<uint16_t>(Braille::UNICODE_BASE + dots), dots, Kind::Raw}; }

Encoding encode(const char *text, size_t length, Cell *output, size_t capacity) {
  Writer writer{output, capacity, 0};
  bool numeric = false;
  bool capsWord = false;
  bool straightQuoteOpen = false;
  bool singleQuoteOpen = false;
  uint32_t previous = INVALID;
  size_t position = 0;
  size_t at = 0;
  while (at < length) {
    ++position;
    const uint32_t code = readUtf8(text, length, at);
    if (code == INVALID) return {writer.count, position, Error::InvalidUtf8};
    if (code == '\r' && at < length && text[at] == '\n') ++at;
    size_t afterNext = at;
    const uint32_t next = readUtf8(text, length, afterNext);
    const auto letter = letterFor(code);
    const auto label = static_cast<uint16_t>(code);
    if (letter.base) {
      if (!letter.upper && capsWord) {
        writer.sign(label, 6, Kind::CapitalEnd);
        writer.sign(label, 3, Kind::CapitalEnd);
        capsWord = false;
      }
      if (letter.upper && !capsWord) {
        writer.sign(label, 6, Kind::Capital);
        capsWord = letterFor(next).upper;
        if (capsWord) writer.sign(label, 6, Kind::Capital);
      } else if (numeric && !letter.upper && !letter.modifier && letter.base <= 'j') {
        writer.sign(label, 56, Kind::Grade1);
      }
      if (letter.modifier) {
        writer.sign(label, 45);
        writer.sign(label, letter.modifier);
      }
      writer.add({label, Braille::LETTERS[letter.base - 'a']});
      numeric = false;
    } else if (digit(code)) {
      if (!numeric) writer.sign(label, 3456, Kind::Number);
      writer.add({label, Braille::LETTERS[(code - '0' + 9) % 10]});
      numeric = true;
      capsWord = false;
    } else if (blank(code)) {
      writer.add({' ', 0});
      numeric = capsWord = false;
    } else if (code >= Braille::UNICODE_BASE && code <= Braille::UNICODE_BASE + Braille::ALL_DOTS) {
      writer.add(rawCell(static_cast<uint8_t>(code - Braille::UNICODE_BASE)));
      numeric = capsWord = false;
    } else if (code > Braille::UNICODE_BASE + Braille::ALL_DOTS && code <= Braille::UNICODE_BASE + 0xFF) {
      return {writer.count, position, Error::EightDotPattern};
    } else {
      const Sign *found = nullptr;
      for (const auto &sign : SIGNS) {
        if (code == sign.character) {
          found = &sign;
          break;
        }
      }
      if (!found) return {writer.count, position, Error::Unsupported};
      const bool startDecimal = !numeric && code == '.' && digit(next) &&
                                (previous == INVALID || blank(previous) || previous == '(' ||
                                 previous == '+' || previous == '-' || previous == '=');
      if (startDecimal) writer.sign(label, 3456, Kind::Number);
      if (code == '?' && (previous == INVALID || blank(previous) || previous == '-' ||
                          previous == 0x2013 || previous == 0x2014 || previous == '(' ||
                          previous == '[' || previous == '{')) writer.sign(label, 56, Kind::Grade1);
      if (code == '"' && (straightQuoteOpen || letterFor(next).base || digit(next))) {
        writer.sign(label, straightQuoteOpen ? 356 : 236);
        straightQuoteOpen = !straightQuoteOpen;
      } else if (code == 0x2019 && (!singleQuoteOpen || (letterFor(previous).base && letterFor(next).base))) {
        writer.sign(label, 3);
      } else {
        for (const auto dots : found->dots) {
          if (dots) writer.sign(label, dots);
        }
        if (code == 0x2018) singleQuoteOpen = true;
        if (code == 0x2019) singleQuoteOpen = false;
      }
      numeric = startDecimal || (numeric && (code == '.' || code == ','));
      capsWord = false;
    }
    if (writer.count > capacity) return {writer.count, position, Error::TooManyCells};
    previous = code;
  }
  return {writer.count, 0, Error::None};
}

const char *kindName(Kind kind) {
  switch (kind) {
    case Kind::Raw: return "raw";
    case Kind::Capital: return "capital";
    case Kind::CapitalEnd: return "capital_end";
    case Kind::Number: return "number";
    case Kind::Grade1: return "grade1";
    case Kind::Text: return "text";
  }
  return "text";
}

size_t writeUtf8(uint16_t character, char (&label)[4]) {
  size_t length = 0;
  if (character < 0x80) {
    label[length++] = static_cast<char>(character);
  } else {
    if (character >= 0x800) {
      label[length++] = static_cast<char>(0xE0 | (character >> 12));
      label[length++] = static_cast<char>(0x80 | ((character >> 6) & 0x3F));
    } else {
      label[length++] = static_cast<char>(0xC0 | (character >> 6));
    }
    label[length++] = static_cast<char>(0x80 | (character & 0x3F));
  }
  label[length] = '\0';
  return length;
}
} // namespace TextBraille
