# Third-party notices

The [MIT License](../LICENSE) covers the application code and its tests. The following components retain their own licenses.

| Component | Source | Terms |
| --- | --- | --- |
| M5GFX 0.2.22 | [M5Stack](https://github.com/m5stack/M5GFX/tree/3944fedcaa7999b3c8943dfce972d804cb6dacc5) | [MIT](M5Stack-MIT.txt) |
| M5Unified 0.2.17 | [M5Stack](https://github.com/m5stack/M5Unified/tree/8108bfad04a20ff4e57c0751f62dd6fdf6b137a6) | [MIT](M5Stack-MIT.txt) |
| Noto Sans SC | [Google Fonts](https://github.com/google/fonts/tree/a85815a42757630ce188fdad368c2dfc444d4773/ofl/notosanssc) | [SIL Open Font License 1.1](NotoSansSC-OFL.txt) |
| Nunito | [Google Fonts](https://github.com/google/fonts/tree/8b0a1d0f5983c89bc2b93f1b5fb55f9e252744b5/ofl/nunito) | [SIL Open Font License 1.1](Nunito-OFL.txt) |
| Arduino core for ESP32 2.0.17 | [Espressif](https://github.com/espressif/arduino-esp32/tree/2.0.17) | [LGPL 2.1](Arduino-LGPL-2.1.md) |
| ESP-IDF 4.4.7 | [Espressif](https://github.com/espressif/esp-idf/tree/v4.4.7) | [Apache 2.0](ESP-IDF-Apache-2.0.txt), with [component-specific licenses](https://github.com/espressif/esp-idf/blob/v4.4.7/README.md#license) |

[The glyph table](../src/glyphs.inc) contains rasterized labels and digits derived from Noto Sans SC and Nunito. The original font files are not included. Preserve both copyright and license notices alongside the masks.

The firmware bundle includes the application sources and build configuration. [Build instructions](../docs/development.md) describe how to rebuild it. PlatformIO obtains the framework and libraries at build time. The Arduino core can be replaced by a compatible modified version through the `platform_packages` setting in [platformio.ini](../platformio.ini), followed by a clean rebuild. Retain the applicable notices when redistributing firmware.
