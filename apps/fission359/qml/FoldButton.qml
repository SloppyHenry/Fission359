// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// A line that folds out what is below it: an arrow and a name.
AbstractButton {
    id: button

    property bool open: false

    height: Theme.smallControlHeight
    hoverEnabled: true
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: open

    background: Focusring {
        visible: button.visualFocus
    }

    contentItem: Item {
        Icon {
            id: arrow

            anchors.verticalCenter: parent.verticalCenter
            name: "chev"
            rotation: button.open ? 0 : -90
            size: 13
            color: Theme.fg3
        }

        Txt {
            anchors.left: arrow.right
            anchors.leftMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            text: button.text
            color: button.hovered ? Theme.fg : Theme.fg2
            elide: Text.ElideNone
        }
    }
}
