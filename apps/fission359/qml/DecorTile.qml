// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import Fission359.Ui

// A tile of a gallery: a picture (a pattern, or an icon of the program) above its name.
AbstractButton {
    id: tile

    property string path
    /// Instead of `path`: the name of an icon.
    property string iconName: ""
    /// The picture is drawn with lines (grooves) instead of filled (holes).
    property bool lines: false
    property string tipText: ""
    /// Why it cannot work now: the tile is greyed but can be pointed at (a switched off one hears
    /// no pointer), and its card says this sentence.
    property string reason: ""

    implicitWidth: 84
    implicitHeight: 70
    hoverEnabled: true
    opacity: reason === "" ? 1.0 : 0.45
    Accessible.name: text
    Accessible.description: reason

    TooltipCard {
        visible: tile.hovered && !tile.pressed && sentence !== ""
        x: 0
        y: tile.height + 6
        title: tile.text
        sentence: tile.reason !== "" ? tile.reason : tile.tipText
    }

    contentItem: Item {
        Icon {
            visible: tile.iconName !== ""
            x: (parent.width - width) / 2
            y: 6
            size: 28
            strokeWidth: 1.5
            name: tile.iconName
            color: Theme.fg2
        }

        Shape {
            visible: tile.path !== ""
            x: (parent.width - width) / 2
            y: 1
            width: 64
            height: 40
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: tile.lines ? (tile.checked ? Theme.accent : Theme.fg2) : "transparent"
                strokeWidth: tile.lines ? 1.6 : -1
                fillColor: tile.lines ? "transparent" : (tile.checked ? Theme.accent : Theme.fg2)

                PathSvg {
                    path: tile.path
                }
            }
        }

        Txt {
            y: 45
            width: parent.width
            text: tile.text
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Theme.fontSizeSmallPlus
            fontSizeMode: Text.HorizontalFit // a long name gets a little smaller
            minimumPixelSize: Theme.fontSizeSmall
            color: tile.enabled ? Theme.fg : Theme.fg3
        }
    }

    background: Rectangle {
        radius: Theme.radius
        color: tile.checked ? Theme.accentSoft : tile.hovered && tile.reason === "" ? Theme.field2 : Theme.field
        border.width: 1
        border.color: tile.checked ? Theme.accentLine : Theme.line2

        Focusring {
            visible: tile.visualFocus
        }
    }
}
