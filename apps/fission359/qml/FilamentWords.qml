// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// The words for the filaments of the project (AP-3.4, AP-5.5): colours, materials, and the name
// of a filament. One without a name of its own is called after both: "Red PLA".
QtObject {
    id: root

    readonly property var materials: ["plaMatte", "silk", "petg", "clear", "marble", "wood"]

    function colorWord(key) {
        switch (key) {
        case "black": return qsTr("Black")
        case "white": return qsTr("White")
        case "grey": return qsTr("Grey")
        case "red": return qsTr("Red")
        case "blue": return qsTr("Blue")
        case "green": return qsTr("Green")
        case "yellow": return qsTr("Yellow")
        case "orange": return qsTr("Orange")
        case "silver": return qsTr("Silver")
        case "natural": return qsTr("Natural")
        case "turquoise": return qsTr("Turquoise")
        case "violet": return qsTr("Violet")
        case "pink": return qsTr("Pink")
        case "brown": return qsTr("Brown")
        default: return key
        }
    }

    function materialWord(key) {
        switch (key) {
        case "silk": return qsTr("Silk")
        case "petg": return qsTr("PETG")
        case "clear": return qsTr("Clear PLA")
        case "marble": return qsTr("Marble PLA")
        case "wood": return qsTr("Wood PLA")
        default: return qsTr("Matte PLA")
        }
    }

    // `entry` is one of DocumentModel.palette.
    function filamentName(entry) {
        if (entry.name !== "") {
            return entry.name
        }
        const color = colorWord(entry.nameKey)
        switch (entry.material) {
        case "silk": return qsTr("%1 Silk").arg(color)
        case "petg": return qsTr("%1 PETG").arg(color)
        case "clear": return qsTr("%1 clear PLA").arg(color)
        case "marble": return qsTr("%1 marble PLA").arg(color)
        case "wood": return qsTr("%1 wood PLA").arg(color)
        default: return qsTr("%1 PLA").arg(color)
        }
    }

    // What an export calls the filaments: [{ color, name }].
    function exportNames() {
        return DocumentModel.palette.map(entry => ({ color: entry.color, name: filamentName(entry) }))
    }
}
