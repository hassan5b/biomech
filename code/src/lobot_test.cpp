#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/uart.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>
#include <string.h>

#include "migrated/lobot_protocol.h"
#include "migrated/servo_driver.h"

namespace {
constexpr uint8_t SERVO_ID = 1;
constexpr uint16_t MOVE_MS = 1000;
constexpr uint32_t STEP_MS = 2000;
bool uartReady = false;
bool secondMovePending = false;
uint32_t firstMoveAt = 0;

void printHelp() {
  Serial.println("p = read controller voltage, t = check TX pin with voltage probe");
  Serial.println("m = move S1 to 1400 then 1600 us once");
}

void checkTxPin() {
  constexpr uart_port_t monitor = UART_NUM_1;
  uart_config_t config = {};
  config.baud_rate = LobotProtocol::BAUD;
  config.data_bits = UART_DATA_8_BITS;
  config.parity = UART_PARITY_DISABLE;
  config.stop_bits = UART_STOP_BITS_1;
  config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  config.source_clk = UART_SCLK_APB;
  if (uart_param_config(monitor, &config) != ESP_OK ||
      uart_driver_install(monitor, 256, 0, 0, nullptr, 0) != ESP_OK) {
    Serial.println("Could not initialize the TX pin monitor.");
    return;
  }

  // Sample the pad with UART1 RX while UART2 continues driving it.
  gpio_iomux_in(LOBOT_TX_GPIO, U1RXD_IN_IDX);
  esp_rom_gpio_connect_in_signal(LOBOT_TX_GPIO, U1RXD_IN_IDX, false);
  uart_flush_input(monitor);

  const uint8_t expected[] = {LobotProtocol::HEADER, LobotProtocol::HEADER, 2,
                              LobotProtocol::BATTERY};
  uint8_t sample[sizeof(expected)] = {};
  ServoDriver::probe();
  const int received = uart_read_bytes(monitor, sample, sizeof(sample), pdMS_TO_TICKS(50));
  uart_driver_delete(monitor);

  Serial.printf("GPIO%d TX pin readback (%d/%u bytes):", LOBOT_TX_GPIO, received,
                static_cast<unsigned>(sizeof(sample)));
  for (int i = 0; i < received; ++i) {
    Serial.printf(" %02X", static_cast<unsigned>(sample[i]));
  }
  const bool matches = received == static_cast<int>(sizeof(expected)) &&
                       memcmp(sample, expected, sizeof(expected)) == 0;
  Serial.println(matches ? " [matches voltage request]" : " [voltage request did not match]");
}

bool moveServo(uint16_t position) {
  using namespace LobotProtocol;
  uint8_t packet[] = {HEADER, HEADER, 8, MOVE, 1, 0, 0, SERVO_ID, 0, 0};
  writeWord(packet + 5, MOVE_MS);
  writeWord(packet + 8, position);

  const size_t written = Serial2.write(packet, sizeof(packet));
  Serial.printf("UART2 wrote %u/%u bytes for S1 at %u us:",
                static_cast<unsigned>(written), static_cast<unsigned>(sizeof(packet)),
                static_cast<unsigned>(position));
  for (size_t i = 0; i < written; ++i) {
    Serial.printf(" %02X", static_cast<unsigned>(packet[i]));
  }
  Serial.println();
  return written == sizeof(packet);
}
}

void setup() {
  Serial.begin(115200);
  uartReady = ServoDriver::begin();
  Serial.printf("LSC-16 bench test. UART2 %s at 9600 8N1, RX GPIO%d, TX GPIO%d.\n",
                uartReady ? "ready" : "failed to initialize", LOBOT_RX_GPIO, LOBOT_TX_GPIO);
  printHelp();
}

void loop() {
  if (!uartReady) return;
  ServoDriver::poll();

  if (secondMovePending && millis() - firstMoveAt >= STEP_MS) {
    secondMovePending = false;
    moveServo(1600);
  }

  switch (Serial.read()) {
    case 'p':
      ServoDriver::probe();
      break;
    case 't':
      checkTxPin();
      break;
    case 'm':
      if (!secondMovePending && moveServo(1400)) {
        firstMoveAt = millis();
        secondMovePending = true;
      }
      break;
    case '?':
      printHelp();
      break;
  }
}
