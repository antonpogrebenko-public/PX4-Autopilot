# Ariadne Lite (TH3SEUS)

Ariadne Lite is a PX4 flight controller made by TH3SEUS: an STM32F765 flight
management unit with a PX4IO co-processor, dual IMUs, a barometer, a
magnetometer and FRAM parameter storage.

- Product page: <https://th3seus.net/store/ariadne-lite>
- Documentation: <https://th3seus.net/store/ariadne-lite/docs> (pending: published with the store launch)
- Datasheet (pinout, connectors, electrical ratings): <https://th3seus.net/downloads/ariadne-lite-datasheet.pdf> (pending)
- Firmware downloads: <https://th3seus.net/store/ariadne-lite/firmware> (pending) and this repository's GitHub Releases

This directory is the PX4 board support. Build target: `th3seus_ariadne-lite_default`.
Board ID: 42024 (a private TH3SEUS board ID, not registered with PX4).

## Hardware summary

| Item | Part | Bus / notes |
|------|------|-------------|
| MCU (FMU) | STM32F765VIT6, Cortex-M7, 216 MHz, 2 MB flash, 512 KB RAM | 24 MHz crystal |
| IO co-processor | STM32F103C8T6 running PX4IO firmware | USART6 at 1.5 Mbit/s |
| IMU 1 | TDK ICM-42670-P | SPI1 |
| IMU 2 | TDK ICM-42670-P | SPI4 |
| Magnetometer | ST LIS3MDL | SPI4 |
| Barometer | TE MS5611 | SPI1 |
| Parameter storage | Infineon FM25V02A FRAM, 32 KB | SPI2 |
| Logging | microSD card | SDMMC1, 4-bit |

## Ports

| Function | MCU peripheral | PX4 device | Default use |
|----------|----------------|------------|-------------|
| TELEM1 | USART2 | `/dev/ttyS1` | MAVLink |
| TELEM2 | USART3 | `/dev/ttyS2` | configurable (e.g. a second MAVLink link) |
| GPS1 | UART4 | `/dev/ttyS3` | GPS |
| RC | UART8 | `/dev/ttyS5` | CRSF / ExpressLRS receiver, with telemetry |
| TELEM4 / SERIAL5 | UART7 | `/dev/ttyS6` | also the NuttX debug console in this configuration |
| I2C1 | I2C1 | external bus | external sensors |
| I2C2 | I2C2 | external bus | external sensors |
| USB | OTG FS | | QGroundControl, MAVLink |

Outputs: 6 FMU PWM outputs (TIM1 CH1–4, TIM4 CH2–3) and 8 IO PWM outputs from
the PX4IO co-processor. RC input is also possible through the IO
co-processor (PPM, S.BUS, DSM). The safety switch is read by the IO
co-processor.

CAN is wired on the board, but no CAN driver (UAVCAN/DroneCAN) is enabled in
this firmware. The board also has an external SPI connector sharing SPI4; the
firmware does not configure a device on it (see the note in `src/spi.cpp`).

For connector pinouts and electrical ratings use the datasheet linked above.

## Firmware configuration

Onboard sensors are started in `init/rc.board_sensors`. Board defaults
(`init/rc.board_defaults`):

| Parameter | Default | Meaning |
|-----------|---------|---------|
| `BAT1_V_DIV` | 10.1 | battery voltage divider |
| `BAT1_A_PER_V` | 17.0 | battery current sensor scaling |
| `SYS_FMU_TASK` | 0 | required for FMU + IO boards |
| `RC_CRSF_PRT_CFG` | 300 | CRSF receiver on the RC port |
| `RC_CRSF_TEL_EN` | 1 | CRSF telemetry on |

### Optional I2C peripherals

Two drivers are built into the firmware but start only when enabled. Set the
parameter to 1 in QGroundControl and reboot; both default to 0.

| Parameter | Device | Driver |
|-----------|--------|--------|
| `SENS_EN_BMP180` | Bosch BMP180 barometer (address 0x77) on an external I2C port | `bmp180` |
| `SENS_EN_SSD1306` | 128×64 SSD1306 OLED (address 0x3C) on an external I2C port, shows flight mode and arming state | `ssd1306` |

When enabled and no device answers, the driver reports that no device was
found and the boot continues.

## Building

Build in the container PX4 uses for v1.16 NuttX targets:

```sh
git clone --recursive -b th3seus/v1.16 https://github.com/antonpogrebenko-public/PX4-Autopilot.git
cd PX4-Autopilot
docker run --rm -v "$PWD":/src -w /src px4io/px4-dev-nuttx-focal:2022-08-12 \
  bash -c "git config --global --add safe.directory '*' && make th3seus_ariadne-lite_default"
```

The firmware file is `build/th3seus_ariadne-lite_default/th3seus_ariadne-lite_default.px4`.

## Flashing with QGroundControl

Ariadne Lite firmware is not offered by QGroundControl's standard PX4
download; the custom-file path below is the only supported one.

1. Open QGroundControl with the board unplugged.
2. Go to **Vehicle Setup → Firmware**.
3. Plug the board in by USB.
4. Choose **PX4 Pro**, tick **Advanced settings**, and choose **Custom firmware file…**.
5. Pick the `.px4` file (`ariadne-lite-<version>.px4` from a release) and wait for the reboot.

The TH3SEUS bootloader only accepts firmware with board ID 42024, and other
boards' bootloaders refuse this firmware.

## Bootloader and recovery

The board runs the TH3SEUS bootloader (PX4-Bootloader target `th3seus_bl`,
USB name "PX4 BL TH3SEUS"), built from
<https://github.com/antonpogrebenko-public/PX4-Bootloader> at the commit in
[`bootloader.ref`](bootloader.ref). The same binary is in `extras/` (available
on the board as `/etc/extras/th3seus_ariadne-lite_bootloader.bin` for the
`bl_update` command) and is attached to every release as
`ariadne-lite-bootloader-<version>.bin`.

A bootloader is only needed to recover a board that no longer enters it:
write the `.bin` at address `0x08000000` with STM32 DFU or an ST-Link, then
flash the `.px4` through QGroundControl. Step-by-step instructions:
<https://th3seus.net/store/ariadne-lite/docs/recovery> (pending).

## Files

- `default.px4board` — PX4 modules and drivers in the build
- `firmware.prototype` — `.px4` metadata (board ID, maximum image size)
- `nuttx-config/` — NuttX configuration, clocks, pin and DMA mapping
- `src/` — board initialisation, SPI/I2C/timer tables, FRAM layout
- `init/` — board start-up scripts
- `extras/` — PX4IO firmware and the TH3SEUS bootloader
- `CHANGELOG.md` — firmware release notes
- `VALIDATION.md` — bench and flight validation per PX4 base
- `docs/sdcard-debug.md` — microSD bring-up notes
