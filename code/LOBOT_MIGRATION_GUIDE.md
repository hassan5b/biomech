# LOBOT migration guide

## Firmware and fallback

The original project was a PlatformIO Arduino sketch for an ESP32 Dev Module. It accepted angles over the 115200 baud USB serial console and drove PCA9685 channels 0–5 over I²C. The workspace contained no Braille lookup table, per-pin travel endpoints, or stored movement sequences. The migrated builds retain the serial angle commands and the offset values from the original source. They add a single-cell UEB alphabet and blank, plus simultaneous and staggered movement commands. The dot-to-servo assignments are provisional until checked on the mechanism.

| PlatformIO environment | Firmware |
| --- | --- |
| `esp32dev-lobot` | Migrated console with the LSC-16 hardware UART driver |
| `esp32dev-lobot-diag` | Separate diagnostic binary with endpoint and mapping commands |
| `esp32dev-pca9685` (default) | Braille display with the calibrated PCA9685 pin layout |
| `esp32dev` | Manual PCA9685 tester with the wider bench-test range |

The manual tester is in `src/main.cpp`. `backup/pca9685-original/` is a standalone source and configuration snapshot made before the migration. Select the driver through the PlatformIO environment. Both migrated drivers implement the interface in `src/migrated/servo_driver.h` and use the same serial console and motion scheduler. The [PCA9685 layout and calibration](README.md) are documented with its commands.

The LOBOT builds use PlatformIO's `espressif32` platform and Arduino-ESP32 `HardwareSerial`. The PCA9685 builds also use Arduino `Wire` and Adafruit PWM Servo Driver Library `^3.0.2`, which brings in Adafruit BusIO. The PCA9685 I²C configuration remains address `0x40`, SDA GPIO21, SCL GPIO22, and 50 Hz PWM.

## Controller identification and UART protocol

The documented match is **Hiwonder LSC-16**, sold as a 16-channel intelligent PWM servo controller. Hiwonder lists a 58 × 42 mm board, micro-USB, and a separate TTL serial header. Match the PCB markings, revision, connector labels and layout against the vendor's photographs and manual before wiring. The workspace did not identify the physical replacement board or its revision. [Hiwonder LSC-16 product page](https://www.hiwonder.com/products/lsc-16) · [LSC-16 user manual](https://wiki.hiwonder.com/projects/16-Channel-Servo-Controller/en/latest/docs/1_User_Manual_formatted.html)

| Item | Manufacturer documentation and firmware setting |
| --- | --- |
| Serial | 9600 baud, 8 data bits, no parity, one stop bit, no flow control |
| Move | Binary `55 55 LEN 03 N Tlo Thi [ID Plo Phi] × N`, with `LEN = 5 + 3 × N` and two additional header bytes on the wire |
| Pulse | PWM position values are in microseconds. Vendor example range is 500–2500 µs. The migrated firmware keeps the original 600–2400 µs envelope and narrows it per servo. |
| Duration | One little-endian millisecond value for the whole packet. The vendor example code bounds values to 0–30,000 ms. This project uses 0 ms to request the legacy immediate update. Verify how your board handles zero and its first move with an oscilloscope. |
| Channels | Physical labels are S0–S15. The vendor example uses ID 1 for connector 1. This project starts with IDs 1–6. Verify each connector, especially if you remap a servo to S0. The vendor's example UART helper excludes ID 0 even though the board has an S0 label. |
| Feedback | Command `0F` reads the controller's reported supply voltage. Move packets have no documented ACK, target readback, or completion report. The board's LED2 and buzzer provide local feedback for received packets and errors. |
| Output release | The published UART protocol documents action-group stop, with no command for releasing PWM outputs. `off` cancels unsent moves on both drivers and releases outputs on the PCA9685. Use the external servo supply switch to release LSC-16-controlled servos. |

