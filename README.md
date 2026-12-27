# StickS3 Sound Meter

[简体中文](README.zh-CN.md) · [Flashing a prebuilt image](docs/flashing.md) · [Development](docs/development.md)

A pocket sound level meter for the **M5Stack StickS3**. Set it beside a piano or a speaker and glance at the screen while you play. The same reading can be fine for an afternoon practice session and a cue to turn down the volume at night.

<p align="center">
  <img src="docs/wave.gif" width="580" alt="Four examples at 58, 74, 88 and 104 dB. Two moving waves change from green to amber to red as the reading crosses a threshold.">
</p>

*Four examples drawn by the firmware, with Chinese labels. [Full-size still](docs/display.png)*

The large number shows an estimated A-weighted equivalent level about once a second. The waves below it react quickly enough to show short sounds between readings. Night mode dims the screen and lowers the reminder thresholds. The meter works offline. Optional Wi-Fi only sets the clock.

## Build and flash

Use a StickS3 with **8 MB flash and 8 MB PSRAM**, a USB data cable and [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html). Run these commands from the directory containing `platformio.ini`.

```sh
pio run -e sticks3
pio device list
```

Identify the port by unplugging and reconnecting the device. Replace `PORT` below with that port. **Flashing replaces the bootloader, partition table and application.** Back up anything you need first.

```sh
pio run -e sticks3 -t upload --upload-port PORT
pio device monitor --port PORT --baud 115200
```

The first number appears after a full second of samples. Press **Button A** to cycle through Auto, Day and Night. The upper left shows the active period. Type `HELP` followed by Enter in the serial monitor to check whether Auto is enabled. Close the monitor before flashing again.

## Reading the display

| Mode | Green · 安全 | Amber · 偏高 | Red · 太响 |
| --- | ---: | ---: | ---: |
| Day · 白天 | below 70 | 70–84 | 85 and up |
| Night · 夜晚 | below 45 | 45–54 | 55 and up |

At 58 dBA the reminder is green by day and red at night. The battery percentage turns green on external power. At 20% or less it stays red.

These are practice reminders based on the rounded display value. The screen shows `<10` below 10 and tops out at 120. At low levels, microphone noise can dominate the estimate. Calibrate before comparing readings. The prompts cannot establish hearing safety, noise compliance or how loud it is in another room.

## Calibration

Keep the meter and a reference meter close together, with unobstructed microphones. Use A-weighting on the reference. Leave both in place throughout the comparison. This firmware sets and verifies 0 dB microphone gain after selecting 48 kHz. Recalibrate the offset and noise floor when switching firmware.

1. Start with `RESETCAL`. Play a steady sound at a comfortable level and wait for stable readings.
2. If the reference reads 68.5 dBA, send `CAL 68.5`. Substitute the actual reference value. Check the next few `SPL` lines.
3. Optionally, repeat in a quiet room. If the reference reads 38.0 dBA and the StickS3's `raw` value is higher, send `NOISECAL 38.0`. Otherwise skip this step.
4. Check again with the original sound. `CLEARNOISE` removes only the quiet-room correction.

`raw` is the level before noise-floor subtraction. `leq_dba` is the corrected estimate. `fast` is a snapshot of the quicker response that drives the waves. The correction subtracts sound energy, so a small change near the noise floor can move the result considerably. Calibrate each device individually.

Changing the offset with `CAL` or `OFFSET` moves the saved floor by the same amount. If the adjusted floor would be negative, the meter keeps the previous settings. Use `CLEARNOISE` before recalibrating from scratch. The meter rejects a reference reading taken during digital silence or a window with clipped samples.

## Serial commands

Use 115200 baud and end each command with Enter. Settings survive power loss.

| Command | Effect |
| --- | --- |
| `HELP` | Show commands, mode, microphone, calibration and network status |
| `MODE AUTO`, `MODE DAY`, `MODE NIGHT` | Select a mode without pressing the button |
| `CAL 68.5`, `NOISECAL 38.0` | Calibrate against a reference, then estimate the noise floor |
| `OFFSET 94` | Set the offset and rescale the stored noise floor |
| `CLEARNOISE`, `RESETCAL` | Remove the floor, or restore the default offset and remove the floor |
| `WIFI "Example network" example-pass` | Store a 2.4 GHz network for clock sync |
| `WIFICLEAR` | Stop Wi-Fi and remove this application's network setting |

**Auto mode** uses daytime settings until it has a clock. The default timezone is UTC+8. Day starts at 06:00 and night at 22:00. With a network configured, the meter requests time at boot, then turns Wi-Fi off. An unsuccessful attempt times out after 30 seconds and retries after five minutes. [Change the timezone](docs/development.md#clock).

**Privacy.** Audio is processed in RAM. The firmware does not save or transmit recordings. Network credentials are entered over USB and stored in device flash. It does not print them back. Use a trusted terminal, avoid sharing terminal logs and clear the network before lending the device. `WIFICLEAR` removes the saved setting. It does not securely erase flash history.

## Troubleshooting

- **MIC OFF** means the microphone did not start, its gain could not be verified or recording stopped. The meter retries, waiting up to 30 seconds between attempts. A persistently blocked queue can trigger one automatic restart. Check the hardware if the error persists.
- **Irregular USB timing.** Check that `seq` increases by one and compare device timestamps in `ms`. A single USB transfer can carry two readings.
- **A `clip=1` reading** means at least one sample reached the digital limit. Turn the source down or move the meter farther away and wait for a fresh reading.
- **No serial output** usually calls for checking the data cable and reselecting the USB port after reboot.
- **Night mode at the wrong time** can indicate a manual override, missing sync or a different timezone. Use `MODE NIGHT` for immediate offline operation.

## License

The application code is available under the [MIT License](LICENSE). Fonts and dependencies retain their own [licenses and notices](licenses/README.md).
