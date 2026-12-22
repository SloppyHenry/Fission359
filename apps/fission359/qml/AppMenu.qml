// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// A drop-down menu in the design of the program. items: [{ id, text, shortcut, enabled,
// checked, separator, submenu }]. An entry with `submenu` ("Open recent") opens a second menu of
// the same kind beside it (hover, click or the right arrow key).
Menu {
    // Not "menu": inside an entry that name is the entry's own (empty) property MenuItem.menu.
    id: appMenu

    property var items: []
    signal actionTriggered(string id)

    padding: 6
    topPadding: 6
    bottomPadding: 6
    implicitWidth: 240

    background: Rectangle {
        implicitWidth: 240
        radius: Theme.radiusFloat
        color: Theme.panel
        border.width: 1
        border.color: Theme.line2
    }

    // The row of an entry with a submenu: the controls make it from `delegate` for the submenu.
    delegate: MenuItem {
        id: subRow

        implicitHeight: 30
        implicitWidth: 228
        indicator: null
        arrow: Txt {
            x: subRow.width - width - 10
            anchors.verticalCenter: parent.verticalCenter
            text: "›"
            color: subRow.enabled ? Theme.fg2 : Theme.fg4
        }
        contentItem: Txt {
            leftPadding: 24
            text: subRow.text
            color: subRow.enabled ? Theme.fg : Theme.fg4
        }
        background: Rectangle {
            radius: 5
            color: subRow.highlighted ? Theme.accentSoft : "transparent"
        }
    }

    Repeater {
        // Each entry carries its menu along: in the created rows the ids of this file are not
        // visible (Qt 6.12 in the browser), so `owner` stands in for `appMenu` there.
        model: appMenu.items.map(entry => Object.assign({ owner: appMenu }, entry))

        delegate: Loader {
            id: slot

            required property var modelData
            readonly property var owner: modelData.owner
            property var subMenu: null

            sourceComponent: modelData.separator === true ? separatorComponent
                           : modelData.submenu !== undefined ? placeholderComponent
                           : entryComponent
            onLoaded: {
                item.entry = modelData
                if (item.chosen !== undefined) {
                    item.chosen.connect(id => {
                        slot.owner.actionTriggered(id)
                        slot.owner.close()
                    })
                }
                if (modelData.submenu !== undefined) {
                    slot.addSubMenu()
                }
            }

            // The submenu goes right after this (empty) place in the menu.
            function addSubMenu() {
                const component = Qt.createComponent(Qt.resolvedUrl("AppMenu.qml"))
                subMenu = component.createObject(slot.owner, { title: modelData.text, items: modelData.submenu })
                subMenu.enabled = modelData.enabled !== false
                subMenu.actionTriggered.connect(id => {
                    slot.owner.actionTriggered(id)
                    slot.owner.close()
                })
                for (let i = 0; i < slot.owner.count; ++i) {
                    if (slot.owner.itemAt(i) === slot) {
                        slot.owner.insertMenu(i + 1, subMenu)
                        return
                    }
                }
                slot.owner.addMenu(subMenu)
            }

            Component.onDestruction: {
                if (subMenu !== null) {
                    slot.owner.removeMenu(subMenu)
                    subMenu.destroy()
                }
            }
        }
    }

    Component {
        id: placeholderComponent

        Item {
            property var entry
            implicitHeight: 0
            visible: false
        }
    }

    Component {
        id: separatorComponent

        MenuSeparator {
            property var entry
            padding: 4
            contentItem: Rectangle {
                implicitHeight: 1
                color: Theme.line
            }
        }
    }

    Component {
        id: entryComponent

        MenuItem {
            id: entryItem

            property var entry

            text: entry.text
            // An entry with a `reason` looks switched off but can be pointed at: it says why
            // (a switched off one hears no pointer). Clicked, the window says it as a hint.
            readonly property string reason: entry.reason || ""
            enabled: entry.enabled !== false || reason !== ""
            Accessible.description: reason
            // Not `checkable`: a checkable item turns its own tick over when clicked (and so
            // stops following `entry.checked`), and the style draws a tick of its own on top of
            // the one below. The tick is drawn from `entry.checked` alone.
            readonly property bool ticked: entry.checked === true
            Accessible.role: entry.checked !== undefined ? Accessible.CheckBox : Accessible.MenuItem
            Accessible.checked: ticked
            indicator: null
            implicitHeight: 30
            implicitWidth: 228
            // The menu hears it through the loader (an id of this file is not reliably visible
            // from here, Qt 6.12 in the browser).
            signal chosen(string id)
            onTriggered: chosen(entry.id)

            contentItem: Row {
                spacing: 8

                Item {
                    width: 16
                    height: parent.height

                    Icon {
                        visible: entryItem.ticked
                        anchors.centerIn: parent
                        name: "ok"
                        size: 14
                        color: Theme.accentText
                        strokeWidth: 2.2
                    }
                }

                Txt {
                    anchors.verticalCenter: parent.verticalCenter
                    width: entryItem.width - 16 - 8 - 24 - shortcutText.width - 8
                    text: entryItem.text
                    color: entryItem.enabled && entryItem.reason === "" ? Theme.fg : Theme.fg4
                }

                Txt {
                    id: shortcutText

                    anchors.verticalCenter: parent.verticalCenter
                    text: entryItem.entry.shortcut || ""
                    color: Theme.fg4
                    mono: true
                    font.pixelSize: Theme.fontSizeSmall
                    elide: Text.ElideNone
                }
            }

            background: Rectangle {
                radius: 5
                color: entryItem.highlighted ? Theme.accentSoft : "transparent"
            }

            TooltipCard {
                visible: entryItem.reason !== "" && entryItem.hovered
                x: entryItem.width + 6
                y: 0
                title: entryItem.text
                sentence: entryItem.reason
            }
        }
    }
}
