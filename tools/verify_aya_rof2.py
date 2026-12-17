#!/usr/bin/env python3
"""Check a generated Aya port against the same installed RoF2 baseline."""
import argparse
import json
from pathlib import Path
import xml.etree.ElementTree as ET

from convert_aya_rof2 import ARTWORK, Schema, client_file, definitions, reachable, validate


def signature(node):
    return (node.tag, tuple(sorted(node.attrib.items())), (node.text or '').strip(),
            tuple(signature(child) for child in node))


def verify(native, output):
    for path in output.glob('*.xml'):
        declaration = path.read_bytes().splitlines()[0]
        assert declaration == b'<?xml version="1.0" encoding="us-ascii"?>', (
            f'{path.name}: XML declaration incompatible with RoF2 lexer')
    result = validate(native, output, Schema(native / 'SIDL.xml'))
    checked = 0
    report = json.loads((output / 'conversion-report.json').read_text())
    native_art = set(report.get('native_art_preserved', []))
    reparented = {'EQUI_Inventory.xml': 'IW_InvPage', 'EQUI_PetInfoWindow.xml': 'PetInfoWindow'}
    for path in output.glob('EQUI_*.xml'):
        if path.name == 'EQUI_AyaRoF2Resources.xml':
            continue
        baseline = definitions(ET.parse(client_file(native, path.name)).getroot())
        actual = definitions(ET.parse(path).getroot())
        if path.name == 'EQUI_Inventory.xml':
            assert 'IW_ConsumeKrono' in reachable('InventoryWindow', actual), (
                'InventoryWindow: missing required IW_ConsumeKrono control')
        for item, original in baseline.items():
            node = actual.get(item)
            assert node is not None, f'{path.name}: missing native item {item}'
            assert node.tag == original.tag, f'{path.name}: changed type of {item}'
            for field in ('ScreenID', 'EQType', 'InvSlot'):
                old = [signature(e) for e in original.findall(field)]
                new = [signature(e) for e in node.findall(field)]
                assert old == new, f'{path.name}: changed {item}.{field}'
            if f'{path.name}:{item}' in native_art:
                for field in ARTWORK | {'Font'}:
                    assert [signature(e) for e in original.findall(field)] == [
                        signature(e) for e in node.findall(field)
                    ], f'{path.name}: incompatible artwork applied to {item}.{field}'
            for field in ('Pieces', 'Pages'):
                old = [e.text for e in original.findall(field)]
                new = [e.text for e in node.findall(field)]
                if (field == 'Pieces' and reparented.get(path.name) == item
                        and path.name in report.get('explicit_aya_layouts', {})):
                    # The controls moved between pages or into tabs. They
                    # must still be reachable from the same top-level screen.
                    continue
                assert set(old) <= set(new), f'{path.name}: removed {item}.{field}'
            if original.tag == 'Screen':
                assert reachable(item, baseline) <= reachable(item, actual), (
                    f'{path.name}: disconnected a native control from {item}')
            checked += 1
    # The resources must precede any window that uses them.
    includes = [e.text for e in ET.parse(output / 'EQUI.xml').getroot()
                .findall('./Composite/Include')]
    assert includes.index('EQUI_Templates.xml') < includes.index('EQUI_AyaRoF2Resources.xml')
    assert includes.index('EQUI_AyaRoF2Resources.xml') < includes.index('EQUI_PlayerWindow.xml')
    print(f'PASS: {checked} native definitions retained; {result["parsed_files"]} XML files; '
          f'{result["definitions"]} definitions; Aya references and textures resolved.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--native', type=Path,
                        default=Path.home() / '.wine/drive_c/rof2/uifiles/default')
    args = parser.parse_args()
    verify(args.native, args.output)
