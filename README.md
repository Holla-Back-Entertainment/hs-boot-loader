# HS Boot loader

A boot menu for the Akai MPC Sample. It lives on the SD card, sits on top of the
stock firmware and lets you pick which OS runs. Nothing on internal storage changes.
This repo is only the loader. It holds no OS.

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
- `src/hw.h`, `src/font.h`: panel (fb + rawmidi) access and the font.
- `src/boot/check_menu.c`, `check-hs-os.sh`, `tests/check-menukey.sh`: checks.

## Build (aarch64 Linux, native or cross)

```sh
gcc -O2 -Wall -Wextra -Werror -o out/hsboot src/boot/hsboot.c src/boot/menu.c
gcc -O2 -Wall -Wextra -Werror -shared -fPIC -o out/hs-menukey.so src/boot/hs-menukey.c -ldl -lpthread
```

## Status and gaps

- Source is the boot code from the D.S.B Boot card, branch `feat/dsb-boot` (with the
  SHIFT+STOP commit 3831616). It ran on hardware on 19 Nov 2026.
- Not yet built or run from this standalone layout. `check-hs-os.sh` expects the
  full card build (`../../out`) and needs adapting.
- `boot.sh` can use `hsrecords` (a graphical picker) when a card ships it, and falls
  back to `hsboot`'s text menu. `hsrecords` is not in this repo.
- The splash screens carry Henry Skillz branding (`bootdraw.h`). Change it for your own build.
- No licence yet. Do not redistribute until one is added.
