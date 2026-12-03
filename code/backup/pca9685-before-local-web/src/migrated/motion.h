#pragma once

#include "config.h"

namespace Motion {
void begin();
void poll();
void angles(uint8_t channels, const int (&requested)[Config::CHANNEL_COUNT]);
void positions(uint8_t channels, uint8_t raisedDots, bool stagger);
void off();
void status();
void probe();
} // namespace Motion
