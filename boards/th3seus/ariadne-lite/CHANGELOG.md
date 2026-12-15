# Changelog

All notable changes to the Ariadne Lite firmware are recorded here. The format
follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

Versions are the Ariadne Lite firmware (vendor) version, released as tags
`v<PX4 version>-<vendor version>` on the `th3seus/*` branches, for example
`v1.16.1-1.0.0`. The vendor version is semantic and increases across PX4
bases. Release candidates (`-rcN`) use the section of the version they are a
candidate for. A released version is never rebuilt or republished.

## [Unreleased]

## [1.0.0] - 2026-12-16

First public release, based on PX4 v1.16.1.

### Added

- Board support for the Ariadne Lite flight controller (`boards/th3seus/ariadne-lite`,
  build target `th3seus_ariadne-lite_default`, board ID 42024), ported from the
  bench- and flight-tested build on a PX4 `main` snapshot to the PX4 v1.16.1
  stable release.
- Optional BMP180 barometer driver (`bmp180`), started when `SENS_EN_BMP180` is 1
  (default 0).
- Optional SSD1306 OLED display driver (`ssd1306`), showing flight mode and arming
  state, started when `SENS_EN_SSD1306` is 1 (default 0).
- The TH3SEUS recovery bootloader (`th3seus_bl`) shipped in the firmware's ROMFS
  (`/etc/extras`) and as a separate release file.
- PX4IO co-processor firmware rebuilt from PX4 v1.16.1.

### Validation

- Same source as release candidate 1.0.0-rc1, which was checked on a board:
  all sensors detected with sane readings. Released as stable by owner
  decision on 2026-12-16; the remaining bench items and the flight session are
  recorded in [VALIDATION.md](VALIDATION.md) as they are run.
