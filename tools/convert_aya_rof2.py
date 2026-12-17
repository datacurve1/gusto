#!/usr/bin/env python3
"""Build a local Aya visual port using the installed RoF2 UI as its baseline.

No game files are modified. The output uses RoF2's default fallback for windows
that Aya does not customize. Game artwork is packaged locally, not committed.
"""
import argparse
from copy import deepcopy
from functools import lru_cache
import json
from pathlib import Path
import shutil
import xml.etree.ElementTree as ET

NS = '{EverQuestData}'
PREFIX = 'AYA_ROF2_'
# Preserve native geometry and behavior except for windows whose entire native
# piece graph is represented by Aya. Colors, artwork and fonts are portable.
VISUAL = {
    'DrawTemplate', 'ButtonDrawTemplate', 'GaugeDrawTemplate', 'Animation',
    'SliderDrawTemplate', 'FillTint', 'LinesFillTint', 'DrawLinesFill',
    'TextColor', 'DisabledColor', 'MouseoverColor', 'PressedColor', 'Font',
    'UseCustomMouseoverColor', 'UseCustomDisabledColor', 'UseCustomPressedColor',
    'TabBorderTemplate', 'PageBorderTemplate',
}
GEOMETRY = {'Location', 'Size', 'RelativePosition', 'TextOffsetX', 'TextOffsetY',
            'GaugeOffsetX', 'GaugeOffsetY', 'DecalOffset', 'DecalSize'}
LINKS = {'Pieces', 'Pages'}
ARTWORK = {'DrawTemplate', 'ButtonDrawTemplate', 'GaugeDrawTemplate',
           'Animation', 'SliderDrawTemplate', 'TabBorderTemplate',
           'PageBorderTemplate'}


def client_file(directory, name):
    path = directory / name
    if path.exists():
        return path
    matches = [p for p in directory.iterdir() if p.name.lower() == name.lower()]
    if len(matches) != 1:
        raise ValueError(f'Missing or ambiguous client file: {path}')
    return matches[0]


class Schema:
    def __init__(self, path):
        self.types = {}
        for node in ET.parse(path).getroot().iter(NS + 'ElementType'):
            parent = node.find(NS + 'superType')
            self.types[node.get('name')] = (
                parent.get('type') if parent is not None else None,
                {e.get('name'): e.get('type') for e in node.findall(NS + 'element')})

    @lru_cache(maxsize=None)
    def fields(self, kind):
        if kind not in self.types:
            return {}
        parent, own = self.types[kind]
        return {**self.fields(parent), **own}

    def is_piece(self, kind):
        if kind == 'ScreenPiece':
            return True
        return kind in self.types and self.is_piece(self.types[kind][0])


def definitions(root):
    return {e.get('item'): e for e in root if e.get('item')}


def reachable(item, defs):
    found = set()
    todo = [item]
    while todo:
        name = todo.pop()
        # RoF2 uses typed references such as Page:IW_InvPage and
        # TileLayoutBox:IW_Slots in its native inventory graph.
        if name not in defs and ':' in name:
            name = name.split(':', 1)[1]
        if name in found or name not in defs:
            continue
        found.add(name)
        todo.extend(e.text for e in defs[name] if e.tag in LINKS)
    return found


def write_xml(path, root):
    # Keep the client's expected schema namespace spelling.
    root = deepcopy(root)
    for index, node in enumerate(list(root)):
        if node.tag == NS + 'Schema':
            if len(node):
                raise ValueError('Expected an empty window schema declaration')
            root.remove(node)
            root.insert(index, ET.Element('Schema', {
                'xmlns': 'EverQuestData', 'xmlns:dt': 'EverQuestDataTypes'}))
    ET.indent(root, space='  ')
    # RoF2's XML lexer rejects ElementTree's single-quoted XML declaration
    # with "Expecting TKxmlString" on line 1, despite it being valid XML.
    body = ET.tostring(root, encoding='us-ascii', xml_declaration=False)
    path.write_bytes(b'<?xml version="1.0" encoding="us-ascii"?>\r\n' +
                     body.replace(b'\n', b'\r\n') + b'\r\n')


