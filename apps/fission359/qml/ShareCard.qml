// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// Something to show around (AP-5.5): a picture of the visible bodies, or a short film in which they
// turn once. Both are saved as a file; nothing is sent anywhere. Blocks nothing behind it.
Float {
    id: root

    property string kind: "image" // or "turntable"
    property int factor: 2
    property bool transparent: true

    // Asked again when the window changes its size.
    property real viewWidth: 0
    property real viewHeight: 0
    readonly property var size: viewWidth + viewHeight > 0 && visible ? Share.pictureSize(factor) : ({ width: 0, height: 0 })

    signal closeRequested
    signal saveRequested(string kind, int factor, bool transparent)

    width: 340
    height: content.implicitHeight + 32
    Accessible.name: qsTr("Share")

    component Note: Txt {
        width: parent ? parent.width : 0
        color: Theme.fg3
        font.pixelSize: Theme.fontSizeSmall
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    Column {
        id: content

        x: 16
        y: 16
        width: parent.width - 32
        spacing: 12

        Txt {
            text: qsTr("Share")
            color: Theme.fg
            font.weight: Font.DemiBold
        }

        Segmented {
            enabled: !Share.busy
            accessibleName: qsTr("What to share")
            current: root.kind
            model: [{ value: "image", text: qsTr("Picture") }, { value: "turntable", text: qsTr("Turntable") }]
            onActivated: value => root.kind = value
        }

        Note {
            text: root.kind === "image"
                  ? qsTr("A PNG picture of the visible bodies from where you look, without print bed and handles.")
                  : qsTr("An animated GIF of 3 seconds in which the visible bodies turn once, at most 5 MB.")
        }

        Txt {
            visible: root.kind === "image"
            text: qsTr("Size")
            font.pixelSize: Theme.fontSizeSmall
        }

        Segmented {
            visible: root.kind === "image"
            enabled: !Share.busy
            accessibleName: qsTr("Size")
            current: root.factor
            model: [{ value: 2, text: qsTr("2× the view") }, { value: 4, text: qsTr("4× the view") }]
            onActivated: value => root.factor = value
        }

        Note {
            visible: root.kind === "image"
            text: qsTr("%1 × %2 pixels").arg(root.size.width).arg(root.size.height)
        }

        Txt {
            visible: root.kind === "image"
            text: qsTr("Background")
            font.pixelSize: Theme.fontSizeSmall
        }

        Segmented {
            visible: root.kind === "image"
            enabled: !Share.busy
            accessibleName: qsTr("Background")
            current: root.transparent ? "transparent" : "neutral"
            model: [{ value: "transparent", text: qsTr("Transparent") }, { value: "neutral", text: qsTr("Light grey") }]
            onActivated: value => root.transparent = value === "transparent"
        }

        Column {
            visible: Share.busy
            width: parent.width
            spacing: 6

            Note {
                text: root.kind === "image" ? qsTr("Making the picture…") : qsTr("Making the turntable…")
            }

            Rectangle {
                width: parent.width
                height: 4
                radius: 2
                color: Theme.field2
                Accessible.role: Accessible.ProgressBar
                Accessible.name: qsTr("Progress")

                Rectangle {
                    width: parent.width * Share.progress
                    height: parent.height
                    radius: 2
                    color: Theme.accent
                }
            }
        }

        Row {
            spacing: 8

            Btn {
                objectName: "shareSave"
                visible: !Share.busy
                variant: "primary"
                text: root.kind === "image" ? qsTr("Save picture…") : qsTr("Save turntable…")
                onClicked: root.saveRequested(root.kind, root.factor, root.transparent)
            }

            Btn {
                objectName: "shareCancel"
                visible: Share.busy
                text: qsTr("Cancel")
                onClicked: Share.cancel()
            }

            Btn {
                visible: !Share.busy
                text: qsTr("Close")
                onClicked: root.closeRequested()
            }
        }
    }
}
