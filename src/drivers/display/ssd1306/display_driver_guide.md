# SSD1306 OLED Display Driver — Developer Guide

This document explains every decision made when writing the SSD1306 driver from scratch for PX4.
It is written for someone who knows C++ but has not written a PX4 driver before.

---

## Table of Contents

1. [What We Built and Why](#1-what-we-built-and-why)
2. [Background Concepts](#2-background-concepts)
   - I2C Protocol
   - The SSD1306 Chip
   - PX4 Driver Framework
   - uORB Messaging
3. [File Structure and What Each File Does](#3-file-structure-and-what-each-file-does)
4. [How PX4 Discovers and Builds the Driver](#4-how-px4-discovers-and-builds-the-driver)
5. [The Driver Class in Detail](#5-the-driver-class-in-detail)
6. [The SSD1306 Hardware Protocol](#6-the-ssd1306-hardware-protocol)
7. [Bugs Found and Fixed](#7-bugs-found-and-fixed)
8. [Files Modified Outside the Driver](#8-files-modified-outside-the-driver)
9. [How to Test It](#9-how-to-test-it)
10. [How to Extend It](#10-how-to-extend-it)

---

## 1. What We Built and Why

The Ariadne Lite flight controller (`boards/th3seus/ariadne-lite`) supports an optional SSD1306 OLED
display (128×64 pixels) connected to an external I2C port at address 0x3C. The goal: show the current **flight mode** (e.g. STABILIZED, LOITER, RTL) and
**arming status** (ARMED / DISARMED) on that screen so you can read it without a ground station.

PX4 had no I2C OLED driver at all. We wrote one from scratch following the same conventions every
other PX4 driver uses. This means it integrates cleanly into the build system, responds to the same
`start / stop / status` shell commands as every other driver, and reads from the same uORB topic
that the commander module publishes.

---

## 2. Background Concepts

### I2C Protocol

I2C is a two-wire serial bus (SDA = data, SCL = clock). Many chips can share the same two wires;
each chip has a fixed 7-bit **address** so the master (the flight controller) can pick who it is
talking to.

A write transaction looks like this:

```
[START] [ADDR+W] [ACK] [BYTE 0] [ACK] [BYTE 1] [ACK] ... [STOP]
```

- **ACK** is a single bit the slave pulls low to say "got it".
- If nothing is at that address the master gets a **NACK** — no acknowledgement. This is how we
  detect whether the display is connected.

In PX4, the `device::I2C` base class wraps all of this. You call `transfer(buf, len, nullptr, 0)`
and the OS handles the wire-level details.

### The SSD1306 Chip

The SSD1306 is a display controller. It has its own 1 KB RAM (called GDDRAM — Graphic Display Data
RAM) that maps directly to pixels. Every byte you write to GDDRAM controls 8 vertical pixels in a
column. The display scans that RAM and lights up the OLED elements accordingly.

**Physical layout of GDDRAM:**

```
         column 0          column 127
Page 0:  [8 pixels tall] ... [8 pixels tall]   ← top of screen
Page 1:  [8 pixels tall] ... [8 pixels tall]
...
Page 7:  [8 pixels tall] ... [8 pixels tall]   ← bottom of screen
```

Total: 128 columns × 8 pages × 8 pixels/page = 128×64 = 8192 pixels = 1024 bytes of RAM.

**The I2C control byte:**

The SSD1306 uses the first byte of every I2C write to decide what the following bytes are:

| Control byte | Meaning                              |
|:------------:|--------------------------------------|
| `0x00`       | Everything that follows is a **command** (configures the chip) |
| `0x40`       | Everything that follows is **data** (written to GDDRAM)        |

So sending `[0x00, 0xAF]` turns the display on (0xAF is the "display on" command), and sending
`[0x40, 0xFF, 0xFF]` lights up 16 pixels starting at the current cursor position.

### PX4 Driver Framework

PX4 drivers are not plain executables. They run as **work queue tasks** — small functions that are
scheduled by the OS to run periodically. The framework provides:

- **`I2CSPIDriver<T>`** — a template base class that gives your driver a work queue, the
  `start / stop / status` CLI interface, and the ability to run on multiple buses.
- **`device::I2C`** — a base class that wraps the NuttX I2C driver, giving you `transfer()`,
  `init()`, and `probe()`.

Your driver class inherits from **both**:

```cpp
class SSD1306 : public device::I2C, public I2CSPIDriver<SSD1306>
```

This is called the "I2C-only driver pattern" in PX4. You can see the same pattern in
`src/drivers/lights/rgbled_ncp5623c/`.

The framework calls your methods in this order:

```
ssd1306_main()         ← shell command handler
  └─ instantiate()     ← creates the SSD1306 object and calls init()
       └─ init()       ← calls I2C::init() → probe(), then starts the work queue
            └─ RunImpl() is scheduled and repeats every 250 ms
```

### uORB Messaging

uORB (Micro Object Request Broker) is PX4's publish/subscribe system for inter-module communication.
Modules publish **topics** (structs of data) and other modules subscribe to them.

The `commander` module publishes `vehicle_status` which contains the fields we care about:

```cpp
uint8_t  nav_state;      // integer code for the current flight mode
uint8_t  arming_state;   // 1 = DISARMED, 2 = ARMED
bool     failsafe;       // true if the system is in failsafe
```

In our driver we create a **subscription** in the header:

```cpp
uORB::Subscription _vehicle_status_sub{ORB_ID(vehicle_status)};
```

And in `RunImpl()` we call:

```cpp
vehicle_status_s status{};
if (_vehicle_status_sub.copy(&status)) { ... }
```

`copy()` fills `status` with the latest published data and returns `true` if any data has ever been
published. If `commander` hasn't started yet it returns `false` and we skip the redraw — the
initial draw done in `init()` already put something on screen.

---

## 3. File Structure and What Each File Does

```
src/drivers/display/
├── Kconfig                      ← tells the PX4 config system "display" is a category
└── ssd1306/
    ├── Kconfig                  ← defines CONFIG_DRIVERS_DISPLAY_SSD1306
    ├── CMakeLists.txt           ← tells the compiler which .cpp files to build
    ├── SSD1306.hpp              ← class declaration (what the driver CAN do)
    ├── SSD1306.cpp              ← class implementation (how it DOES it)
    ├── ssd1306_main.cpp         ← entry point: the shell command "ssd1306 start"
    └── display_driver_guide.md  ← this file
```

### `src/drivers/display/Kconfig`

```kconfig
menu "display"
    rsource "*/Kconfig"
endmenu
```

`rsource "*/Kconfig"` tells the Kconfig system to source every `Kconfig` file found in immediate
subdirectories. When we create `ssd1306/Kconfig`, it is automatically picked up here. We did not
need to list it explicitly.

`src/drivers/Kconfig` already has `rsource "*/Kconfig"`, which picks up our new
`display/Kconfig`. So the chain is:

```
src/drivers/Kconfig
  └─ rsource "*/Kconfig"  →  display/Kconfig
                                └─ rsource "*/Kconfig"  →  ssd1306/Kconfig
```

### `src/drivers/display/ssd1306/Kconfig`

```kconfig
menuconfig DRIVERS_DISPLAY_SSD1306
    bool "ssd1306"
    default n
```

This creates the Kconfig symbol `CONFIG_DRIVERS_DISPLAY_SSD1306`. When set to `y` in a board's
`.px4board` file, it tells the build system to compile this driver.

### `src/drivers/display/ssd1306/CMakeLists.txt`

```cmake
px4_add_module(
    MODULE drivers__display__ssd1306
    MAIN ssd1306
    SRCS
        SSD1306.cpp
        ssd1306_main.cpp
    DEPENDS
        px4_work_queue
)
```

- `MODULE` — the internal name. Double underscores (`__`) represent path separators. The CMake
  build system uses this name when creating the static library.
- `MAIN ssd1306` — this is the name of the shell command. It also sets the `MODULE_NAME` macro
  to `"ssd1306"` for logging.
- `SRCS` — the source files to compile.
- `DEPENDS px4_work_queue` — links the work queue library, which provides `ScheduleNow()` and
  `ScheduleDelayed()`.

### `SSD1306.hpp`

Declares the class. Key parts:

```cpp
class SSD1306 : public device::I2C, public I2CSPIDriver<SSD1306>
```

The driver inherits from `device::I2C` (gives us `transfer()`, `probe()`, `init()`) and
`I2CSPIDriver<SSD1306>` (gives us the work queue, `ScheduleNow()`, `ScheduleDelayed()`, and the
`start/stop/status` CLI wiring).

The private cached state:

```cpp
uint8_t  _last_nav_state{0xFF};    // initialised to 0xFF (not a valid nav_state)
uint8_t  _last_arming_state{0xFF}; // same trick
bool     _last_failsafe{false};
```

These are used to detect when something has changed so we only redraw when needed.
`0xFF` is chosen as the initial value because no real `nav_state` ever equals 255, so the first
real update will always trigger a redraw.

### `SSD1306.cpp`

The implementation. Covered in detail in [Section 5](#5-the-driver-class-in-detail).

### `ssd1306_main.cpp`

The entry point called by the NuttX shell when you type `ssd1306 start`.

```cpp
extern "C" __EXPORT int ssd1306_main(int argc, char *argv[])
{
    BusCLIArguments cli{true, false};   // I2C=true, SPI=false
    cli.i2c_address = 0x3C;
    cli.default_i2c_frequency = 400 * 1000;

    const char *verb = cli.parseDefaultArguments(argc, argv);
    BusInstanceIterator iterator(MODULE_NAME, cli, DRV_DISP_DEVTYPE_SSD1306);

    if (!strcmp(verb, "start"))  return ThisDriver::module_start(cli, iterator);
    if (!strcmp(verb, "stop"))   return ThisDriver::module_stop(iterator);
    if (!strcmp(verb, "status")) return ThisDriver::module_status(iterator);
}
```

`BusCLIArguments` parses common flags like `-X` (external bus), `-b N` (bus number), `-a ADDR`
(I2C address). `BusInstanceIterator` walks over matching bus instances. `module_start` calls
`instantiate()` on each one.

`DRV_DISP_DEVTYPE_SSD1306` is a numeric ID (0xF2) we registered in `drv_sensor.h`. It uniquely
identifies this device type in the system so the framework can manage multiple instances.

---

## 4. How PX4 Discovers and Builds the Driver

This tripped us up during planning — there is no `src/drivers/CMakeLists.txt`. The build system
does not use a chain of `add_subdirectory()` calls for drivers. Instead it uses Kconfig.

Here is the exact chain from a `.px4board` config line to a compiled binary:

```
1. boards/th3seus/ariadne-lite/default.px4board:
       CONFIG_DRIVERS_DISPLAY_SSD1306=y

2. cmake/kconfig.cmake reads the .px4board file and finds CONFIG_DRIVERS_DISPLAY_SSD1306=y.
   It strips the prefix: "display_ssd1306"
   It replaces underscores with slashes: "display/ssd1306"
   It checks whether src/drivers/display/ssd1306/ exists → yes.
   It appends "drivers/display/ssd1306" to config_module_list.

3. The top-level CMakeLists.txt does:
       foreach(module ${config_module_list})
           add_subdirectory(src/${module})
       endforeach()
   Which becomes: add_subdirectory(src/drivers/display/ssd1306)

4. That picks up src/drivers/display/ssd1306/CMakeLists.txt
   which calls px4_add_module(...) and compiles SSD1306.cpp + ssd1306_main.cpp.
```

**Important conclusion:** You do NOT need a parent `src/drivers/display/CMakeLists.txt`. The
module is wired in purely through Kconfig and the name-to-path mapping in `kconfig.cmake`. Only
the leaf `CMakeLists.txt` (inside `ssd1306/`) is needed.

---

## 5. The Driver Class in Detail

### Constructor

```cpp
SSD1306::SSD1306(const I2CSPIDriverConfig &config)
    : I2C(config),
      I2CSPIDriver(config)
{}
```

`I2CSPIDriverConfig` is a struct the framework fills in from the CLI arguments (bus number, I2C
address, frequency, etc.). Both base classes need it, so we pass it to both.

### `probe()`

```cpp
int SSD1306::probe()
{
    const uint8_t nop = 0xE3;
    return sendCommand(&nop, 1);
}
```

`probe()` is called by `I2C::init()` to test whether the device actually responds.
`0xE3` is the SSD1306's NOP command — it does nothing except let us check for an ACK.
If the display is not connected we get a NACK and `transfer()` returns an error, which propagates
back to stop the driver from starting.

### `init()`

```cpp
int SSD1306::init()
{
    int ret = I2C::init();       // sets up the I2C bus, calls probe()
    if (ret != OK) return ret;

    ret = initDisplay();         // send the hardware init sequence
    if (ret != OK) return ret;

    clearDisplay();              // zero all 1024 bytes of GDDRAM
    updateDisplay();             // draw the initial screen immediately
    ScheduleNow();               // start the periodic RunImpl() loop
    return OK;
}
```

`updateDisplay()` is called here unconditionally. Without this, the display stays blank until
`commander` publishes `vehicle_status` — which might not happen for several seconds after the
driver starts. With this call the display shows "MODE: UNKNOWN / DISARMED" immediately at boot,
which is accurate before commander knows the actual state.

### `sendCommand()` and `sendData()`

```cpp
int SSD1306::sendCommand(const uint8_t *cmds, size_t len)
{
    uint8_t buf[32];
    buf[0] = 0x00;           // control byte: this is a command stream
    memcpy(&buf[1], cmds, len);
    return transfer(buf, len + 1, nullptr, 0);
}

int SSD1306::sendData(const uint8_t *data, size_t len)
{
    uint8_t buf[SSD1306_DISPLAY_WIDTH + 1];
    buf[0] = 0x40;           // control byte: this is pixel data
    memcpy(&buf[1], data, len);
    return transfer(buf, len + 1, nullptr, 0);
}
```

The SSD1306 I2C protocol always puts the control byte first. `sendCommand` is capped at 31 payload
bytes (fixed buffer = 32). `sendData` allows up to 128 bytes (one full row).

The `transfer()` function is inherited from `device::I2C`. It blocks until the I2C transaction
completes. Since we're on a work queue task, blocking briefly here is fine.

### `initDisplay()`

The SSD1306 ships in an undefined state. You must send a specific sequence of commands to configure
it correctly before any data you write will appear on screen.

The sequence is 28 bytes total, which exceeds our 31-byte limit per call (with overhead it would
be 29 bytes), so we split it into two chunks sent back to back:

```cpp
static const uint8_t part1[] = {
    0xAE,           // display off (safe to configure while off)
    0x20, 0x02,     // PAGE addressing mode  ← critical, see bug section
    0xB0,           // page start = 0
    0xC8,           // COM scan direction: remapped (flips display vertically)
    0x00,           // lower nibble of column start = 0
    0x10,           // upper nibble of column start = 0
    0x40,           // display start line = 0
    0x81, 0x7F,     // contrast = 127 (mid-range)
    0xA1,           // segment remap (flips display horizontally)
    0xA6,           // normal display (0xA7 would invert colours)
    0xA8, 0x3F,     // multiplex ratio = 64 (for 64-pixel height)
    0xA4,           // display follows GDDRAM content
    0xD3, 0x00,     // display vertical offset = 0
};
static const uint8_t part2[] = {
    0xD5, 0x80,     // oscillator frequency / clock divider
    0xD9, 0xF1,     // pre-charge period
    0xDA, 0x12,     // COM pins hardware config (for 128x64)
    0xDB, 0x40,     // VCOMH deselect level
    0x8D, 0x14,     // charge pump: ON (needed for modules without external VCOMH supply)
    0xAF,           // display ON
};
```

The most important commands are the **charge pump** (`0x8D, 0x14`) and **display on** (`0xAF`).
Without the charge pump the OLED panel gets no voltage and nothing lights up regardless of what
you write to GDDRAM.

### `clearDisplay()`

```cpp
void SSD1306::clearDisplay()
{
    uint8_t zeros[128];
    memset(zeros, 0, sizeof(zeros));

    for (uint8_t page = 0; page < 8; page++) {
        uint8_t page_cmds[3] = {
            (uint8_t)(0xB0 | page),   // move cursor to this page
            0x00,                      // column 0, lower nibble
            0x10,                      // column 0, upper nibble
        };
        sendCommand(page_cmds, 3);
        sendData(zeros, 128);          // write 128 zero bytes = black row
    }
}
```

`0xB0` through `0xB7` set the current page (0–7) in page addressing mode.
`0x00` and `0x10` set the column to 0 (column address = lower nibble `0x00` | upper nibble `0x10`,
both zero here).

After setting the cursor position, we send 128 bytes of zeros which writes one entire blank row.
We repeat this for all 8 pages, erasing the whole 128×64 screen.

### `drawText()`

```cpp
void SSD1306::drawText(uint8_t col, uint8_t page, const char *str)
{
    uint8_t pixel_col = col * 6u;   // character column → pixel column (6px per char)

    uint8_t addr_cmds[3] = {
        (uint8_t)(0xB0 | page),
        (uint8_t)(0x00 | (pixel_col & 0x0F)),   // lower nibble of column
        (uint8_t)(0x10 | (pixel_col >> 4)),      // upper nibble of column
    };
    sendCommand(addr_cmds, 3);

    uint8_t data[128];
    size_t len = 0;

    while (*str && len + 6 <= max_len) {
        uint8_t c = (uint8_t)(*str++);
        memcpy(&data[len], font5x8[c - 0x20], 5);   // 5 font bytes
        len += 5;
        data[len++] = 0x00;   // 1-pixel spacer between characters
    }

    sendData(data, len);   // send the whole row in one I2C transaction
}
```

Each character is 5 pixels wide plus a 1-pixel spacer = 6 pixels. The font table `font5x8` is a
96-entry array (ASCII 0x20 through 0x7F). Each entry is 5 bytes; each byte controls one column
of 8 pixels.

How the font bytes work — example letter "A" (`font5x8[0x41 - 0x20]`):

```
Bytes:   0x7E  0x11  0x11  0x11  0x7E
Binary:  01111110  00010001  00010001  00010001  01111110

Column:    0         1         2         3         4
Pixel row (from top):
  0:       0         0         0         0         0
  1:       1         0         0         0         1
  2:       1         0         0         0         1
  3:       1         1         1         1         1
  4:       1         0         0         0         1
  5:       1         0         0         0         1
  6:       1         0         0         0         1
  7:       0         0         0         0         0
```

Bit 0 is the **top** pixel (row 0), bit 7 is the **bottom** pixel (row 7).

We batch all characters into a single buffer and send them in one `sendData()` call. This is more
efficient than sending each character separately since each `transfer()` has I2C overhead.

### `RunImpl()`

```cpp
void SSD1306::RunImpl()
{
    vehicle_status_s status{};

    if (_vehicle_status_sub.copy(&status)) {
        bool changed = (_last_nav_state    != status.nav_state)
                    || (_last_arming_state != status.arming_state)
                    || (_last_failsafe     != status.failsafe);

        if (changed) {
            _last_nav_state    = status.nav_state;
            _last_arming_state = status.arming_state;
            _last_failsafe     = status.failsafe;
            updateDisplay();
        }
    }

    ScheduleDelayed(250_ms);
}
```

This runs every 250 ms. We only redraw when something actually changed. A full redraw (clear +
draw text) sends about 1100 bytes over I2C, which at 400 kHz takes roughly 22 ms — acceptable but
not something you want to do 4 times a second for no reason.

`ScheduleDelayed(250_ms)` re-queues this function to run again in 250 ms. The `_ms` suffix is a
PX4 time literal; `250_ms` expands to 250000 (microseconds).

---

## 6. The SSD1306 Hardware Protocol

### Addressing Modes

The SSD1306 has three ways to advance its internal cursor after you write data bytes:

| Mode         | Command      | How it works                                    |
|:-------------|:-------------|:------------------------------------------------|
| **Page**     | `0x20, 0x02` | Column increments within the page; wraps at 127 back to column 0, **same page** |
| Horizontal   | `0x20, 0x00` | Column increments; at end of page, moves to next page automatically |
| Vertical     | `0x20, 0x01` | Page increments; at end of column, moves to next column |

We use **page mode** because our drawing model is row-by-row: we set a specific page with
`0xB0|page`, set a column with `0x00|col_low` and `0x10|col_high`, then stream pixel data for
that row only. This is the natural fit when you want to write text line by line.

### Column Address Commands

In page mode, you set the cursor column by sending two separate 4-bit nibble commands:

```
Lower nibble: 0x00 | (col & 0x0F)    — bits 3:0 of column address
Upper nibble: 0x10 | (col >> 4)      — bits 7:4 of column address
```

For column 12 (pixel_col = 12 = 0x0C):
```
Lower: 0x00 | 0x0C = 0x0C
Upper: 0x10 | 0x00 = 0x10
```

For column 48 (pixel_col = 48 = 0x30):
```
Lower: 0x00 | 0x00 = 0x00
Upper: 0x10 | 0x03 = 0x13
```

### Screen Layout

```
┌────────────────────────────────────────────────────────────────┐
│ Page 0 │ MODE:                                                  │
│ Page 1 │ STABILIZED                                             │
│ Page 2 │ (blank)                                                │
│ Page 3 │ ────────────────────                                   │
│ Page 4 │ (blank)                                                │
│ Page 5 │ ARMED                                                  │
│ Page 6 │ (blank)                                                │
│ Page 7 │ !FAILSAFE!     (only visible when failsafe is active)  │
└────────────────────────────────────────────────────────────────┘
  128 pixels wide, 64 pixels tall, 8 rows of 8px each
```

---

## 7. Bugs Found and Fixed

### Bug 1 — Addressing Mode Mismatch (display completely blank)

**Symptom:** Device detected at 0x3C, I2C working, but nothing appeared on screen.

**Root cause:** The init sequence set **horizontal** addressing mode (`0x20, 0x00`), but every
cursor-positioning call in `clearDisplay()` and `drawText()` used `0xB0|page` — a command that
is only valid in **page** addressing mode.

In horizontal mode the chip simply ignores `0xBx` page-set commands. Without a valid cursor
position, all data writes went to whatever the chip's internal cursor happened to be pointing at
after power-up. Nothing appeared where expected.

**The fix:** Change `0x20, 0x00` → `0x20, 0x02` in `initDisplay()`.

```cpp
// WRONG — horizontal mode; 0xB0|page commands are silently ignored
0x20, 0x00,

// CORRECT — page mode; 0xB0|page commands work as intended
0x20, 0x02,
```

**Why this is easy to miss:** Both commands are valid SSD1306 commands. The chip accepts them
without an error. The mismatch between the mode you configure and the mode your drawing code
assumes is a purely logical error with no I2C-level symptom.

### Bug 2 — No Initial Draw (display blank until flight mode changes)

**Symptom:** Display blank at boot; only lights up after arming, disarming, or changing modes.

**Root cause:** `RunImpl()` only called `updateDisplay()` when the cached `nav_state`,
`arming_state`, or `failsafe` values differed from the newly read ones. On the very first call to
`RunImpl()`, if `commander` had not yet published `vehicle_status`, `copy()` returned `false` and
the draw was skipped. The display would remain blank until `commander` started AND the state
changed from the initial cached sentinel values.

**The fix:** Call `updateDisplay()` once unconditionally at the end of `init()`:

```cpp
clearDisplay();
updateDisplay();   // ← added: draws "MODE: UNKNOWN / DISARMED" immediately
ScheduleNow();
```

Now the display shows something the moment the driver starts, regardless of whether `commander`
is running yet.

---

## 8. Files Modified Outside the Driver

### `src/drivers/drv_sensor.h`

Every device type in PX4 needs a unique numeric ID so the framework can distinguish instances,
track device IDs, and log correctly.

```c
// Added at the end of the file:
#define DRV_DISP_DEVTYPE_SSD1306    0xF2
```

We chose `0xF2` because `0xF1` was the last assigned value (for BMP180). The `DRV_DISP_` prefix
groups it with display devices (analogous to `DRV_BARO_`, `DRV_IMU_`, etc.).

This constant is used in `ssd1306_main.cpp`:
```cpp
BusInstanceIterator iterator(MODULE_NAME, cli, DRV_DISP_DEVTYPE_SSD1306);
```

### `boards/th3seus/ariadne-lite/default.px4board`

```
CONFIG_DRIVERS_DISPLAY_SSD1306=y
```

This one line is what tells the entire build system to compile the driver into the Ariadne Lite
firmware. Without it the driver source exists but is never compiled in.

### `boards/th3seus/ariadne-lite/init/rc.board_sensors`

```sh
# Optional SSD1306 OLED display on an external I2C port
if param compare -s SENS_EN_SSD1306 1
then
	ssd1306 -X -a 0x3C start
fi
```

This shell script runs on boot. The driver only starts when the parameter `SENS_EN_SSD1306`
(defined in `src/drivers/display/ssd1306/module.yaml`, default 0) is set to 1. The flags:
- `-X` — use the **external** I2C bus (the connector on the board, not internal)
- `-a 0x3C` — I2C address 0x3C (SA0 pin pulled to GND on most 4-pin SSD1306 modules)
- `start` — standard PX4 driver verb

If your module has SA0 pulled high, the address is `0x3D` — change `-a 0x3C` to `-a 0x3D`.

---

## 9. How to Test It

**Build and flash:**
```sh
make th3seus_ariadne-lite_default
# then flash via your method (dfu, openocd, etc.)
```

**Check from the NuttX shell (via MAVLink console or USB serial):**
```sh
# Verify the driver is running
ssd1306 status

# Expected output:
# Running on I2C Bus X, Address 0x3C
# ...

# Stop and restart manually:
ssd1306 stop
ssd1306 -X -a 0x3C start

# Scan the I2C bus to confirm device is visible:
i2cdetect -X
```

**Verify it updates:**
Arm and disarm the vehicle — the OLED should switch between "ARMED" and "DISARMED".
Change flight modes via GCS — the mode name should update within 250 ms.

---

## 10. How to Extend It

### Add a new flight mode name

In `SSD1306.cpp`, add a `case` to `nav_state_name()`:
```cpp
case 22: return "FOLLOW ME";
```
The `nav_state` values are defined in `msg/versioned/VehicleStatus.msg`.

### Show battery voltage

Add a second uORB subscription:
```cpp
// In SSD1306.hpp:
uORB::Subscription _battery_sub{ORB_ID(battery_status)};

// In RunImpl(), after the vehicle_status copy:
battery_status_s bat{};
if (_battery_sub.copy(&bat)) {
    // bat.voltage_v is the battery voltage
}
```
Then add a `drawText` call in `updateDisplay()` to render it.

### Change font size

The current font is 5×8 (fits 21 characters per row). A 3×5 font would fit 32+ characters. A
doubled 10×16 font would give larger, more readable text using two pages per row. Both are just
a matter of changing the font table and adjusting the `drawText` logic.

### Port to a different I2C OLED

Most SSD1306-compatible chips (SSD1315, SSH1106) accept the same command set. The SSH1106 differs
slightly — it has a 132-pixel-wide internal RAM (vs 128) and needs the column start address
adjusted to 2 instead of 0. That is a one-line change in `clearDisplay()` and `drawText()`.
