# ESP32 + PCA9685 Braille display

| PlatformIO environment | Use |
| --- | --- |
| `esp32dev-braille-v1` | Offline browser interface with direct Braille playback |
| `esp32dev-braille-v2` | Same interface with optional forward and reverse dot sweeps |
| `esp32dev-pca9685` | Default serial-only Braille console |
| `esp32dev` | Standalone manual PCA9685 servo tester |

For either web build, upload the firmware and the LittleFS website. Join
`Braille_Display` and open `http://192.168.4.1/`. See the
[local web setup and bench tests](README_LOCAL_WEB_INTERFACE.md) and the
[V2 transition design](V2_TRANSITION_DESIGN.md).

Both web versions accept English letters, digits, printable ASCII symbols,
selected accented Latin letters and Unicode symbols, and all 64 six-dot
Braille patterns. Use **Choose dots** to display a pattern immediately or
insert it into the text. Uppercase letters and numbers add indicator cells.

PlatformIO Arduino project for a generic ESP32 Dev Module, with positional servos
on PCA9685 channels **0 through 5** (the printed channel labels).
For an ESP32-S3/C3 or another board, change `board` in `platformio.ini` and the
I2C pins in `src/migrated/servo_driver.cpp` to match your hardware.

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

## Build, upload, and run the serial console

1. Open this folder in VS Code with the PlatformIO extension installed.
2. Select the `esp32dev-pca9685` environment, then run **PlatformIO: Build** and **PlatformIO: Upload** with the ESP32 connected.
3. Open **PlatformIO: Serial Monitor** at **115200 baud**. Press Enter to send each command.
   If you missed the startup text, type `help` or press the board's reset button.

Equivalent commands from a PlatformIO terminal:

```sh
pio run -e esp32dev-pca9685
pio run -e esp32dev-pca9685 --target upload
pio device monitor -e esp32dev-pca9685
```

PlatformIO normally detects the serial port. If needed, set `upload_port` and
`monitor_port` in `platformio.ini` to your actual port, for example `COM5`.
Close the serial monitor before uploading if the port is busy.

## Serial commands

```text
a                 # Display a, raising only the top-left dot
blank             # Lower all six dots
braille w stagger # Display w with staggered servo writes
dots 146          # Display the cell with dots 1, 4, and 6 raised
0 15              # Set channel 0 to 15 degrees
all 15            # Set all six channels to 15 degrees
both 10 20        # Set channel 0 to 10 degrees and channel 1 to 20 degrees
status            # Show the last targets
probe             # Check the PCA9685 connection
off               # Disable PWM on all six servos
help              # Show available commands
```

Send the command text before `#` and press Enter. Letters `a` through `z` each
display one cell. Uppercase input displays the corresponding lowercase pattern.
Each letter updates all six pins. Numeric commands accept whole angles from
0 to 180 and cap each channel to its configured raised and down positions.
The console accepts LF, CR, and CRLF line endings.
The serial `dots` command accepts any combination of distinct dots 1 through 6.
Use `dots 0` for blank.

The zero offsets for channels 0 through 5 are **5°, 0°, 30°, 5°, 50°, 30°**.
The firmware uses the calibrated `0°` command on each channel as its raised
position and applies the channel offset to both endpoints.

For the down position, enter **35°** on channels **0–3**, **55°** on channel
**4**, and **50°** on channel **5**. Enter each channel and its angle as a
separate serial command.

The physical pin layout uses these PCA9685 channel numbers.

| Row | Left channel | Right channel |
| --- | --- | --- |
| Top | 3 | 1 |
| Middle | 5 | 2 |
| Bottom | 4 | 0 |

All PCA9685 outputs are disabled at startup. `off` removes the holding signal.

The pulse range is **600–2400 microseconds at 50 Hz**, a wider starting range
for SG90 travel calibration. This replaces the previous 1000–2000 microsecond
range, which can give reduced travel. The displayed angles are requested values,
not measured positions; 180 is not a guarantee of 180 degrees of physical travel.
SG90 versions vary in their available travel and pulse endpoints.

The PCA9685 Braille calibration is in `src/migrated/config.h`. Use the `esp32dev`
manual tester to find new travel limits before changing the Braille endpoints.

References: [PlatformIO ESP32 Dev Module](https://docs.platformio.org/en/stable/boards/espressif32/esp32dev.html)
and [Adafruit PCA9685 library](https://github.com/adafruit/Adafruit-PWM-Servo-Driver-Library).
