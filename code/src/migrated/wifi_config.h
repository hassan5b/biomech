#pragma once

namespace LocalWiFi {
constexpr char SSID[] = "Braille_Display";
constexpr char PASSWORD[] = "braille-local";
static_assert(sizeof(PASSWORD) >= 9 && sizeof(PASSWORD) <= 64,
              "Set a Wi-Fi password between 8 and 63 characters");
} // namespace LocalWiFi
