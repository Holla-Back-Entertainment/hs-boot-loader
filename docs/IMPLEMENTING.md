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
| `HSBOOT_MENUKEY` | path of the SHIFT+STOP shim, if active (already in `LD_PRELOAD`) |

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

Every entry gets this with no code: `hs-menukey.so` is put first in `LD_PRELOAD` and
watches the panel for SHIFT+STOP held 2 s, then runs `back.sh`, which closes the process
that was reading the buttons and returns to the menu. The shim only reads the panel's
rawmidi stream (the card named "Surface") and passes all bytes through.

If your app handles SHIFT+STOP itself (saving first, say), put an empty file named
`hs-own-exit` in your OS folder and return 102 when it exits.

It does not reach an app that is:

- started as a systemd service (services do not inherit `LD_PRELOAD`),
- statically linked,
- reading the buttons without libc `open`/`read` on the rawmidi device.

Do not clear or overwrite `LD_PRELOAD` (append to it), and do not restart your app in a
loop without stopping when `/run/hs-boot/back` exists.

### Optional: pinning your files

`autorun.sh` hands the loader a `pins` list (`sha256  path`). Entries whose files
appear in it are verified before start; entries with no lines in it are not checked.

## B. Shipping it to stock users with no pre-loaded OS

Goal: a user with an untouched Sample downloads one zip, copies it to an SD card,
and gets a menu with Stock, and can add any OS later by dropping a folder in.

### Card layout (loader-only)

| Firmware | Where the loader sits on the card |
|---|---|
| 1.3 | `autorun/` folder: `autorun/autorun.sh`, `autorun/boot/`, `autorun/os/` |
| 1.4 | card root: `autorun.sh`, `boot/`, `os/` |

Both hold `autorun.sh`, `autorun.json`, `autorun.check`, `boot/` (the two scripts, the two
binaries, LICENSE and NOTICE) and an empty `os/`. In section A, `<card>/autorun/os/` is
`<card>/os/` on 1.4. With `os/` empty the menu defaults to Stock. The 1.4 layout also offers SD Card Access. Dropped-in folders need
no re-signing.

For download, setup and PNG placement instructions, see
[Set up your SD card](../README.md#set-up-your-sd-card) and
[Change an OS cover](../README.md#change-an-os-cover).

### Build the starter zip

```sh
sh build.sh check                       # aarch64 Linux: builds out/hsboot, out/hs-menukey.so, runs checks
python3 tools/make_card.py --layout 1.3
python3 tools/make_card.py --layout 1.4
python3 tools/make_card.py --layout 1.4 --theme carousel
python3 tools/make_card.py --layout 1.4 --theme records
python3 tools/make_card.py --layout 1.4 --theme sdcard
```

The classic build produces `out/hs-boot-loader-<layout>.zip`. The carousel build
adds `-carousel` to the filename and includes an empty `boot/carousel` marker.
Choose one ZIP. With the Sample powered off, add or remove that marker inside
the loader's `boot/` directory to switch themes on your next boot. Use a spare SD
card for the loader-only ZIP if your current card already has an autorun launcher.

Records and SD Card add `boot/hsrecords`, credited classic MPC covers in
`boot/art/`, and a default theme in `dsb-boot.conf`. Both builds support
SHIFT + encoder turn to switch themes. An entry can also supply its own
`dsb-record.png` or `dsb-cover.png` in its OS folder.

Add `--branding official` to a Records or SD Card build to produce an
`-official.zip` using the official D.S.B wordmark and alternate neon emblem.
For example, `python3 tools/make_card.py --layout 1.3 --theme records --branding official`.

The builder includes the stock-app hash for
1.3 and for 1.4.0.7. For another firmware add `--fw <sha256>` or `--fw-from <copy of the stock app>`
(repeatable). Label simulator-only builds as developer previews and report the hardware coverage separately.

### Firmware 1.4 notes (menu, test entry and Stock run on hardware 26 Nov 2026; see README)

- No `/dev/fb0`: the menu falls back to DRM (`src/display/`, taken from the D.S.B 1.4 display work).
  When `hsboot` exits, the DRM picture goes with it, so the Loading screen may go dark
  before the OS draws.
- The session is started with `systemd-run` so it outlives the firmware's autorun service.
- Entry OSes must themselves support 1.4. A 1.3-only OS will not work there.
- If the firmware skips the autorun prompt (seen on our unit), nothing runs and stock stays up.
  Reboot with the card in.

### SD Card Access (1.4)

Select **SD Card Access** and push the encoder to confirm the USB handoff.
The loader unmounts the card before presenting it to the computer as USB storage.
Eject the drive on your computer when finished. The loader takes the card back
and returns to the menu. USB MIDI and networking pause during the transfer.
The loader requires the stock USB gadget scheme and a removable SD card it can
unmount. The USB eject and return path was checked on firmware 1.4.0.8 with the integrated D.S.B menu and a Mac.

### User install (put this on the download page)

1. On firmware 1.4, enable Developer Mode on the Sample (`Enhancements.DeveloperPanel=1`; the app's
   developer setting).
2. Copy the zip's contents to the card root, insert the card, power on.
3. Wait about 10 s. When the stock app asks "run autorun script?", accept.
4. The menu appears (about 9.6 s after power-on). Pick Stock or an added OS.
5. To remove: delete the files or take the card out.

### Behaviour users should know

- **Safe by default:** if hashes do not match, the firmware is not the tested one, a
  start fails, or an OS starts no app, the loader starts stock again.
- **Firmware gate:** an OS only starts on firmware whose stock-app hash is in `FW` (a
  space-separated list). A new Akai firmware needs a new starter release, else users get stock.
- **Boot time:** stock shows for about 9 s first; that is firmware and cannot be removed.
- **Prompt:** the Developer Mode autorun prompt is Akai's. We cannot skip it.
- **Networking:** OSes that stop the stock app also drop the USB network, so SSH
  is not available in them.

### Legal and attribution

- The Henry Skillz, D.S.B and Drums Sample Bass names and artwork are reserved (`LICENSE`).
- The loader code is MIT (`LICENSE`). Keep `NOTICE.txt` with it: it credits SampleBoot, the fonts and
  the signing method. The builder puts both on the card.
- Third-party OSes stay under their own licences. Do not bundle one without
  the author's permission.
- Avoid "MPC" and Akai marks in public product names.

## Checks before release

- `sh build.sh check`: menu parsing, DRM display (mocked), SHIFT+STOP shim, boot session
  with firmware and pin gates. Linux only.
- Hardware, per firmware: cold boot, menu visible, pick each entry, SHIFT+STOP back,
  pull the card, a bad-pin card falls back to stock.
