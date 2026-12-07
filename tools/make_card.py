#!/usr/bin/env python3
"""Assemble the loader-only HS Boot card: a zip that holds the menu and nothing else.

  tools/make_card.py [--layout 1.3|1.4]                      (uses the known stock hash for that layout)
  tools/make_card.py --theme records --branding official     (use the official D.S.B cover)
  tools/make_card.py --fw <sha256> [--fw <sha256> ...]        (add more tested firmwares)
  tools/make_card.py --fw-from /path/to/'MPC Sample' ...      (hash read from a copy of the stock app)
  tools/make_card.py --check-sign <folder>                    (verify an existing autorun.check)
  tools/make_card.py --version 1.2.0 --releases <dir>         (copy the zip into <dir>, list it in <dir>/releases.json)

--bin holds the built hsboot and hs-menukey.so (aarch64). Output: out/card-<layout>/ and
out/hs-boot-loader-<layout>.zip. Layout 1.3 puts everything in autorun/ (the zip is unzipped at the card
root). Layout 1.4 puts autorun.sh at the card root with boot/ and os/ beside it. autorun.sh finds its own
folder, so the same file works in both. The os/ folder starts empty: add OS folders to it.
hs-installed.json beside autorun.sh says which loader version and layout the card holds (for the updater).
"""
import argparse
import hashlib
import json
import shutil
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src" / "boot"
# autorun.check = sha256(autorun.json + autorun.sh + runner salt). Method and salt as published by
# orrpunk-art/mpc-sample-root-ssh.
FIRMWARE_SALT = b"f7bed1c9-7e90-4731-9194-c996666b4331"
BOOT_FILES = ["boot/boot.sh", "boot/back.sh", "boot/hsboot", "boot/hs-menukey.so"]
# sha256 of the stock app on the firmwares our own cards were built for
KNOWN_FW = {"1.3": "b6584cba76e416e432ad202509099d34373dc2c3d6a8fb625f5678bf0193b508",
            "1.4": "2271252ffded26830546d4ee1852e39a2c1f4c574a40c47fba10b5a397727ec2"}  # 1.4.0.7
# firmware names for releases.json: only hashes whose firmware version is known for sure
FW_NAMES = {KNOWN_FW["1.3"]: "1.3.0.12", KNOWN_FW["1.4"]: "1.4.0.7"}
OS_README = """Put OS folders here: one folder per OS.
- An OS release folder that has an autorun.sh (and optional autorun.json) works as it is.
- A native entry has os.json {"name": "...", "version": "...", "start": "start.sh"} and a start.sh.
Take a folder out to remove it. The menu always keeps Stock.
"""


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def sign(folder: Path) -> str:
    data = (folder / "autorun.json").read_bytes() + (folder / "autorun.sh").read_bytes() + FIRMWARE_SALT
    return hashlib.sha256(data).hexdigest()


