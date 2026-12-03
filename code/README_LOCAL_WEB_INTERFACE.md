# Local Braille web interface

V1 plays text with direct six-channel commands. V2 includes the same direct mode
and adds two experimental dot sweeps. Both use the existing ESP32, PCA9685, and
six SG90 servos. Use V1 for the first bench test.

## Architecture and dependencies

| Component | Location or interface |
| --- | --- |
| Local Wi-Fi | ESP32 access point `Braille_Display` at `192.168.4.1` |
| Website | Arduino `WebServer` on HTTP port 80 serves `data/` from LittleFS |
| Commands and progress | Links2004 WebSockets 2.7.1 on port 81 at `/ws`, with ArduinoJson 7.4.3 |
| Playback | `src/migrated/playback.cpp` runs the bounded queue and timers from the firmware loop |
| Text encoder | `src/migrated/text_braille.cpp` builds the sequence of six-dot cells |
| Actuation | Existing `Motion`, `Braille`, `Config::SERVOS` and Adafruit PCA9685 driver |
| V2 sweep | `src/migrated/transition.cpp`, compiled in the V2 environment |

PlatformIO installs the libraries on the development computer for the first
build. Both web environments pin Espressif32 6.10.0 (Arduino-ESP32 2.0.17).
`WiFi`, `WebServer`, `LittleFS`, and `Wire` are bundled with Arduino-ESP32.
The existing Adafruit PWM Servo Driver dependency remains in place. The browser
loads its HTML, CSS, and JavaScript from the ESP32 and works offline. HTTP
asset requests run in a separate ESP32 task so a slow page load cannot hold the
playback loop. Library references [WebSockets](https://github.com/Links2004/arduinoWebSockets/tree/2.7.1) and [ArduinoJson](https://arduinojson.org/v7/revisions/).

## Build and upload

1. Use the [existing wiring](README.md#wiring). Keep the actuator power switch
   accessible and leave the fingertip out of the mechanism during bench work.
2. Edit `src/migrated/wifi_config.h` to set an 8–63 character Wi-Fi password.
   The development default is `braille-local`. Rebuild and upload the firmware
   after changing credentials.
3. Connect the ESP32 over USB and close any serial monitor before uploading.
   From a PlatformIO terminal in this project directory, run the block for the
   version you want. If needed, append `--upload-port COM5` to both upload
   commands, using the port shown by `pio device list`.

**V1**

```sh
pio run -e esp32dev-braille-v1
pio run -e esp32dev-braille-v1 --target upload
pio run -e esp32dev-braille-v1 --target uploadfs
pio device monitor -e esp32dev-braille-v1
```

**V2**

```sh
pio run -e esp32dev-braille-v2
pio run -e esp32dev-braille-v2 --target upload
pio run -e esp32dev-braille-v2 --target uploadfs
pio device monitor -e esp32dev-braille-v2
```

`uploadfs` builds a LittleFS image from `data/` and writes it to the ESP32
filesystem partition. Run it again after changing any web asset. Both versions
use the same website files. To build an image without writing the ESP32, use
`pio run -e esp32dev-braille-v1 --target buildfs` or the V2 equivalent.

Join the ESP32 Wi-Fi network on your laptop or phone. If the OS reports that the
network has no Internet access, choose to stay connected. Open
`http://192.168.4.1/`. The page reports the ESP32, WebSocket and PCA9685 status,
firmware version, and playback state. Check the 115200-baud serial monitor for
the startup messages and use `probe` to check the PCA9685 link.

## Use the interface

- Type or paste text, or choose a UTF-8 `.txt` file to load into the editor.
  **Queue text** sends it to the ESP32 without starting. **Start text** queues
  the editor contents if needed and starts playback. **Start queue** starts
  the loaded queue from the first cell. **Clear text** clears the editor.
- The ESP32 validates text and reports the number of encoded cells as you type.
  The queue holds 512 Braille cells, including indicators. The first
  unsupported character or the character that crosses the cell limit is
  reported at a one-based Unicode character position. CRLF counts once.
  A rejected submission leaves the loaded queue intact.
- **Pause** freezes the current timer and holds the commanded mask. **Resume**
  continues explicitly. **Next cell** skips to the next encoded cell. When
  playback is paused or stopped, Next displays one cell and waits for
  another command. In a sweep it advances from the selected character, using
  the currently commanded dots as the starting mask.
- **Stop** cancels the sequence and holds position. The loaded text remains
  available to start again. **Clear queue** cancels and empties the queue
  with the current servo signals held. On completion the last mask is held.
- **Manual test** displays a selected letter or blank immediately and cancels
  text playback. In **Choose dots**, select any combination from the physical
  layout. **Display pattern** sends it to the servos immediately. **Insert in
  text** writes the corresponding literal Braille character at the cursor.
  USB serial motion commands likewise cancel browser playback.
  Read-only serial commands such as `status` and `probe` can run without
  cancelling it. The existing serial `off` releases the PWM outputs.
- **Apply timing** sets the dwell for the next cell, from 300 to 3000 ms.
  The initial value is 800 ms. Timing and queue contents are stored in RAM.
- The controlling tab claims control on connection. Other tabs can see
  status and use **Take control** once the controller disconnects. A dropped
  controller connection pauses playback and holds the last commanded mask.
  A Wi-Fi station count check detects loss when no stations remain, and a
  WebSocket ping every 1.5 seconds detects an unresponsive connection with a
  750 ms pong timeout. The browser reconnects automatically. Select **Resume**
  to continue.

### Text and literal Braille

- All printable ASCII is accepted, including English letters, digits,
  punctuation, and common math and programming symbols. Supported non-ASCII
  examples include `é`, `ñ`, `ü`, `ç`, `€`, `£`, `¥`, `°`, `×`, `÷`, `≠`,
  curly quotes, dashes, and ellipses. Accent support uses selected
  precomposed Latin letters. Spaces, tabs, and line breaks produce blank cells.
- Printed text uses uncontracted UEB signs with number and capitalization
  indicators. For example, `A12!` produces six cells
  `⠠⠁⠼⠁⠃⠖`. The encoder covers basic English text and symbols. For specialist
  notation, other languages, or contracted Braille, supply the exact
  Braille cells. [ICEB UEB Rulebook](https://iceb.org/publications/ueb/)
- Each Unicode character U+2800–U+283F plays its exact six-dot pattern,
  including the blank pattern. A pattern with dot 7 or 8 returns an error.
  [Unicode Braille Patterns chart](https://www.unicode.org/Public/UCD/latest/charts/PDF/U2800.pdf)

## WebSocket messages

Connect to `ws://192.168.4.1:81/ws` from the page at
`http://192.168.4.1`. The WebSocket handshake requires that browser origin.
Each command is one JSON text frame. Optional unsigned integer `id` values
are echoed in replies. Accepted commands receive `ack`. Acknowledgment
confirms the request was accepted. Subsequent status reports show the
scheduled operation's results.

| Command type | Other fields | Purpose |
| --- | --- | --- |
| `hello`, `status` | — | Claim available control or query device state |
| `validate_text` | `text` string | Report encoded cell count or a validation error without changing the queue |
| `queue_text` | `text` string | Validate and replace the loaded text while playback is inactive |
| `play`, `pause`, `resume`, `stop`, `clear`, `next` | — | Playback controls |
| `manual_letter` | `character` string | A single ASCII letter or `blank` |
| `manual_cell` | `dots` integer from 0 to 63 | Display a raw six-dot mask |
| `set_settings` | `dwell_ms` integer | Update timing. V2 also accepts `transition_mode` and `transition_ms` |

```json
{"type":"queue_text","id":5,"text":"hello world"}
{"type":"ack","id":5,"command":"queue_text","cells":11}
{"type":"error","id":6,"command":"validate_text","message":"This pattern uses dot 7 or 8. The display has dots 1 through 6.","position":6}
```

The ESP32 pushes full `status` snapshots as playback changes. The important
fields are shown in this V1 example.

```json
{
  "type":"status",
  "connected":true,
  "pca_ready":true,
  "serial_busy":false,
  "version":1,
  "control":true,
  "control_available":false,
  "playback":"playing",
  "current_character":"a",
  "cell_kind":"text",
  "current_index":1,
  "total_cells":11,
  "total_characters":11,
  "dots":1,
  "queue_limit":512,
  "text_byte_limit":2048,
  "dwell_ms":800,
  "dwell_min_ms":300,
  "dwell_max_ms":3000,
  "playback_error":null
}
```

Dot 1 is the least significant bit and dot 6 the highest. A blank gives
`current_character: " "` and `dots: 0`. A null `dots` means a complete
commanded endpoint mask is unavailable, for example at boot or after serial
`off`. Index zero means there is no selected queue cell. Playback counts
include indicators and other multi-cell signs. `total_characters` is retained
as an alias for `total_cells`. `current_character` gives the print symbol or
literal Braille character, and `cell_kind` identifies text, a raw cell, or
an indicator. V2 adds `target_character` and `target_kind` during a sweep
along with the mode, interval, and interval bounds.
The cell visualization reflects commanded endpoints. The mechanism
provides no pin position feedback.

## Bench acceptance tests

Keep the physical power disconnect accessible and verify that the mechanical
travel stops function independently. The browser Stop is a playback command
that holds PWM. Use the physical disconnect to cut actuator power.

| Test | Expected result |
| --- | --- |
| Power on and open the page | No software-commanded servo motion. Wi-Fi joins, PCA9685 reports initialized, and the WebSocket stays connected. |
| Manual `a`, `b`, `c`, Blank | Dots 1, 1+2, 1+4, and none respectively. Compare the fingertip with the screen and the channel mapping in the main README. |
| Queue `abc`, `HELLO WORLD`, and `A12!` | No movement on queueing. Start shows the expected cells with capitalization and number indicators at the configured dwell. A space displays a blank. |
| Load a `.txt` file with line breaks | Text loads locally. Queue or Start sends it. A CRLF line break displays a single blank. |
| Enter `é, 50%`, an emoji, an eight-dot pattern, and 513 lowercase letters | The supported text queues. Unsupported input reports its first invalid position. Oversized input leaves the previous queue loaded. |
| Select dots 1, 4, and 6 | Display sends those dots only. Insert adds `⠩` to the editor and counts as one cell. |
| Start, Pause, Next, Resume, Stop, Clear queue | Verify timing freezes, the selected cell advances, and progress matches. Stop and Clear hold the current pattern. Clear resets the queue count. |
| Disconnect the controlling device while playing | Verify the pins hold after disconnect detection. Rejoin the AP and verify the UI shows Paused. Only Resume continues the sequence. |
| Test from a phone and laptop | Controls fit and respond. A secondary tab receives status while the first tab controls playback. |
| Run USB serial commands | Verify `help`, `status`, `probe`, a letter, `blank`, `braille c stagger`, `0 15`, `all 15`, `both 10 20`, and `off`. Motion commands supersede playback. |

The original baseline, both web builds, the manual tester, and both LittleFS
images built successfully. Host tests used a simulated clock and servo driver
to check normalization, queue boundaries, timing, pause, disconnect, and
serial arbitration. The V2 sweep passed every source and target six-bit mask
in both directions. Chromium exercised the desktop and phone-width UI against
a simulated WebSocket connection.

V1 firmware and LittleFS flashed successfully over COM10. USB logs confirmed
access point startup, PCA9685 initialization and acknowledgment at `0x40`,
all six outputs off at boot, and the expected serial command targets.
Physical pin travel, live browser playback, and tactile performance still
need independent bench observations.

## Troubleshooting and rollback

| Symptom | Check |
| --- | --- |
| No Wi-Fi network | Check that V1 or V2 was uploaded. Reset the board and check the serial log for AP startup. |
| Page reports missing website assets | Upload LittleFS with `--target uploadfs`, then reload the page. |
| Page loads but WebSocket is offline | Use the exact HTTP address above, stay on the ESP32 network, and close excess tabs. Check that port 81 is reachable from the client. |
| Another tab has control | Close the controlling tab, wait for disconnect, then use **Take control**. |
| PCA9685 is unavailable | Check GPIO 21/22, logic power, common ground, and address `0x40`. Run serial `probe` and reset after correcting the connection. |
| PCA9685 is initialized, but pins do not move | Check the separate servo supply, common ground, OE, channel wiring, and mechanical travel. Initialization and target reporting cannot verify physical movement. |

To return to the serial-only firmware, use
`pio run -e esp32dev-pca9685 --target upload`. For the exact pre-change source
and binaries, see [the baseline backup](backup/pca9685-before-local-web/BASELINE_BUILD.txt).
You can open that backup directory as a standalone PlatformIO project and
upload its `esp32dev-pca9685` build. The manual tester remains available as
`esp32dev`.
