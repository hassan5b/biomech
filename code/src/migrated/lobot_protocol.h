#pragma once

#include "config.h"

namespace LobotProtocol {
constexpr uint8_t HEADER = 0x55;
constexpr uint8_t MOVE = 0x03;
constexpr uint8_t BATTERY = 0x0F;
constexpr uint32_t BAUD = 9600;
constexpr uint16_t MAX_MOVE_MS = 30000;
constexpr size_t MAX_MOVE_SIZE = 7 + 3 * Config::CHANNEL_COUNT;

inline void writeWord(uint8_t *bytes, uint16_t value) {
  bytes[0] = static_cast<uint8_t>(value);
  bytes[1] = static_cast<uint8_t>(value >> 8);
}

inline uint16_t readWord(const uint8_t *bytes) {
  return bytes[0] | (static_cast<uint16_t>(bytes[1]) << 8);
}
} // namespace LobotProtocol
