// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// One mission in the overview (AP-5.1): what it is about, how far one is, and a button to start it
// or go on with it. A finished one has a small green badge; there are no points and no ranking.
Rectangle {
    id: root

    property var mission: ({})
    readonly property bool going: mission.resumable === true && mission.step > 0 && mission.step < mission.steps

    signal startRequested
    signal restartRequested

    width: 286
    height: 176
    radius: Theme.radiusCard
    color: Theme.panel
    border.width: 1
    border.color: mission.current ? Theme.amber : Theme.line
    Accessible.role: Accessible.Grouping
    Accessible.name: title.text + ". " + description.text + ". " + state.text

    Rectangle {
        x: 14
        y: 14
        width: 32
        height: 32
        radius: 8
        color: root.mission.done ? Theme.okSoft : Theme.amberSoft

        Icon {
            anchors.centerIn: parent
            name: root.mission.icon ?? "learn"
            size: 18
            color: root.mission.done ? Theme.ok : Theme.amber
        }
    }

    Txt {
        id: title

        x: 56
        y: 12
        width: parent.width - x - 14
        height: 36
        text: root.mission.title ?? ""
        color: Theme.fg
        font.weight: Font.DemiBold
        wrapMode: Text.WordWrap
        maximumLineCount: 2
        verticalAlignment: Text.AlignVCenter
    }

    Txt {
        id: description

        x: 14
        y: 56
        width: parent.width - 28
        text: root.mission.description ?? ""
        color: Theme.fg2
        font.pixelSize: Theme.fontSizeSmall
        wrapMode: Text.WordWrap
        maximumLineCount: 3
    }

    Rectangle {
        visible: root.going
        x: 14
        y: 116
        width: parent.width - 28
        height: 4
        radius: 2
        color: Theme.line2

        Rectangle {
            width: parent.width * (root.mission.step ?? 0) / Math.max(1, root.mission.steps ?? 1)
            height: parent.height
            radius: 2
            color: Theme.amber
        }
    }

    Row {
        x: 14
        anchors.verticalCenter: buttons.verticalCenter
        spacing: 5

        Icon {
            visible: root.mission.done === true && !root.going
            anchors.verticalCenter: parent.verticalCenter
            name: "ok"
            size: 14
            color: Theme.ok
        }
        Txt {
            id: state

            anchors.verticalCenter: parent.verticalCenter
            text: root.going ? qsTr("Step %1 of %2").arg(root.mission.step + 1).arg(root.mission.steps)
                : root.mission.done ? qsTr("Done") : qsTr("about %1 min").arg(root.mission.minutes ?? 5)
            color: root.mission.done && !root.going ? Theme.ok : Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
        }
    }

    Row {
        id: buttons

        anchors.right: parent.right
        anchors.rightMargin: 12
        y: parent.height - height - 12
        spacing: 6

        Btn {
            objectName: "missionRestart_" + root.mission.id
            visible: root.going
            small: true
            text: qsTr("Start over")
            onClicked: root.restartRequested()
        }
        Btn {
            objectName: "missionStart_" + root.mission.id
            small: true
            variant: root.mission.done && !root.going ? "default" : "primary"
            text: root.going ? qsTr("Continue") : root.mission.done ? qsTr("Once more") : qsTr("Start")
            onClicked: root.startRequested()
        }
    }
}
