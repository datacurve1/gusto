"""Explicit Aya layouts with RoF2 identities, bindings and dynamic containers."""
from copy import deepcopy
import xml.etree.ElementTree as ET


# Face, chest and legs already appear on the spellbar ornaments.
SECOND_BAR_EQUIPMENT = (
    ('Primary', 13), ('Secondary', 14), ('Ranged', 11), ('Ammo', 22),
    ('Head', 2), ('Neck', 5), ('Shoulders', 6), ('Arms', 7),
    ('Back', 8), ('Waist', 20),
)

GROUP_WINDOW_SIZE = (870, 94)
GROUP_BACKDROP_SIZE = (780, 56)
GROUP_FIRST_SLOT_X = 34
GROUP_SLOT_PITCH = 125
ATTACK_PLAQUE_WIDTH = 71
ATTACK_LIGHT_WIDTH = round(128 * ATTACK_PLAQUE_WIDTH / 156)
ATTACK_PLAQUE_TEXTURE = 'AYA_ROF2_attack_plaque_compact.tga'
ATTACK_LIGHT_TEXTURE = 'AYA_ROF2_attack_light_compact.tga'
ATTACK_TEXTURES = {
    ATTACK_PLAQUE_TEXTURE: ('PW_ATKDecal', ATTACK_PLAQUE_WIDTH, 33),
    ATTACK_LIGHT_TEXTURE: ('A_AttackIndicator', ATTACK_LIGHT_WIDTH, 32),
}
MERCENARY_WINDOW_SIZE = (296, 118)
PLAYER_STAT_LABELS = (
    'IW_Poison#', 'IW_PoisonNumber#', 'IW_Magic#', 'IW_MagicNumber#',
    'IW_Disease#', 'IW_DiseaseNumber#', 'IW_Fire#', 'IW_FireNumber#',
    'IW_Cold#', 'IW_ColdNumber#', 'IW_STR#', 'IW_STRNumber#',
    'IW_STA#', 'IW_STANumber#', 'IW_AGI#', 'IW_AGINumber#',
    'IW_DEX#', 'IW_DEXNumber#', 'IW_WIS#', 'IW_WISNumber#',
    'IW_INT#', 'IW_INTNumber#', 'IW_CHA#', 'IW_CHANumber#',
    'Player_ACNote#', 'Player_AC#', 'Player_ATKNote#', 'Player_ATK#',
    'PW_Level2', 'PW_Level',
)


def put(node, tag, value):
    for old in list(node):
        if old.tag == tag:
            node.remove(old)
    ET.SubElement(node, tag).text = str(value)


def rect(node, x, y, width, height, root=False):
    for old in list(node):
        if 'Anchor' in old.tag or old.tag.startswith('AutoStretch') or old.tag in ('Location', 'Size'):
            node.remove(old)
    put(node, 'AutoStretch', 'false')
    put(node, 'RelativePosition', 'false' if root else 'true')
    location = ET.SubElement(node, 'Location')
    ET.SubElement(location, 'X').text = str(x)
    ET.SubElement(location, 'Y').text = str(y)
    size = ET.SubElement(node, 'Size')
    ET.SubElement(size, 'CX').text = str(width)
    ET.SubElement(size, 'CY').text = str(height)


def skin(node, aya, convert):
    """Copy art together with its geometry; keep native identity and behavior."""
    converted = convert(aya)
    if converted.find('ButtonDrawTemplate') is not None:
        for old in node.findall('Template'):
            node.remove(old)
    elif converted.find('Template') is not None:
        for old in node.findall('ButtonDrawTemplate'):
            node.remove(old)
    skip = {'ScreenID', 'EQType', 'Pieces', 'Pages', 'Text', 'TooltipReference',
            'Style_Checkbox', 'Style_Radio', 'RadioGroup'}
    for old in list(node):
        if 'Anchor' in old.tag or old.tag.startswith('AutoStretch'):
            node.remove(old)
    for child in converted:
        if child.tag in skip:
            continue
        for old in list(node):
            if old.tag == child.tag:
                node.remove(old)
        node.append(deepcopy(child))


def defs(root):
    return {node.get('item'): node for node in root if node.get('item')}


def flat_panel(screen):
    for tag in ('Style_Titlebar', 'Style_Border', 'Style_TransparentControl', 'Style_Closebox',
                'Style_Minimizebox'):
        put(screen, tag, 'false')


def attach_source(root, screen, source, name, convert, first=False):
    node = convert(source[name])
    if node.get('item') not in defs(root):
        root.append(node)
    if not any(p.text == node.get('item') for p in screen.findall('Pieces')):
        link = ET.Element('Pieces')
        link.text = node.get('item')
        if first:
            index = next((i for i, child in enumerate(screen) if child.tag == 'Pieces'), len(screen))
            screen.insert(index, link)
        else:
            screen.append(link)
    return node


def backdrop(root, screen, source, convert, width, height, *, define_art=True):
    """Use the static-art layer so a child window cannot cover Aya's frames."""
    stem = screen.get('item')
    texture = f'AYA_ROF2_backdrop_{width}x{height}.tga'
    animation_name = f'AYA_ROF2_BackdropAnimation_{width}x{height}'
    if define_art and texture not in defs(root):
        info = ET.Element('TextureInfo', {'item': texture})
        size = ET.SubElement(info, 'Size')
        # EQ's texture loader rounds non-power-of-two images internally. A
        # matching power-of-two canvas prevents its extra coordinate scaling
        # from shortening the visible gray frame (745px became about 542px).
        put(size, 'CX', 1 << (width - 1).bit_length())
        put(size, 'CY', 1 << (height - 1).bit_length())
        animation = ET.Element('Ui2DAnimation', {'item': animation_name})
        put(animation, 'Cycle', 'false')
        frame = ET.SubElement(animation, 'Frames')
        put(frame, 'Texture', texture)
        location = ET.SubElement(frame, 'Location')
        put(location, 'X', 0)
        put(location, 'Y', 0)
        size = ET.SubElement(frame, 'Size')
        put(size, 'CX', width)
        put(size, 'CY', height)
        put(frame, 'Duration', 1000)
        root.insert(1, info)
        root.insert(2, animation)
    name = f'AYA_ROF2_Backdrop_{stem}'
    artwork = ET.Element('StaticAnimation', {'item': name})
    put(artwork, 'ScreenID', name)
    rect(artwork, 0, 0, width, height)
    put(artwork, 'Animation', animation_name)
    root.append(artwork)
    link = ET.Element('Pieces')
    link.text = name
    index = next((i for i, child in enumerate(screen) if child.tag == 'Pieces'), len(screen))
    screen.insert(index, link)


