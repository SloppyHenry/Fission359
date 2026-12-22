// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The earlier versions of this project (AP-5.7a): what saving kept in the file, newest first.
// "Restore" puts one in place of the project, as a step that undo takes back; "Open as copy" shows
// it in a tab of its own. Like the export card it blocks nothing behind it, and the question before
// removing everything is asked in the card itself.
Float {
    id: root

    property real maxHeight: 600
    property bool asking: false

    readonly property bool saved: Files.filePath !== ""
    readonly property bool empty: Files.versions.length === 0

    signal closeRequested
    signal saveRequested
    signal hintRequested(string text)

    function timeText(when) {
        if (isNaN(when.getTime())) {
            return qsTr("an unknown time")
        }
        return when.toDateString() === new Date().toDateString()
            ? Qt.formatTime(when, "HH:mm") : when.toLocaleString(Qt.locale(), Locale.ShortFormat)
    }

    function refresh() {
        asking = false
        if (visible) {
            Files.refreshVersions()
        }
    }

    onVisibleChanged: refresh()

    Connections {
        target: Files

        function onFileChanged() { root.refresh() }
        function onSaveFinished() { root.refresh() }
    }

    // Wide enough for both buttons of an entry in German.
    width: 396
    height: Math.min(maxHeight, content.implicitHeight + 32)
    Accessible.name: qsTr("Versions")

    Column {
        id: content

        x: 16
        y: 16
        width: parent.width - 32
        spacing: 12

        Txt {
            text: qsTr("Versions")
            color: Theme.fg
            font.weight: Font.DemiBold
        }

        component Note: Txt {
            width: parent ? parent.width : 0
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        Note {
            id: intro

            visible: !root.saved || Preferences.keepVersions
            text: !root.saved ? qsTr("Save the project first. From then on every save keeps the state before it.")
                : root.empty ? qsTr("No earlier versions yet. Every save with changes keeps the state before it.")
                : qsTr("Every save with changes keeps the state before it: up to 50 versions or 20 MB, then the oldest go.")
        }

        Note {
            id: offNote

            visible: !Preferences.keepVersions
            color: Theme.amberFg
            text: qsTr("Keeping versions is switched off in the settings. The next save removes the versions from the file.")
        }

        Note {
            id: damagedNote

            visible: Files.damagedVersions > 0
            color: Theme.amberFg
            text: qsTr("%n version(s) are damaged and cannot be restored. The project itself is fine.", "", Files.damagedVersions)
        }

        ListView {
            id: list

            // What is left of the window after the texts and the buttons.
            readonly property real room: root.maxHeight - 32 - 24 - intro.height - footer.height - 5 * content.spacing
                                         - (offNote.visible ? offNote.height + content.spacing : 0)
                                         - (damagedNote.visible ? damagedNote.height + content.spacing : 0)

            visible: !root.empty
            width: parent.width
            height: Math.min(contentHeight, Math.max(96, room))
            clip: true
            spacing: 8
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            model: Files.versions

            delegate: Rectangle {
                id: entry

                required property var modelData
                required property int index

                readonly property string time: root.timeText(modelData.savedAt)

                width: list.width
                height: 92
                radius: Theme.radius
                color: Theme.field
                Accessible.role: Accessible.ListItem
                Accessible.name: qsTr("Version from %1").arg(time)

                Rectangle {
                    id: frame

                    x: 8
                    y: 8
                    width: 84
                    height: 76
                    radius: Theme.radius
                    color: Theme.field2
                    clip: true

                    Image {
                        anchors.fill: parent
                        source: entry.modelData.preview
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }

                Column {
                    anchors.left: frame.right
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4

                    Txt {
                        width: parent.width
                        text: entry.time
                        color: Theme.fg
                        font.weight: Font.Medium
                    }

                    Txt {
                        width: parent.width
                        text: qsTr("%n step(s)", "", entry.modelData.steps) + " · " + qsTr("%n body(ies)", "", entry.modelData.bodies)
                        color: Theme.fg3
                        font.pixelSize: Theme.fontSizeSmall
                    }

                    Row {
                        spacing: 6

                        Btn {
                            objectName: "versionRestore_" + entry.index
                            small: true
                            text: qsTr("Restore")
                            Accessible.name: qsTr("Restore the version from %1").arg(entry.time)
                            onClicked: {
                                const time = entry.time
                                if (Files.restoreVersion(entry.modelData.number)) {
                                    root.hintRequested(qsTr("Version from %1 restored. Undo brings your last state back.").arg(time))
                                }
                            }
                        }

                        Btn {
                            objectName: "versionCopy_" + entry.index
                            small: true
                            text: qsTr("Open as copy")
                            Accessible.name: qsTr("Open the version from %1 as a copy").arg(entry.time)
                            onClicked: Files.openVersionCopy(entry.modelData.number)
                        }
                    }
                }
            }
        }

        Column {
            id: footer

            width: parent.width
            spacing: 8

            Note {
                visible: root.asking
                color: Theme.fg
                text: qsTr("Remove all versions from the file? This cannot be undone. The project stays as it is.")
            }

            Row {
                visible: root.asking
                spacing: 8

                Btn {
                    objectName: "versionsRemoveYes"
                    variant: "amber"
                    text: qsTr("Remove all")
                    onClicked: {
                        root.asking = false
                        Files.removeVersions()
                    }
                }

                Btn {
                    text: qsTr("Keep them")
                    onClicked: root.asking = false
                }
            }

            Row {
                visible: !root.asking
                spacing: 8

                Btn {
                    visible: !root.saved
                    variant: "primary"
                    text: qsTr("Save…")
                    onClicked: root.saveRequested()
                }

                Btn {
                    objectName: "versionsRemove"
                    visible: !root.empty || Files.damagedVersions > 0
                    text: qsTr("Remove all versions…")
                    onClicked: root.asking = true
                }

                Btn {
                    text: qsTr("Close")
                    onClicked: root.closeRequested()
                }
            }
        }
    }
}
