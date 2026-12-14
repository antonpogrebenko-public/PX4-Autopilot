# Maintaining the TH3SEUS PX4 fork

This fork carries Ariadne Lite board support on top of PX4 stable releases.
Each PX4 base has its own branch, `th3seus/v<major>.<minor>`, created from the
PX4 release tag and holding only our commits. The default branch is the newest
one. Old branches stay, so every released tag keeps building.

## Commit series

Every `th3seus/*` branch is the PX4 tag plus this ordered series and nothing
else. Keep it this way: it is what makes a move to a new PX4 release a
cherry-pick.

1. `drivers: add BMP180 and SSD1306 device type IDs` — `src/drivers/drv_sensor.h`
2. `drivers/barometer: add bmp180 (I2C) driver` — `src/drivers/barometer/bmp180/`
3. `drivers/display: add display menu and ssd1306 (I2C OLED) driver` — `src/drivers/display/`
4. Board `boards/th3seus/ariadne-lite/`:
   - `boards: add th3seus/ariadne-lite (Ariadne Lite, board ID 42024)`
   - `boards/th3seus/ariadne-lite: PX4IO firmware from v1.16.1, TH3SEUS bootloader`
   - `boards/th3seus/ariadne-lite: build bmp180 and ssd1306, start them by parameter`
   - `boards/th3seus/ariadne-lite: public board README`
5. Fork CI (`.github/`):
   - `ci: Ariadne Lite build on GitHub-hosted runners; drop upstream workflows`
   - `ci: tag releases, playground publish and production promotion`
6. Docs:
   - `docs: fork README and Ariadne Lite CHANGELOG`
   - `docs: validation checklist and fork maintenance guide`

New work goes on top of the branch as further small commits. When a fix belongs
to one of the series' areas, keep it in that area (don't mix board and CI
changes in one commit), so the next move can pick it with the rest.

List the series on a branch with:

```sh
git log --oneline --reverse v1.16.1..th3seus/v1.16
```

## Remotes

```sh
git remote add upstream https://github.com/PX4/PX4-Autopilot.git   # once
git fetch upstream --tags
```

## Moving to a new PX4 release

Example: PX4 publishes `v1.17.0` and TH3SEUS adopts it. The current branch is
`th3seus/v1.16` on `v1.16.1`.

```sh
# 1. get the new tag
git fetch upstream --tags
git fetch origin

# 2. new branch from the PX4 release tag
git switch -c th3seus/v1.17 v1.17.0
git submodule update --init --recursive

# 3. carry the whole series over (oldest first)
git cherry-pick v1.16.1..origin/th3seus/v1.16

# 4. fix API drift as it comes up, one fix per area, then
git cherry-pick --continue
```

Then:

5. **Board options.** Check every `CONFIG_` symbol in
   `boards/th3seus/ariadne-lite/default.px4board` still exists
   (`grep -rE "^\s*(menu)?config\s+<SYMBOL>$" --include='Kconfig*' src platforms`)
   and compare the board's NuttX `defconfig` with `boards/px4/fmu-v5` at the
   new tag (`git diff v1.16.1 v1.17.0 -- boards/px4/fmu-v5/nuttx-config`).
   Diff the resolved `build/th3seus_ariadne-lite_default/boardconfig` and
   NuttX `.config` of the old and new builds and explain every option that
   disappeared or changed in the commit message.
6. **Container.** Use the container PX4 uses for NuttX targets at the new tag:
   ```sh
   git grep -n "px4-dev-nuttx" v1.17.0 -- Tools/ci/generate_board_targets_json.py
   ```
   Put that image into `.github/workflows/ariadne-build.yml` and
   `ariadne-release.yml` (`container: image:`), and into the build command in
   `boards/th3seus/ariadne-lite/README.md`. If the image changes, rebuild the
   bootloader in it and check it still matches
   `extras/th3seus_ariadne-lite_bootloader.bin` (the build CI does this).
7. **PX4IO firmware.** Rebuild it from the new tag and commit it:
   ```sh
   make px4_io-v2_default
   cp build/px4_io-v2_default/px4_io-v2_default.bin boards/th3seus/ariadne-lite/extras/
   ```
