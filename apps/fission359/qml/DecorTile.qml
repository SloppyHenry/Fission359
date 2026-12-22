// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import Fission359.Ui

// A tile of a gallery: a picture of the pattern above its name.
AbstractButton {
    id: tile

    property string path
    /// The picture is drawn with lines (grooves) instead of filled (holes).
    property bool lines: false
    property string tipText: ""

    implicitWidth: 84
    implicitHeight: 70
    hoverEnabled: true
    Accessible.name: text

    TooltipCard {
        visible: tile.hovered && !tile.pressed && tile.tipText !== ""
        x: 0
        y: tile.height + 6
        title: tile.text
        sentence: tile.tipText
    }

    contentItem: Item {
        Shape {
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
            color: tile.enabled ? Theme.fg : Theme.fg3
        }
    }

    background: Rectangle {
        radius: Theme.radius
        color: tile.checked ? Theme.accentSoft : tile.hovered ? Theme.field2 : Theme.field
        border.width: 1
        border.color: tile.checked ? Theme.accentLine : Theme.line2

        Focusring {
            visible: tile.visualFocus
        }
    }
}