[Hiwonder LSC communication protocol](https://wiki.hiwonder.com/projects/16-Channel-Servo-Controller/en/latest/docs/2_Communication_Protocol.html) · [Arduino wiring and channel example](https://wiki.hiwonder.com/projects/16-Channel-Servo-Controller/en/latest/docs/3_Arduino_Development.html) · [STM32 UART settings and PWM units](https://docs.hiwonder.com/projects/16-Channel-Servo-Controller/en/latest/docs/5_STM32_Development.html) · [Raspberry Pi example and duration bounds](https://wiki.hiwonder.com/projects/16-Channel-Servo-Controller/en/latest/docs/6_Raspberry_Pi_Development.html)

A group move sends one packet containing all targets. With `stagger`, the ESP32 queues one packet per channel in ascending logical channel order. The configured start spacing is 120 ms, measured from the previous send. The USB console and link probe stay responsive during the queue. The spacing controls when commands are sent. Check actual servo travel time and current on the bench. PCA9685 group updates use consecutive I²C writes and support the same staggered start schedule.

## Wiring and power

Power down both devices before wiring. Confirm compatibility before joining the UART signals. Hiwonder documents a TTL port and demonstrates using a Raspberry Pi UART, which supports the inference that the documented LSC-16 works with 3.3 V signals. The manufacturer pages reviewed do not state TX output voltage, RX thresholds, or pin direction for the 3.3 V header pin. With the controller powered and the ESP32 RX disconnected, measure the controller TX idle and active high levels against ground. At a 3.3 V supply the ESP32 specifies a high input range of 2.475–3.6 V. Verify that the LSC-16 accepts an ESP32-level TX signal, using a voltage-appropriate translator if either direction requires one. [Hiwonder Raspberry Pi wiring](https://wiki.hiwonder.com/projects/16-Channel-Servo-Controller/en/latest/docs/6_Raspberry_Pi_Development.html#6-1-1-wiring-instruction) · [Espressif ESP32-WROOM-32 GPIO DC characteristics](https://documentation.espressif.com/esp32-wroom-32_datasheet_en.html)

| From | To | Notes |
| --- | --- | --- |
| ESP32 GPIO17 (UART2 TX) | LSC-16 development `RX` | TX to RX. Verify that the board recognizes 3.3 V TX. |
| ESP32 GPIO16 (UART2 RX) | LSC-16 development `TX` | Connect directly only after measuring the LSC-16 output levels. |
| ESP32 GND | LSC-16 development `GND` | Common UART reference. Join the supply negative to this ground through the controller power input. |
| Regulated external 5 V positive | LSC-16 power input `+` | Verify polarity and the voltage on the servo headers before installing SG90s. |
| External 5 V negative | LSC-16 power input `−` | Route servo power return to the external supply. |
| ESP32 USB | ESP32 power and console | Keep the controller header's 3.3 V pin unconnected with both devices separately powered. |
| SG90 signal, positive, ground | Verified servo-output `S`, `+`, `−` pins | Confirm connector polarity, one channel at a time. |

Change `LOBOT_TX_GPIO` and `LOBOT_RX_GPIO` in `platformio.ini` if needed. The diagnostic environment inherits those settings. GPIO16/17 are intended for the generic ESP32-WROOM Dev Module. Verify availability if using a PSRAM-equipped module or a different board. Leave UART0 available for the USB console and upload. [Espressif ESP32 pin and interface documentation](https://documentation.espressif.com/esp32_datasheet_en.html)

Hiwonder rates the LSC-16 input at 5–8.4 V. This project uses the regulated 5 V external supply for the SG90s. Measure the actual servo rail rather than inferring it from the controller input rating. Keep servo power off the ESP32. The measured ~1 A is for the tested setup. Check transient current and voltage droop with all six moving before relying on the supply, wiring, or connector rating. The vendor identifies over-current protection on outputs 0–3 and 12–15. The proposed wiring uses ports with and without that protection. [Hiwonder LSC-16 power and interface specifications](https://wiki.hiwonder.com/projects/16-Channel-Servo-Controller/en/latest/docs/1_User_Manual_formatted.html#1-2-interface-and-power-supply-instruction)

## Channel assignments and calibration

| Serial channel / PCA9685 label | Proposed LSC-16 output | Proposed Braille dot | Legacy zero angle | Legacy zero pulse |
| --- | --- | --- | --- | --- |
| 0 | S1 | 1 (top left) | 7° | 670 µs |
| 1 | S2 | 2 (middle left) | 35° | 950 µs |
| 2 | S3 | 3 (bottom left) | 0° | 600 µs |
| 3 | S4 | 4 (top right) | 60° | 1200 µs |
| 4 | S5 | 5 (middle right) | 40° | 1000 µs |
| 5 | S6 | 6 (bottom right) | 10° | 700 µs |

The offset values above come from the `src/main.cpp` snapshot made for this migration. The archived README lists older values for channels 1, 3 and 4. The conversion uses the original law, `600 + 10 × clamp(angle + zeroOffsetDeg, 0, 180)`, in microseconds. The zero pulse is a reference for an angle command. The raised and retracted values come from separate physical measurements. [Braille Authority dot numbering](https://www.brailleauthority.org/signage/index.html) · [UEB alphabet reference, lessons 1–4](https://www.brailleauthority.org/ueb/NZ%20UEB%20Manual%202011.pdf)

For a quick bench test with the linkage detached, leave both endpoints at zero and use `0 90`, `both 90 45`, or `all 90`. These commands use the original offsets and the 600–2400 µs pulse range. Enter measured endpoints before testing with the linkage attached.

1. Start with the wearable off the body and the servo horns or linkage detached. Keep servo power switched off while changing wiring. Verify the voltage, serial response and startup PWM with the servos unplugged. Confirm the board has no active offline action group and review any stored deviation trims in the vendor tool with the mechanism detached. Use zero deviation for the migrated calibration or account for the actual output waveform during measurement.
2. Use the vendor tool and an analyzer or scope for initial output identification and pulse measurements. If prior working endpoint pulses can be recovered, use them as references. If you only have prior endpoint angles, convert them using the formula above and confirm the new board reproduces the pulses. Measure safe retracted and raised pulses for each SG90 and its linkage, using small controlled adjustments on the bench, away from the travel stops. Record the dot number from the reading side of the cell.
3. Edit `SERVOS` in `src/migrated/config.h`. In each row enter the actual `lobotId`, `dot`, `retractedUs` and `raisedUs`. `raisedUs` can be lower than `retractedUs` when the mechanism reverses travel. `raise`, `retract`, and `braille` require two distinct values within 600–2400 µs for each selected channel. Angle commands use the original range when both entries are zero and clamp to the calibrated interval when both values are valid. A partially entered or invalid pair blocks all moves for that channel. The firmware checks every selected channel before sending a group command.
4. Rebuild and check `calibration` on the diagnostic console. Verify each UART command ID at its physical connector and measure the real PWM from controller power-up, ESP32 reset, and the first and subsequent commands, including any interpolation from a controller-defined starting position. Confirm all relevant output pulses stay within each mechanism's safe travel interval before attaching it. Observe one servo at a time before testing grouped motion.

The LSC-16 controls stored offsets, offline actions, initial PWM and interpolation. The ESP32 sends no move at startup and bounds its own requests. Use the power switch to stop movement or release holding torque during bench testing.

## Upload and functional tests

Close any open serial monitor before uploading. The following commands target the ESP32. Keep the servo supply off during the upload.

```sh
pio run -e esp32dev-lobot-diag
pio run -e esp32dev-lobot-diag -t upload
pio device monitor -e esp32dev-lobot-diag
```

Enter each command as its own line in the 115200 baud monitor. The expected sequence is one output at a time, then grouped movement, then physical dot verification. For the regular firmware, substitute `esp32dev-lobot` in the commands above. For the migrated PCA9685 driver, substitute `esp32dev-pca9685` and use the original I²C wiring.

| Command | Expected result |
| --- | --- |
| `status` | Driver initialized or unavailable, queued writes, last targets and missing endpoint flags |
| `probe` | LSC-16 battery reply in mV or a timeout after about 500 ms. On PCA9685, checks its I²C address. |
| `calibration` | Diagnostic build prints all routing, zero pulses and endpoint values |
| `map`, `map w` | Diagnostic build prints the full alphabet or a single mapping without moving servos. `w` is dots 2, 4, 5, 6. |
| `raise 0`, `retract 0` | Diagnostic build moves only logical channel 0. Repeat separately on channels 1–5. |
| `raise all`, `retract all` | Diagnostic build sends all six endpoints in one move packet |
| `raise all stagger`, `retract all stagger` | Diagnostic build sends one move per channel with 120 ms start spacing |
| `braille a`, `braille w stagger`, `braille z`, `braille blank` | Prints intended dots and moves the six-pin cell. Verify the actual raised pins from the reading side against the lookup. |
| `0 90`, `all 90`, `both 90 45` | Legacy angle syntax. Uses the original pulse range before calibration and clips to measured endpoints once they are set. |
| `off` | Cancels future stagger steps. On LSC-16, the power switch releases the outputs. |

Listen and watch during first tests. Before wearing the unit, check the physical raised/retracted states against `map`, check simultaneous and staggered current draw, and repeat the startup, reset, and power-cycle checks with the unit on the bench.

## Troubleshooting and remaining checks

| Symptom | What to check |
| --- | --- |
| Link probe times out | Board model and power, common ground, crossed TX/RX, pin configuration, TTL voltage levels, and 9600 8N1. A UART initialized message describes the ESP32 peripheral only. |
| Link probe succeeds and a servo stays still | Endpoint configuration, intended physical output and connector polarity, position command bytes, output waveform, power rail and controller LED2. The voltage reply verifies the link. It provides no servo motion feedback. |
| Controller beeps or reports incoming action-group status | Check packets and board revision. Disable or clear unexpected offline/remote actions through the vendor software with the mechanism detached. |
| A pin moves backward or the wrong dot rises | Check physical channel and dot assignment in `SERVOS`, swap the raised/retracted values if their measured labels were reversed, and rerun `raise`/`retract` individually. |
| The servo binds, overshoots, or jumps at startup | Cut external power and detach the linkage. Measure real PWM, stored deviation, startup/first-move behavior and linkage travel before repeating the test. |
| The board resets or browns out under load | Measure voltage at the controller during simultaneous moves, check power and ground connections, and compare simultaneous with staggered draw. |

Hardware verification is pending for the exact board revision, UART logic levels in both directions, S1–S6 routing, rail voltage and current peaks, initial and commanded PWM duration, and the six mechanical endpoints and tactile dot locations. A previous Braille firmware or calibration record, if available, is needed to reproduce project-specific mapping, interfaces and movement timing beyond the contents of this workspace.

## Software validation

All four PlatformIO targets compiled for `esp32dev` with Espressif32 6.10.0 and Arduino-ESP32 2.0.17. Host tests with a simulated console and UART checked startup inactivity, the 26 letter mappings, manufacturer example packet bytes, six-channel packet layout, stagger timing and cancellation, and voltage-reply parsing and timeout. Physical tests remain pending.
