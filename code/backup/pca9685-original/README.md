# ESP32 + PCA9685 serial servo tester

PlatformIO Arduino project for a generic ESP32 Dev Module, with positional servos
on PCA9685 channels **0 through 5** (the printed channel labels).
For an ESP32-S3/C3 or another board, change `board` in `platformio.ini` and the
I2C pins in `src/main.cpp` to match your hardware.

## Wiring

| ESP32 / supply | PCA9685 |
| --- | --- |
| ESP32 3V3 | VCC (logic power) |
| ESP32 GND | GND |
| ESP32 GPIO 21 | SDA |
| ESP32 GPIO 22 | SCL |
| External servo supply positive | V+ (servo power) |
| External supply ground | GND (common with ESP32) |

Use a regulated servo supply at the voltage specified for your servos (often 5 V),
with sufficient current for all connected servos. Do not power the servos from ESP32 3V3.
Connect each servo's signal, positive, and ground to the corresponding S, V+, and
GND pins on channels 0 through 5. If OE is exposed, keep it low to enable outputs.
The default I2C address is `0x40`; address jumpers must match `PCA_ADDRESS`.

## Build, upload, and run

1. Open this folder in VS Code with the PlatformIO extension installed.
2. Run **PlatformIO: Build**, then **PlatformIO: Upload** with the ESP32 connected.
3. Open **PlatformIO: Serial Monitor** at **115200 baud**. Press Enter to send each command.
   If you missed the startup text, type `help` or press the board's reset button.

Equivalent commands from a PlatformIO terminal:

```sh
pio run
pio run --target upload
pio device monitor
```

PlatformIO normally detects the serial port. If needed, set `upload_port` and
`monitor_port` in `platformio.ini` to your actual port, for example `COM5`.
Close the serial monitor before uploading if the port is busy.

## Serial commands

```text
0 90          # Set channel 0 to 90 degrees
1 90          # Set channel 1 to 90 degrees
2 45          # Set channel 2 to 45 degrees
3 90          # Set channel 3 to 90 degrees
4 90          # Set channel 4 to 90 degrees
5 90          # Set channel 5 to 90 degrees
all 90        # Set all six channels to 90 degrees
both 90 120   # Set channel 0 to 90 and channel 1 to 120
status        # Show the last commanded angles
off           # Disable PWM on all six servos
help          # Show available commands
```

Send only the command text before `#`; inline comments are not accepted.
Angles must be whole numbers from 0 to 180. Both angles are validated before
either servo is changed. Commands are lowercase. LF, CR, and CRLF line endings
are accepted. Invalid or oversized commands are rejected without moving servos.

The firmware adds these zero offsets in channel order 0 through 5: **7°, 30°,
0°, 25°, 30°, 10°**. For example, `1 0` sends the pulse for 30°. The resulting
servo angle is capped at 180° to stay within the configured pulse range.

All PCA9685 outputs are disabled at startup; there is no automatic sweep or
centering. Start with `0 90` for one servo or `all 90` for all six, then try small changes. Movement is immediate,
without speed control. `off` removes the holding signal; it does not disconnect power.

The pulse range is **600–2400 microseconds at 50 Hz**, a wider starting range
for SG90 travel calibration. This replaces the previous 1000–2000 microsecond
range, which can give reduced travel. The displayed angles are requested values,
not measured positions; 180 is not a guarantee of 180 degrees of physical travel.
SG90 versions vary in their available travel and pulse endpoints.

After uploading, test one unloaded servo at a time. Start with `0 90`, then
approach 0 and 180 in small angle steps, pausing to observe each movement.
If it buzzes, strains, or stops moving while commands continue toward an endpoint,
send `off` and narrow `MIN_PULSE_US` / `MAX_PULSE_US` in `src/main.cpp` before
retesting. Repeat for each connected channel. Calibrate using your servo specifications and
observed travel; do not force a mechanical stop to obtain 180 degrees.
Continuous-rotation servos interpret these pulses as speed/direction, not position.

References: [PlatformIO ESP32 Dev Module](https://docs.platformio.org/en/stable/boards/espressif32/esp32dev.html)
and [Adafruit PCA9685 library](https://github.com/adafruit/Adafruit-PWM-Servo-Driver-Library).
