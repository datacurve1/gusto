#!/usr/bin/env python3
"""Regression checks for explicit Aya layouts and native RoF2 bindings."""
import argparse
import json
from pathlib import Path
import tempfile
import xml.etree.ElementTree as ET

from aya_layouts import defs
from convert_aya_rof2 import reachable
from install_aya_rof2 import reset_ported_geometry


def rectangle(node):
    return tuple(int(node.findtext(field)) for field in
                 ('Location/X', 'Location/Y', 'Size/CX', 'Size/CY'))


def verify(output):
    group = defs(ET.parse(output / 'EQUI_GroupWindow.xml').getroot())
    for i in range(1, 6):
        bar = group[f'GW_Gauge{i}']
        assert rectangle(bar) == (34 + i * 125, -5, 120, 38)
        assert bar.findtext('EQType') == str(10 + i)
        assert bar.findtext('ScreenID') == f'Gauge{i}'
        assert bar.findtext('GaugeDrawTemplate/Fill') == 'AYA_ROF2_Playergauge100'
        assert not any('Anchor' in e.tag for e in bar)
        for stem in ('GW_Voice', 'GW_GroupRoleTank', 'GW_GroupRoleAssist',
                     'GW_GroupRolePuller', 'GW_AggroPctPlayer'):
            x, y, w, h = rectangle(group[f'{stem}{i}'])
            assert x >= 0 and y >= 0 and x + w <= 870 and y + h <= 94
        for stem in ('GW_ManaGauge', 'GW_STAGauge'):
            x, y, w, h = rectangle(group[f'{stem}{i}'])
            assert x + w < 0 and y + h < 0
    # Self is independent of all five native member and pet bindings.
    visible = reachable('GroupWindow', group)
    for suffix, binding in [('HP', 1), ('Name', 1), ('Percent', 19), ('PetHP', 16)]:
        name = 'AYA_ROF2_GroupSelf' + suffix
        assert name in visible
        assert group[name].findtext('EQType') == str(binding)
        assert rectangle(group[name])[0] < 159
    assert rectangle(group['AYA_ROF2_GroupSelfPetHP']) == (54, 45, 100, 9)
    assert {'AYA_ROF2_GroupSelfMana', 'AYA_ROF2_GroupSelfEndurance'}.isdisjoint(visible)
    assert int(group['AYA_ROF2_GroupSelfHP'].findtext('TextOffsetY')) < -38
    for i in range(1, 6):
        assert group[f'GW_PetGauge{i}'].findtext('EQType') == str(16 + i)
        assert rectangle(group[f'GW_PetGauge{i}']) == (54 + i * 125, 45, 100, 9)
    extended = defs(ET.parse(output / 'EQUI_ExtendedTargetWindow.xml').getroot())
    assert rectangle(extended['ExtendedTargetWnd'])[2:] == rectangle(group['GroupWindow'])[2:]
    for field in ('Style_VScroll', 'Style_AutoVScroll', 'Style_Sizable'):
        assert extended['ExtendedTargetWnd'].findtext(field) == 'false'
    panel = extended['AYA_ROF2_Backdrop_ExtendedTargetWnd']
    group_panel = group['AYA_ROF2_Backdrop_GroupWindow']
    assert rectangle(panel) == rectangle(group_panel)
    assert panel.findtext('Animation') == group_panel.findtext('Animation')
    assert extended['ExtendedTargetWnd'].findtext('Pieces') == panel.get('item')
    linked = reachable('ExtendedTargetWnd', extended)
    assert not any('Invite' in name or 'Disband' in name for name in linked)
    for i in range(20):
        name = f'ETW_Gauge{i}'
        assert name in linked
        assert extended[name].findtext('EQType') == str(42 + i)
        if i < 6:
            assert rectangle(extended[name]) == (34 + i * 125, -5, 120, 38)
            assert f'AYA_ROF2_ExtendedFrame{i}' in linked
        else:
            assert f'AYA_ROF2_ExtendedFrame{i}' not in linked
            for stem in ('Gauge', 'ManaGauge', 'STAGauge', 'HPLabel',
                         'HPPercLabel', 'Role', 'AggroPct'):
                x, y, w, h = rectangle(extended[f'ETW_{stem}{i}'])
                assert x + w < 0 and y + h < 0
    selector = defs(ET.parse(output / 'EQUI_SelectorWnd.xml').getroot())
    assert rectangle(selector['SelectorWindow'])[2:] == (484, 34)
    pieces = selector['SelectorWindow'].findall('Pieces')
    assert len(pieces) == 17
    for index, piece in enumerate(pieces):
        assert rectangle(selector[piece.text]) == (4 + index * 28, 4, 26, 26)
    for name in ('GW_InviteButton', 'GW_DisbandButton', 'GW_FollowButton', 'GW_DeclineButton'):
        assert group[name].findtext('TextColor/Alpha') == '0'
    inventory = defs(ET.parse(output / 'EQUI_Inventory.xml').getroot())
    for i in range(33):
        assert inventory[f'InvSlot{i}'].findtext('EQType') == f'inventory/Equip {i}'
    assert inventory['InvSlot21'].findtext('Background').startswith('AYA_ROF2_')
    assert inventory['InvSlot22'].findtext('Background') == 'AYA_ROF2_A_InvAmmo'
    assert inventory['InvSlot23'].findtext('Background') == 'AYA_ROF2_A_RecessedBox30'
    # Equipment rectangles must not overlap each other.
    slots = [rectangle(inventory[f'InvSlot{i}']) for i in range(23)]
    for i, (x, y, w, h) in enumerate(slots):
        for j, (a, b, c, d) in enumerate(slots[:i]):
            assert x + w <= a or a + c <= x or y + h <= b or b + d <= y, (i, j)
    assert rectangle(inventory['IW_Slots']) == (205, 3, 32, 302)
    assert rectangle(inventory['IW_Subwindows']) == (129, -3, 276, 350)
    assert inventory['IW_Subwindows'].findtext('TabWidth') == '120'
    for name, caption in [('IW_InvPage', 'INVENTORY'), ('IW_StatPage', 'PLAYER STATS')]:
        assert inventory[name].findtext('TabText') == caption
        assert inventory[name].find('TabIcon') is None
        assert inventory[name].find('TabIconActive') is None
    assert rectangle(inventory['IW_Weight'])[0] < 0
    inventory_pieces = {piece.text for piece in inventory['InventoryWindow'].findall('Pieces')}
    _, done_y, _, done_height = rectangle(inventory['IW_DoneButton'])
    last_y = done_y + done_height
    for name, binding in [('IW_ExpGauge', '4'), ('IW_AltAdvGauge', '5')]:
        assert name in inventory_pieces
        assert inventory[name].findtext('EQType') == binding
        x, y, width, height = rectangle(inventory[name])
        assert x + width < rectangle(inventory['IW_Subwindows'])[0]
        assert last_y < y and y + height + 16 <= rectangle(inventory['InventoryWindow'])[3]
        last_y = y + height
    assert 'AYA_ROF2_Inv_PortraitView' in reachable('InventoryWindow', inventory)
    assert inventory['AYA_ROF2_Inv_PortraitView'].findtext('Animation') == 'AYA_ROF2_IW_Portrait'
    assert group['GroupWindow'].findtext('Style_Transparent') == 'true'
    assert not any(name.startswith('AYA_ROF2_GW_PlayerPercent') for name in group)
    paint_order = [piece.text for piece in group['GroupWindow'].findall('Pieces')]
    assert paint_order.index('AYA_ROF2_A_Gauge_bg01') < paint_order.index('GW_Gauge1')
    assert all(f'InvSlot{i}' in reachable('InventoryWindow', inventory) for i in range(33))
    assert 'IW_ConsumeKrono' in reachable('InventoryWindow', inventory)
    stat_grid = inventory['IW_Stats']
    assert rectangle(stat_grid)[:3] == (8, 8, 236)
    assert stat_grid.findtext('HorizontalFirst') == 'true'
    assert stat_grid.findtext('SecondarySpacing') == '2'
    assert inventory['IW_StatPage'].findtext('Style_HScroll') == 'false'
    assert inventory['IW_StatPage'].findtext('Style_VScroll') == 'true'
    assert 8 + 236 + 16 <= 260  # leave room for the vertical scrollbar
    container = defs(ET.parse(output / 'EQUI_Container.xml').getroot())
    assert container['Container_Slot'].findtext('EQType') == '-1'
    assert container['Container_Slot'].findtext('Background').startswith('AYA_ROF2_')
    assert 'ContainerStandard_Items' in container  # dynamic bag machinery retained
    target = defs(ET.parse(output / 'EQUI_TargetWindow.xml').getroot())
    target_size = rectangle(target['TargetWindow'])[2:]
    assert target_size == rectangle(group['GroupWindow'])[2:]
    x, y, width, height = rectangle(target['Target_BuffWindow'])
    assert x + width <= target_size[0] and y + height + 16 <= target_size[1]
    grid = target['Target_Buttons']
    assert rectangle(grid) == (0, 0, width, height)
    assert (width // (16 + int(grid.findtext('Spacing')))) * (height // 16) >= 85
    for i in range(85):
        button = target[f'Target_Buff{i}_Button']
        assert rectangle(button) == (0, 0, 16, 16)
        assert button.findtext('DecalSize/CX') == '14'
        assert f'Target_Buff{i}_Button' in reachable('TargetWindow', target)
    assert 'AYA_ROF2_MY_HP' in reachable('TargetWindow', target)
    assert target['AYA_ROF2_MY_HP'].findtext('EQType') == '1'
    target_of_target = defs(ET.parse(output / 'EQUI_TargetOfTargetWindow.xml').getroot())
    hidden = target_of_target['TargetOfTargetWindow']
    assert hidden.findtext('Style_TransparentControl') == 'true'
    for piece in hidden.findall('Pieces'):
        x, y, w, h = rectangle(target_of_target[piece.text])
        assert x + w < 0 and y + h < 0
    player = defs(ET.parse(output / 'EQUI_PlayerWindow.xml').getroot())
    pet_window = defs(ET.parse(output / 'EQUI_PetInfoWindow.xml').getroot())
    stats = reachable('PetInfoWindow', pet_window)
    attack_controls = reachable('PlayerWindow', player)
    for name, eq_type in [('IW_STRNumber#', '5'), ('IW_STANumber#', '6'),
                          ('IW_AGINumber#', '8'), ('IW_DEXNumber#', '7'),
                          ('IW_WISNumber#', '9'), ('IW_INTNumber#', '10'),
                          ('IW_CHANumber#', '11'), ('Player_AC#', '22'),
                          ('Player_ATK#', '23'), ('PW_Level', '2')]:
        name = 'AYA_ROF2_' + name
        assert name in stats and name not in attack_controls
        assert pet_window[name].findtext('EQType') == eq_type
    assert rectangle(pet_window['AYA_ROF2_IW_STRNumber#'])[1] == 4
    decal = 'AYA_ROF2_A_AttackIndicatorDecal'
    assert {decal, 'PW_CombatStateAnim'} <= attack_controls
    assert rectangle(player['PlayerWindow'])[2:] == (96, 35)
    x, y, w, h = rectangle(player['PW_CombatStateAnim'])
    assert x >= rectangle(player[decal])[2] and x + w <= rectangle(player['PlayerWindow'])[2]
    assert y + h <= rectangle(player['PlayerWindow'])[3]
    for suffix in ('Top', 'Bottom', 'Left', 'Right', 'Fill'):
        part = player[f'A_AttackIndicatorAnim{suffix}']
        assert part.findtext('AutoDraw') == 'false'
        assert all(value >= 0 for value in rectangle(part))
        animation = player[part.findtext('Animation')]
        assert animation.findtext('Frames/Texture') == 'AYA_ROF2_attack_light_compact.tga'
    stat_name = 'AYA_ROF2_IW_STRNumber#'
    assert stat_name in {piece.text for piece in pet_window['PetInfoWindow'].findall('Pieces')}
    equip_page = 'AYA_ROF2_PetPlayerStatus'
    pet_page = 'AYA_ROF2_PetPetStatus'
    pages = pet_window['AYA_ROF2_PetSubWindow'].findall('Pages')
    assert [link.text for link in pages] == ['Page:' + name for name in (equip_page, pet_page)]
    equipment = reachable(equip_page, pet_window) - {equip_page}
    assert all(pet_window[name].tag == 'InvSlot' for name in equipment)
    assert {pet_window[name].findtext('EQType') for name in equipment} == {
        f'inventory/Equip {slot}' for slot in range(23)
    }
    pet_controls = reachable(pet_page, pet_window)
    assert 'PIW_PetHPGauge' in pet_controls
    assert {f'PIW_Pet{i}_Button' for i in range(14)} <= pet_controls
    assert {f'PIW_PetBuff{i}_Button' for i in range(85)} <= pet_controls
    assert equipment.isdisjoint(pet_controls)
    assert {stat_name, equip_page, pet_page} <= stats
    merc = defs(ET.parse(output / 'EQUI_MercenaryManageWnd.xml').getroot())
    assert rectangle(merc['MMGW_ManageWnd'])[2:] == (296, 118)
    merc_tabs = merc['MMGW_Subwindows']
    assert merc_tabs.findtext('AutoStretch') == 'true'
    assert merc_tabs.findtext('TabBorderTemplate') == 'AYA_ROF2_FT_BlankTabBorder'
    assert merc_tabs.findtext('PageBorderTemplate') == 'FT_DefPageBorder'
    assert [node.text for node in merc_tabs.findall('Pages')] == [
        'Page:MMGW_ManagePage', 'Page:MMGW_SwitchPage'
    ]
    assert not any(node.tag == 'FrameTemplate' for node in merc.values())
    assert [p.text for p in merc['MMGW_ManageWnd'].findall('Pieces')] == [
        'AYA_ROF2_MercenarySwitchFace', 'AYA_ROF2_MercenaryManageFace', 'MMGW_Subwindows'
    ]
    for name, list_name in [('MMGW_ManagePage', 'MMGW_StanceListBox'),
                            ('MMGW_SwitchPage', 'MMGW_OwnedListBox')]:
        for piece in merc[name].findall('Pieces'):
            node = merc[piece.text.split(':', 1)[-1]]
            assert node.findtext('AutoStretch') == 'true'
            assert node.findtext('TopAnchorToTop') == node.findtext('BottomAnchorToTop') == 'true'
            assert int(node.findtext('BottomAnchorOffset')) <= 80
            if node.tag == 'Button':
                assert node.findtext('Template') == 'BDT_BigNormal'
                assert int(node.findtext('LeftAnchorOffset')) >= int(merc[list_name].findtext('RightAnchorOffset'))
    assert target['Target_BuffWindow'].findtext('Style_Transparent') == 'true'
    assert target['Target_BuffWindow'].find('DrawTemplate') is None
    assert target['AYA_ROF2_Player_HPPercentage#'].findtext('Font') == '5'
    assert len([node for node in target.values() if node.tag == 'Button' and node.get('item').startswith('Target_Buff')]) == 85
    spells = defs(ET.parse(output / 'EQUI_CastSpellWnd.xml').getroot())
    assert len([node for node in spells.values() if node.tag == 'SpellGem']) == 12
    assert rectangle(spells['CSPW_SpellGemLayout']) == (96, 17, 336, 70)
    assert spells['CastSpellWnd'].find('Layout') is None
    for name in ['CW_InvSlot2', 'CW_InvSlot4', 'CW_InvSlot5', 'CW_InvSlot6', 'CW_InvSlot8']:
        assert 'AYA_ROF2_' + name in reachable('CastSpellWnd', spells)
        assert spells['AYA_ROF2_' + name].findtext('EQType').startswith('inventory/Equip ')
    assert all(spells[f'CSPW_Spell{i}'].findtext('ScreenID') == f'CSPW_Spell{i}' for i in range(12))
    hotbars = defs(ET.parse(output / 'EQUI_HotButtonWnd.xml').getroot())
    assert len([node for node in hotbars.values() if node.tag == 'HotButton']) == 12
    assert len([name for name in hotbars if name.startswith('HotButtonWnd')]) == 10
    assert all(node.find('Layout') is None for name, node in hotbars.items() if name.startswith('HotButtonWnd'))
    for i in range(10):
        assert hotbars[f'AYA_ROF2_HB_Bag{i}'].findtext('EQType') == f'inventory/Equip {23 + i}'
    first_strip = [hotbars[p.text].findtext('EQType') for p in hotbars['HotButtonWnd'].findall('Pieces')
                   if p.text.startswith('AYA_ROF2_HB_Bag')]
    second_strip = [hotbars[p.text].findtext('EQType') for p in hotbars['HotButtonWnd2'].findall('Pieces')
                    if p.text.startswith('AYA_ROF2_HB_Equip')]
    assert first_strip == [f'inventory/Equip {23 + i}' for i in range(10)]
    assert second_strip == [f'inventory/Equip {i}' for i in (13, 14, 11, 22, 2, 5, 6, 7, 8, 20)]
    assert not any(p.text.startswith('AYA_ROF2_HB_Bag') for p in hotbars['HotButtonWnd2'].findall('Pieces'))
    ornament_slots = {spells[name].findtext('EQType') for name in spells if name.startswith('AYA_ROF2_CW_InvSlot')}
    assert not set(second_strip) & ornament_slots
    for name in ('HB_PageUpButton', 'HB_PageDownButton', 'HB_PageLeftButton', 'HB_PageRightButton',
                 'HB_HorizontalCurrentPageLabel', 'HB_VerticalCurrentPageLabel'):
        x, y, w, h = rectangle(hotbars[name])
        assert x >= 0 and y >= 0 and x + w <= 70 and y + h <= 20
    assert rectangle(hotbars['HB_SpellGem']) == (0, 0, 40, 34)
    background_checks = [(group, 'GroupWindow', (780, 56)),
                         (target, 'TargetWindow', (780, 56)),
                         (pet_window, 'PetInfoWindow', (236, 70))]
    assert 'AYA_ROF2_Backdrop_CastSpellWnd' not in spells
    background_checks.extend((hotbars, 'HotButtonWnd' + (str(i) if i > 1 else ''), (270, 166))
                             for i in range(1, 11))
    for controls, owner, size in background_checks:
        name = f'AYA_ROF2_Backdrop_{owner}'
        panel = controls[name]
        assert controls[owner].find('Pieces').text == name  # static art, painted first
        assert panel.tag == 'StaticAnimation'  # a child Screen covers parent-owned artwork
        assert rectangle(panel)[2:] == size
        assert panel.find('BackgroundTextureTint') is None  # opacity belongs to in-game settings
        animation_name = panel.findtext('Animation')
        animation = controls.get(animation_name, group.get(animation_name))
        assert animation.tag == 'Ui2DAnimation'
        assert (int(animation.findtext('Frames/Size/CX')), int(animation.findtext('Frames/Size/CY'))) == size
        from PIL import Image
        with Image.open(output / animation.findtext('Frames/Texture')) as image:
            assert image.size == tuple(1 << (value - 1).bit_length() for value in size)
            assert image.getpixel((0, 0)) == (32, 32, 34, 255)
    flat = [group['GroupWindow'], extended['ExtendedTargetWnd'], selector['SelectorWindow'],
            player['PlayerWindow'], pet_window['PetInfoWindow'], target['TargetWindow'],
            spells['CastSpellWnd']]
    flat.extend(node for name, node in hotbars.items() if name.startswith('HotButtonWnd'))
    for name, count in [('EQUI_BuffWindow.xml', 42), ('EQUI_ShortDurationBuffWindow.xml', 20)]:
        controls = defs(ET.parse(output / name).getroot())
        assert len([node for node in controls.values() if node.tag == 'Button']) == count
        flat.append(controls[name.removeprefix('EQUI_').removesuffix('.xml')])
        if count == 42:
            assert 'AYA_ROF2_A_buff_bg01' in reachable('BuffWindow', controls)
            assert controls['BW_Buttons'].findtext('SnapToChildren') == 'true'
            assert controls['BuffWindow'].findtext('Style_VScroll') == 'false'
            assert controls['BW_Buttons'].findtext('HorizontalFirst') == 'false'
            assert rectangle(controls['BW_Buttons']) == (0, 0, 450, 315)
            assert controls['AYA_ROF2_BuffIndex15'].findtext('Frames/Size/CY') == '315'
            icon_width = rectangle(controls['BW_Buff0_Button'])[2]
            assert icon_width < rectangle(controls['AYA_ROF2_BW_Buff0'])[0]
            assert icon_width + int(controls['BW_Buttons'].findtext('SecondarySpacing')) == 150
    actions = defs(ET.parse(output / 'EQUI_ActionsWindow.xml').getroot())
    flat.append(actions['ActionsWindow'])
    assert actions['ActionsMainPage'].findtext('TabIcon') == 'AYA_ROF2_A_MainTabIcon'
    assert actions['AMP_WhoButton'].findtext('ButtonDrawTemplate/Normal') == 'AYA_ROF2_A_BtnNormal65'
    assert actions['AAP_FirstAbilityButton'].findtext('ButtonDrawTemplate/Normal') == 'AYA_ROF2_A_SquareBtnNormal'
    linked = reachable('ActionsWindow', actions)
    assert {'AMP_FindButton', 'AMP_EndFindButton', 'AMP_WhoButton'} <= linked
    assert 'AYA_ROF2_ActionsInventoryButton' not in linked
    assert all(actions[name].tag != 'InvSlot' for name in linked)
    compass = defs(ET.parse(output / 'EQUI_CompassWnd.xml').getroot())
    flat.append(compass['CompassWindow'])
    chat = defs(ET.parse(output / 'EQUI_ChatWindow.xml').getroot())
    assert chat['ChatWindow'].findtext('Style_Titlebar') == 'true'
    for node in flat:
        assert node.findtext('Style_Titlebar') == 'false', node.get('item')
        assert node.findtext('Style_TransparentControl') == 'false', node.get('item')
    # Old saved dimensions must not force the horizontal group back into a
    # 147x260 vertical box. Only affected windows for Aya users are migrated.
    with tempfile.TemporaryDirectory() as folder:
        game = Path(folder)
        destination = game / 'uifiles/Aya-RoF2'
        destination.mkdir(parents=True)
        (destination / 'conversion-report.json').write_text((output / 'conversion-report.json').read_text())
        before = (b'[Main]\r\nUISkin=Aya-RoF2\r\n[GroupWindow]\r\nWidthWindowed=147\r\n'
                  b'Height1920x1080=260\r\nPetbars=true\r\n[ChatWindow]\r\nXPosWindowed=40\r\n')
        character = game / 'UI_Test.ini'
        character.write_bytes(before)
        other = game / 'UI_Other.ini'
        other.write_bytes(before.replace(b'UISkin=Aya-RoF2', b'UISkin=Default'))
        other_before = other.read_bytes()
        reset_ported_geometry(destination, None)
        expected = before.replace(b'WidthWindowed=147\r\n', b'').replace(b'Height1920x1080=260\r\n', b'')
        assert character.read_bytes() == expected
        assert other.read_bytes() == other_before
        character.write_bytes(before)
        revision = json.loads((output / 'conversion-report.json').read_text())['layout_revision']
        reset_ported_geometry(destination, revision)
        assert character.read_bytes() == before
        if revision >= 2:
            before_upgrade = before + b'[InventoryWindow]\r\nWidthWindowed=428\r\n'
            character.write_bytes(before_upgrade)
            reset_ported_geometry(destination, 1)
            assert b'WidthWindowed=147' not in character.read_bytes()  # six-slot group needs new width
            assert b'WidthWindowed=428' not in character.read_bytes()
        if revision >= 3:
            custom = before_upgrade + b'XPosWindowed=740\r\nYPos1920x1080=350\r\n'
            character.write_bytes(custom)
            reset_ported_geometry(destination, 2)
            assert b'XPosWindowed=740' in character.read_bytes()
            assert b'YPos1920x1080=350' in character.read_bytes()
            assert b'WidthWindowed=428' not in character.read_bytes()
        if revision >= 13:
            extended_saved = (b'[ExtendedTargetWnd]\r\nXPos1920x1080=7\r\n'
                              b'YPos1920x1080=617\r\nWidth1920x1080=625\r\n'
                              b'RestoreHeight1920x1080=304\r\n')
            character.write_bytes(before + extended_saved)
            reset_ported_geometry(destination, 12)
            assert character.read_bytes() == before + extended_saved.split(b'Width1920x1080=')[0]
        if revision >= 15:
            selector_position = b'[SelectorWindow]\r\nShow=1\r\nXPos1920x1080=1284\r\nYPos1920x1080=787\r\n'
            other_window_sizes = before + extended_saved
            character.write_bytes(other_window_sizes + selector_position + b'Height1920x1080=50\r\n')
            reset_ported_geometry(destination, 14)
            assert character.read_bytes() == other_window_sizes + selector_position
        if revision >= 18:
            status = (b'[PlayerWindow]\r\nShow=0\r\nXPos1920x1080=1511\r\nHeight1920x1080=170\r\n'
                      b'[PetInfoWindow]\r\nShow=0\r\nPopupOnPet=1\r\n'
                      b'XPos1920x1080=259\r\nWidth1920x1080=154\r\n'
                      b'PetButtonState=attack follow\r\n')
            character.write_bytes(before + status)
            reset_ported_geometry(destination, 17)
            expected_status = (b'[PlayerWindow]\r\nShow=1\r\nXPos1920x1080=1511\r\n'
                               b'[PetInfoWindow]\r\nShow=1\r\nPopupOnPet=0\r\n'
                               b'XPos1920x1080=259\r\nWidth1920x1080=154\r\n'
                               b'PetButtonState=attack follow\r\n')
            assert character.read_bytes() == before + expected_status
        if revision == 22:
            pet = b'[PetInfoWindow]\r\nXPos1920x1080=1381\r\nYPos1920x1080=828\r\n'
            merc = (b'[MMGW_ManageWnd]\r\nXPos1920x1080=5\r\nYPos1920x1080=595\r\n'
                    b'Width1920x1080=296\r\nHeight1920x1080=118\r\nXPosWindowed=252\r\n')
            character.write_bytes(before + pet + merc)
            reset_ported_geometry(destination, 21)
            assert character.read_bytes() == before + pet + (
                b'[MMGW_ManageWnd]\r\nXPos1920x1080=1621\r\nYPos1920x1080=960\r\nXPosWindowed=252\r\n'
            )
    print('PASS: Aya layouts, 33 slot bindings, nonoverlapping equipment, native group extras, '
          'dynamic bags, and one-time saved-geometry migration.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    verify(parser.parse_args().output)
