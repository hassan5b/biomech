#include <Arduino.h>

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, 16, 17);
  delay(2000);
}

void loop() {
  // Channel 1, 1400 us, 1000 ms
  const uint8_t cmd1[] = {
    0x55, 0x55, 0x08, 0x03, 0x01,
    0xE8, 0x03, 0x01, 0x78, 0x05
  };

  Serial2.write(cmd1, sizeof(cmd1));
  Serial.println("Command 1 sent");
  delay(2000);

  // Channel 1, 1600 us, 1000 ms
  const uint8_t cmd2[] = {
    0x55, 0x55, 0x08, 0x03, 0x01,
    0xE8, 0x03, 0x01, 0x40, 0x06
  };

  Serial2.write(cmd2, sizeof(cmd2));
  Serial.println("Command 2 sent");
  delay(2000);
}
