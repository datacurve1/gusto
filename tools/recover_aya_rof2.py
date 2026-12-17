#!/usr/bin/env python3
"""After closing EQ, restore characters using Aya to the default skin."""
from datetime import datetime
from pathlib import Path
import re
import shutil


def recover(game):
    count = 0
    for path in game.glob('UI_*.ini'):
        data = path.read_bytes()
        updated = re.sub(rb'(?im)^(UISkin[ \t]*=)Aya-RoF2(?:-Test)?[ \t]*\r?$',
                         lambda m: m[1] + b'Default' + (b'\r' if m[0].endswith(b'\r') else b''), data)
        if updated != data:
            backup = path.with_name(path.name + datetime.now().strftime('.aya-recovery-%Y%m%d-%H%M%S-%f.bak'))
            shutil.copy2(path, backup)
            path.write_bytes(updated)
            print(f'Restored Default skin: {path.name}; backup: {backup.name}')
            count += 1
    print(f'Recovered {count} character configuration(s). Start EQ normally; do not load Aya yet.')


if __name__ == '__main__':
    recover(Path.home() / '.wine/drive_c/rof2')
