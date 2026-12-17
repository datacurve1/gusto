#!/usr/bin/env python3
"""Set EQ's startup display mode after closing the game; back up the INI."""
import argparse
from datetime import datetime
from pathlib import Path
import re
import shutil


def fullscreen_config(data, windowed=False):
    pattern = rb"(?im)^(WindowedMode[ \t]*=)[^\r\n]*"
    value = b"TRUE" if windowed else b"FALSE"
    updated, count = re.subn(pattern, lambda match: match[1] + value, data)
    if count != 1:
        raise ValueError(f"Expected one WindowedMode setting, found {count}")
    if windowed:
        # A desktop-sized window with negative offsets looks fullscreen and can
        # leave the client area partly outside the monitor.
        for section, key, value in (
            (b"Defaults", b"WindowedModeXOffset", b"80"),
            (b"Defaults", b"WindowedModeYOffset", b"80"),
            (b"VideoMode", b"WindowedWidth", b"1280"),
            (b"VideoMode", b"WindowedHeight", b"720"),
        ):
            updated = set_ini_value(updated, section, key, value)
    return updated


def set_ini_value(data, section, key, value):
    header = re.search(rb"(?im)^\[" + re.escape(section) + rb"\][ \t]*\r?$", data)
    if header is None:
        raise ValueError(f"Missing INI section: {section.decode()}")
    following = re.search(rb"(?m)^\[", data[header.end():])
    end = header.end() + following.start() if following else len(data)
    body = data[header.end():end]
    pattern = rb"(?im)^(" + re.escape(key) + rb"[ \t]*=)[^\r\n]*"
    body, count = re.subn(pattern, lambda match: match[1] + value, body)
    if count > 1:
        raise ValueError(f"Duplicate INI setting: {key.decode()}")
    if not count:
        newline = b"\r\n" if b"\r\n" in data else b"\n"
        if not body.endswith(b"\n"):
            body += newline
        body += key + b"=" + value + newline
    return data[:header.end()] + body + data[end:]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--windowed", action="store_true",
                        help="Restore a 1280x720 window positioned at 80,80")
    parser.add_argument("ini", nargs="?", type=Path,
                        default=Path.home() / ".wine/drive_c/rof2/eqclient.ini")
    args = parser.parse_args()
    original = args.ini.read_bytes()
    updated = fullscreen_config(original, args.windowed)
    mode = "Windowed" if args.windowed else "Fullscreen"
    if updated == original:
        print(f"{mode} startup is already enabled.")
    else:
        backup = args.ini.with_name(args.ini.name + datetime.now().strftime(".%Y%m%d-%H%M%S-%f.bak"))
        shutil.copy2(args.ini, backup)
        args.ini.write_bytes(updated)
        print(f"Enabled {mode.lower()} startup. Backup: {backup}")
