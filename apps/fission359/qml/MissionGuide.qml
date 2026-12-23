// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui
import Fission359.View

// The guide ("Lotse", AP-5.1, docs/08-gestaltung.md §5): a card at the bottom of the 3D view with
// the current step of the mission. Never modal. It shows help and takes help away, never a tool or
// a field. It keeps off the handles of the chosen body: with one under it, the card moves to the
// top of the view. "Got it" folds it to a pill; the next step unfolds it again.
Item {
    id: root

    property Viewport3D viewport
    /// Galleries that are open over the view, as rectangles in its coordinates.
    property var blocked: []
    /// True while a handle is pulled: the card stays where it is.
    property bool busy: false
    property bool folded: false
    /// Unfolded by hand although a gallery is in the way.
    property bool pinned: false
    readonly property bool shown: Missions.active && Missions.guideShown
    readonly property bool cardShown: shown && !folded && (!covered || pinned)
    /// Where the card (or the pill) lies: labels of the handles keep out from under it.
    readonly property rect place: cardShown ? Qt.rect(card.x, card.y, card.width, card.height)
                                : shown ? Qt.rect(pill.x, pill.y, pill.width, pill.height) : Qt.rect(0, 0, 0, 0)

    signal overviewRequested
    signal hintRequested(string text)

    // Between the palette on the left and the view buttons on the right.
    // A gallery that is open pushes the card to its right while there is room; else the card folds.
    readonly property real leftEdge: {
        let edge = 108
        for (const r of blocked) {
            if (r.width > 0 && (atTop || r.y + r.height > height - 200) && width - 66 - r.x - r.width >= 310) {
                edge = Math.max(edge, r.x + r.width + 10)
            }
        }
        return edge
    }
    readonly property real cardWidth: Math.max(260, Math.min(560, width - leftEdge - 66))
    readonly property real cardX: leftEdge + Math.max(0, (width - leftEdge - 66 - cardWidth) / 2)
    readonly property real lowY: height - card.height - 14
    readonly property real highY: 104 // below the bars at the top
    property bool atTop: false
    readonly property bool covered: {
        const y = root.atTop ? root.highY : root.lowY
        return root.blocked.some(r => r.width > 0 && r.x < cardX + cardWidth && r.x + r.width > cardX
                                      && r.y < y + card.height && r.y + r.height > y)
    }

    // The points a hand may want to grab, in view coordinates.
    function handlePoints() {
        const points = []
        const add = list => {
            for (const part of list) {
                if (part && part.x !== undefined && part.shown !== false) {
                    points.push(Qt.point(part.x, part.y))
                }
            }
        }
        add(Handles.handles)
        add(Gizmo.parts)
        add(Scale.corners)
        return points
    }
    function hits(y, points) {
        return points.filter(p => p.x > cardX - 16 && p.x < cardX + cardWidth + 16
                                  && p.y > y - 16 && p.y < y + card.height + 16).length
    }
    function settle() {
        if (!shown || busy || card.activeFocusInside) { return }
        const points = handlePoints()
        const here = hits(atTop ? highY : lowY, points)
        const there = hits(atTop ? lowY : highY, points)
        // Down is its place. It changes sides only when that helps, so it does not jump about.
        if (atTop ? there === 0 : here > there) { atTop = !atTop }
    }

    function unfold() {
        folded = false
        pinned = covered
    }
    onCoveredChanged: if (!covered) { pinned = false }

    Timer {
        interval: 400
        repeat: true
        running: root.shown
        onTriggered: root.settle()
    }
    Connections {
        target: Missions

        property string seen: ""

        function onChanged() {
            const now = Missions.id + "/" + Missions.step + "/" + Missions.finished
            if (now !== seen) {
                seen = now
                root.folded = false
                root.pinned = false
            }
        }
    }

    readonly property string adviceText: Missions.adviceKind === "missing"
        ? qsTr("“%1” is not there any more. No problem: do it again, or go on.").arg(Missions.advice)
        : Missions.advice
    readonly property string countText: Missions.finished ? qsTr("Done")
        : qsTr("Step %1 of %2").arg(Missions.step).arg(Missions.stepCount)

    function nextMission() {
        const all = Missions.list
        const at = all.findIndex(m => m.id === Missions.id)
        return all.slice(at + 1).concat(all.slice(0, Math.max(0, at))).find(m => !m.done) ?? null
    }

    Float {
        id: card

        objectName: "missionCard"
        readonly property bool activeFocusInside: gotIt.activeFocus || off.activeFocus || next.activeFocus || leave.activeFocus

        visible: root.cardShown
        x: root.cardX
        y: root.atTop ? root.highY : root.lowY
        width: root.cardWidth
        height: content.implicitHeight + 24
        Accessible.role: Accessible.Pane
        Accessible.name: qsTr("Guide") + ". " + root.countText + ". " + stepTitle.text + ". " + stepText.text
                         + (advice.visible ? ". " + advice.text : "")

        // The card is not the model: a click on it does not reach the view.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onWheel: wheel => wheel.accepted = true
        }

        Rectangle {
            x: 14
            y: 14
            width: 32
            height: 32
            radius: 8
            color: Missions.finished ? Theme.okSoft : Theme.amberSoft

            Icon {
                anchors.centerIn: parent
                name: Missions.finished ? "ok" : "compass"
                size: 18
                color: Missions.finished ? Theme.ok : Theme.amber
            }
        }

        Column {
            id: content

            x: 58
            y: 12
            width: card.width - x - 14
            spacing: 4

            Item {
                width: parent.width
                height: 22

                Txt {
                    anchors.left: parent.left
                    anchors.right: dots.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Guide · %1 · %2").arg(Missions.title).arg(root.countText)
                    color: Theme.fg3
                    font.pixelSize: Theme.fontSizeSmall
                }

                Row {
                    id: dots

                    anchors.right: off.left
                    anchors.rightMargin: 6
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4

                    Repeater {
                        model: Missions.dots

                        Rectangle {
                            required property var modelData
                            required property int index

                            width: 7
                            height: 7
                            radius: 3.5
                            color: modelData ? Theme.ok : index + 1 === Missions.step ? Theme.amber : Theme.line3
                        }
                    }
                }

                IconBtn {
                    id: off

                    objectName: "missionOff"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    buttonSize: 24
                    iconName: "x"
                    tip: Missions.finished ? qsTr("Close") : qsTr("Switch the guide off")
                    onClicked: {
                        if (Missions.finished) {
                            Missions.stop()
                        } else {
                            Missions.guideShown = false
                            root.hintRequested(qsTr("The guide is off, the mission goes on. “Show the guide” in the menu “Help” brings it back."))
                        }
                    }
                }
            }

            Txt {
                id: praise

                objectName: "missionReward"
                visible: Missions.reward !== ""
                width: parent.width
                text: Missions.reward
                color: Theme.ok
                font.weight: Font.Medium
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Txt {
                id: stepTitle

                objectName: "missionTitle"
                width: parent.width
                text: Missions.finished ? qsTr("Mission done!") : Missions.stepTitle
                color: Theme.fg
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Txt {
                id: stepText

                objectName: "missionText"
                width: parent.width
                text: Missions.text
                color: Theme.fg2
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Rectangle {
                visible: advice.text !== ""
                width: parent.width
                height: advice.implicitHeight + 12
                radius: 6
                color: Theme.amberSoft

                Txt {
                    id: advice

                    objectName: "missionAdvice"
                    x: 8
                    y: 6
                    width: parent.width - 16
                    text: root.adviceText
                    color: Theme.fg
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }

            Item {
                width: parent.width
                height: buttons.height + 4

                Row {
                    id: buttons

                    anchors.right: parent.right
                    y: 4
                    spacing: 8

                    Btn {
                        id: leave

                        objectName: "missionOverview"
                        small: true
                        text: qsTr("All missions")
                        onClicked: root.overviewRequested()
                    }
                    Btn {
                        id: next

                        readonly property var mission: Missions.finished ? root.nextMission() : null

                        objectName: "missionNext"
                        visible: mission !== null
                        small: true
                        variant: "primary"
                        text: qsTr("Next mission")
                        onClicked: Missions.start(mission.id)
                    }
                    Btn {
                        id: gotIt

                        objectName: "missionGotIt"
                        visible: !Missions.finished
                        small: true
                        variant: "amber"
                        text: qsTr("Got it")
                        onClicked: {
                            root.pinned = false
                            root.folded = true
                        }
                    }
                }
            }
        }
    }

    Float {
        id: pill

        objectName: "missionPill"
        visible: root.shown && !root.cardShown
        x: Math.max(root.leftEdge, root.width - width - 66)
        y: root.height - height - 14
        width: Math.min(root.width - root.leftEdge - 66, pillRow.implicitWidth + 24)
        height: 34
        cornerRadius: 17
        activeFocusOnTab: visible
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Show the guide") + ". " + pillText.text
        Accessible.onPressAction: root.unfold()
        Keys.onReturnPressed: root.unfold()
        Keys.onEnterPressed: root.unfold()
        Keys.onSpacePressed: root.unfold()

        Row {
            id: pillRow

            x: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: Missions.finished ? "ok" : "compass"
                size: 16
                color: Missions.finished ? Theme.ok : Theme.amber
            }
            Txt {
                id: pillText

                anchors.verticalCenter: parent.verticalCenter
                text: root.countText + (Missions.finished ? "" : " · " + Missions.stepTitle)
                color: Theme.fg
                elide: Text.ElideNone
            }
            Rectangle { // there is something to say
                anchors.verticalCenter: parent.verticalCenter
                visible: Missions.advice !== ""
                width: 8
                height: 8
                radius: 4
                color: Theme.amber
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.unfold()
        }
        Focusring {
            visible: pill.activeFocus
            ringRadius: 17
        }
    }
}
