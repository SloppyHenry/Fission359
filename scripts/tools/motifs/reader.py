# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reads motif files back, for the index and for the check."""

import json
import xml.etree.ElementTree as xml

SVG, OWN = "{http://www.w3.org/2000/svg}", "{urn:fission359:motif:1}"


def words(text):
    return [w.strip() for w in (text or "").split(",") if w.strip()]


def entry(file):
    """What the index says about one file."""
    root = xml.parse(file).getroot()
    own = root.find(SVG + "metadata/" + OWN + "motif")
    if own is None:
        raise ValueError("no metadata of a motif")
    name, keys = own.find(OWN + "name"), own.find(OWN + "keywords")
    if name is None or keys is None:
        raise ValueError("no name or no keywords")
    colours = {g.get("id"): g.get("fill") for g in root.findall(SVG + "g")}
    _, _, wide, high = (float(v) for v in root.get("viewBox", "").split())
    return {
        "id": own.get("id"), "category": own.get("category"), "file": file.parent.name + "/" + file.name,
        "name": {"de": name.get("de"), "en": name.get("en")},
        "keywords": {"de": words(keys.get("de")), "en": words(keys.get("en"))},
        "width": wide, "height": high, "minWidth": float(own.get("min-width", "nan")),
        "layers": [{"id": one.get("id"), "de": one.get("de"), "en": one.get("en"),
                    "color": colours.get(one.get("id"))} for one in own.findall(OWN + "layer")],
        "author": own.get("author"), "source": own.get("source"), "license": own.get("license"),
    }


def index_text(folder):
    entries = [entry(file) for file in sorted(folder.glob("*/*.svg"), key=lambda f: (f.parent.name, f.name))]
    lines = [json.dumps(one, ensure_ascii=False, sort_keys=True) for one in entries]
    return '{"version": 1, "motifs": [\n' + ",\n".join(lines) + "\n]}\n"