def group(root, aya, convert):
    native, source = defs(root), defs(aya)
    screen = native['GroupWindow']
    skin(screen, source['GroupWindow'], convert)
    rect(screen, 20, 80, *GROUP_WINDOW_SIZE, root=True)
    flat_panel(screen)
    put(screen, 'Style_Sizable', 'false')
    put(screen, 'Style_Transparent', 'true')
    # Each member has a health gauge and a thin pet-health gauge beneath it.
    for i in range(1, 6):
        x = GROUP_FIRST_SLOT_X + i * GROUP_SLOT_PITCH
        skin(native[f'GW_Gauge{i}'], source[f'GW_Gauge{i}100'], convert)
        rect(native[f'GW_Gauge{i}'], x, -5, 120, 38)
        pet_health = native[f'GW_PetGauge{i}']
        skin(pet_health, source[f'GW_PetGauge{i}##'], convert)
        rect(pet_health, x + 20, 45, 100, 9)
        put(pet_health, 'GaugeOffsetY', 0)
        skin(native[f'GW_HPLabel{i}'], source[f'GW_PlayerPercent{i}'], convert)
        # Source HP percentage includes the number; retain the native % suffix
        # as a small separate label rather than duplicating the whole value.
        rect(native[f'GW_HPLabel{i}'], x + 69, 21, 32, 14)
        rect(native[f'GW_HPPercLabel{i}'], x + 102, 21, 12, 14)
        # RoF2 still looks these controls up when the group window loads.
        for stem in ('GW_ManaGauge', 'GW_STAGauge'):
            rect(native[f'{stem}{i}'], -500, -500, 100, 4)
        rect(native[f'GW_Voice{i}'], x, 60, 16, 16)
        for role, offset in [('Tank', 18), ('Assist', 36), ('Puller', 54)]:
            rect(native[f'GW_GroupRole{role}{i}'], x + offset, 60, 16, 16)
        rect(native[f'GW_AggroPctPlayer{i}'], x + 76, 60, 42, 16)
    for item in ('GW_InviteButton', 'GW_DisbandButton', 'GW_FollowButton', 'GW_DeclineButton'):
        skin(native[item], source[item], convert)
        put(native[item], 'Text', source[item].findtext('Text', ''))
        # The source art supplies the small button faces. RoF2's longer runtime
        # captions do not fit in those 30px faces; keep the native tooltips.
        for field in ('TextColor', 'DisabledColor', 'MouseoverColor', 'PressedColor'):
            color = native[item].find(field)
            if color is None:
                color = ET.SubElement(native[item], field)
            put(color, 'Alpha', 0)
        for field in ('UseCustomDisabledColor', 'UseCustomMouseoverColor', 'UseCustomPressedColor'):
            put(native[item], field, 'true')
    rect(native['GW_LFGButton'], 790, 48, 65, 20)
    # Original decorative panel strips and function-key captions.
    referenced = {e.text for e in screen.findall('Pieces')}
    for ref in source['GroupWindow'].findall('Pieces'):
        node = source.get(ref.text)
        if node is not None and node.tag == 'Label' and not ref.text.startswith('GW_F'):
            # The native HP labels were already skinned above. Importing Aya's
            # second percentage readouts here paints two values on top of each
            # other when an actual group member is present.
            continue
        if node is not None and node.tag in ('StaticAnimation', 'Label') and ref.text not in native:
            extra = convert(node)
            x = int(extra.findtext('Location/X', '0'))
            put(extra.find('Location'), 'X', x + 125)
            if extra.get('item') not in referenced:
                root.append(extra)
                link = ET.Element('Pieces')
                link.text = extra.get('item')
                if node.tag == 'StaticAnimation':
                    # Panel art is a backdrop, not a late overlay hiding bars.
                    index = next(i for i, child in enumerate(screen) if child.tag == 'Pieces')
                    screen.insert(index, link)
                else:
                    screen.append(link)
    # The five native group indices remain other members. Self uses the
    # player bindings, including EQType 16 for the player's own pet.
    def self_piece(template, suffix, eq_type, bounds):
        node = convert(source[template])
        name = 'AYA_ROF2_GroupSelf' + suffix
        node.set('item', name)
        put(node, 'ScreenID', name)
        put(node, 'EQType', eq_type)
        rect(node, *bounds)
        root.append(node)
        ET.SubElement(screen, 'Pieces').text = name
        return node

    hp = self_piece('GW_Gauge1100', 'HP', 1, (34, -5, 120, 38))
    put(hp, 'TextOffsetY', -50)
    self_piece('GW_PlayerPercent1', 'Percent', 19, (103, 21, 32, 14))
    # Player HP gauges do not provide the player name in every client build.
    name = self_piece('GW_PlayerPercent1', 'Name', 1, (34, 5, 120, 14))
    put(name, 'AlignRight', 'false')
    pet_health = self_piece('GW_PetGauge1##', 'PetHP', 16, (54, 45, 100, 9))
    put(pet_health, 'GaugeOffsetY', 0)
    frame = convert(source['A_Gauge_bg06'])
    frame.set('item', 'AYA_ROF2_GroupSelfFrame')
    put(frame, 'ScreenID', 'AYA_ROF2_GroupSelfFrame')
    rect(frame, 32, 10, 123, 25)
    root.append(frame)
    link = ET.Element('Pieces')
    link.text = frame.get('item')
    screen.insert(next(i for i, child in enumerate(screen) if child.tag == 'Pieces'), link)
    backdrop(root, screen, source, convert, *GROUP_BACKDROP_SIZE)


