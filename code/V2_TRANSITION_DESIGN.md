# V2 dot sweep

V2 tests whether sequential pin changes suggest a scanning sensation under a
stationary fingertip. The six pins move between their existing raised and
retracted endpoints. The display stays physically stationary.

## Dot order and routing

```text
1  4
2  5
3  6
```

- **Forward sweep** follows 1 → 4 → 2 → 5 → 3 → 6.
- **Reverse sweep** follows 6 → 3 → 5 → 2 → 4 → 1.

The engine uses dot numbers for sweep order and resolves each dot to its
PCA9685 channel through `Config::SERVOS`. For example, `c` has dots 1 and 4
and `u` has dots 1, 3, and 6. In a forward sweep from `c` to `u`, dot 4
retracts, dot 3 raises, and dot 6 raises. Dot 1 stays raised throughout.
The reverse sweep for the same change starts with dot 6, then dot 3,
then dot 4.

## Scheduling

1. Read the target mask from the encoded Braille queue and the last set of
   commanded endpoints from the motion controller. Indicators and multi-cell
   symbols sweep one cell at a time.
2. Compute `previous_mask XOR target_mask`. Visit only changed bits in the
   selected order. Each step sends one calibrated endpoint through
   `Motion::positions()`.
3. Wait the configured interval after each write, including the final write.
   Check the final commanded mask and start the character dwell. Equal masks
   go directly to dwell with no servo write.
4. A sweep begun with unknown endpoints, such as at boot or after serial
   `off`, establishes the next character with one direct six-channel command.
   **Direct** mode uses six-channel commands for every cell and matches V1.
   The Manual test controls also use direct commands.

The scheduler uses `millis()` and runs one sweep step at a time. WebSocket
status includes the intermediate dot mask and the transition target. Pause
holds the dots already commanded and preserves time remaining in the active
phase. Resume continues the phase. Stop drops any pending steps and holds
whichever mask was last commanded, including a partial cell.

| Setting | Default | Range or options |
| --- | --- | --- |
| Transition mode | Direct | Direct, forward sweep, reverse sweep |
| Dot interval | 120 ms | 20–1000 ms |
| Character dwell | 800 ms | 300–3000 ms |

Timing and mode changes take effect when the next cell begins. With three
changed dots and the default timing, the sweep adds 360 ms before the 800 ms
dwell, plus loop and write overhead. The interval and dwell are test parameters.

## Compare V1 and V2 on the bench

1. Follow the [local setup and bench tests](README_LOCAL_WEB_INTERFACE.md).
   Confirm V1 direct behavior with `cucu`, `aa`, and a sample containing
   a space. Observe dot states and command timing.
2. Flash V2. Use **Direct** with the same dwell and repeat the samples.
3. Select **Forward sweep**, set 120 ms and replay `cucu`. Check single-dot
   changes against the order above and use `aa` to check that repeated cells
   cause no additional sweeps once the first `a` is reached.
4. Repeat with **Reverse sweep**. Vary interval and dwell, record the tested
   values, and check that the final masks match those from Direct mode.
5. Pause, resume, stop, and disconnect Wi-Fi during deliberately slow
   transitions. Check that the UI continues to respond, that pause and stop
   hold the partial mask, and that reconnecting requires an explicit Resume.
   Check that V2 manual display and serial `off` still work.
6. After passing the bench checks, record any perceived direction, readability,
   and comfort for each mode. Keep the physical servo power disconnect
   accessible.

## Limitations

- Command timestamps and masks describe software output. SG90 transit time,
  spring return, and mechanical load determine when pins settle.
- Intermediate patterns can resemble different Braille characters. The UI
  shows the target separately while the commanded mask changes.
- A sweep changes time per character depending on the number of changed dots.
  No tactile observations are available yet. Whether users perceive scanning
  or read more effectively remains to be tested.
