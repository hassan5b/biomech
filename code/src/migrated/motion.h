#pragma once

#include "config.h"

namespace Motion {
void begin();
bool poll();
void angles(uint8_t channels, const int (&requested)[Config::CHANNEL_COUNT]);
bool positions(uint8_t channels, uint8_t raisedDots, bool stagger);
bool ready();
bool busy();
bool cell(uint8_t &raisedDots);
void off();
void status();
void probe();
} // namespace Motion
