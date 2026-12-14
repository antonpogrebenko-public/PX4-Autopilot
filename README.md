# PX4 Autopilot for Ariadne Lite (TH3SEUS fork)

This is the TH3SEUS fork of [PX4 Autopilot](https://github.com/PX4/PX4-Autopilot).
It adds support for the **Ariadne Lite** flight controller on top of PX4 stable
releases and nothing else: every `th3seus/*` branch is a PX4 release tag plus a
short, ordered series of TH3SEUS commits, so you can see exactly what differs
from PX4 with `git log v1.16.1..th3seus/v1.16`.

| | |
|---|---|
| Board | Ariadne Lite: STM32F765 FMU, STM32F103 PX4IO co-processor, dual ICM-42670-P IMUs, MS5611 barometer, LIS3MDL magnetometer, 32 KB FRAM, microSD |
| Board support | [`boards/th3seus/ariadne-lite`](boards/th3seus/ariadne-lite) ([README](boards/th3seus/ariadne-lite/README.md)) |
| Build target | `th3seus_ariadne-lite_default` |
| Current branch | `th3seus/v1.16`, based on PX4 `v1.16.1` |
| Board ID | 42024 (TH3SEUS bootloader) |
| Bootloader source | [antonpogrebenko-public/PX4-Bootloader](https://github.com/antonpogrebenko-public/PX4-Bootloader), target `th3seus_bl` |

## Download

Released firmware is attached to this repository's
[GitHub Releases](https://github.com/antonpogrebenko-public/PX4-Autopilot/releases):

- `ariadne-lite-<version>.px4` — the firmware, for QGroundControl
- `ariadne-lite-bootloader-<version>.bin` — the recovery bootloader
- `SHA256SUMS` — checksums of both files

Release tags look like `v1.16.1-1.0.0`: PX4 v1.16.1, Ariadne Lite firmware
1.0.0. Tags ending in `-rcN` are release candidates. The same files are on the
TH3SEUS website: <https://th3seus.net/store/ariadne-lite/firmware> (pending).

## Flash with QGroundControl

QGroundControl's standard PX4 download does not include Ariadne Lite firmware;
use the custom-file option:

1. Open QGroundControl with the board unplugged.
2. Go to **Vehicle Setup → Firmware**, then plug the board in by USB.
3. Choose **PX4 Pro**, tick **Advanced settings**, choose **Custom firmware file…**.
4. Pick `ariadne-lite-<version>.px4` and wait for the board to reboot.

Check a download first with `shasum -a 256 -c SHA256SUMS` (macOS) or
`sha256sum -c SHA256SUMS` (Linux).

**Recovery:** if a board no longer enters its bootloader, write
`ariadne-lite-bootloader-<version>.bin` at `0x08000000` with STM32 DFU or an
ST-Link, then flash the `.px4` again. Step by step:
<https://th3seus.net/store/ariadne-lite/docs/recovery> (pending).

## Build

```sh
git clone --recursive -b th3seus/v1.16 https://github.com/antonpogrebenko-public/PX4-Autopilot.git
cd PX4-Autopilot
docker run --rm -v "$PWD":/src -w /src px4io/px4-dev-nuttx-focal:2022-08-12 \
  bash -c "git config --global --add safe.directory '*' && make th3seus_ariadne-lite_default"
```

Output: `build/th3seus_ariadne-lite_default/th3seus_ariadne-lite_default.px4`.
The container is the one PX4 itself uses for v1.16 NuttX builds; CI uses the
same image.

## Links

- Product page: <https://th3seus.net/store/ariadne-lite>
- Documentation: <https://th3seus.net/store/ariadne-lite/docs> (pending)
- Datasheet: <https://th3seus.net/downloads/ariadne-lite-datasheet.pdf> (pending)
- Release notes: [`boards/th3seus/ariadne-lite/CHANGELOG.md`](boards/th3seus/ariadne-lite/CHANGELOG.md)
- Hardware validation record: [`boards/th3seus/ariadne-lite/VALIDATION.md`](boards/th3seus/ariadne-lite/VALIDATION.md)
- Fork maintenance: [`docs/th3seus-fork.md`](docs/th3seus-fork.md)

Pull requests against `th3seus/*` branches are built by CI; changes that are
not specific to Ariadne Lite belong upstream in PX4.

## License and upstream

PX4 is licensed under the BSD 3-Clause license (see [LICENSE](LICENSE)); the
TH3SEUS additions use the same license. PX4 is a Dronecode project; this fork
is maintained by TH3SEUS and is not an official PX4 release. For PX4 itself
see <https://px4.io> and <https://docs.px4.io>.
