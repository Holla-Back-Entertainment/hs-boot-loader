# Implementing HS Boot

Two audiences: (A) an OS developer who wants to appear in the menu, and (B) us shipping
the loader to stock-firmware users as a loader-only card. Written from reading the
source in this repo. Items marked "unverified" have not been run from this layout.

## The one rule

The loader cannot live inside the stock firmware. Root is read-only and the stock app
starts first, so everything here runs from the SD card, after stock is up. Take the
card out and the Sample is plain stock again.

## A. Making your OS a menu entry (any developer, any OS)

You do not need to change your OS to the loader's internals. Pick one route.

### Route 1: drop in your existing release folder (no code changes)

If your OS already ships as an SD-card autorun folder (an `autorun.sh`, optionally an
`autorun.json` naming its script), copy that folder to:

```
<card>/autorun/os/<your-folder>/
```

The loader lists it automatically (kind `autorun`) and runs it the way the firmware does:
`sh <script>` as root, from that folder. Optional label files in the folder:
`dsb-record.txt` (line 1 = menu name, line 2 = small sub-line) or `sampleboot.txt` (line 1 = name).
Otherwise the folder name is the menu name. Your app must be up within 60 s of the
script returning, otherwise the loader starts stock and counts a crash.

Note: an `autorun` entry is the OS's own release unchanged and is not hash-pinned.

### Route 2: native entry (recommended, gives you a clean exit)

Create `<card>/autorun/os/<name>/os.json`:

```json
{ "name": "My OS", "version": "1.0", "start": "start.sh" }
```

`start` is a path relative to the folder, no `..`. Unknown keys are ignored.
The loader runs `sh start.sh` in the foreground, as root, for as long as your OS runs.
Environment it provides:

| Variable | Meaning |
|---|---|
| `HSBOOT_DIR` | the card's `autorun/` folder |
| `HSBOOT_OS_DIR` | your entry's folder |
| `HSBOOT_STOCK` | path of the stock app binary |
| `HSBOOT_MENUKEY` | path of the SHIFT+STOP shim, if active |

Your start script must:

1. Stock is already stopped. Do not start it unless you are handing back.
2. Copy anything you execute to RAM (`/tmp`): the card is mounted `noexec`.
3. Run your app in the foreground.
4. Exit with the right code:

| Exit | Use when | Loader does |
|---|---|---|
| 102 | user left on purpose (SHIFT+STOP) | back to menu, waits for a pick, no crash |
| 100 | you started stock (`systemctl start ac50.service`) | boot done, not a crash |
| 101 | you crashed and started stock | boot done, counted as a crash |
| other | anything else | menu returns, counted as a crash |

An entry counts as crashed until it has run 120 s. Two crashes in a row of the same
entry make Stock the menu's default.

### SHIFT+STOP back to the menu

If your app has no exit of its own, do nothing: `hs-menukey.so` is put first in
`LD_PRELOAD` and watches the panel for SHIFT+STOP held 2 s, then runs `back.sh`, which
stops your app and returns to the menu. If you have your own exit, return 102.
The shim only reads the panel's rawmidi stream (the card named "Surface") and
passes all bytes through.

### Optional: pinning your files

`autorun.sh` hands the loader a `pins` list (`sha256  path`). Entries whose files
appear in it are verified before start; entries with no lines in it are not checked.

## B. Shipping it to stock users with no pre-loaded OS

Goal: a user with an untouched Sample downloads one zip, copies it to an SD card,
and gets a menu with Stock, and can add any OS later by dropping a folder in.

### Card layout (loader-only)

```
<card root>/
  autorun.sh                  # the firmware runs this (fw 1.4: shared package root)
  autorun/
    autorun.sh   autorun.json # from src/boot/autorun.sh.in + autorun.json, PINS filled in
    boot/  boot.sh  back.sh  hsboot  hs-menukey.so
    os/                       # empty: users or OS authors add folders here
    hs-boot.state             # created by the loader
```

With `os/` empty the menu shows only Stock. Everything else is added by copying a folder.
Dropped-in folders need no re-signing.

Layout caveat: this is the fw 1.3 layout (an `autorun/` folder). On fw 1.4 our own card
uses a root `autorun.sh` plus a package folder (`DSB-Performance/`) instead, and the
card mounts at `/media/HS_OS`. This loader has not been re-laid-out for 1.4 in this repo
(unverified): `DIR` in `autorun.sh` is the folder that holds `boot/` and `os/`, so point
it there.

### Build steps for the starter zip

1. Cross-build `hsboot` and `hs-menukey.so` for aarch64 Linux (commands in the README).
2. Compute `FW`: sha256 of `/usr/bin/MPC Sample` for each firmware you support
   (read it from a real unit).
3. Fill `autorun.sh.in`: `FW=` and `PINS=` (sha256 of `boot/boot.sh`, `boot/hsboot`,
   `boot/back.sh`, `boot/hs-menukey.so`, one `sha256  path` per line). Save as `autorun.sh`.
4. Zip the layout above. Test on hardware before publishing (see checks below).

**Gap: the card builder is not in this repo.** The original `make_card.py` fills `@PINS@`
and `FW` and signs the card. Until it is ported or rewritten (about 60 lines of
Python: hash, substitute, zip), steps 3-4 are manual.

### User install (put this on the download page)

1. Enable Developer Mode on the Sample (`Enhancements.DeveloperPanel=1`; the app's
   developer setting).
2. Copy the zip's contents to the card root, insert the card, power on.
3. Wait about 10 s. When the stock app asks "run autorun script?", accept.
4. The menu appears (about 9.6 s after power-on). Pick Stock or an added OS.
5. To remove: delete the files or take the card out.

### Behaviour users should know

- **Safe by default:** if hashes do not match, the firmware is not the tested one, a
  start fails, or an OS starts no app, the loader starts stock again.
- **Firmware gate:** it only runs on firmware whose stock-app hash is in `FW`. A new
  Akai firmware needs a new starter release, else users just get stock. Unverified:
  support for more than one hash needs `FW` to become a list (it is a single value now).
- **Boot time:** stock shows for about 9 s first; that is firmware and cannot be removed.
- **Prompt:** the Developer Mode autorun prompt is Akai's. We cannot skip it.
- **Networking:** OSes that stop the stock app also drop the USB network, so SSH
  is not available in them.

### Legal and attribution

- Ship `boot/NOTICE.txt` crediting SampleBoot (MIT), whose `autorun` entry behaviour
  this follows. It is not in this repo yet.
- Third-party OSes stay under their own licences. Do not bundle one without
  the author's permission.
- Add a licence to this repo before anyone else redistributes it.
- Avoid "MPC" and Akai marks in public product names.

## Checks before release

- `check_menu.c`: parsing, entry list, crash fallback (host build, no hardware).
- `tests/check-menukey.sh`: SHIFT+STOP shim (Linux only: `LD_PRELOAD`).
- Hardware: cold boot, pick each entry, SHIFT+STOP back, pull card, a bad-pin card
  falls back to stock.
