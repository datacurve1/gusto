#!/usr/bin/env python3
"""Install the generated Aya skin and verify every copied file."""
import argparse
from pathlib import Path
import json
import re
import shutil
import tempfile


def install(source, destination):
    if source.resolve() == destination.resolve():
        raise ValueError('Source and destination must be different directories')
    if (source / 'DO_NOT_INSTALL.txt').exists():
        raise ValueError((source / 'DO_NOT_INSTALL.txt').read_text().strip())
    files = sorted(p for p in source.iterdir() if p.is_file())
    if not (source / 'EQUI.xml').is_file():
        raise ValueError(f'No generated skin in {source}')
    expected_header = b'<?xml version="1.0" encoding="us-ascii"?>'
    for path in source.glob('*.xml'):
        if path.read_bytes().splitlines()[0] != expected_header:
            raise ValueError(f'Outdated XML header: {path}; refusing installation')
    destination.parent.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix='.aya-install-', dir=destination.parent))
    try:
        for path in files:
            target = stage / path.name
            shutil.copy2(path, target)
            if target.read_bytes() != path.read_bytes():
                raise RuntimeError(f'Copy verification failed: {target}')
        if destination.is_symlink():
            raise ValueError(f'Refusing to replace a symbolic link: {destination}')
        if destination.exists():
            shutil.rmtree(destination)
        stage.rename(destination)
    finally:
        if stage.exists():
            shutil.rmtree(stage)
    print(f'INSTALLED AND VERIFIED: {len(files)} files in {destination}')
    print(f'After entering the world with Default, test using /loadskin {destination.name}')


def cleanup_aya(destination):
    """Remove only Aya test installs and the backups made by our tools."""
    uifiles = destination.parent
    game = uifiles.parent
    for path in game.glob('UI_*.ini'):
        data = path.read_bytes()
        updated = re.sub(rb'(?im)^(UISkin[ \t]*=)Aya-RoF2-Test([ \t]*\r?)$',
                         lambda m: m[1] + b'Default' + m[2], data)
        if updated != data:
            path.write_bytes(updated)
            print(f'Reset removed test skin to Default: {path.name}')
    paths = [uifiles / 'Aya-RoF2-Test']
    for pattern in ('Aya-RoF2.backup-*', 'Aya-RoF2-Test.backup-*'):
        paths.extend(uifiles.glob(pattern))
    paths.extend(game.glob('UI_*.ini.aya-recovery-*.bak'))
    for path in paths:
        if path == destination:
            continue
        if path.is_symlink() or path.is_file():
            path.unlink()
        elif path.is_dir():
            shutil.rmtree(path)
        else:
            continue
        print(f'Removed: {path}')


def mercenary_positions(data, dock):
    pet = re.search(rb'(?ms)^\[PetInfoWindow\]\r?\n(.*?)(?=^\[|\Z)', data)
    if pet is None:
        return {}
    coords = dict(re.findall(rb'(?m)^([XY]Pos\d+x\d+)[ \t]*=[ \t]*(-?\d+)[ \t]*\r?$', pet[1]))
    width, height = dock['size']
    dx, dy = dock['pet_offset']
    positions = {}
    for key, value in coords.items():
        if not key.startswith(b'XPos'):
            continue
        resolution = key[4:]
        y_key = b'YPos' + resolution
        if y_key not in coords:
            continue
        screen_width, screen_height = map(int, resolution.split(b'x'))
        x, y = int(value) + dx, int(coords[y_key]) + dy
        if 0 <= x <= screen_width - width and 0 <= y <= screen_height - height:
            positions[key] = str(x).encode('ascii')
            positions[y_key] = str(y).encode('ascii')
    return positions


def reset_ported_geometry(destination, previous_revision):
    report = json.loads((destination / 'conversion-report.json').read_text())
    if not report.get('explicit_aya_layouts') or report.get('layout_revision') == previous_revision:
        return
    game = destination.parent.parent
    defaults = report.get('geometry_resets', ['GroupWindow', 'SelectorWindow', 'InventoryWindow'])
    upgrades = report.get('geometry_resets_by_installed_revision', {})
    windows = set(upgrades.get(str(previous_revision), defaults))
    if previous_revision is None:
        windows.update(('GroupWindow', 'SelectorWindow', 'InventoryWindow'))
    merge_revision = report.get('pet_status_merge_revision')
    status_options = {}
    if merge_revision and (previous_revision is None or previous_revision < merge_revision):
        player_visible = b'1' if report.get('show_attack_window') else b'0'
        status_options = {'PlayerWindow': {b'Show': player_visible},
                          'PetInfoWindow': {b'Show': b'1', b'PopupOnPet': b'0'}}
    dock = report.get('mercenary_dock')
    apply_dock = dock and (previous_revision is None or previous_revision < dock['revision'])
    for path in game.glob('UI_*.ini'):
        data = path.read_bytes()
        if not re.search(rb'(?im)^UISkin[ \t]*=[ \t]*Aya-RoF2[ \t]*\r?$', data):
            continue
        window_options = dict(status_options)
        if apply_dock:
            positions = mercenary_positions(data, dock)
            if positions:
                window_options['MMGW_ManageWnd'] = positions
        section = None
        lines = []
        found_option_sections = set()
        newline = b'\r\n' if b'\r\n' in data else b'\n'
        for line in data.splitlines(keepends=True):
            header = re.match(rb'^\[([^\]]+)\]', line)
            if header:
                section = header[1].decode('ascii', errors='replace')
                if section in window_options:
                    found_option_sections.add(section)
                    lines.append(line.rstrip(b'\r\n') + newline)
                    lines.extend(key + b'=' + value + newline
                                 for key, value in window_options[section].items())
                    continue
            key = line.split(b'=', 1)[0].strip()
            if key in window_options.get(section, {}):
                continue
            geometry = re.fullmatch(rb'(?:Restore)?(?:XPos|YPos|Width|Height)(?:Windowed|\d+x\d+)?', key)
            if previous_revision is not None and previous_revision >= 2:
                # Later rendering fixes resize the affected windows without
                # discarding positions the user has already arranged.
                geometry = re.fullmatch(rb'(?:Restore)?(?:Width|Height)(?:Windowed|\d+x\d+)?', key)
            if section in windows and geometry:
                continue
            lines.append(line)
        updated = b''.join(lines)
        if found_option_sections or 'MMGW_ManageWnd' in window_options:
            for section, options in window_options.items():
                if section not in found_option_sections:
                    updated = updated.rstrip(b'\r\n') + newline
                    updated += b'[' + section.encode('ascii') + b']' + newline
                    updated += b''.join(key + b'=' + value + newline for key, value in options.items())
        if updated != data:
            path.write_bytes(updated)
            print(f'Applied Aya layout revision {report.get("layout_revision")} geometry: {path.name}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path,
                        default=Path(__file__).resolve().parents[1] / 'build/Aya-RoF2')
    parser.add_argument('--destination', type=Path,
                        default=None)
    args = parser.parse_args()
    destination = args.destination or Path.home() / '.wine/drive_c/rof2/uifiles' / args.source.name
    previous_report = destination / 'conversion-report.json'
    previous_revision = json.loads(previous_report.read_text()).get('layout_revision') if previous_report.exists() else None
    from verify_aya_rof2 import verify
    verify(destination.parent / 'default', args.source)
    install(args.source, destination)
    reset_ported_geometry(destination, previous_revision)
    if destination.name == 'Aya-RoF2':
        cleanup_aya(destination)
