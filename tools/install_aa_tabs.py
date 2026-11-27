#!/usr/bin/env python3
"""Add the PoP tabs to an installed RoF2 AA window."""

import argparse
from copy import deepcopy
import os
from pathlib import Path
from tempfile import NamedTemporaryFile
import xml.etree.ElementTree as ET

AA_WINDOW = "EQUI_AAWindow.xml"
POP_PAGE = "AAW_PoPAbilityPage"
POP_LIST = "AAW_PoPAbilityList"


def required(parent, tag, screen_id=None):
    nodes = [
        node for node in parent.findall(tag)
        if screen_id is None or node.findtext("ScreenID") == screen_id
    ]
    if len(nodes) != 1:
        name = f"{tag} {screen_id}" if screen_id else tag
        raise ValueError(f"Expected exactly one {name} in the AA window")
    return nodes[0]


def add_tabs(root):
    tabs = required(root, "TabBox", "Subwindows")
    page4 = required(root, "Page", "Page4")
    list4 = required(root, "Listbox", "List4")
    if list4.get("item") not in [piece.text for piece in page4.findall("Pieces")]:
        raise ValueError("Page4 must contain List4")

    pages = tabs.findall("Pages")
    expected = [required(root, "Page", f"Page{i}").get("item") for i in range(1, 5)]
    if [page.text for page in pages] == expected + [POP_PAGE]:
        page5 = required(root, "Page", "Page5")
        list5 = required(root, "Listbox", "List5")
        if (page5.get("item") == POP_PAGE and list5.get("item") == POP_LIST
                and page5.findtext("Pieces") == POP_LIST
                and page5.findtext("TabText") == "PoP Ability"
                and page4.findtext("TabText") == "PoP Advancement"):
            return False
    if (None in expected or [page.text for page in pages] != expected
            or any(node.get("item") in (POP_PAGE, POP_LIST)
                   or node.findtext("ScreenID") in ("Page5", "List5") for node in root)):
        raise ValueError("Expected the four stock RoF2 AA tabs in order")

    list5 = deepcopy(list4)
    list5.set("item", POP_LIST)
    required(list5, "ScreenID").text = "List5"

    page5 = deepcopy(page4)
    page5.set("item", POP_PAGE)
    required(page5, "ScreenID").text = "Page5"
    required(page5, "TabText").text = "PoP Ability"
    for piece in page5.findall("Pieces"):
        if piece.text == list4.get("item"):
            piece.text = POP_LIST
        else:
            page5.remove(piece)
    required(page4, "TabText").text = "PoP Advancement"

    position = list(root).index(tabs)
    root.insert(position, list5)
    root.insert(position + 1, page5)
    ET.SubElement(tabs, "Pages").text = POP_PAGE
    ET.indent(root, space="\t")
    return True


def install(client, skin):
    ui = client / "uifiles"
    target = ui / skin / AA_WINDOW
    if not (client / "eqgame.exe").is_file() or not target.parent.is_dir():
        raise ValueError("Choose the RoF2 folder and an existing UI skin")
    source = target if target.is_file() else ui / "default" / AA_WINDOW
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    tree = ET.parse(source, parser=parser)
    if not add_tabs(tree.getroot()) and source == target:
        return target

    if target.is_file():
        backup = target.with_suffix(".xml.gusto-aa.bak")
        try:
            with backup.open("xb") as file:
                file.write(target.read_bytes())
        except FileExistsError:
            pass

    with NamedTemporaryFile(dir=target.parent, delete=False) as file:
        temporary = Path(file.name)
        try:
            tree.write(file, encoding="us-ascii", xml_declaration=True)
            file.write(b"\n")
            file.close()
            temporary.chmod(source.stat().st_mode & 0o777)
            os.replace(temporary, target)
        finally:
            temporary.unlink(missing_ok=True)
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path, help="RoF2 directory containing eqgame.exe")
    parser.add_argument("--skin", default="default", help="active directory in uifiles")
    args = parser.parse_args()
    if args.skin in ("", ".", "..") or "/" in args.skin or "\\" in args.skin:
        parser.error("--skin must be a folder name inside uifiles")
    try:
        print(install(args.client, args.skin))
    except (OSError, ValueError, ET.ParseError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