def build(source, native, output, profile='full'):
    if output.exists():
        raise ValueError(f'Output already exists: {output}; choose a new directory')
    schema = Schema(native / 'SIDL.xml')
    master = ET.parse(native / 'EQUI.xml').getroot()
    includes = [e.text for e in master.findall('./Composite/Include')]
    native_roots = {name: ET.parse(client_file(native, name)).getroot() for name in includes
                    if name != 'SIDL.xml'}
    source_includes = [e.text for e in ET.parse(source / 'EQUI.xml').getroot()
                       .findall('./Composite/Include')]
    source_roots = {name: ET.parse(source / name).getroot()
                    for name in source_includes
                    if name != 'SIDL.xml' and (source / name).exists()}
    # Some shipped Aya windows (notably Songs) exist on disk but were omitted
    # from its older monolithic include list. Port them when RoF2 includes them.
    for name in includes:
        if name != 'SIDL.xml' and name not in source_roots and (source / name).exists():
            source_roots[name] = ET.parse(source / name).getroot()
    source_defs = {}
    for root in source_roots.values():
        for e in root:
            if e.get('item'):
                source_defs[(e.tag, e.get('item'))] = e
    names = {name for _, name in source_defs}
    native_atlases = {e.get('item') for root in native_roots.values()
                      for e in root.findall('Ui2DAnimation')
                      if e.findtext('Grid', 'false').lower() == 'true'}
    images = {}
    for directory in (native, source.parent / 'default', source):
        if directory.exists():
            images.update({p.name.lower(): p for p in directory.iterdir()
                           if p.suffix.lower() in {'.tga', '.dds', '.bmp', '.png'}})
    textures = {}
    for kind, name in source_defs:
        if kind == 'TextureInfo':
            image = images.get(name.lower())
            if image is None:
                image = images.get(str(Path(name).with_suffix('.tga')).lower())
            if image is None and name.lower().endswith('.tga.tga'):
                image = images.get(name[:-4].lower())
            if image:
                textures[name] = (PREFIX + image.name.lower(), image)

    def convert(node, kind=None):
        kind = kind or node.tag
        result = ET.Element(node.tag, node.attrib)
        if node.get('item'):
            result.set('item', textures[node.get('item')][0]
                       if node.tag == 'TextureInfo' and node.get('item') in textures
                       else PREFIX + node.get('item'))
        fields = schema.fields(kind)
        for child in node:
            field_type = fields.get(child.tag)
            if field_type is None:
                continue
            # Frame.Texture is declared as string in SIDL, but is an artwork
            # dependency just like a TextureInfo:item reference.
            if field_type.endswith(':item') or (kind == 'Frame' and child.tag == 'Texture'):
                copied = deepcopy(child)
                name = (child.text or '').strip()
                if name in textures:
                    copied.text = textures[name][0]
                elif name in native_atlases:
                    copied.text = name
                elif name in names:
                    copied.text = PREFIX + name
                result.append(copied)
            elif field_type in schema.types:
                result.append(convert(child, field_type))
            else:
                result.append(deepcopy(child))
        return result

    resources = ET.Element('XML', {'ID': 'EQInterfaceDefinitionLanguage'})
    ET.SubElement(resources, NS + 'Schema')
    for (kind, name), e in source_defs.items():
        if kind == 'Ui2DAnimation' and name in native_atlases:
            continue
        if kind in schema.types and not schema.is_piece(kind):
            resources.append(convert(e))

    # TAKP represents invisible tab edges using zero-sized animation frames.
    # Give RoF2 a real transparent pixel instead of carrying zero dimensions
    # into its animation code.
    transparent = PREFIX + 'transparent.tga'
    normalized_frames = 0
    for animation in resources.findall('Ui2DAnimation'):
        for frame in animation.findall('Frames'):
            if int(frame.findtext('Size/CX', '0')) <= 0 or int(frame.findtext('Size/CY', '0')) <= 0:
                for child in list(frame):
                    if child.tag in ('Texture', 'Location', 'Size'):
                        frame.remove(child)
                ET.SubElement(frame, 'Texture').text = transparent
                location = ET.SubElement(frame, 'Location')
                ET.SubElement(location, 'X').text = '0'
                ET.SubElement(location, 'Y').text = '0'
                size = ET.SubElement(frame, 'Size')
                ET.SubElement(size, 'CX').text = '1'
                ET.SubElement(size, 'CY').text = '1'
                normalized_frames += 1
    if normalized_frames:
        info = ET.SubElement(resources, 'TextureInfo', {'item': transparent})
        size = ET.SubElement(info, 'Size')
        ET.SubElement(size, 'CX').text = '1'
        ET.SubElement(size, 'CY').text = '1'

    converted = {}
    report = {'source': str(source), 'native': str(native), 'profile': profile, 'windows': [],
              'compatibility_repairs': [],
              'normalized_invisible_frames': normalized_frames,
              'native_art_preserved': [],
              'layout_ports': [], 'styled_controls': 0,
              'policy': 'Native RoF2 control identities, EQTypes and piece graphs retained; '
                        'Aya layout used only when all native pieces match.'}
    for name, root in native_roots.items():
        if profile == 'compass' and name != 'EQUI_CompassWnd.xml':
            continue
        aya = source_roots.get(name)
        if aya is None or name in ('EQUI_Animations.xml', 'EQUI_Templates.xml'):
            continue
        defs = definitions(root)
        aya_defs = definitions(aya)
        by_id = {}
        for e in aya:
            if e.findtext('ScreenID'):
                by_id.setdefault((e.tag, e.findtext('ScreenID')), []).append(e)
        matches = {}
        for item, node in defs.items():
            match = aya_defs.get(item)
            if match is None or match.tag != node.tag:
                candidates = by_id.get((node.tag, node.findtext('ScreenID')), [])
                match = candidates[0] if len(candidates) == 1 else None
            if match is not None:
                matches[item] = match
        layout_items = set()
        # Exact topology avoids putting native inventory/hotbars into TAKP's
        # much smaller slot counts, and avoids losing runtime-created controls.
        for item, node in defs.items():
            if node.tag != 'Screen' or item not in matches:
                continue
            graph = reachable(item, defs)
            if graph <= matches.keys() and all(
                [c.text for c in defs[n] if c.tag in LINKS] ==
                [c.text for c in matches[n] if c.tag in LINKS] for n in graph
            ):
                layout_items.update(graph)
                report['layout_ports'].append(f'{name}:{item}')
        changed = False
        for item, match in matches.items():
            node = defs[item]
            fields = VISUAL | (GEOMETRY if item in layout_items else set())
            # The old art often encodes geometry itself. A native stretch gauge
            # or inventory page cannot safely use a TAKP frame merely because
            # its control identity matches. Keep native art/font metrics until
            # that complete layout is ported. Runtime inventory slots always
            # keep native rendering, including their atlas and slot template.
            if item not in layout_items or node.tag == 'InvSlot':
                fields = fields - ARTWORK - {'Font'}
                report['native_art_preserved'].append(f'{name}:{item}')
            skin = convert(match)
            for child in skin:
                if child.tag not in fields:
                    continue
                for old in list(node):
                    if old.tag == child.tag:
                        node.remove(old)
                node.append(deepcopy(child))
                changed = True
            if any(c.tag in fields for c in skin):
                report['styled_controls'] += 1
        if changed:
            converted[name] = root
            report['windows'].append(name)

    # The compass has no modern dynamic slot container. Port its complete Aya
    # XP/AA/breath layout, keeping the three native compass pieces discoverable.
    compass_name = 'EQUI_CompassWnd.xml'
    if compass_name in source_roots and compass_name in native_roots:
        original = definitions(ET.parse(client_file(native, compass_name)).getroot())
        aya = definitions(source_roots[compass_name])
        graph = reachable('CompassWindow', aya)
        if set(original) <= graph:
            compass = ET.Element('XML', {'ID': 'EQInterfaceDefinitionLanguage'})
            ET.SubElement(compass, NS + 'Schema')
            rename = {PREFIX + item: item for item in original}
            for item in sorted(graph):
                node = convert(aya[item])
                if item in original:
                    for key in ('ScreenID', 'EQType'):
                        for old in list(node):
                            if old.tag == key:
                                node.remove(old)
                        for child in original[item].findall(key):
                            node.append(deepcopy(child))
                for e in node.iter():
                    if e.get('item') in rename:
                        e.set('item', rename[e.get('item')])
                    if e.text in rename and e.tag in LINKS:
                        e.text = rename[e.text]
                compass.append(node)
            converted[compass_name] = compass
            report['native_art_preserved'] = [entry for entry in report['native_art_preserved']
                                            if not entry.startswith(compass_name + ':')]
            report['layout_ports'].append(compass_name + ':CompassWindow (XP/AA/breath)')

    # This installed default UI predates a control required by this eqgame.exe.
    # Supply the actual native button (not an Aya binding) on the inventory
    # page beside the existing subscription-time control. Its position and
    # template match the complete RoF2 definition in the local Drakah skin.
    inventory_name = 'EQUI_Inventory.xml'
    if profile == 'full' and inventory_name in native_roots:
        inventory = converted.get(inventory_name, deepcopy(native_roots[inventory_name]))
        inventory_defs = definitions(inventory)
        if 'IW_ConsumeKrono' not in inventory_defs:
            page = inventory_defs.get('IW_InvPage')
            if page is None:
                raise ValueError('Missing native inventory page for compatibility repair')
            button = ET.fromstring('''<Button item="IW_ConsumeKrono">
              <ScreenID>IW_ConsumeKrono</ScreenID><Font>2</Font>
              <RelativePosition>true</RelativePosition>
              <Location><X>170</X><Y>360</Y></Location>
              <Size><CX>90</CX><CY>20</CY></Size>
              <Style_Transparent>false</Style_Transparent>
              <Style_Checkbox>false</Style_Checkbox><Text>Consume Krono</Text>
              <TextColor><R>255</R><G>255</G><B>255</B></TextColor>
              <Template>BDT_Normal</Template></Button>''')
            inventory.append(button)
            ET.SubElement(page, 'Pieces').text = 'IW_ConsumeKrono'
            converted[inventory_name] = inventory
            report['compatibility_repairs'].append('InventoryWindow: add required IW_ConsumeKrono button')

    if profile == 'full':
        from aya_layouts import MERCENARY_WINDOW_SIZE, apply_layouts
        explicit = apply_layouts(converted, native_roots, source_roots, convert)
        report['explicit_aya_layouts'] = explicit
        report['layout_revision'] = 22
        if 'EQUI_PetInfoWindow.xml' in explicit:
            report['pet_status_merge_revision'] = 18
            report['show_attack_window'] = True
        if 'EQUI_MercenaryManageWnd.xml' in explicit:
            report['mercenary_dock'] = {'revision': 22, 'size': MERCENARY_WINDOW_SIZE,
                                        'pet_offset': [240, 132]}
        resized = ['ActionsWindow', 'SelectorWindow', 'PlayerWindow', 'TargetWindow',
                   'CastSpellWnd', 'BuffWindow', 'ShortDurationBuffWindow', 'CompassWindow']
        resized.extend('HotButtonWnd' + (str(i) if i > 1 else '') for i in range(1, 11))
        resized.extend(('TargetOfTargetWindow', 'PetInfoWindow', 'MMGW_ManageWnd'))
        older_resets = resized + ['ExtendedTargetWnd']
        report['geometry_resets'] = older_resets + ['GroupWindow', 'InventoryWindow']
        report['geometry_resets_by_installed_revision'] = {
            '11': older_resets, '12': older_resets, '13': resized, '14': resized,
            '15': ['TargetOfTargetWindow', 'PetInfoWindow', 'PlayerWindow', 'MMGW_ManageWnd'],
            '16': ['PetInfoWindow', 'PlayerWindow', 'MMGW_ManageWnd'],
            '17': ['PlayerWindow', 'MMGW_ManageWnd'], '18': ['PlayerWindow', 'MMGW_ManageWnd'],
            '19': ['MMGW_ManageWnd'], '20': ['MMGW_ManageWnd'], '21': ['MMGW_ManageWnd'],
        }
        report['native_art_preserved'] = [entry for entry in report['native_art_preserved']
                                        if entry.split(':', 1)[0] not in explicit]
        for name in explicit:
            if name not in report['windows']:
                report['windows'].append(name)

    # Include only artwork actually referenced by the converted windows. The
    # old global library also contains unused character creation and spell art.
    resource_defs = {e.get('item'): e for e in resources if e.get('item')}

    def resource_references(node, kind):
        refs = set()
        for child in node:
            field_type = schema.fields(kind).get(child.tag, '')
            if field_type.endswith(':item') or (kind == 'Frame' and child.tag == 'Texture'):
                if child.text in resource_defs:
                    refs.add(child.text)
            elif field_type in schema.types:
                refs.update(resource_references(child, field_type))
        return refs

    needed = set()
    for root in converted.values():
        for node in root:
            needed.update(resource_references(node, node.tag))
    todo = list(needed)
    while todo:
        node = resource_defs[todo.pop()]
        for ref in resource_references(node, node.tag) - needed:
            needed.add(ref)
            todo.append(ref)
    for node in list(resources):
        if node.get('item') and node.get('item') not in needed:
            resources.remove(node)

    composite = master.find('Composite')
    # Load Aya's isolated resources after native templates, before windows.
    index = next(i for i, e in enumerate(composite)
                 if e.text == 'EQUI_Templates.xml') + 1
    include = ET.Element('Include')
    include.text = 'EQUI_AyaRoF2Resources.xml'
    composite.insert(index, include)
    converted['EQUI_AyaRoF2Resources.xml'] = resources
    converted['EQUI.xml'] = master
    output.mkdir(parents=True)
    for name, root in converted.items():
        write_xml(output / name, root)
    for target, image in set(textures.values()):
        if target in needed:
            shutil.copy2(image, output / target)
    if transparent in needed:
        from PIL import Image
        Image.new('RGBA', (1, 1), (0, 0, 0, 0)).save(output / transparent)
    # Power-of-two canvases with exact visible frame bounds use Aya's neutral
    # gray palette. Opacity is controlled by the game, not baked
    # into the texture or forced by a child Screen's background tint.
    from PIL import Image
    if 'EQUI_PlayerWindow.xml' in report.get('explicit_aya_layouts', {}):
        from aya_layouts import ATTACK_TEXTURES
        resampling = getattr(Image, 'Resampling', Image)
        for filename, (animation, width, height) in ATTACK_TEXTURES.items():
            frame = source_defs['Ui2DAnimation', animation].find('Frames')
            x, y, w, h = (int(frame.findtext(field)) for field in
                          ('Location/X', 'Location/Y', 'Size/CX', 'Size/CY'))
            with Image.open(textures[frame.findtext('Texture')][1]) as source_art:
                sprite = source_art.convert('RGBA').crop((x, y, x + w, y + h))
                sprite = sprite.resize((width, height), resampling.LANCZOS)
            canvas = Image.new('RGBA', (1 << (width - 1).bit_length(),
                                        1 << (height - 1).bit_length()))
            canvas.paste(sprite, (0, 0))
            canvas.save(output / filename)
    for root in converted.values():
        for info in root.findall('TextureInfo'):
            name = info.get('item', '')
            if name.startswith(PREFIX + 'backdrop_'):
                size = (int(info.findtext('Size/CX')), int(info.findtext('Size/CY')))
                Image.new('RGBA', size, (32, 32, 34, 255)).save(output / name)
    report['validation'] = validate(native, output, schema)
    (output / 'conversion-report.json').write_text(json.dumps(report, indent=2) + '\n')
    return report


