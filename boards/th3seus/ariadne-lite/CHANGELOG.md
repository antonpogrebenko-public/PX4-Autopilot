# Changelog

All notable changes to the Ariadne Lite firmware are recorded here. The format
follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

Versions are the Ariadne Lite firmware (vendor) version, released as tags
`v<PX4 version>-<vendor version>` on the `th3seus/*` branches, for example
`v1.16.1-1.0.0`. The vendor version is semantic and increases across PX4
bases. Release candidates (`-rcN`) use the section of the version they are a
candidate for. A released version is never rebuilt or republished.

Each version's section is published word for word as the release notes on the
store's firmware page and on GitHub Releases. Write it for customers: what
changed for them and how it was tested. Leave out internal paths, build
targets, IDs and development history.

## [Unreleased]

## [1.0.1] - 2026-12-19

Fixes airspeed sensors and adds PX4 features that 1.0.0 left out.

### Fixed

- Airspeed sensors work: the airspeed reading now reaches the flight
  controller, the preflight checks and QGroundControl. In 1.0.0 the preflight
  check reported "No airspeed data" and the airspeed stayed at 0 even with a
  working, calibrated sensor.

### Added

- VTOL airframes.
- Attitude autotuning for fixed-wing and multicopter vehicles.
- Hover thrust estimation for multicopters: the hover throttle is learned in
  flight instead of taken only from `MPC_THR_HOVER`.

### Tested

- Checked on a board with an MS4525DO airspeed sensor: airspeed shows in
  QGroundControl and the preflight check passes.

## [1.0.0] - 2026-12-16

First public release of the Ariadne Lite firmware, based on PX4 v1.16.1.

### Included

- Support for the Ariadne Lite flight controller.
- Optional BMP180 barometer: set `SENS_EN_BMP180` to 1 to enable it (off by default).
- Optional SSD1306 OLED display showing flight mode and arming state:
  set `SENS_EN_SSD1306` to 1 to enable it (off by default).
- Recovery bootloader, included in the firmware and as a separate download.

### Tested

- Checked on a board: all sensors detected with sane readings.
