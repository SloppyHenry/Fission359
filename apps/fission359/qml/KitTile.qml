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
    /// The picture of the model is still being made (`live` may be the one from before).
    property bool waiting: false
    /// The printer does not suit it: greyed out, but it can be chosen.
    property bool unsuited: false
    /// Why there is no picture of the model, or why it does not suit the printer.
    property string obstacle: ""
    readonly property string more: (tip + (adapted ? " " + qsTr("You have adapted this yourself.") : "") + " " + obstacle).trim()
    readonly property string kind: picture.slice(0, picture.indexOf(":"))
    readonly property string what: picture.slice(picture.indexOf(":") + 1)

    implicitHeight: 92
    hoverEnabled: true
    checkable: false
    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.checked: chosen
    Accessible.description: more

    TooltipCard {
        visible: tile.hovered && !tile.pressed && tile.more !== ""
        y: tile.height + 6
        title: tile.text
        sentence: tile.more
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
        opacity: tile.unsuited ? 0.45 : 1.0

        Image {
            id: own

            anchors.horizontalCenter: parent.horizontalCenter
            y: 2
            visible: tile.live !== ""
            width: Math.min(parent.width, 88)
            height: 56
            fillMode: Image.PreserveAspectFit
            opacity: tile.waiting ? 0.5 : 1.0
            source: tile.live
        }

        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 2
            visible: tile.live === "" && tile.kind === "shape"
            width: 62
            height: 52
            sourceSize: Qt.size(124, 104)
            asynchronous: true
            source: visible ? "image://shapes/" + tile.what : ""
        }

        // Quietly: the picture of the person's own model is on its way.
        Row {
            anchors.left: parent.left
            anchors.leftMargin: 6
            y: 6
            spacing: 3
            visible: tile.waiting

            Repeater {
                model: 3

                Rectangle {
                    width: 3
                    height: 3
                    radius: 1.5
                    color: Theme.fg4
                }
            }
        }

        Icon {
            anchors.left: parent.left
            anchors.leftMargin: 4
            y: 3
            visible: !tile.waiting && tile.obstacle !== ""
            name: tile.unsuited ? "printer" : "warn"
            size: 13
            color: Theme.amber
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