def validate(native, output, schema):
    from PIL import Image

    master = ET.parse(output / 'EQUI.xml').getroot()
    defs = {}
    duplicates = []
    roots = []
    for include in master.findall('./Composite/Include'):
        path = output / include.text
        if not path.exists():
            path = client_file(native, include.text)
        root = ET.parse(path).getroot()
        if include.text == 'SIDL.xml':
            continue
        roots.append(root)
        for e in root:
            if e.get('item'):
                key = (e.tag, e.get('item'))
                if key in defs:
                    duplicates.append(key)
                defs[key] = e

    types_by_name = {}
    for kind, name in defs:
        types_by_name.setdefault(name, set()).add(kind)

    def has_definition(kind, name):
        return any(t == kind or inherits(t, kind) for t in types_by_name.get(name, ()))

    def inherits(kind, base):
        parent = schema.types.get(kind, (None, {}))[0]
        return parent is not None and (parent == base or inherits(parent, base))

    errors = []

    def check(node, kind, owner):
        for child in node:
            field_type = schema.fields(kind).get(child.tag)
            if field_type is None:
                if owner.startswith(PREFIX):
                    errors.append(f'{owner}: unsupported {kind}.{child.tag}')
                continue
            if field_type.endswith(':item') or (kind == 'Frame' and child.tag == 'Texture'):
                target = (child.text or '').strip()
                reference_kind = 'TextureInfo' if kind == 'Frame' and child.tag == 'Texture' else field_type[:-5]
                if ':' in target:
                    explicit_kind, explicit_name = target.split(':', 1)
                    if explicit_kind in schema.types:
                        reference_kind, target = explicit_kind, explicit_name
                if target and not has_definition(reference_kind, target):
                    if target.startswith(PREFIX) or owner.startswith(PREFIX):
                        errors.append(f'{owner}: unresolved {child.tag}={target}')
                elif (child.tag == 'Pieces' and target.startswith(PREFIX)
                      and ('Screen', target) in defs and not (child.text or '').startswith('Screen:')):
                    errors.append(f'{owner}: nested Screen requires Screen: reference: {target}')
            elif field_type in schema.types:
                check(child, field_type, owner)

    for (kind, name), node in defs.items():
        check(node, kind, name)
        if kind == 'TextureInfo' and name.startswith(PREFIX):
            if not (output / name).exists():
                errors.append(f'Missing texture: {name}')
        if kind == 'Ui2DAnimation' and name.startswith(PREFIX):
            grid = node.findtext('Grid', 'false').lower() == 'true'
            cell_w = int(node.findtext('CellWidth', '0'))
            cell_h = int(node.findtext('CellHeight', '0'))
            if grid and (cell_w <= 0 or cell_h <= 0):
                errors.append(f'{name}: grid cell dimensions must be positive')
            if not node.findall('Frames'):
                errors.append(f'{name}: animation has no frames')
            for frame in node.findall('Frames'):
                texture = frame.findtext('Texture', '')
                path = output / texture
                if not path.is_file():
                    try:
                        path = client_file(native, texture)
                    except ValueError:
                        errors.append(f'{name}: missing frame artwork {texture}')
                        continue
                try:
                    with Image.open(path) as image:
                        width, height = image.size
                        image.load()
                except (OSError, ValueError) as error:
                    errors.append(f'{name}: unreadable texture {texture}: {error}')
                    continue
                frame_w = int(frame.findtext('Size/CX', '0'))
                frame_h = int(frame.findtext('Size/CY', '0'))
                x = int(frame.findtext('Location/X', '0'))
                y = int(frame.findtext('Location/Y', '0'))
                if frame_w <= 0 or frame_h <= 0:
                    errors.append(f'{name}: frame dimensions must be positive')
                if x < 0 or y < 0 or x + frame_w > width or y + frame_h > height:
                    errors.append(f'{name}: frame exceeds texture bounds: {texture}')
                if grid and (frame_w < cell_w or frame_h < cell_h):
                    errors.append(f'{name}: sprite grid contains zero rows or columns')
    if errors:
        raise ValueError('\n'.join(sorted(set(errors))))
    aya_duplicates = [d for d in duplicates if d[1].startswith(PREFIX)]
    if aya_duplicates:
        raise ValueError(f'Duplicate Aya definitions: {aya_duplicates}')
    return {'parsed_files': len(roots) + 1, 'definitions': len(defs),
            'aya_reference_errors': 0, 'baseline_duplicate_definitions': len(duplicates)}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=Path.home() / 'TAKPv22/uifiles/Aya7.50X_p2002_v1')
    parser.add_argument('--native', type=Path, default=Path.home() / '.wine/drive_c/rof2/uifiles/default')
    parser.add_argument('--output', type=Path, default=Path('build/Aya-RoF2'))
    parser.add_argument('--profile', choices=('compass', 'full'), default='full')
    args = parser.parse_args()
    result = build(args.source, args.native, args.output, args.profile)
    print(json.dumps(result, indent=2))
