# Ariadne Lite validation record

Every PX4 base the firmware moves to (a new `th3seus/vX.Y` branch) is checked on
real hardware before its first stable release. Until the bench and flight
checklists below pass for a base, only release candidates (`-rcN` tags) are cut
from it.

How to record a run: add a results table for the PX4 base, one row per item,
with the date, the firmware tested (release tag or commit), the result
(pass / fail / n/a) and a reference to the evidence (log file name, QGC
screenshot, console capture). Keep earlier bases' tables; they are the history.

## Bench checklist

| # | Item | How |
|---|------|-----|
| B1 | QGroundControl custom-file flash from the stock bootloader state | Vehicle Setup → Firmware → PX4 Pro → Advanced → Custom firmware file, using the release `.px4`; board reboots and QGC connects |
| B2 | Version reporting | `ver all` shows the PX4 version and the vendor version; QGC / MAVLink `AUTOPILOT_VERSION` shows the same; an `-rc` build is marked as a release candidate |
| B3 | Both IMUs detected with sane values | `icm42670p status` (two instances, SPI1 and SPI4); `listener sensor_accel` / `sensor_gyro` at rest |
| B4 | Barometer detected with sane values | `ms5611 status`; `listener sensor_baro` (pressure and temperature plausible) |
| B5 | Magnetometer detected with sane values | `lis3mdl status`; `listener sensor_mag`; compass calibration completes |
| B6 | FRAM detected and parameters persist across a reboot | `mtd status` reports the FM25V02A at 32 KB; change a parameter, reboot, value kept |
| B7 | SD logging | card mounted at `/fs/microsd`; a log is written while armed and downloads in QGC |
| B8 | PX4IO link and outputs | `px4io status`; all 8 IO PWM and all 6 FMU PWM outputs drive a servo or are seen on a scope |
| B9 | CRSF RC in and CRSF telemetry | receiver on the RC port: sticks in QGC radio page; telemetry visible on the transmitter |
| B10 | GPS on GPS1 | fix and satellites in QGC |
| B11 | MAVLink on TELEM1 and TELEM2 | a telemetry radio or companion on each port connects |
| B12 | Battery voltage scaling | reported voltage within 0.1 V of a multimeter |
| B13 | Safety switch | toggles the IO safety state; arming blocked while safety is on |
| B14 | BMP180, enabled with a device | `SENS_EN_BMP180=1`, BMP180 on an external I2C port: `bmp180 status` runs, `sensor_baro` has a second instance |
| B15 | BMP180, enabled without a device | `SENS_EN_BMP180=1`, nothing attached: boot completes, driver reports no device, arming not blocked |
| B16 | SSD1306, enabled with a device | `SENS_EN_SSD1306=1`, OLED on an external I2C port: shows flight mode and arming state |
| B17 | SSD1306, enabled without a device | `SENS_EN_SSD1306=1`, nothing attached: boot completes, driver reports no device |
| B18 | Optional drivers off by default | default parameters: neither `bmp180` nor `ssd1306` is running |
| B19 | Bootloader recovery | erase/overwrite the bootloader, write the release `ariadne-lite-bootloader-<version>.bin` at `0x08000000` with STM32 DFU or an ST-Link; board enumerates as "PX4 BL TH3SEUS" and accepts the `.px4` through QGC |
| B20 | HITL daemon connects | the TH3SEUS HITL daemon connects to the board over USB |
| B21 | Airspeed sensor | `SENS_EN_MS4525DO=1`, `SYS_HAS_NUM_ASPD=1`, MS4525DO on an external I2C port: `ms4525do status` reads without errors, airspeed shows in QGC and responds to the pitot, no "No airspeed data" preflight failure |

## Flight checklist

On the airframe used for the original test flight. Compare the logs with the
alpha-build flight logs and record parameter differences.

| # | Item |
|---|------|
| F1 | Hover (manual / stabilized and altitude) |
| F2 | Position hold |
| F3 | Short mission (takeoff, waypoints, land) |
| F4 | Return to launch (RTL) |
| F5 | RC-loss failsafe |
| F6 | Log comparison with the alpha-build flight; parameter differences listed |

## Results

### PX4 v1.16.1 (`th3seus/v1.16`)

Bench session:

The owner released 1.0.0 on 2026-12-16 from the 1.0.0-rc1 source after
checking the sensors (B3–B5) on a board. The other bench items and the flight
session were not yet run then; record them below as they are.

| # | Date | Firmware | Result | Evidence / notes |
|---|------|----------|--------|------------------|
| B1 | | | | |
| B2 | | | | |
| B3 | 2026-12-16 | v1.16.1-1.0.0-rc1 | pass | owner bench check: all sensors working |
| B4 | 2026-12-16 | v1.16.1-1.0.0-rc1 | pass | owner bench check: all sensors working |
| B5 | 2026-12-16 | v1.16.1-1.0.0-rc1 | pass | owner bench check: all sensors working |
| B6 | | | | |
| B7 | | | | |
| B8 | | | | |
| B9 | | | | |
| B10 | | | | |
| B11 | | | | |
| B12 | | | | |
| B13 | | | | |
| B14 | | | | |
| B15 | | | | |
| B16 | | | | |
| B17 | | | | |
| B18 | | | | |
| B19 | | | | |
| B20 | | | | |
| B21 | 2026-12-19 | 1.0.1 candidate (CI build of c0ce2f57c8) | pass | owner bench check: MS4525DO on I2C2, airspeed in QGC, no preflight error. Fails on 1.0.0 (airspeed_selector not built) |

Flight session:

| # | Date | Firmware | Airframe | Result | Log / notes |
|---|------|----------|----------|--------|-------------|
| F1 | | | | | |
| F2 | | | | | |
| F3 | | | | | |
| F4 | | | | | |
| F5 | | | | | |
| F6 | | | | | |

Parameter differences against the alpha build:

- (none recorded yet)
