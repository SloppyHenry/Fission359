// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// One option of a kit, or a kit in the gallery: a picture and its name. The picture comes from the
// file ("shape:box", "icon:star", "colour:#rrggbb") until `live` holds one of the person's model.
AbstractButton {
    id: tile

    property string picture: ""
    property string live: ""
    property string tip: ""
    property bool chosen: false
    /// The person changed something of what this option made.
    property bool adapted: false
    readonly property string kind: picture.slice(0, picture.indexOf(":"))
    readonly property string what: picture.slice(picture.indexOf(":") + 1)

    implicitHeight: 92
    hoverEnabled: true
    checkable: false
    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.checked: chosen
    Accessible.description: adapted ? qsTr("Adapted by you") : tip

    TooltipCard {
        visible: tile.hovered && !tile.pressed && (tile.tip !== "" || tile.adapted)
        y: tile.height + 6
        title: tile.text
        sentence: (tile.tip + (tile.adapted ? " " + qsTr("You have adapted this yourself.") : "")).trim()
    }

    background: Rectangle {
        radius: 8
        color: tile.chosen ? Theme.accentSoft : tile.hovered ? Theme.field2 : Theme.raise
        border.width: tile.chosen ? 2 : 1
        border.color: tile.chosen || tile.hovered ? Theme.accentLine : Theme.line

        Focusring {
            visible: tile.visualFocus
            ringRadius: 8
        }
    }

    contentItem: Item {
        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 2
            visible: source.toString() !== ""
            width: 62
            height: 52
            sourceSize: Qt.size(124, 104)
            asynchronous: true
            source: tile.live !== "" ? tile.live : tile.kind === "shape" ? "image://shapes/" + tile.what : ""
        }

        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 14
            visible: tile.live === "" && tile.kind === "icon"
            name: visible ? tile.what : "cube"
            size: 26
            color: tile.chosen ? Theme.accentText : Theme.fg3
        }

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 9
            visible: tile.live === "" && tile.kind === "colour"
            width: 36
            height: 36
            radius: 18
            color: visible ? tile.what : "transparent"
            border.width: 1
            border.color: Theme.line3
        }

        Txt {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 28
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: tile.text
            color: tile.chosen ? Theme.fg : Theme.fg2
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            lineHeight: 0.9
        }

        // Never colour alone: a tick for the chosen one, a pencil for an adapted one.
        Icon {
            anchors.right: parent.right
            anchors.rightMargin: 3
            y: 3
            visible: tile.chosen
            name: tile.adapted ? "pencil" : "ok"
            size: 13
            strokeWidth: 2.4
            color: Theme.accentText
        }
    }
}
