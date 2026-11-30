# HS Boot loader

A boot menu for the Akai MPC Sample. It lives on the SD card, sits on top of the
stock firmware and lets you pick which OS runs. Nothing on internal storage changes.
This repo is only the loader. It holds no OS.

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
4. `boot.sh` copies the boot files to `/tmp/hs-boot` (the card is noexec), stops the
   stock app, and runs `hsboot pick`: the menu, drawn straight to the panel.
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
- `boot.sh` can use `hsrecords` (a graphical picker) when a card ships it; it is not in this repo,
  so the menu is `hsboot`'s.
- `back.sh` knows how to stop a few specific OSes (stock-app based, HS Tools, MPC Simple). An OS
  with other processes should exit 102 itself, or add its process to `back.sh`.
- The menu and splash screens carry Henry Skillz branding (`bootdraw.h`, `src/os/`).

MIT licence for the code: see `LICENSE` and `NOTICE.txt`. The Henry Skillz, D.S.B and
Drums Sample Bass names and artwork are reserved.
