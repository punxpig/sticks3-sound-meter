# Development

[English guide](../README.md) · [中文使用说明](../README.zh-CN.md)

## Code map

The hardware entry point is [src/main.cpp](../src/main.cpp). It submits microphone buffers, handles controls, saves settings and sends changed RGB565 regions to the display. The board definition lives in [boards](../boards/sticks3_n8r8.json). [platformio.ini](../platformio.ini) pins the platform and the two M5Stack libraries.

| Component | What to change |
| --- | --- |
| [level_meter.cpp](../src/level_meter.cpp) | A-weighting, equivalent level, fast response and calibration |
| [screen.cpp](../src/screen.cpp), [battery.h](../src/battery.h) | Color thresholds, text placement, battery median and low-battery indicator |
| [display.h](../src/display.h), [wave.cpp](../src/wave.cpp) | Panel refresh, animation timing, amplitude and color transitions |
| [commands.cpp](../src/commands.cpp) | USB line framing and validation |
| [period.h](../src/period.h) | Day and night schedule, button cycle |
| [network_clock.cpp](../src/network_clock.cpp), [sync_policy.h](../src/sync_policy.h) | Network storage, time sync, retry and power management |

## Host tests

Python 3 and a C++17 compiler are enough. No board, fonts or PlatformIO packages are needed.

```sh
python3 tools/test.py
python3 tools/test.py --sanitize
```

The optional second command enables AddressSanitizer and UndefinedBehaviorSanitizer. Set `CXX` to select another compiler. Run `pio run -e sticks3` for the ESP32-S3 build. The [CI workflow](../.github/workflows/check.yml) runs the host tests and builds the target.

## Measurement

Use a mono, signed 16-bit PCM stream at 48 kHz. The input circuit sets the ES8311 ADC volume to 0 dB after the driver has selected its sample rate. A failed readback disables measurement. Three 1,024-sample buffers allow the driver to hold two while the oldest completed buffer is processed.

Each frame is centered before filtering. Four high-pass and two low-pass sections approximate A-weighting. The filter retains its state across frames. A window closes at the first complete frame that reaches 48,000 samples. With 1,024-sample frames, this is 47 frames or 48,128 samples (about 1.003 seconds). The one-second mean square is converted to dBFS, then a per-device offset is added. The initial 94 dB offset is a starting estimate. Keep placement, microphone direction and gain consistent after calibration.

Noise correction subtracts estimated noise power from total power. When total power is at or below the estimated floor the serial estimate falls back to zero. The display and the animation envelope are limited to 30–120. The serial `leq_dba` value keeps the corrected estimate. Test signals check relative response and arithmetic. Absolute accuracy depends on calibration, signal spectrum and the hardware.

## Display

Each 1,024-sample frame also yields a level for the animation. The meter smooths this value with a factor of 0.45 on the way up and 0.16 on the way down. The `fast` serial field reports the current value when a window closes. It describes this animation envelope, without claiming a standardized time weighting.

The upper 172 rows change when the displayed reading, battery, period or microphone state changes. The bottom 68 rows draw two waves at intervals of at least 50 ms. Their height and speed track the envelope. Their colors follow the reminder thresholds, so a transient can lift the waves without changing the number or the color. The CPU runs at 80 MHz. Backlight settings are 150 by day and 80 at night.

## Clock

The default is UTC+8 with no daylight saving. To use another fixed offset, edit `kUtcOffsetSeconds` in [network_clock.cpp](../src/network_clock.cpp) and rebuild. Auto mode switches at 06:00 and 22:00 local time. Until sync succeeds it uses the daytime profile. A configured unit contacts the NTP servers listed in that file on startup or after the network is changed. It stops the radio after a successful sync and uses the local clock until restart.

The SSID accepts 1–32 bytes. Enclose a name containing spaces in double quotes. Within quotes escape a double quote as `\"` and a backslash as `\\`. Use a single space between the SSID and password. Subsequent spaces are part of the password. A maximum of 64 bytes is accepted by the parser. A saved setting does not guarantee the access point will accept it.

## Preview

The generated [glyph masks](../src/glyphs.inc) are checked in. No font download is required to compile the firmware. The optional preview tool uses Pillow and the same C++ renderer as the device.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install Pillow==12.2.0
.venv/bin/python tools/preview.py
.venv/bin/python tools/preview.py --output docs/wave.gif
.venv/bin/python tools/preview.py --db 58 --output comparison.png
```

The default scenes show 58, 74, 88 and 104 dB. Use `--db` to compare day and night at the same level. Previews show the pixel data before the hardware backlight is applied.

To change labels, edit [tools/glyphs.py](../tools/glyphs.py). Download [Noto Sans SC from Google Fonts](https://raw.githubusercontent.com/google/fonts/a85815a42757630ce188fdad368c2dfc444d4773/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf) and [Nunito from Google Fonts](https://raw.githubusercontent.com/google/fonts/8b0a1d0f5983c89bc2b93f1b5fb55f9e252744b5/ofl/nunito/Nunito%5Bwght%5D.ttf). Save them outside the project as `NotoSansSC.ttf` and `Nunito.ttf`. The generator checks both files against pinned SHA-256 digests. The reference masks use Pillow 12.2.0 with FreeType 2.14.3. Rasterization can differ between versions.

```sh
.venv/bin/python tools/glyphs.py ../NotoSansSC.ttf ../Nunito.ttf
.venv/bin/python tools/preview.py
.venv/bin/python tools/preview.py --output docs/wave.gif
python3 tools/test.py
pio run -e sticks3
```

## On-device checks

1. Start without Wi-Fi. Confirm that a number appears after sampling and that it responds to a steady sound. Check `HELP` for `mic=0dB`.
2. At a stable reading between 55 and 69, switch from Day to Night. The prompt should turn from green to red, the backlight should dim and the waves should change color. Confirm that a short sound moves the waves between readings. Return to Auto and check `HELP`.
3. Calibrate with a reference source. Restart the device and compare the offset and readings. Try the optional floor correction, then reset it.
4. Configure a test network. Check for the time-sync message and radio shutdown. Clear the network, restart, and check for `network=off`. Avoid recording a live provisioning session.
5. Compare battery behavior on and off USB. A low battery should remain red when powered.
