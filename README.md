# HS Boot loader

A boot menu for the Akai MPC Sample. It lives on the SD card, sits on top of the
stock firmware and lets you pick which OS runs. Nothing on internal storage changes.
This repo is only the loader. It holds no OS.

## Menu previews

| Edition | Records | SD Card |
|---|---|---|
| Illustrated | ![Records menu with illustrated D.S.B drum pads and waveform](docs/screens/menu-illustrated-records.png) | ![SD Card menu with illustrated D.S.B artwork](docs/screens/menu-illustrated-sdcard.png) |
| Official | ![Records menu with official D.S.B wordmark](docs/screens/menu-official-records.png) | ![SD Card menu with official D.S.B wordmark](docs/screens/menu-official-sdcard.png) |

These 320 × 240 stills were rendered by the loader with demo entries. The
[cover catalogue](docs/COMMUNITY-OS.md) shows the available artwork and links
to each creator’s downloads.

## Current download: one ZIP for firmware 1.3 and 1.4

The current HS Boot download is on [hsdsb.app](https://hsdsb.app/update/#tab-dl),
with its own install steps. It is **one ZIP for both firmware versions** and
uses one layout:

| Files at the card root | Where added OS entries go |
|---|---|
| `autorun/` and `autorun.sh` | `autorun/os/<entry>/` |

Follow the guide on hsdsb.app for that ZIP. The easiest route is the
[SD card updater](https://hsdsb.app/update/), which puts HS Boot on the card
for you. The complete DSB kit already contains HS Boot, so DSB users do not
need a separate loader download.

The source for that one-ZIP build is not on this repository's `main` branch
yet. The rest of this page documents the **developer preview releases** on
GitHub Releases, which are firmware-specific and use the older layouts below.
Do not mix the two sets of instructions.

## Set up your SD card (developer preview releases)

1. Check the stock firmware version in your Sample’s settings. Pick **one ZIP**
   from [GitHub Releases](https://github.com/Holla-Back-Entertainment/hs-boot-loader/releases).
2. Back up your card and use a spare exFAT card for your first test. Extract the
   ZIP **to the card root**, keeping the files and folders shown below in place.
3. Eject the card on your computer, insert it into the Sample, and power on.
   On **1.4**, enable Developer Mode in **Settings → Dev Enhancements (Beta)**
   and accept Akai’s prompt to run the autorun script. On **1.3.0.12**, the
   firmware runs the loader from the `autorun/` folder.
4. Turn the encoder or tap a pad to choose an entry, then push the encoder to
   boot it. In Records or SD Card, hold **SHIFT** and turn the encoder to switch
   between those themes.

| Stock firmware | Files at the card root | Where added OS entries go |
|---|---|---|
| **1.3.0.12** | `autorun/` and its contents | `autorun/os/<entry>/` |
| **1.4.0.7 or 1.4.0.8** | `autorun.sh`, `boot/`, `os/`, and the other extracted files | `os/<entry>/` |

The ZIP contains the loader and its artwork. To add an OS, get the release
from its creator, check its stock-firmware requirements, and put a copy of its
inner `autorun` folder in the OS directory above. Give that copy a unique name
such as `melodee`, and keep the creator's files together. Preserve any separate
content folders their install guide calls for. The
[community catalogue](docs/COMMUNITY-OS.md) links to OS downloads and known
firmware requirements. [OS integration notes](docs/IMPLEMENTING.md) cover
native entries and releases that need a different layout.


On both firmware layouts, the picker opens before HS Boot hashes the stock
firmware or stages the return-to-menu helper. Selecting an entry triggers
the firmware check and any checksums supplied for that entry. Community OS
releases run their own install or startup scripts after selection.

## Change an OS cover

Use a **Records** or **SD Card** ZIP. Both themes use the same artwork.

1. Make a square PNG, ideally **128 × 128 px**. Transparency is supported.
   Keep important details near the centre so they read clearly on the screen.
2. Open the OS entry folder from the table above. Add your PNG as
   **`dsb-cover.png`** beside its launch files. For example, Melodee on 1.4
   uses `os/melodee/dsb-cover.png`.
3. If the entry already contains `dsb-record.png`, back it up and move it out
   of the entry first. A valid `dsb-record.png` takes priority. For a prepared
   record label, use a square PNG and keep its art inside the centre circle.
4. Eject the card and reopen the boot menu. To restore the bundled artwork,
   remove your custom cover and put back any original art you moved.

To change an image supplied by HS Boot, replace the matching PNG in
`boot/art/` on 1.4 or `autorun/boot/art/` on 1.3. The
[cover catalogue](docs/COMMUNITY-OS.md) lists the filenames. For example,
`stock.png` changes Stock and `dsb.png` changes the default D.S.B cover.
An OS entry can still supply its own cover. Cover changes only require editing
the PNG files. Keep the launcher files intact.

## Official D.S.B edition

Look for **`records-official`** or **`sdcard-official`** in
[GitHub Releases](https://github.com/Holla-Back-Entertainment/hs-boot-loader/releases).
Choose 1.3 or 1.4 to match your stock firmware. These ZIPs use the official
flat D.S.B wordmark as the default D.S.B cover and include the supplied neon
red emblem as an alternate. They also include creator artwork for all 21
projects in the catalogue, using logos, boot screens, or creator-published
screenshots. The standard Records and SD Card ZIPs use the illustrated covers.
See the [Official edition artwork credits](src/records/official/CREDITS.md).

To switch to neon, copy `boot/art/official/dsb-neon.png` to
`boot/art/dsb.png`, replacing that file. Copy `dsb-flat.png` from the same
`official` folder to switch back. On 1.3, these paths are inside `autorun/`.
These files are covers for D.S.B entries you add to the loader.

![Official edition artwork](docs/screens/official-covers.png)

## Screens

Renders from this repo's own drawing code (`sh tools/render_menu.sh`, aarch64 Linux), shown at 2x.
They use example entries. These renders are not captures from a unit.

| Stock only | Countdown to the last OS |
|---|---|
| ![Menu with only Stock listed](docs/screens/menu-stock-only.png) | ![Menu counting down to My OS](docs/screens/menu-countdown.png) |

| Picking an entry | After two crashes |
|---|---|
| ![Menu with Second OS selected](docs/screens/menu-pick.png) | ![Menu defaulting to Stock after two crashes](docs/screens/menu-crash-fallback.png) |

![Loading screen for My OS](docs/screens/splash-loading.png)

Screen capture from a firmware 1.4 Sample, 26 Nov 2026, with a dummy test entry:

![HS Boot menu captured on a firmware 1.4 Sample](docs/screens/hardware-menu-fw14.png)

## Menu themes

Classic shows all OS names in a scrolling list. Carousel slides between entries and spins a vinyl record or
SD card for the highlighted entry and displays its name and version below it.
Both use the encoder and pads. The carousel draws its media shapes directly on
the 320 × 240 panel, with no external images to copy. The standalone Records and SD Card builds include the graphical picker and
five credited MPC hardware covers. SHIFT + encoder switches between these
two themes on the device. The ZIPs contain the loader and artwork.
[Community OS cover catalogue](docs/COMMUNITY-OS.md)

| Vinyl record | SD card |
|---|---|
| ![Carousel vinyl record](docs/screens/menu-carousel-record.png) | ![Carousel SD card](docs/screens/menu-carousel-card.png) |

| Records with an MPC2500 cover | SD Card with the same cover |
|---|---|
| ![Records theme](docs/screens/menu-records.png) | ![SD Card theme](docs/screens/menu-sdcard.png) |

## How it runs

1. The stock app (`ac50.service`) starts. Root is read-only, so nothing can run earlier.
2. The firmware runs the card's `autorun.sh` (on fw 1.4 this needs Developer Mode and
   the "run autorun script?" prompt). `src/boot/autorun.sh.in` is the template.
3. `autorun.sh` checks only `boot.sh` and `hsboot` against pinned sha256 hashes, then
   starts `boot.sh` in its own session.
4. The launcher stages the executable boot files in RAM. The session runs
   `hsboot pick` or `hsrecords pick` to draw the menu on the panel.
5. On a pick, `hsboot splash` shows a Loading screen while `boot.sh` checks that
   entry's own pins, then runs its start script in the foreground.
6. When the start script exits, the menu comes back.

If any step after the stock kill fails, stock is started again, so a bad check never
leaves a dead screen.

## Start script contract (what an OS must do to be an entry)

`sh start.sh`, in the foreground, for as long as the OS runs. Environment:
`HSBOOT_DIR` (the card's autorun folder), `HSBOOT_OS_DIR` (the entry's folder),
`HSBOOT_STOCK` (the stock app binary).

| Exit code | Meaning |
|---|---|
| 100 | "I started stock (ac50.service)". Boot is done. |
| 101 | Same, after a crash. The start stays counted as a crash. |
| 102 | The user left on purpose (SHIFT+STOP). Stock was NOT started; the menu returns and waits (no auto-start). |

Two crashes in a row of the same entry make Stock the menu's default.
`examples/entry-os.sh` is a worked example.

## SHIFT+STOP back to the menu

An OS with no way out of its own gets `hs-menukey.so` first in `LD_PRELOAD`
(`src/boot/hs-menukey.c`). It watches `read()` on the "Surface" rawmidi fd for SHIFT (49)
and STOP (81) held 2 s, then spawns `/tmp/hs-boot/back.sh`, which stops the OS and
re-runs `boot.sh` with `HSBOOT_BACK=1` (menu shown, no auto-start). It only reads: the
panel's bytes pass through untouched.

## Files

- `src/boot/autorun.sh.in`, `autorun.json`: card entry point (fill in `@PINS@` and the firmware hash).
- `src/boot/boot.sh`, `back.sh`: the session and the way back.
- `src/boot/hsboot.c`, `menu.c`, `menu.h`, `bootdraw.h`: the menu, splash screens and entry parsing.
- `src/boot/hs-menukey.c`: the SHIFT+STOP shim.
- `docs/IMPLEMENTING.md`: how to add an OS entry and how to ship a loader-only card.
- `src/hw.h`, `src/font.h`: panel (fb or DRM, plus rawmidi) access and the font.
- `src/display/`: DRM display for firmware 1.4. `src/os/`: theme headers the screens draw with.
- `build.sh`, `tools/make_card.py`: build, check and package the loader-only card.
- `tools/render_menu.c`, `render_menu.sh`: draw the screens in `docs/screens/`.
- `src/boot/check_menu.c`, `check-hs-os.sh`, `tests/check-menukey.sh`: checks.

## Build

```sh
sh build.sh check                       # aarch64 Linux (or CC=<cross gcc>, without `check`)
python3 tools/make_card.py --layout 1.3 --theme records
python3 tools/make_card.py --layout 1.4
python3 tools/make_card.py --layout 1.4 --theme carousel
python3 tools/make_card.py --layout 1.4 --theme records
python3 tools/make_card.py --layout 1.4 --theme sdcard
```

See `docs/IMPLEMENTING.md`.

## Status

- Source is the boot code from the D.S.B Boot card (`feat/dsb-boot`, commit 3831616), which ran
  on firmware 1.3 hardware on 19 Nov 2026.
- This standalone repo builds and passes its checks in a Debian bookworm aarch64 container.
- **First hardware run: 26 Nov 2026, MPC Sample, firmware 1.4**, main at `2eab979`, 1.4 card
  layout plus one dummy test entry.
  - Passed: Akai's autorun prompt, the menu on screen (DRM path, `systemd-run` start), a native
    entry that ran and exited 102 back to the menu, and Stock.
  - The 5 s countdown did not run on the first boot. The menu now ignores zero encoder steps and
    pad touches under velocity 12, and logs the message that stops the countdown. Retested the
    same day with that change: the countdown timed out and started the test entry. The original
    trigger was never logged, so the cause is likely, not proven.
  - Not tested: SHIFT+STOP, an unchanged OS release folder, the pin and crash fallbacks.
- The 1.3.0.12 firmware runner, framebuffer, virtual panel, theme switch and
  automatic Stock recovery were exercised in Virtual MPC Sample. The standalone
  1.3 packages are developer previews and still need a physical-device pass.
- Classic and Carousel loaded on firmware 1.4.0.8 and returned to Stock automatically after two test-entry failures.
- On firmware 1.4.0.8 the integrated D.S.B menu shared its SD card with a Mac, accepted a Mac eject, remounted the card and displayed the picker again. The test used scripted selection and confirmation.
- The Records and SD Card ZIPs include the `hsrecords` graphical picker. Classic and Carousel use `hsboot`.
- `back.sh` knows how to stop a few specific OSes (stock-app based, HS Tools, MPC Simple). An OS
  with other processes should exit 102 itself, or add its process to `back.sh`.
- The menu and splash screens carry Henry Skillz branding (`bootdraw.h`, `src/os/`).

MIT licence for the code: see `LICENSE` and `NOTICE.txt`. The Henry Skillz, D.S.B and
Drums Sample Bass names and artwork are reserved.