def extended_targets(root, aya, convert):
    """Display one row while retaining the controls RoF2 looks up at load."""
    native, source = defs(root), defs(aya)
    screen = native['ExtendedTargetWnd']
    skin(screen, source['GroupWindow'], convert)
    rect(screen, 20, 180, *GROUP_WINDOW_SIZE, root=True)
    flat_panel(screen)
    for tag in ('Style_Sizable', 'Style_VScroll', 'Style_AutoVScroll'):
        put(screen, tag, 'false')
    put(screen, 'Style_Transparent', 'true')
    for i in range(20):
        if i >= 6:
            # Keep the native IDs and references even if the player unlocks
            # more slots. The compact strip only presents the first six.
            for stem in ('Gauge', 'ManaGauge', 'STAGauge', 'HPLabel',
                         'HPPercLabel', 'Role', 'AggroPct'):
                rect(native[f'ETW_{stem}{i}'], -500, -500, 1, 1)
            continue
        x = GROUP_FIRST_SLOT_X + i * GROUP_SLOT_PITCH
        bar = native[f'ETW_Gauge{i}']
        skin(bar, source['GW_Gauge1100'], convert)
        rect(bar, x, -5, 120, 38)
        hp = native[f'ETW_HPLabel{i}']
        skin(hp, source['GW_PlayerPercent1'], convert)
        rect(hp, x + 69, 21, 32, 14)
        rect(native[f'ETW_HPPercLabel{i}'], x + 102, 21, 12, 14)
        for stem, offset, rgb in [('Mana', 45, (0, 90, 250)),
                                  ('STA', 50, (240, 220, 0))]:
            node = native[f'ETW_{stem}Gauge{i}']
            skin(node, source['GW_PetGauge1##'], convert)
            rect(node, x + 20, offset, 100, 4)
            put(node, 'GaugeOffsetY', 0)
            for channel, value in zip(('R', 'G', 'B'), rgb):
                put(node.find('FillTint'), channel, value)
        rect(native[f'ETW_Role{i}'], x, 37, 16, 16)
        rect(native[f'ETW_AggroPct{i}'], x + 76, 58, 42, 16)
        frame = convert(source['A_Gauge_bg06'])
        name = f'AYA_ROF2_ExtendedFrame{i}'
        frame.set('item', name)
        put(frame, 'ScreenID', name)
        rect(frame, x - 2, 10, 123, 25)
        root.append(frame)
        link = ET.Element('Pieces')
        link.text = name
        index = next(j for j, child in enumerate(screen) if child.tag == 'Pieces')
        screen.insert(index, link)
    # EQUI_GroupWindow.xml declares the identical backdrop animation earlier
    # in EQUI.xml. Reuse it to keep the rendered strips the same size.
    backdrop(root, screen, source, convert, *GROUP_BACKDROP_SIZE, define_art=False)


def selector(root, aya, convert):
    native, source = defs(root), defs(aya)
    screen = native['SelectorWindow']
    skin(screen, source['SelectorWindow'], convert)
    buttons = [native[p.text] for p in screen.findall('Pieces') if p.text in native]
    rect(screen, 20, 20, len(buttons) * 28 + 8, 34, root=True)
    flat_panel(screen)
    put(screen, 'Style_Sizable', 'false')
    for index, button in enumerate(buttons):
        skin(button, source.get(button.get('item'), source['SELW_ActionsToggleButton']), convert)
        rect(button, 4 + index * 28, 4, 26, 26)
        # Aya's selector texture uses small recesses rather than RoF2's large
        # circular icons. Use readable short captions for every native action,
        # including actions that did not exist in TAKP, on the same Aya art.
        captions = ['AC', 'IN', 'OP', 'FR', 'HB', 'SP', 'CS', 'PT', 'BF',
                    'SB', 'GU', 'MP', 'ST', 'JR', 'ME', 'ML', '?']
        put(button, 'Text', captions[index])
        put(button, 'Font', 1)
        put(button, 'TextAlignCenter', 'true')
        put(button, 'TextAlignVCenter', 'true')
        for field, rgb in [('TextColor', (230, 230, 230)), ('DisabledColor', (135, 135, 135))]:
            color = button.find(field)
            if color is None:
                color = ET.SubElement(button, field)
            for channel, value in zip(('R', 'G', 'B'), rgb):
                put(color, channel, value)
        put(button, 'UseCustomDisabledColor', 'true')


