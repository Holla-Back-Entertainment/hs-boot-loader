"""Rebuild an existing D.S.B firmware 1.4 installer with a verified integrated snapshot."""
import argparse
import hashlib
from pathlib import Path, PurePosixPath
import re
import zipfile

PACKAGE = "DSB-Performance"
SESSION = Path(__file__).resolve().parents[1] / "src/boot/integrated-session.sh"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def verified(snapshot):
    payload = snapshot / PACKAGE
    manifest = (payload / "files.sha256").read_bytes()
    for line in manifest.decode().splitlines():
        digest, path = line.split("  ", 1)
        path = PurePosixPath(path)
        if path.is_absolute() or ".." in path.parts:
            raise ValueError(f"Unsafe manifest path {path}")
        body = (payload / path).read_bytes()
        if sha(body) != digest:
            raise ValueError(f"Invalid snapshot checksum for {path}")
        yield str(path), body


def build(snapshot, original, output):
    launcher = (snapshot / "autorun.sh").read_text()
    actual_pin = sha((snapshot / PACKAGE / "files.sha256").read_bytes())
    if launcher.count(actual_pin + "  files.sha256") != 1:
        raise ValueError("Launcher and snapshot manifest do not match")
    entries = dict(verified(snapshot))
    entries["session.sh"] = SESSION.read_bytes()
    with zipfile.ZipFile(original) as old:
        names = [name for name in old.namelist() if not name.endswith("/")]
        visible = {match[1] for name in names
                   if (match := re.fullmatch(fr"{PACKAGE}/os/([^/]+)/os.json", name))}
        if "dsb-os" not in visible:
            raise ValueError("Expected an installer with D.S.B Pro")
        keep = visible | {"dsb"}  # Pro still needs the USB trackout helper.
        for name in tuple(entries):
            parts = name.split("/")
            if parts[0] == "os" and (parts[1] not in keep or
                   (len(parts) == 3 and parts[2] == "os.json" and parts[1] not in visible)):
                del entries[name]
        if "sxl" not in visible:
            entries.pop("boot/sxl-bootstrap.sha256", None)
        # Preserve the existing installer-specific instruments and HS25 runtime.
        for name in names:
            if name.startswith(tuple(f"{PACKAGE}/os/{id}/" for id in ("hs25", "hs-treble-bass"))):
                entries[name.removeprefix(PACKAGE + "/")] = old.read(name)
        if "hs-treble-bass" in visible:
            helper = entries["boot/stage-files.sh"].decode()
            helper = helper.replace("start\\.sh|studio\\.sh", "start\\.sh|studio\\.sh|play\\.sh")
            helper = helper.replace("|hs60|sxl) ;;", "|hs60|hs-treble-bass|sxl) ;;")
            helper = helper.replace("        sxl)\n", """        hs-treble-bass)
            chmod 700 "$run/os/hs-treble-bass/play.sh" "$run/os/hs-treble-bass/hs-treble-bass"
            ;;
        sxl)
""")
            entries["boot/stage-files.sh"] = helper.encode()
            session = entries["session.sh"].decode().replace(
                "        stock) exit 0 ;;",
                "        hs-treble-bass) app=./os/hs-treble-bass/play.sh ;;\n        stock) exit 0 ;;")
            entries["session.sh"] = session.encode()
        if {m[1] for name in entries if (m := re.fullmatch(r"os/([^/]+)/os.json", name))} != visible:
            raise ValueError("Refusing to change the installer's OS catalogue")
        manifest = "".join(f"{sha(data)}  ./{name}\n" for name, data in sorted(entries.items())).encode()
        boot = launcher.replace(actual_pin + "  files.sha256", sha(manifest) + "  files.sha256")
        with zipfile.ZipFile(output, "x", zipfile.ZIP_DEFLATED, compresslevel=3) as new:
            for name in names:
                if name != "autorun.sh" and not name.startswith(PACKAGE + "/"):
                    new.writestr(old.getinfo(name), old.read(name))
            new.writestr("autorun.sh", boot)
            new.writestr(PACKAGE + "/files.sha256", manifest)
            for name, data in sorted(entries.items()):
                new.writestr(PACKAGE + "/" + name, data)
    with zipfile.ZipFile(output) as new:
        if new.testzip() is not None:
            raise ValueError(f"Invalid ZIP {output}")
    print(f"{output}  {sha(output.read_bytes())}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("snapshot", "original", "output"):
        parser.add_argument(name, type=Path)
    build(**vars(parser.parse_args()))