def build(bindir: Path, fws: list[str], layout: str, theme: str, branding: str = "community",
          version: str = "dev") -> Path:
    for h in fws:
        if len(h) != 64 or any(c not in "0123456789abcdef" for c in h):
            raise SystemExit(f"not a sha256: {h}")
    need = [bindir / "hsboot", bindir / "hs-menukey.so"]
    if theme in {"records", "sdcard"}:
        need.append(bindir / "hsrecords")
    miss = [p.name for p in need if not p.is_file()]
    if miss:
        raise SystemExit(f"{', '.join(miss)} missing in {bindir}: build them first (README)")
    suffix = layout if theme == "classic" else f"{layout}-{theme}"
    if branding == "official":
        suffix += "-official"
    card = ROOT / "out" / f"card-{suffix}"
    shutil.rmtree(card, ignore_errors=True)
    auto = card / "autorun" if layout == "1.3" else card
    (auto / "boot").mkdir(parents=True)
    (auto / "os").mkdir()
    if theme in {"records", "sdcard"}:
        shutil.copy2(bindir / "hsrecords", auto / "boot" / "hsrecords")
        art = auto / "boot" / "art"
        shutil.copytree(ROOT / "src" / "records" / "art", art)
        if branding == "official":
            official = ROOT / "src" / "records" / "official"
            alternatives = art / "official"
            alternatives.mkdir()
            for cover in official.glob("*.png"):
                if cover.name in {"dsb-flat.png", "dsb-neon.png"}:
                    shutil.copy2(cover, alternatives)
                else:
                    shutil.copy2(cover, art)
            shutil.copy2(official / "dsb-flat.png", art / "dsb.png")
            shutil.copy2(official / "CREDITS.md", art / "OFFICIAL-CREDITS.md")
        catalogue = (ROOT / "docs" / "COMMUNITY-OS.md").read_text(encoding="utf-8")
        catalogue = catalogue.replace("screens/community-covers.png", "art/community-covers.png")
        catalogue = catalogue.replace("../src/records/art/PHOTO-CREDITS.txt", "art/PHOTO-CREDITS.txt")
        if branding == "official":
            catalogue = catalogue.replace("../src/records/official/CREDITS.md", "art/OFFICIAL-CREDITS.md")
        else:
            official_credits = "https://github.com/Holla-Back-Entertainment/hs-boot-loader/blob/main/src/records/official/CREDITS.md"
            catalogue = catalogue.replace("../src/records/official/CREDITS.md", official_credits)
        (auto / "boot" / "COMMUNITY-OS.md").write_text(catalogue, encoding="utf-8")
        sheet = "official-covers.png" if branding == "official" else "community-covers.png"
        shutil.copy2(ROOT / "docs" / "screens" / sheet, art / "community-covers.png")
        header = ROOT / "src" / "records" / "vendor" / "stb" / "stb_image.h"
        license_text = header.read_text().split("ALTERNATIVE A - MIT License", 1)[1].split("*/", 1)[0]
        (auto / "boot" / "STB-LICENSE.txt").write_text(
            "ALTERNATIVE A - MIT License" + license_text, encoding="utf-8"
        )
        (auto / "dsb-boot.conf").write_text(f"THEME={theme}\n", encoding="ascii")
    if theme == "carousel":
        (auto / "boot" / "carousel").touch()
    shutil.copy2(SRC / "autorun.json", auto)
    for name in ("boot.sh", "back.sh"):
        shutil.copy2(SRC / name, auto / "boot" / name)
    if layout == "1.4":
        shutil.copy2(SRC / "sd-access.sh", auto / "boot" / "sd-access.sh")
    shutil.copy2(bindir / "hsboot", auto / "boot" / "hsboot")
    shutil.copy2(bindir / "hs-menukey.so", auto / "boot" / "hs-menukey.so")
    shutil.copy2(ROOT / "NOTICE.txt", auto / "boot" / "NOTICE.txt")
    shutil.copy2(ROOT / "LICENSE", auto / "boot" / "LICENSE.txt")
    (auto / "os" / "README.txt").write_text(OS_README, encoding="ascii")
    files = [*BOOT_FILES]
    if theme in {"records", "sdcard"}:
        files.append("boot/hsrecords")
    if layout == "1.4":
        files.append("boot/sd-access.sh")
    pins = "\n".join(f"{sha256(auto / p)}  {p}" for p in files)
    tpl = (SRC / "autorun.sh.in").read_text(encoding="ascii")
    if tpl.count("@PINS@") != 1 or tpl.count("@FW@") != 1:
        raise SystemExit("autorun.sh.in must hold @PINS@ and @FW@ once each")
    text = "".join(l for l in tpl.replace("@PINS@", pins).replace("@FW@", " ".join(fws)).splitlines(True)
                   if "ssh" not in l.lower())          # the public loader has no SSH
    (auto / "autorun.sh").write_text(text, encoding="ascii")
    (auto / "autorun.check").write_text(sign(auto), encoding="ascii")
    (auto / "hs-installed.json").write_text(json.dumps({"loader": version, "layout": layout}) + "\n", encoding="ascii")
    zpath = ROOT / "out" / f"hs-boot-loader-{suffix}.zip"
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for p in sorted(card.rglob("*")):
            z.write(p, p.relative_to(card).as_posix())
    print(f"layout {layout}, firmware hashes: {len(fws)}\nautorun.check {sign(auto)}\n{zpath}")
    return zpath


def publish(zpath: Path, releases: Path, layout: str, version: str, fws: list[str]) -> None:
    """Copy the zip into RELEASES and list it in RELEASES/releases.json (other layouts already listed are kept)."""
    releases.mkdir(parents=True, exist_ok=True)
    shutil.copy2(zpath, releases / zpath.name)
    index = releases / "releases.json"
    data = json.loads(index.read_text(encoding="utf-8")) if index.is_file() else {}
    data.setdefault("loader", {})[layout] = {
        "version": version, "zip": zpath.name, "sha256": sha256(zpath),
        "firmware": fws, "firmwareNames": [FW_NAMES[h] for h in fws if h in FW_NAMES],
    }
    index.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    print(index)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", type=Path, default=ROOT / "out", help="folder with hsboot and hs-menukey.so")
    ap.add_argument("--fw", action="append", default=[], help="sha256 of a tested stock app (repeat per firmware)")
    ap.add_argument("--fw-from", action="append", type=Path, default=[], metavar="FILE",
                    help="a copy of the stock app ('MPC Sample'); its sha256 is used")
    ap.add_argument("--layout", choices=["1.3", "1.4"], default="1.4")
    ap.add_argument("--theme", choices=["classic", "carousel", "records", "sdcard"], default="classic")
    ap.add_argument("--branding", choices=["community", "official"], default="community")
    ap.add_argument("--check-sign", type=Path, metavar="DIR", help="verify DIR/autorun.check and exit")
    ap.add_argument("--version", default="dev", help="loader version written to hs-installed.json (default dev)")
    ap.add_argument("--releases", type=Path, metavar="DIR", help="copy the zip into DIR and update DIR/releases.json")
    a = ap.parse_args()
    if a.check_sign:
        ok = (a.check_sign / "autorun.check").read_text().strip() == sign(a.check_sign)
        print("autorun.check OK" if ok else "autorun.check MISMATCH")
        return 0 if ok else 1
    if a.branding == "official" and a.theme not in {"records", "sdcard"}:
        ap.error("--branding official requires --theme records or --theme sdcard")
    fws = [h.lower() for h in a.fw] + [sha256(p) for p in a.fw_from]
    fws = list(dict.fromkeys([KNOWN_FW[a.layout], *fws]))
    zpath = build(a.bin, fws, a.layout, a.theme, a.branding, a.version)
    if a.releases:
        publish(zpath, a.releases, a.layout, a.version, fws)
    return 0


if __name__ == "__main__":
    sys.exit(main())