def inventory(root, aya, convert):
    native, source = defs(root), defs(aya)
    screen = native['InventoryWindow']
    skin(screen, source['InventoryWindow'], convert)
    rect(screen, 180, 80, 410, 366, root=True)
    page = native['IW_InvPage']
    skin(page, source['InventryPage'], convert)
    rect(page, 0, 22, 260, 320)
    put(page, 'Text', 'INVENTORY')
    put(page, 'TabText', 'INVENTORY')
    put(page, 'Font', 1)
    # RoF2 renders tab icons in an icon-sized rectangle even when TabWidth is
    # enlarged. The old 120px word images are therefore clipped. Use the native
    # tab caption API with Aya's flat tab frame and full source wording.
    for field in ('TabIcon', 'TabIconActive'):
        for old in page.findall(field):
            page.remove(old)
    rect(native['IW_Subwindows'], 129, -3, 276, 350)
    tab = convert(source['IW_Pagesetting'])
    for field in ('TabBorderTemplate', 'PageBorderTemplate'):
        put(native['IW_Subwindows'], field, tab.findtext(field))
    put(native['IW_Subwindows'], 'TabWidth', 120)
    # Preserve the full native auto-equip drop region over Aya's portrait.
    rect(native['IW_CharacterView'], 3, 3, 124, 206)
    put(native['IW_CharacterView'], 'Style_Transparent', 'true')
    put(native['IW_CharacterView'], 'Style_Border', 'false')
    for old in native['IW_CharacterView'].findall('DrawTemplate'):
        native['IW_CharacterView'].remove(old)
    rect(native['ClassAnim'], -100, -100, 1, 1)
    portrait = attach_source(root, screen, source, 'Inv_PortraitView', convert, first=True)
    rect(portrait, 3, 3, 124, 206)
    slot_names = set()
    for index in range(33):
        item = f'InvSlot{index}'
        node = native[item]
        slot_names.add(item)
        if 1 <= index <= 20 or index == 22:
            original = source['InvSlot21' if index == 22 else item]
            skin(node, original, convert)
            rect(node, int(original.findtext('Location/X')),
                 int(original.findtext('Location/Y')), 40, 40)
        elif index in (0, 21):
            rect(node, 82 if index == 0 else 122, 205, 40, 40)
            put(node, 'Background', convert(source['ContainerSlot1']).findtext('Background'))
        else:
            skin(node, source['InvSlot22'], convert)
            rect(node, 0, 0, 30, 30)
    slots = native['IW_Slots']
    rect(slots, 205, 3, 32, 302)
    for tag, value in [('Spacing', 0), ('SecondarySpacing', 0), ('HorizontalFirst', 'true')]:
        put(slots, tag, value)
    keep = slot_names | {'IW_Slots', 'TileLayoutBox:IW_Slots'}
    details = ET.Element('Page', {'item': 'AYA_ROF2_InventoryDetails'})
    ET.SubElement(details, 'ScreenID').text = 'AYA_ROF2_InventoryDetails'
    ET.SubElement(details, 'Text').text = 'Details'
    rect(details, 0, 22, 260, 320)
    put(details, 'Style_VScroll', 'true')
    put(details, 'Style_HScroll', 'true')
    main_controls = ['IW_Money0', 'IW_Money1', 'IW_Money2', 'IW_Money3',
                     'IW_Weight', 'IW_CurrentWeight', 'IW_WeightNumber', 'IW_MaxWeight']
    keep.update(main_controls)
    portrait_controls = {'IW_CharacterView', 'IW_DoneButton', 'IW_Skills', 'IW_Destroy',
                         'IW_ExpGauge', 'IW_AltAdv', 'IW_AltAdvGauge'}
    for piece in list(page.findall('Pieces')):
        plain = piece.text.split(':', 1)[-1]
        if plain in portrait_controls:
            page.remove(piece)
            ET.SubElement(screen, 'Pieces').text = piece.text
        elif piece.text not in keep:
            page.remove(piece)
            details.append(deepcopy(piece))
    for name in main_controls + ['IW_DoneButton', 'IW_Skills', 'IW_Destroy']:
        if name in source:
            skin(native[name], source[name], convert)
    xp_label = deepcopy(native['IW_AltAdv'])
    name = 'AYA_ROF2_InventoryExpLabel'
    xp_label.set('item', name)
    put(xp_label, 'ScreenID', name)
    put(xp_label, 'Text', 'EXPERIENCE')
    rect(xp_label, 4, 277, 120, 14)
    root.append(xp_label)
    ET.SubElement(screen, 'Pieces').text = name
    rect(native['IW_ExpGauge'], 4, 292, 118, 11)
    rect(native['IW_AltAdv'], 4, 307, 120, 14)
    rect(native['IW_AltAdvGauge'], 4, 322, 118, 11)
    # This legacy caption sat below the original clipped page. The larger
    # modern page must not expose it as a second floating WEIGHT heading.
    rect(native['IW_Weight'], -100, -100, 1, 1)
    for node in root.findall('Page'):
        if node is not page:
            put(node, 'Style_VScroll', 'true')
            put(node, 'Style_HScroll', 'true')
            rect(node, 0, 22, 260, 320)
    # A single readable column prevents the native vertical-fill grid from
    # wrapping its right-hand values outside Aya's narrower inventory pane.
    stat_rows = native['IW_Stats'].findall('Pieces')
    rect(native['IW_Stats'], 8, 8, 236, len(stat_rows) * 16)
    put(native['IW_Stats'], 'HorizontalFirst', 'true')
    put(native['IW_Stats'], 'Spacing', 0)
    put(native['IW_Stats'], 'SecondarySpacing', 2)
    put(native['IW_Stats'], 'SnapToChildren', 'true')
    put(native['IW_StatPage'], 'Style_HScroll', 'false')
    put(native['IW_StatPage'], 'Style_VScroll', 'true')
    for field in ('TabIcon', 'TabIconActive'):
        for old in native['IW_StatPage'].findall(field):
            native['IW_StatPage'].remove(old)
    put(native['IW_StatPage'], 'Text', 'PLAYER STATS')
    put(native['IW_StatPage'], 'TabText', 'PLAYER STATS')
    put(native['IW_StatPage'], 'Font', 1)
    root.append(details)
    ET.SubElement(native['IW_Subwindows'], 'Pages').text = 'Page:AYA_ROF2_InventoryDetails'


def source_composition(root, aya, screen_name, convert):
    """Lay out original Aya pieces in their original paint order."""
    native, source = defs(root), defs(aya)
    screen = native[screen_name]
    old_pieces = [p.text for p in screen.findall('Pieces')]
    skin(screen, source[screen_name], convert)
    for piece in list(screen.findall('Pieces')):
        screen.remove(piece)
    mapped = set()
    for piece in source[screen_name].findall('Pieces'):
        name = piece.text
        if name not in source:
            continue
        if name in native and native[name].tag == source[name].tag:
            skin(native[name], source[name], convert)
            ET.SubElement(screen, 'Pieces').text = name
            mapped.add(name)
        else:
            attach_source(root, screen, source, name, convert)
    for name in old_pieces:
        if name not in mapped:
            ET.SubElement(screen, 'Pieces').text = name
    for tag in ('Style_Titlebar', 'Style_Border', 'Style_Sizable'):
        put(screen, tag, 'false')
    put(screen, 'Style_Transparent', 'true')
    return native, source, screen, set(old_pieces) - mapped


def player(root, aya, convert):
    native, source = defs(root), defs(aya)
    screen = native['PlayerWindow']
    skin(screen, source['PlayerWindow'], convert)
    state_size = 24
    state_x = ATTACK_PLAQUE_WIDTH + 1
    rect(screen, 800, 410, state_x + state_size, 35, root=True)
    flat_panel(screen)
    put(screen, 'Style_Sizable', 'false')
    put(screen, 'Style_Transparent', 'true')
    for piece in screen.findall('Pieces'):
        node = native[piece.text.split(':', 1)[-1]]
        rect(node, -500, -500, 108, 32)
    for texture, (_, width, height) in ATTACK_TEXTURES.items():
        info = ET.Element('TextureInfo', {'item': texture})
        size = ET.SubElement(info, 'Size')
        put(size, 'CX', 1 << (width - 1).bit_length())
        put(size, 'CY', 1 << (height - 1).bit_length())
        root.insert(1, info)
    plaque = attach_source(root, screen, source, 'A_AttackIndicatorDecal', convert, first=True)
    put(plaque, 'Animation', 'AYA_ROF2_CompactAttackPlaque')
    rect(plaque, 0, 0, ATTACK_PLAQUE_WIDTH, 33)
    animation = convert(source['PW_ATKDecal'])
    animation.set('item', 'AYA_ROF2_CompactAttackPlaque')
    frame = animation.find('Frames')
    put(frame, 'Texture', ATTACK_PLAQUE_TEXTURE)
    put(frame.find('Location'), 'X', 0)
    put(frame.find('Location'), 'Y', 0)
    put(frame.find('Size'), 'CX', ATTACK_PLAQUE_WIDTH)
    root.insert(3, animation)
    state = native['PW_CombatStateAnim']
    skin(state, source['ACP_FirstAbilityButton'], convert)
    rect(state, state_x, 8, state_size, state_size)
    put(state.find('DecalSize'), 'CX', state_size)
    put(state.find('DecalSize'), 'CY', state_size)

    # RoF2 animates five pieces. Slice the old single overlay along the
    # edges and center of its painted area so those pieces form Aya's light.
    # Include the translucent edge introduced by resizing the narrow light.
    left = max(0, round(21 * ATTACK_PLAQUE_WIDTH / 156) - 3)
    lit_width = ATTACK_LIGHT_WIDTH - left
    for suffix, bounds in {'Top': (left, 19, lit_width, 1), 'Bottom': (left, 28, lit_width, 1),
                           'Left': (left, 20, 1, 8), 'Right': (ATTACK_LIGHT_WIDTH - 1, 20, 1, 8),
                           'Fill': (left + 1, 20, lit_width - 2, 8)}.items():
        rect(native[f'A_AttackIndicatorAnim{suffix}'], *bounds)
        frame = native[f'A_AttackIndicator{suffix}'].find('Frames')
        put(frame, 'Texture', ATTACK_LIGHT_TEXTURE)
        x, y, width, height = bounds
        put(frame.find('Location'), 'X', x)
        put(frame.find('Location'), 'Y', y)
        put(frame.find('Size'), 'CX', width)
        put(frame.find('Size'), 'CY', height)