8. **Build.** In the container: `make th3seus_ariadne-lite_default`. Push the
   branch; the build workflow must be green.
9. **Release candidates.** Add a `CHANGELOG.md` section for the new vendor
   version and tag `-rc` builds, e.g. `git tag -a v1.17.0-2.0.0-rc1 -m "..."`
   and `git push origin v1.17.0-2.0.0-rc1`.
10. **Validate** on hardware with the checklists in
    `boards/th3seus/ariadne-lite/VALIDATION.md` and commit the results table
    for the new base.
11. **Stable tag**, e.g. `v1.17.0-2.0.0`, with a vendor version greater than
    any released on the previous branch.
12. **Default branch.** Switch the GitHub default branch to `th3seus/v1.17`
    (Settings → General → Default branch, or
    `gh repo edit --default-branch th3seus/v1.17`).

The bootloader fork (`PX4-Bootloader`, branch `th3seus/v1.16`) moves only when
an upstream bootloader fix matters to us. When it moves, update
`boards/th3seus/ariadne-lite/bootloader.ref` to the new commit and commit the
rebuilt `extras/th3seus_ariadne-lite_bootloader.bin` together.

## Versions and tags

- Release tags are `v<PX4 version>-<vendor version>[-rcN]`, e.g.
  `v1.16.1-1.0.0` and `v1.16.1-1.0.0-rc1`. PX4's own version code reads the
  PX4 version and the vendor version out of this tag; `ver all` and MAVLink
  `AUTOPILOT_VERSION` report both, and `-rc` marks a release candidate.
- The vendor version is semver and increases monotonically across PX4 bases:
  the first stable on `th3seus/v1.17` is greater than anything released on
  `th3seus/v1.16`.
- Tags must point at a commit on a `th3seus/*` branch and need a
  `CHANGELOG.md` section (an `-rc` may use the section of the version it
  precedes). The release workflow refuses anything else.
- Only `-rc` tags until `VALIDATION.md` has a passing record for the base.
- Untagged builds report the PX4 tag plus a development marker, never a
  release version.

## Never republish

A released vendor version is never rebuilt or released again with different
bytes. Re-running the release workflow for a tag whose GitHub Release already
has assets leaves them unchanged. The release channel refuses an already
published version (HTTP 409). A bad release is fixed by a new vendor version,
never by replacing files. Do not delete and recreate a release tag.

## Releasing and promoting

1. Push a release tag. `ariadne-release.yml` validates it, builds in the
   container, checks the embedded version against the tag, creates the GitHub
   Release with `ariadne-lite-<version>.px4`, `ariadne-lite-bootloader-<version>.bin`
   and `SHA256SUMS`, then publishes those Release files to the playground
   release channel (environment `release-playground`). Without a playground
   token the publish step logs "skipped".
2. If the publish job fails (for example the channel was down), re-run it
   ("Re-run failed jobs"). It downloads the GitHub Release files again and
   sends the same bytes.
3. Check the release in the playground API listing (`curl -s https://playground-api.th3seus.net/api/firmware/ariadne-lite/releases`). Both websites prerender from the production API, so the playground site does not show it.
4. Promote: Actions → **Promote to production** → Run workflow → **Use
   workflow from: Tags → `<tag>`** (no inputs), or
   `gh workflow run promote.yml --ref <tag>`. The run refuses a branch ref,
   re-checks the Release files against `SHA256SUMS`, refuses unless the
   playground channel lists the version with identical SHA-256 values, and
   then waits for the owner's approval of environment `release-prod` before
   publishing the same bytes to production. `-rc` tags are published to
   production as prereleases.
5. Rebuild the website after a promote (the release-channel runbook in the
   th3seus repository describes the deploy step).

## CI overview

| Workflow | Trigger | Secrets |
|----------|---------|---------|
| `ariadne-build.yml` | push to `th3seus/**`, pull requests | none |
| `ariadne-release.yml` | push of a `v*.*.*-*` tag | `release-playground` token in the publish job only |
| `promote.yml` | manual dispatch from a tag ref | `release-prod` token, after owner approval |

All jobs run on GitHub-hosted runners. PX4's upstream workflows are removed on
`th3seus/*` branches because they target PX4's own runners.
