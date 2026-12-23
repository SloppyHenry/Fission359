// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// A tile of the start page (AP-5.4): a large picture with a name and a line below. With `targets`
// it opens where it stands and offers them beside the picture; nothing covers the page.
FocusScope {
    id: tile

    property string title: ""
    property string sentence: ""
    property color sentenceColor: Theme.fg3
    /// An address, or "icon:plus".
    property string picture: ""
    property string symbol: "cube"
    /// Pictures of files are cropped; the ones of the program show the whole thing.
    property bool cropped: false
    property bool waiting: false
    property bool faded: false
    /// Something stands below the symbol.
    property bool lifted: false
    /// More than one way on (`clicked` opens and closes them): [{ type, id, name, text }].
    property var targets: []
    property bool opened: false
    property string targetPrefix: ""
    /// The part of the page that is seen, for loading pictures late.
    property Flickable page: null
    /// True from the moment the tile was first seen.
    property bool seen: false
    readonly property bool several: targets.length > 1
    readonly property bool startItem: true // the arrow keys go from one to the next

    /// As wide as it takes to fill the row.
    readonly property real usual: {
        const room = parent !== null ? parent.width : 0
        return room < 214 ? 200 : Math.floor((room + 14) / Math.floor((room + 14) / 214)) - 14
    }
    readonly property real low: 204
    readonly property bool wide: parent !== null && parent.width >= 2 * usual + 14

    signal clicked
    signal targetChosen(var target)
    signal arrow(int key)

    implicitWidth: opened && wide ? 2 * usual + 14 : usual
    implicitHeight: !opened ? low : wide ? Math.max(low, ways.implicitHeight + 20) : low + ways.implicitHeight + 6

    function near() {
        if (page === null || !visible || !page.visible) {
            return false
        }
        const y = mapToItem(page.contentItem, 0, 0).y
        return y < page.contentY + page.height + 120 && y + height > page.contentY - 120
    }

    // Not while the page is still being laid out: then everything lies at the top.
    Timer {
        interval: 60
        repeat: true
        running: !tile.seen && tile.visible && tile.page !== null && !tile.page.moving
        onTriggered: tile.seen = tile.near()
    }

    onActiveFocusChanged: {
        if (activeFocus && page !== null) {
            const y = mapToItem(page.contentItem, 0, 0).y
            if (y < page.contentY || y + height > page.contentY + page.height) {
                page.contentY = Math.max(0, Math.min(y - 40, page.contentHeight - page.height))
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusCard
        color: button.hovered && !tile.opened ? Theme.field : Theme.panel
        border.width: tile.opened ? 2 : 1
        border.color: tile.opened || button.hovered ? Theme.accentLine : Theme.line

        Focusring {
            visible: button.visualFocus
            ringRadius: Theme.radiusCard
        }
    }

    AbstractButton {
        id: button

        width: tile.usual
        height: tile.low
        focus: true
        hoverEnabled: true
        text: tile.title
        Accessible.name: tile.title
        Accessible.description: tile.sentence
        Accessible.checkable: tile.several
        Accessible.checked: tile.opened
        onClicked: {
            const byKey = visualFocus
            tile.clicked()
            if (byKey && tile.opened && offered.count > 0) { // Enter twice leads to the first one
                offered.itemAt(0).forceActiveFocus(Qt.TabFocusReason)
            }
        }
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()
        // The arrows and Enter belong to the tiles while one has the focus, not to the view behind.
        Keys.onShortcutOverride: event => event.accepted = tile.isOurs(event.key)
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Escape && tile.opened) {
                tile.clicked()
                event.accepted = true
            } else if (event.key === Qt.Key_Right && tile.opened) {
                offered.itemAt(0).forceActiveFocus(Qt.TabFocusReason)
                event.accepted = true
            } else if (tile.isArrow(event.key)) {
                tile.arrow(event.key)
                event.accepted = true
            }
        }

        contentItem: Item {
            Rectangle {
                x: 8
                y: 8
                width: parent.width - 16
                height: 122
                radius: Theme.radius
                color: Theme.chrome
                clip: true

                Image {
                    id: image

                    anchors.fill: parent
                    visible: status === Image.Ready
                    source: tile.seen && tile.picture !== "" && !tile.picture.startsWith("icon:") ? tile.picture : ""
                    sourceSize.width: 2 * width
                    asynchronous: true
                    fillMode: tile.cropped ? Image.PreserveAspectCrop : Image.PreserveAspectFit
                }
                Icon {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: tile.lifted ? -18 : 0
                    opacity: tile.faded ? 0.6 : 1.0
                    visible: !image.visible && !tile.waiting && image.status !== Image.Loading
                    name: tile.picture.startsWith("icon:") ? tile.picture.slice(5) : tile.symbol
                    size: 40
                    color: Theme.fg3
                }
                Txt {
                    anchors.centerIn: parent
                    visible: tile.waiting
                    text: "…"
                    color: Theme.fg4
                    font.pixelSize: 24
                }
            }
            Txt {
                x: 12
                y: 138
                width: parent.width - 24 - (tile.several ? 18 : 0)
                text: tile.title
                color: Theme.fg
                font.weight: Font.DemiBold
            }
            Icon {
                x: parent.width - 28
                y: 140
                visible: tile.several
                name: "chev"
                size: 14
                rotation: tile.opened ? 180 : 0
                color: Theme.fg3
            }
            Txt {
                x: 12
                y: 159
                width: parent.width - 24
                text: tile.sentence
                color: tile.sentenceColor
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.Wrap
                maximumLineCount: 2
            }
        }
    }

    function isArrow(key) {
        return key === Qt.Key_Left || key === Qt.Key_Right || key === Qt.Key_Up || key === Qt.Key_Down
    }
    function isOurs(key) {
        return isArrow(key) || key === Qt.Key_Return || key === Qt.Key_Enter || (key === Qt.Key_Escape && opened)
    }

    Column {
        id: ways

        visible: tile.opened
        x: tile.wide ? tile.usual + 4 : 8
        y: tile.wide ? 10 : tile.low
        width: tile.wide ? tile.usual : tile.usual - 16
        spacing: 4

        Repeater {
            id: offered

            model: tile.opened ? tile.targets : []

            AbstractButton {
                id: way

                required property var modelData
                required property int index

                objectName: tile.targetPrefix + modelData.id
                width: ways.width
                height: 50
                hoverEnabled: true
                text: modelData.name
                Accessible.name: modelData.name
                Accessible.description: modelData.text
                onClicked: tile.targetChosen(modelData)
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                Keys.onShortcutOverride: event => event.accepted = tile.isOurs(event.key)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape || event.key === Qt.Key_Left
                            || (event.key === Qt.Key_Up && index === 0)) {
                        button.forceActiveFocus(Qt.TabFocusReason)
                        if (event.key === Qt.Key_Escape) { tile.clicked() }
                    } else if (event.key === Qt.Key_Up) {
                        offered.itemAt(index - 1).forceActiveFocus(Qt.TabFocusReason)
                    } else if (event.key === Qt.Key_Down && index < tile.targets.length - 1) {
                        offered.itemAt(index + 1).forceActiveFocus(Qt.TabFocusReason)
                    } else if (event.key === Qt.Key_Down || event.key === Qt.Key_Right) {
                        tile.arrow(event.key)
                    } else {
                        return
                    }
                    event.accepted = true
                }

                background: Rectangle {
                    radius: 8
                    color: way.hovered ? Theme.field2 : Theme.raise
                    border.width: 1
                    border.color: way.hovered ? Theme.accentLine : Theme.line

                    Focusring {
                        visible: way.visualFocus
                        ringRadius: 8
                    }
                }
                contentItem: Item {
                    Txt {
                        x: 10
                        y: 7
                        width: parent.width - 20
                        text: way.modelData.name
                        color: Theme.fg
                        font.weight: Font.DemiBold
                    }
                    Txt {
                        x: 10
                        y: 27
                        width: parent.width - 20
                        text: way.modelData.text
                        color: Theme.fg3
                        font.pixelSize: Theme.fontSizeSmall
                    }
                }
            }
        }
    }
}