def pet_status(root, aya, convert):
    native, source = defs(root), defs(aya)
    screen = native['PetInfoWindow']
    skin(screen, source['PetInfoWindow'], convert)
    rect(screen, 800, 410, 464, 244, root=True)
    flat_panel(screen)
    put(screen, 'Style_Transparent', 'true')
    put(screen, 'Style_Sizable', 'false')
    # Move the existing native pet controls into the tab; the parent window
    # that looks them up and receives their commands is still PetInfoWindow.
    pet_controls = screen.findall('Pieces')
    for piece in pet_controls:
        screen.remove(piece)
    for name in PLAYER_STAT_LABELS:
        if name in source:
            node = attach_source(root, screen, source, name, convert)
            location = node.find('Location')
            put(location, 'Y', int(location.findtext('Y')) - 18)
    backdrop(root, screen, source, convert, 236, 70)

    tab = convert(source['PetSubWindow'])
    rect(tab, 236, 0, 228, 244)
    put(tab, 'TabWidth', 106)
    for link in tab.findall('Pages'):
        tab.remove(link)
    equipment, pet = (convert(source[name]) for name in ('PetPlayerStatus', 'PetPetStatus'))
    for page, caption in ((equipment, 'Equipment'), (pet, 'Pet')):
        for link in page.findall('Pieces'):
            page.remove(link)
        rect(page, 0, 20, 228, 224)
        put(page, 'TabText', caption)
        put(page, 'TooltipReference', caption)
        put(page, 'Style_Transparent', 'true')
        put(page, 'Font', 1)
        root.append(page)
        ET.SubElement(tab, 'Pages').text = 'Page:' + page.get('item')
    root.append(tab)
    ET.SubElement(screen, 'Pieces').text = 'TabBox:' + tab.get('item')

    for old_slot in range(22):
        node = attach_source(root, equipment, source, f'InvSlot{old_slot}#', convert)
        put(node, 'ScreenID', node.get('item'))
        put(node, 'EQType', f'inventory/Equip {22 if old_slot == 21 else old_slot}')
    # Power source is the only RoF2 equipment slot absent from Aya's grid.
    power = convert(source['InvSlot0#'])
    power.set('item', 'AYA_ROF2_PetPowerSource')
    put(power, 'ScreenID', power.get('item'))
    put(power, 'EQType', 'inventory/Equip 21')
    put(power, 'TooltipReference', 'Power Source')
    rect(power, 7, 3, 20, 20)
    root.append(power)
    ET.SubElement(equipment, 'Pieces').text = power.get('item')

    for piece in pet_controls:
        if piece.text == 'PIW_BuffWindow':
            piece.text = 'Screen:PIW_BuffWindow'
        pet.append(piece)
    rect(native['PIW_PetHPGauge'], 2, 0, 108, 26)
    rect(native['PIW_PetTargetHPGauge'], 115, 0, 108, 26)
    for i in range(14):
        node = native[f'PIW_Pet{i}_Button']
        skin(node, source['PIW_GuardButton'], convert)
        rect(node, 2 + (i % 4) * 56, 28 + (i // 4) * 20, 54, 20)
    buffs = native['PIW_BuffWindow']
    rect(buffs, 2, 110, 224, 112)
    put(buffs, 'Style_Transparent', 'true')
    put(buffs, 'Style_Border', 'false')
    put(buffs, 'Style_VScroll', 'false')
    put(buffs, 'Style_HScroll', 'false')
    for old in buffs.findall('DrawTemplate'):
        buffs.remove(old)
    tile = native['PIW_Buttons']
    rect(tile, 0, 0, 224, 112)
    put(tile, 'HorizontalFirst', 'true')
    put(tile, 'Spacing', 0)
    put(tile, 'SecondarySpacing', 0)
    for i in range(85):
        button = native[f'PIW_PetBuff{i}_Button']
        rect(button, 0, 0, 16, 16)
        for axis in ('X', 'Y'):
            put(button.find('DecalOffset'), axis, 1)
        for axis in ('CX', 'CY'):
            put(button.find('DecalSize'), axis, 14)


def target(root, aya, convert):
    native, source, screen, extra = source_composition(root, aya, 'TargetWindow', convert)
    rect(screen, 20, 360, *GROUP_WINDOW_SIZE, root=True)
    flat_panel(screen)
    for name in extra:
        if name.startswith('A_TargetBoxStaticAnim'):
            rect(native[name], -50, -50, 1, 1)
    rect(native['Target_AggroPctPlayerLabel'], 4, 42, 126, 12)
    for name in ('Target_AggroNameSecondaryLabel', 'Target_AggroPctSecondaryLabel'):
        rect(native[name], -500, -500, 126, 12)
    # Two rows fit all native buffs while leaving room for the player's aggro.
    buff_x = 132
    buff_width = GROUP_WINDOW_SIZE[0] - buff_x
    rect(native['Target_BuffWindow'], buff_x, 42, buff_width, 32)
    put(native['Target_BuffWindow'], 'Style_Transparent', 'true')
    put(native['Target_BuffWindow'], 'Style_Border', 'false')
    for old in native['Target_BuffWindow'].findall('DrawTemplate'):
        native['Target_BuffWindow'].remove(old)
    for i in range(85):
        button = native[f'Target_Buff{i}_Button']
        rect(button, 0, 0, 16, 16)
        put(button.find('DecalOffset'), 'X', 1)
        put(button.find('DecalOffset'), 'Y', 1)
        put(button.find('DecalSize'), 'CX', 14)
        put(button.find('DecalSize'), 'CY', 14)
    rect(native['Target_Buttons'], 0, 0, buff_width, 32)
    put(native['Target_Buttons'], 'Spacing', 1)
    put(native['Target_Buttons'], 'SecondarySpacing', 0)
    put(native['Target_Buttons'], 'HorizontalFirst', 'true')
    # RoF2's font 6 is wider than the Quarm font used by the source. Keep the
    # narrow percentage fields readable rather than clipping 100 to 10.
    for node in root.findall('Label'):
        if node.findtext('Font') == '6' and node.get('item', '').startswith('AYA_ROF2_'):
            put(node, 'Font', 5)
    source_height = int(source['TargetWindow'].findtext('Size/CY', '60'))
    for node in root:
        if node.get('item', '').startswith('AYA_ROF2_') and int(node.findtext('Location/Y', '-1')) >= source_height:
            location = node.find('Location')
            put(location, 'X', -500)
            put(location, 'Y', -500)
    backdrop(root, screen, source, convert, *GROUP_BACKDROP_SIZE, define_art=False)


def hide_target_of_target(root):
    native = defs(root)
    screen = native['TargetOfTargetWindow']
    # The client can activate this screen on its own. Keep the bindings in
    # place, but keep its contents clipped and the empty frame click-through.
    flat_panel(screen)
    put(screen, 'Style_Transparent', 'true')
    put(screen, 'Style_TransparentControl', 'true')
    put(screen, 'Style_Sizable', 'false')
    rect(screen, -500, -500, 1, 1, root=True)
    for link in screen.findall('Pieces'):
        node = native[link.text]
        size = tuple(int(node.findtext(f'Size/{axis}')) for axis in ('CX', 'CY'))
        rect(node, -500, -500, *size)


def spellbar(root, aya, convert):
    native, source = defs(root), defs(aya)
    screen = native['CastSpellWnd']
    skin(screen, source['CastSpellWnd'], convert)
    rect(screen, 20, 300, 570, 92, root=True)
    for old in list(screen):
        if old.tag in ('Layout', 'LayoutStrategy', 'LayoutStrategyType'):
            screen.remove(old)
    flat_panel(screen)
    put(screen, 'Style_Transparent', 'true')
    for i in range(12):
        skin(native[f'CSPW_Spell{i}'], source[f'CSPW_Spell{i % 8}'], convert)
        rect(native[f'CSPW_Spell{i}'], 0, 0, 40, 34)
    rect(native['CSPW_SpellGemLayout'], 96, 17, 336, 70)
    for tag, value in [('Spacing', 2), ('SecondarySpacing', 0), ('HorizontalFirst', 'true')]:
        put(native['CSPW_SpellGemLayout'], tag, value)
    for name in ('CSPW_HorizontalOrientationBook', 'CSPW_VerticalOrientationBook'):
        rect(native[name], 432, 17, 42, 34)
    for name in ('CSPW_HorizontalOrientationTemplate', 'CSPW_VerticalOrientationTemplate'):
        rect(native[name], -100, -100, 1, 1)
    for name, x in [('CW_HrGemL', 0), ('CW_HrGemR', 478)]:
        node = attach_source(root, screen, source, name, convert, first=True)
        rect(node, x, 30, 91, 26)
    # These are the equipped-item ornaments visible on the Quarm reference,
    # not part of the decorative wing texture. Remap their old slot numbers.
    ornaments = {'CW_InvSlot2': (50, 15, 40), 'CW_InvSlot4': (21, 25, 30),
                 'CW_InvSlot5': (483, 34, 20), 'CW_InvSlot6': (506, 34, 20),
                 'CW_InvSlot8': (529, 34, 20)}
    for name, (x, y, size) in ornaments.items():
        if name not in source:
            continue
        node = attach_source(root, screen, source, name, convert)
        old_slot = int(source[name].findtext('EQType'))
        new_slot = old_slot if old_slot <= 20 else old_slot + 1
        put(node, 'EQType', f'inventory/Equip {new_slot}')
        rect(node, x, y, size, size)
    node = attach_source(root, screen, source, 'NowCastName', convert)
    rect(node, 96, 0, 231, 15)
    if 'Casting_Gauge#' in source:
        node = attach_source(root, screen, source, 'Casting_Gauge#', convert)
        rect(node, 96, 0, 231, 15)


def hotbars(root, aya, convert):
    native, source = defs(root), defs(aya)
    for i in range(1, 13):
        node = native[f'HB_Button{i}']
        skin(node, source[f'HB_Button{((i - 1) % 10) + 1}'], convert)
        rect(node, 0, 0, 40, 40)
        put(node, 'Font', 1)
        offset = node.find('DecalOffset')
        if offset is not None:
            put(offset, 'X', 0)
            put(offset, 'Y', 0)
    if 'HB_InvSlot1' in source:
        skin(native['HB_InvSlot'], source['HB_InvSlot1'], convert)
        rect(native['HB_InvSlot'], 0, 0, 40, 40)
    if 'HB_SpellGem1' in source:
        skin(native['HB_SpellGem'], source['HB_SpellGem1'], convert)
        rect(native['HB_SpellGem'], 0, 0, 40, 34)
    rect(native['HB_HotButtonLayout'], 3, 60, 260, 84)
    put(native['HB_HotButtonLayout'], 'Spacing', 4)
    put(native['HB_HotButtonLayout'], 'SecondarySpacing', 4)
    for name in ('HB_HorizontalBarPageButtons', 'HB_VerticalBarPageButtons'):
        rect(native[name], 100, 35, 70, 20)
    for name, bounds in {
        'HB_PageUpButton': (0, 2, 11, 16),
        'HB_HorizontalCurrentPageLabel': (14, 2, 26, 16),
        'HB_PageDownButton': (42, 2, 11, 16),
        'HB_PageLeftButton': (0, 4, 16, 11),
        'HB_VerticalCurrentPageLabel': (18, 2, 26, 16),
        'HB_PageRightButton': (46, 4, 16, 11),
    }.items():
        rect(native[name], *bounds)
    for name in ('HB_NoSpinnerBarTemplate', 'HB_HorizontalBarTemplate', 'HB_VerticalBarTemplate'):
        rect(native[name], -100, -100, 1, 1)
    bags = []
    for i in range(10):
        node = convert(source[f'HB_InvSlot{22 + i % 8}'])
        name = f'AYA_ROF2_HB_Bag{i}'
        node.set('item', name)
        put(node, 'ScreenID', name)
        put(node, 'EQType', f'inventory/Equip {23 + i}')
        rect(node, 8 + i * 25, 4, 25, 25)
        root.append(node)
        bags.append(name)
    footer = []
    equipment = []
    for i, (caption, slot) in enumerate(SECOND_BAR_EQUIPMENT):
        node = convert(source['HB_InvSlot22'])
        name = f'AYA_ROF2_HB_Equip{i}'
        node.set('item', name)
        put(node, 'ScreenID', name)
        put(node, 'EQType', f'inventory/Equip {slot}')
        put(node, 'TooltipReference', caption)
        rect(node, 8 + i * 25, 4, 25, 25)
        root.append(node)
        equipment.append(name)
    for name, x, w in [('HB_CurrentWeight', 105, 35), ('HB_MaxWeight', 145, 35)]:
        if name in source:
            node = convert(source[name])
            rect(node, x, 148, w, 14)
            root.append(node)
            footer.append(node.get('item'))
    divider = ET.Element('Label', {'item': 'AYA_ROF2_HB_WeightDivider'})
    put(divider, 'ScreenID', 'AYA_ROF2_HB_WeightDivider')
    put(divider, 'Text', '/')
    put(divider, 'Font', 1)
    color = ET.SubElement(divider, 'TextColor')
    for channel in ('R', 'G', 'B'):
        ET.SubElement(color, channel).text = '255'
    rect(divider, 140, 148, 8, 14)
    root.append(divider)
    footer.append(divider.get('item'))
    for i in range(10):
        name = 'HotButtonWnd' + (str(i + 1) if i else '')
        node = native[name]
        skin(node, source['HotButtonWnd'], convert)
        rect(node, 20 + (i % 2) * 280, max(10, 580 - (i // 2) * 170), 270, 166, root=True)
        for name in (equipment if i == 1 else bags) + footer:
            ET.SubElement(node, 'Pieces').text = name
        for old in list(node):
            if old.tag in ('Layout', 'LayoutStrategy', 'LayoutStrategyType'):
                node.remove(old)
        flat_panel(node)
        put(node, 'Style_Transparent', 'true')
        backdrop(root, node, source, convert, 270, 166)


def buffs(root, aya, convert):
    native, source = defs(root), defs(aya)
    long_buffs = 'BuffWindow' in native
    screen_name = 'BuffWindow' if long_buffs else 'ShortDurationBuffWindow'
    stem = 'BW' if long_buffs else 'SDBW'
    count = 42 if long_buffs else 20
    screen = native[screen_name]
    skin(screen, source[screen_name], convert)
    rect(screen, 5 if long_buffs else 170, 80, 462 if long_buffs else 220,
         326 if long_buffs else 160, root=True)
    put(screen, 'Style_VScroll', 'false')
    flat_panel(screen)
    put(screen, 'Style_Transparent', 'true')
    for i in range(count):
        button = native[f'{stem}_Buff{i}_Button']
        skin(button, source[f'{stem}_Buff0_Button'], convert)
        rect(button, 0, 0, 26 if long_buffs else 34, 21 if long_buffs else 34)
        if long_buffs:
            # RoF2 supplies the benefit/detriment art for active icons.
            # Confine it to the icon area so it cannot paint behind the name.
            put(button.find('ButtonDrawTemplate'), 'Normal', 'BlueIconBackground')
    layout = native[f'{stem}_Buttons']
    rect(layout, 0, 0, 450 if long_buffs else 216, 315 if long_buffs else 144)
    put(layout, 'Spacing', 0 if long_buffs else 2)
    put(layout, 'SecondarySpacing', 124 if long_buffs else 2)
    put(layout, 'HorizontalFirst', 'false' if long_buffs else 'true')
    put(layout, 'SnapToChildren', 'true')
    if long_buffs:
        if 'A_buff_bg01' in source:
            node = attach_source(root, screen, source, 'A_buff_bg01', convert, first=True)
            animation = convert(source['buff_bg01'])
            animation.set('item', 'AYA_ROF2_BuffIndex15')
            # The shipped atlas strip contains 20 indices; the reference shows
            # the first 15 at its native 21px row spacing. Crop the atlas frame, not the
            # inventory/buff data or its supported native slot count.
            put(animation.find('Frames/Size'), 'CY', 315)
            root.insert(1, animation)
            put(node, 'Animation', animation.get('item'))
            rect(node, 0, 0, 47, 315)
        for i in range(15):
            name = f'BW_Buff{i}'
            if name in source:
                node = attach_source(root, screen, source, name, convert)
                rect(node, 38, i * 21 + 1, 114, 20)


def chat(root, aya, convert):
    native, source = defs(root), defs(aya)
    for name in ('CW_ChatOutput', 'CW_ChatInput', 'ChatWindow'):
        if name in source and name in native:
            skin(native[name], source[name], convert)


def compass(root, aya, convert):
    screen = defs(root)['CompassWindow']
    flat_panel(screen)
    put(screen.find('Size'), 'CY', 90)


def containers(root, aya, convert):
    native, source = defs(root), defs(aya)
    skin(native['ContainerWindow'], source['ContainerWindow'], convert)
    # Preserve RoF2's dynamic bag machinery, but render its repeating template
    # with Aya slot art. Hard-coded TAKP container-slot IDs would cap bag size.
    skin(native['Container_Slot'], source['ContainerSlot1'], convert)
    rect(native['Container_Slot'], 0, 0, 40, 40)
    rect(native['ContainerWindow'], 350, 100, 115, 260, root=True)


def actions(root, aya, convert):
    native, source = defs(root), defs(aya)
    # Apply Aya's button faces, tabs and coordinates while keeping the
    # native tab order and controls, including the newer Find actions.
    for name, node in native.items():
        original = source.get(name)
        if original is not None and original.tag == node.tag:
            skin(node, original, convert)
    screen = native['ActionsWindow']
    rect(screen, 516, 292, 90, 192, root=True)
    flat_panel(screen)
    tab = native['ACTW_ActionsSubwindows']
    rect(tab, 2, 1, 86, 190)
    put(tab, 'TabWidth', 21)
    for piece in tab.findall('Pages'):
        rect(native[piece.text], 0, 20, 86, 170)
    put(native['AMP_CampButton'], 'Text', source['AMP_CampButton'].findtext('Text'))
    for name in ('AMP_FindButton', 'AMP_EndFindButton'):
        node = native[name]
        skin(node, source['AMP_WhoButton'], convert)
        rect(node, 10, 150, 65, 20)
        put(node, 'Font', 1)


def modern_chrome(root, aya, convert):
    source = defs(aya)
    framed = convert(source['WDT_RoundedNew']).get('item')
    plain = convert(source['WDT_DefNew']).get('item')
    for node in root:
        if node.tag == 'Screen' and node.find('DrawTemplate') is not None:
            put(node, 'DrawTemplate', framed)
        elif node.tag == 'Page' and node.find('DrawTemplate') is not None:
            put(node, 'DrawTemplate', plain)
            put(node, 'Style_Transparent', 'true')


def mercenary(root, aya, convert):
    modern_chrome(root, aya, convert)
    native, source = defs(root), defs(aya)
    screen = native['MMGW_ManageWnd']
    width, height = MERCENARY_WINDOW_SIZE
    rect(screen, 1040, 542, width, height, root=True)
    put(screen, 'MinHSize', width)
    put(screen, 'MinVSize', height)
    put(screen, 'Style_Titlebar', 'false')
    put(screen, 'Style_Sizable', 'false')

    tab = native['MMGW_Subwindows']
    # Use the complete tab frame already used by Pet Info. The faces are
    # static underneath the native selectors, which still handle the clicks.
    put(tab, 'TabBorderTemplate', convert(source['FT_BlankTabBorder']).get('item'))
    put(tab, 'TabWidth', 65)
    put(tab, 'Font', 1)
    face = convert(source['A_BtnNormal65']).get('item')
    for name, x in (('Manage', 2), ('Switch', 73)):
        item = f'AYA_ROF2_Mercenary{name}Face'
        node = ET.Element('StaticAnimation', {'item': item})
        put(node, 'ScreenID', item)
        rect(node, x, 1, 65, 20)
        put(node, 'Animation', face)
        root.append(node)
        link = ET.Element('Pieces')
        link.text = item
        screen.insert(list(screen).index(screen.find('Pieces')), link)

    # Keep the native auto-stretch layout and the page/list/button templates.
    # Anchor the controls from the upper left instead of below the lists.
    bounds = {
        'TimeLeftLabel': (3, 0, 62, 16), 'TimeLeftText': (66, 0, 44, 16),
        'StanceListBox': (2, 18, 108, 61),
        'AssistModeCheckbox': (115, 0, 82, 19), 'CallForAssistButton': (200, 0, 82, 19),
        'SetActiveStanceButton': (115, 20, 82, 19), 'SetStanceHotkeyButton': (200, 20, 82, 19),
        'SetOwnerButton': (115, 40, 82, 19), 'DismissButton': (200, 40, 82, 19),
        'InfoButton': (115, 60, 82, 19), 'SuspendButton': (200, 60, 82, 19),
        'TotalSlotsLabel': (3, 0, 73, 16), 'TotalSlotsText': (77, 0, 35, 16),
        'OwnedListBox': (2, 18, 176, 61),
        'SetMercenaryHotkeyButton': (182, 0, 100, 19),
        'SwitchButton': (182, 22, 100, 19), 'BuyButton': (182, 22, 100, 19),
    }
    for name, (x, y, w, h) in bounds.items():
        node = native[f'MMGW_{name}']
        for field, value in [('LeftAnchorOffset', x), ('RightAnchorOffset', x + w),
                             ('TopAnchorOffset', y), ('BottomAnchorOffset', y + h),
                             ('LeftAnchorToLeft', 'true'), ('RightAnchorToLeft', 'true'),
                             ('TopAnchorToTop', 'true'), ('BottomAnchorToTop', 'true')]:
            put(node, field, value)
    put(native['MMGW_StanceListBox'].find('Columns'), 'Width', 87)
    put(native['MMGW_OwnedListBox'].findall('Columns')[1], 'Width', 135)


def apply_layouts(converted, native_roots, source_roots, convert):
    result = {}
    # Aya's windows share ScreenPiece declarations across files. For example,
    # group backplates live in EQUI_TargetWindow.xml, not EQUI_GroupWindow.xml.
    # Treat these as the original composite does instead of dropping them.
    shared = {}
    for source_root in source_roots.values():
        shared.update(defs(source_root))
    for name, function in [('EQUI_GroupWindow.xml', group),
                           ('EQUI_PlayerWindow.xml', player),
                           ('EQUI_PetInfoWindow.xml', pet_status),
                           ('EQUI_TargetWindow.xml', target),
                           ('EQUI_CastSpellWnd.xml', spellbar),
                           ('EQUI_HotButtonWnd.xml', hotbars),
                           ('EQUI_BuffWindow.xml', buffs),
                           ('EQUI_ShortDurationBuffWindow.xml', buffs),
                           ('EQUI_ChatWindow.xml', chat),
                           ('EQUI_SelectorWnd.xml', selector),
                           ('EQUI_CompassWnd.xml', compass),
                           ('EQUI_ActionsWindow.xml', actions),
                           ('EQUI_Inventory.xml', inventory),
                           ('EQUI_Container.xml', containers)]:
        if name in native_roots and name in source_roots:
            root = converted.get(name, deepcopy(native_roots[name]))
            source_root = deepcopy(source_roots[name])
            local_names = defs(source_root)
            for item, node in shared.items():
                if item not in local_names:
                    source_root.append(deepcopy(node))
            function(root, source_root, convert)
            converted[name] = root
            result[name] = function.__name__
    for name, function in [('EQUI_ExtendedTargetWindow.xml', extended_targets),
                           ('EQUI_MercenaryManageWnd.xml', mercenary)]:
        if name not in native_roots:
            continue
        root = converted.get(name, deepcopy(native_roots[name]))
        shared_root = ET.Element('XML')
        shared_root.extend(deepcopy(list(shared.values())))
        function(root, shared_root, convert)
        converted[name] = root
        result[name] = function.__name__
    name = 'EQUI_TargetOfTargetWindow.xml'
    if name in native_roots:
        root = converted.get(name, deepcopy(native_roots[name]))
        hide_target_of_target(root)
        converted[name] = root
        result[name] = 'hide_target_of_target'
    return result
