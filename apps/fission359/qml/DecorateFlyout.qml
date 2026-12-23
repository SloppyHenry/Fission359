// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The gallery of the group "Decorate", next to its button in the palette: groups of tiles, each
// under a heading with a line that says how its tiles work (AP-4.3 deform, AP-4.7 patterns). It
// knows nothing about the tools themselves; another group is one more entry of `groups`.
Float {
    id: root

    /// [{ id, heading, note, waitingNote, reason, tiles: [{ id, objectName, name, tip, icon | path,
    /// lines, span, reason }] }]. `reason`: why a tile (or the whole group) cannot work now, or "".
    property var groups: []
    /// The tile that waits for a face to be clicked, or "".
    property string waiting: ""
    /// The room there is; a longer gallery scrolls.
    property real maximumHeight: 600
    signal tileChosen(string group, string id)
    /// A greyed tile was clicked: say why it cannot work.
    signal reasonRequested(string reason)

    readonly property int tileWidth: 84
    readonly property int gap: 6

    width: 4 * tileWidth + 3 * gap + 24
    height: Math.min(content.implicitHeight + 20, maximumHeight)
    z: 5

    Flickable {
        id: list

        anchors.fill: parent
        anchors.topMargin: 10
        anchors.bottomMargin: 10
        contentHeight: content.implicitHeight
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        clip: interactive

        ScrollBar.vertical: ScrollBar {
            policy: list.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }

        Column {
            id: content

            x: 12
            width: root.width - 24
            spacing: 12

            Repeater {
                model: root.groups

                delegate: Column {
                    id: group

                    required property var modelData
                    readonly property bool waits: root.waiting !== ""
                        && modelData.tiles.some(tile => tile.id === root.waiting)

                    width: content.width
                    spacing: 6

                    Column {
                        width: parent.width
                        spacing: 1

                        Txt {
                            text: group.modelData.heading
                            color: Theme.fg
                            font.weight: Font.DemiBold
                        }

                        Txt {
                            objectName: "decorateNote_" + group.modelData.id
                            width: parent.width
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            font.pixelSize: Theme.fontSizeSmallPlus
                            color: group.waits ? Theme.accentText : Theme.fg2
                            text: group.modelData.reason ? group.modelData.reason
                                : group.waits ? group.modelData.waitingNote : group.modelData.note
                        }
                    }

                    Flow {
                        width: parent.width
                        spacing: root.gap

                        Repeater {
                            model: group.modelData.tiles

                            delegate: DecorTile {
                                required property var modelData
                                readonly property int span: modelData.span || 1

                                objectName: modelData.objectName
                                width: span * root.tileWidth + (span - 1) * root.gap
                                text: modelData.name
                                tipText: modelData.tip
                                iconName: modelData.icon || ""
                                path: modelData.path || ""
                                lines: modelData.lines === true
                                reason: modelData.reason || ""
                                checked: root.waiting === modelData.id
                                onClicked: reason !== "" ? root.reasonRequested(reason)
                                                         : root.tileChosen(group.modelData.id, modelData.id)
                            }
                        }
                    }
                }
            }
        }
    }
}
