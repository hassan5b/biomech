#include "braille.h"
#include "text_braille.h"

#include <array>
#include <cassert>
#include <cstring>
#include <initializer_list>
#include <string>

namespace {
using namespace TextBraille;

void expect(const char *text, std::initializer_list<uint8_t> masks) {
  std::array<Cell, 32> cells;
  const auto result = encode(text, std::strlen(text), cells.data(), cells.size());
  assert(result.error == Error::None && result.cells == masks.size());
  size_t index = 0;
  for (const auto expected : masks) assert(cells[index++].dots == expected);
}
} // namespace

int main() {
  expect("abc", {1, 3, 9});
  expect("A12!", {0x20, 1, 0x3C, 1, 3, 0x16});
  expect("ABc", {0x20, 0x20, 1, 3, 0x20, 4, 9});
  expect("2.50b", {0x3C, 3, 0x32, 0x11, 0x1A, 0x30, 3});
  expect(".5", {0x3C, 0x32, 0x11});
  expect("K.5", {0x20, 5, 0x32, 0x3C, 0x11});
  expect("\t \r\n", {0, 0, 0});
  expect(u8"\u00C9 \u00E7", {0x20, 0x18, 0x0C, 0x11, 0, 0x18, 0x2F, 9});
  expect(u8"\u2026 5\u20AC", {0x32, 0x32, 0x32, 0, 0x3C, 0x11, 8, 0x11});
  expect(u8"\"a\" \u2018a\u2019 don\u2019t", {0x26, 1, 0x34, 0, 0x20, 0x26, 1,
                                              0x20, 0x34, 0, 0x19, 0x15, 0x1D, 4, 0x1E});

  for (char printable = ' '; printable <= '~'; ++printable) {
    const auto result = encode(&printable, 1, nullptr, 8);
    assert(result.error == Error::None && result.cells > 0);
  }
  std::string raw;
  for (uint8_t mask = 0; mask <= Braille::ALL_DOTS; ++mask) {
    char label[4];
    const auto length = writeUtf8(Braille::UNICODE_BASE + mask, label);
    raw.append(label, length);
    Cell cell;
    const auto result = encode(label, length, &cell, 1);
    assert(length == 3);
    assert(result.error == Error::None && result.cells == 1);
    assert(cell.dots == mask && cell.kind == Kind::Raw && cell.character == Braille::UNICODE_BASE + mask);
  }
  raw += raw;
  raw += raw;
  raw += raw;
  assert(encode(raw.data(), raw.size(), nullptr, 512).cells == 512);
  assert(encode(raw.data(), raw.size(), nullptr, 511).error == Error::TooManyCells);

  const auto tooMany = encode("A1", 2, nullptr, 3);
  assert(tooMany.error == Error::TooManyCells && tooMany.position == 2);
  const char unsupported[] = u8"\u00E9\r\n\U0001F600";
  const auto invalid = encode(unsupported, sizeof(unsupported) - 1, nullptr, 32);
  assert(invalid.error == Error::Unsupported && invalid.position == 3);
  const char eightDot[] = u8"b\u2840";
  assert(encode(eightDot, sizeof(eightDot) - 1, nullptr, 32).error == Error::EightDotPattern);
  assert(encode("a\xE2\xA0", 3, nullptr, 32).error == Error::InvalidUtf8);
  assert(encode("\xED\xA0\x80", 3, nullptr, 32).error == Error::InvalidUtf8);
  assert(encode("a\0b", 3, nullptr, 32).position == 2);
}
