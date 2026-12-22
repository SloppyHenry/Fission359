// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The top bar (40 px): logo, menus (in the window except on macOS, where they are in the
// system menu bar), command search, settings and printer profile.
Rectangle {
    id: root

    property var menus: []          // [{ title, items: [{ id, text, shortcut, enabled, checked, separator, submenu }] }]
    property bool inWindowMenus: true
    property string printerText: ""
    signal actionTriggered(string id)
    signal searchRequested
    signal settingsRequested
    signal printerRequested

    height: Theme.menuBarHeight
    color: Theme.chrome

    // Opens menu number `index` (developer option --open-menu, for screenshots).
    function openMenu(index) {
        const button = menuRepeater.itemAt(index)
        if (button) {
            button.openPopup()
        }
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Theme.line
    }

    Row {
        id: left

        anchors.left: parent.left
        anchors.leftMargin: Theme.space3
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4

        Row {
            id: brand

            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            rightPadding: Theme.space3

            Logo {
                anchors.verticalCenter: parent.verticalCenter
            }

            Txt {
                anchors.verticalCenter: parent.verticalCenter
                text: "Fission359"
                color: Theme.fg
                font.weight: Font.DemiBold
                elide: Text.ElideNone
            }
        }

        Repeater {
            id: menuRepeater

            model: root.inWindowMenus ? root.menus : []

            delegate: AbstractButton {
                id: menuButton

                required property var modelData
                required property int index
                property bool open: popup.visible

                objectName: "menubar_" + index
                implicitHeight: 28
                implicitWidth: label.implicitWidth + Theme.space4
                hoverEnabled: true
                Accessible.name: modelData.title
                function openPopup() {
                    popup.popup(0, height + Theme.space1)
                }

                onClicked: popup.visible ? popup.close() : openPopup()

                contentItem: Txt {
                    id: label

                    text: menuButton.modelData.title
                    color: menuButton.hovered || menuButton.open ? Theme.fg : Theme.fg2
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideNone
                }

                background: Rectangle {
                    radius: 5
                    color: menuButton.hovered || menuButton.open ? Theme.field : "transparent"

                    Focusring {
                        visible: menuButton.visualFocus
                    }
                }

                AppMenu {
                    id: popup

                    items: menuButton.modelData.items
                    onActionTriggered: id => root.actionTriggered(id)
                }
            }
        }
    }

    // Command search: always in the middle, up to 440 px wide.
    AbstractButton {
        id: search

        // like the design grid: the free space between the menus and the buttons on the right,
        // the search in the middle of it, up to 440 px wide
        readonly property real free: root.width - 24 - left.width - right.width - 24
        width: Math.max(160, Math.min(440, free))
        x: Theme.space3 + left.width + Theme.space3 + Math.max(0, (free - width) / 2)
        visible: free >= 140 // very narrow windows: the search moves to the keyboard (Ctrl+K)
        anchors.verticalCenter: parent.verticalCenter
        height: 28
        hoverEnabled: true
        Accessible.name: qsTr("Open command search")
        onClicked: root.searchRequested()

        background: Rectangle {
            radius: 7
            color: Theme.bar
            border.width: 1
            border.color: search.hovered ? Theme.line3 : Theme.line2

            Focusring {
                visible: search.visualFocus
            }
        }

        contentItem: Row {
            spacing: Theme.space2
            leftPadding: Theme.space3
            rightPadding: Theme.space2

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "search"
                color: search.hovered ? Theme.fg3 : Theme.fg4
            }

            Txt {
                anchors.verticalCenter: parent.verticalCenter
                width: search.width - 11 - 6 - 16 - 10 * 2 - kbd.width
                text: qsTr("What do you want to do?")
                color: search.hovered ? Theme.fg3 : Theme.fg4
            }

            Rectangle {
                id: kbd

                anchors.verticalCenter: parent.verticalCenter
                width: kbdText.implicitWidth + Theme.space3
                height: 20
                radius: 4
                color: Theme.field
                border.width: 1
                border.color: Theme.line2

                Txt {
                    id: kbdText

                    anchors.centerIn: parent
                    text: Qt.platform.os === "osx" ? "⌘K" : qsTr("Ctrl+K")
                    mono: true
                    font.pixelSize: Theme.fontSizeSmall
                    font.weight: Font.Medium
                    elide: Text.ElideNone
                }
            }
        }
    }

    Row {
        id: right

        anchors.right: parent.right
        anchors.rightMargin: Theme.space3
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8

        IconBtn {
            anchors.verticalCenter: parent.verticalCenter
            iconName: "gear"
            tip: Qt.platform.os === "osx" ? qsTr("Settings (⌘,)") : qsTr("Settings (Ctrl+,)")
            onClicked: root.settingsRequested()
        }

        AbstractButton {
            id: printer

            anchors.verticalCenter: parent.verticalCenter
            implicitHeight: 28
            implicitWidth: printerRow.implicitWidth + Theme.space4
            hoverEnabled: true
            Accessible.name: root.printerText
            onClicked: root.printerRequested()

            contentItem: Row {
                id: printerRow

                spacing: 6

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "printer"
                    color: printer.hovered ? Theme.fg : Theme.fg4
                }

                Txt {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.printerText
                    color: printer.hovered ? Theme.fg : Theme.fg4
                    font.pixelSize: Theme.fontSizeSmall
                    elide: Text.ElideNone
                }
            }

            background: Rectangle {
                radius: 5
                color: printer.hovered ? Theme.field : "transparent"

                Focusring {
                    visible: printer.visualFocus
                }
            }
        }
    }
}
