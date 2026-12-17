#!/usr/bin/env python3
"""Draw an offline layout proof from generated XML and its actual artwork.

This is not a client renderer: window chrome and dynamic text are schematic.
Slot backgrounds, selector icons and gauge fills use their real atlas frames.
"""
import argparse
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image, ImageDraw, ImageFont

from convert_aya_rof2 import client_file
from aya_layouts import defs


def preview(skin, native, target):
    definitions = {}
    master = ET.parse(skin / 'EQUI.xml').getroot()
    for include in master.findall('./Composite/Include'):
        if include.text == 'SIDL.xml':
            continue
        path = skin / include.text
        if not path.exists():
            path = client_file(native, include.text)
        definitions.update(defs(ET.parse(path).getroot()))
    canvas = Image.new('RGBA', (800, 950), '#15171e')
    draw = ImageDraw.Draw(canvas)
    font = ImageFont.truetype('/usr/share/fonts/dejavu/DejaVuSans.ttf', 11)

    def text(x, y, value, color='#eee9d7'):
        draw.text((x, y), value, font=font, fill=color)

    def artwork(name):
        node = definitions.get(name)
        if node is None:
            return None
        frame = node.find('Frames')
        if frame is None:
            return None
        path = skin / frame.findtext('Texture')
        if not path.exists():
            path = client_file(native, frame.findtext('Texture'))
        with Image.open(path) as image:
            image = image.convert('RGBA')
            x = int(frame.findtext('Location/X', '0'))
            y = int(frame.findtext('Location/Y', '0'))
            w = int(frame.findtext('Size/CX'))
            h = int(frame.findtext('Size/CY'))
            return image.crop((x, y, x + w, y + h))

    def paste(name, x, y, size=None):
        image = artwork(name)
        if image is not None:
            if size:
                image = image.resize(size)
            canvas.alpha_composite(image, (x, y))

    text(20, 12, 'AYA / RoF2 — XML layout proof')
    text(20, 30, 'Actual atlas artwork; schematic window borders and sample text. Not an in-game screenshot.', '#a6abb8')
    group = defs(ET.parse(skin / 'EQUI_GroupWindow.xml').getroot())
    draw.rectangle((20, 70, 765, 164), outline='#82754d')
    text(20, 52, 'Aya horizontal group — five columns, native RoF2 footer controls')
    for piece in group['GroupWindow'].findall('Pieces'):
        node = group.get(piece.text)
        if node is not None and node.tag == 'StaticAnimation':
            x = 20 + int(node.findtext('Location/X', '0'))
            y = 70 + int(node.findtext('Location/Y', '0'))
            if y >= 70:
                paste(node.findtext('Animation'), x, y)
    for i in range(1, 6):
        for stem in ('GW_Gauge', 'GW_PetGauge', 'GW_ManaGauge', 'GW_STAGauge'):
            node = group[f'{stem}{i}']
            x = 20 + int(node.findtext('Location/X')) + int(node.findtext('GaugeOffsetX', '0'))
            y = 70 + int(node.findtext('Location/Y')) + int(node.findtext('GaugeOffsetY', '0'))
            paste(node.findtext('GaugeDrawTemplate/Fill'), x, y)
        x = 54 + (i - 1) * 125
        text(x, 72, f'Member {i}')
        text(x + 70, 92, '100%')
        text(x, 132, 'Voice  T  A  P')
    selector = defs(ET.parse(skin / 'EQUI_SelectorWnd.xml').getroot())
    text(20, 182, 'Aya compact selector — all 17 RoF2 buttons')
    draw.rectangle((20, 202, 504, 236), fill='#252630', outline='#82754d')
    for piece in selector['SelectorWindow'].findall('Pieces'):
        node = selector[piece.text]
        x = 20 + int(node.findtext('Location/X'))
        y = 202 + int(node.findtext('Location/Y'))
        for tag in ('Normal', 'NormalDecal'):
            name = node.findtext('ButtonDrawTemplate/' + tag)
            if name:
                paste(name, x, y)
        if node.findtext('Text'):
            text(x + 3, y + 6, node.findtext('Text'))
    inventory = defs(ET.parse(skin / 'EQUI_Inventory.xml').getroot())
    text(20, 258, 'Aya portrait / paper doll — 33 native slot bindings')
    draw.rectangle((20, 282, 430, 648), fill='#252630', outline='#82754d')
    text(153, 286, 'Inventory | Stats | Details')
    portrait = inventory['AYA_ROF2_Inv_PortraitView']
    paste(portrait.findtext('Animation'), 23, 285, (124, 206))
    for i in range(33):
        node = inventory[f'InvSlot{i}']
        if i < 23:
            x = 149 + int(node.findtext('Location/X'))
            y = 304 + int(node.findtext('Location/Y'))
        else:
            x, y = 354, 307 + (i - 23) * 30
        size = (int(node.findtext('Size/CX')), int(node.findtext('Size/CY')))
        paste(node.findtext('Background'), x, y, size)
        text(x + 2, y + 1, str(i), '#f5e3ad')
    for label, y in [('Skills', 494), ('Destroy', 514), ('Done', 534)]:
        draw.rectangle((20, y, 150 if label == 'Done' else 85, y + 20), outline='#82754d')
        text(24, y + 3, label)
    for index, sample in enumerate(('2762', '2', '4', '4')):
        text(154, 434 + index * 24, sample)
    text(480, 284, 'Bags use Aya slot art')
    text(480, 302, 'with RoF2 dynamic allocation')
    bag = defs(ET.parse(skin / 'EQUI_Container.xml').getroot())['Container_Slot']
    for i in range(10):
        paste(bag.findtext('Background'), 490 + (i % 2) * 42, 330 + (i // 2) * 42)
    text(480, 570, 'Equipment slot 21: power source')
    text(480, 590, 'Equipment slot 22: ammo')
    text(480, 610, 'General slots 23–32: ten bags')
    text(20, 672, 'Aya target / self HUD — actual imported panel artwork')
    target_root = defs(ET.parse(skin / 'EQUI_TargetWindow.xml').getroot())
    for piece in target_root['TargetWindow'].findall('Pieces'):
        node = target_root.get(piece.text)
        if node is None:
            continue
        x = 20 + int(node.findtext('Location/X', '0'))
        y = 720 + int(node.findtext('Location/Y', '0'))
        if x < 0 or y < 700:
            continue
        if node.tag == 'StaticAnimation':
            paste(node.findtext('Animation'), x, y,
                  (int(node.findtext('Size/CX', '1')), int(node.findtext('Size/CY', '1'))))
        elif node.tag == 'Gauge':
            paste(node.findtext('GaugeDrawTemplate/Fill'),
                  x + int(node.findtext('GaugeOffsetX', '0')),
                  y + int(node.findtext('GaugeOffsetY', '16')))
    text(20, 910, 'Modern target buffs use the retained native 85-slot container below the source HUD.', '#a6abb8')
    canvas.convert('RGB').save(target)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('skin', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--native', type=Path, default=Path.home() / '.wine/drive_c/rof2/uifiles/default')
    args = parser.parse_args()
    preview(args.skin, args.native, args.output)
