# SD Card Debugging (Molex 47352-1001 microSD slot)

## Hardware Overview

The microSD card slot is connected to the STM32F765's **SDMMC1 peripheral** in 4-bit SDIO mode
(the pins are the same as on the earlier STM32F427 revision, where this investigation was first done):

| SD Card Pin | Signal     | MCU Pin |
|-------------|------------|---------|
| DATA0       | SDMMC1_D0  | PC8     |
| DATA1       | SDMMC1_D1  | PC9     |
| DATA2       | SDMMC1_D2  | PC10    |
| DATA3/CD    | SDMMC1_D3  | PC11    |
| CMD         | SDMMC1_CMD | PD2     |
| CLK         | SDMMC1_CK  | PC12    |

The data and command lines have 100K pull-ups to the 3.3 V FMU rail.

No hardware card-detect pin is wired — the connector's SW switch is not connected to the MCU.

---

## The Problem

The SD card was physically inserted but never mounted. No filesystem appeared at `/fs/microsd`.

The boot log showed no error (sdio_initialize and mmcsd_slotinitialize both succeeded silently), but the card was never enumerated.

---

## Root Cause

In `boards/th3seus/ariadne-lite/src/init.c`, the SDIO initialization sequence was:

```c
struct sdio_dev_s *sdio = sdio_initialize(0);

if (!sdio) {
    syslog(LOG_ERR, "[boot] FAILED to initialize SDIO slot 0\n");
} else {
    int ret = mmcsd_slotinitialize(0, sdio);

    if (ret != OK) {
        syslog(LOG_ERR, "[boot] FAILED to bind SDIO to MMC/SD slot 0: %d\n", ret);
    }
    // ← MISSING: sdio_mediachange(sdio, true)
}
```

The missing call is `sdio_mediachange(sdio, true)`.

### Why this matters

NuttX's MMCSD layer supports two modes for knowing when a card is present:

1. **Hardware card detect** — a GPIO interrupt fires when a card is inserted/removed. Enabled by `CONFIG_MMCSD_HAVE_CARDDETECT=y`.
2. **Software notification** — the board code calls `sdio_mediachange(sdio, true)` to tell the driver "a card is present right now."

Our defconfig has:
```
# CONFIG_MMCSD_HAVE_CARDDETECT is not set
```

So mode 1 is disabled. Without mode 2 either, the MMCSD driver initialises the slot but sits idle — it has no way of knowing a card was inserted and never attempts to enumerate or mount it.

---

## The Fix

Add `sdio_mediachange(sdio, true)` after a successful `mmcsd_slotinitialize`:

```c
} else {
    sdio_mediachange(sdio, true);
}
```

Full context in `init.c`:

```c
struct sdio_dev_s *sdio = sdio_initialize(0);

if (!sdio) {
    syslog(LOG_ERR, "[boot] FAILED to initialize SDIO slot 0\n");
    led_on(LED_RED);

} else {
    int ret = mmcsd_slotinitialize(0, sdio);

    if (ret != OK) {
        syslog(LOG_ERR, "[boot] FAILED to bind SDIO to MMC/SD slot 0: %d\n", ret);

    } else {
        sdio_mediachange(sdio, true);
    }
}
```

This is the same pattern used by the upstream `px4/fmu-v2` reference board (`boards/px4/fmu-v2/src/init.c:526`).

---

## Other Things Found During Investigation

### SD DMA not enabled

`board_dma_map.h` defines `DMAMAP_SDMMC1` (DMA2 Stream 6 Channel 4), but `defconfig` does not enable SDMMC DMA. Not a bug, but a possible future performance improvement.

### 100K pull-ups are marginal

The pull-ups are 100K. The SD spec allows this, but most reference designs use 10K–47K for more reliable signal integrity. If SD card issues reappear with certain cards, consider reducing to 47K.

---

## Debugging Checklist for Future SD Issues

1. Check boot log for `[boot] FAILED to initialize SDIO` — means `sdio_initialize()` returned null.
2. Check for `FAILED to bind SDIO to MMC/SD slot` — means `mmcsd_slotinitialize()` failed.
3. If no errors but `/fs/microsd` is empty — `sdio_mediachange` is likely missing or card is not being detected.
4. Scope SDMMC1_CK (PC12) and SDMMC1_CMD (PD2) during boot to verify the MCU is actually driving the bus.
5. Try a known-good SD card formatted as FAT32. Some cards are picky about 100K pull-ups.
