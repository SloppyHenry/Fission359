// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The start page "What do you want to build?" (AP-5.4): tiles that lead to a kit, a generator, a
// mission or a building block, the files opened last, the person's own combinations, the missions
// and a gallery of finished things. What lies further down is only made after the first picture,
// and pictures only load when they are seen: the start of the program must not wait for them.
Rectangle {
    id: root

    signal newRequested
    signal openRequested(string path)
    signal askOpenRequested
    signal exampleRequested(string id)
    signal combinationRequested(string id)
    signal targetRequested(var target)
    signal closeRequested
    signal missionRequested(string id, bool again)

    /// The tile that is open.
    property string openTile: ""
    /// Everything below the tiles is there.
    property bool complete: false

    /// Scrolls to the missions (Help > Missions).
    function showMissions() {
        complete = true
        Qt.callLater(() => {
            scroll.contentY = Math.max(0, Math.min(missionsTitle.y + column.y - 16, scroll.contentHeight - scroll.height))
        })
    }

    // The next tile in the direction of an arrow key, across the sections.
    function goFrom(item, key) {
        const all = []
        const collect = parent => {
            for (const child of parent.children) {
                if (child.visible && child.startItem === true) {
                    all.push(child)
                } else if (child.visible) {
                    collect(child)
                }
            }
        }
        collect(column)
        const here = item.mapToItem(column, 0, 0)
        const upright = key === Qt.Key_Up || key === Qt.Key_Down
        const way = key === Qt.Key_Down || key === Qt.Key_Right ? 1 : -1
        let best = null
        let least = Infinity
        for (const other of all) {
            const there = other.mapToItem(column, 0, 0)
            const along = way * (upright ? there.y - here.y : there.x - here.x)
            const across = Math.abs(upright ? there.x - here.x : there.y - here.y)
            // Left and right stay in the row.
            if (other === item || along < 1 || (!upright && across > 1)) {
                continue
            }
            const cost = upright ? along * 10000 + across : along
            if (cost < least) {
                least = cost
                best = other
            }
        }
        if (best !== null) {
            best.forceActiveFocus(Qt.TabFocusReason)
        }
    }

    onVisibleChanged: {
        if (visible) {
            Start.lookAgain() // files may have come or gone
            openTile = ""
            later.restart()
            Qt.callLater(root.takeFocus)
        } else {
            openTile = ""
            Qt.callLater(root.leaveFocus)
        }
    }
    Component.onCompleted: if (visible) { later.start(); Qt.callLater(root.takeFocus) }

    // The keys belong to the project again, not to a tile nobody sees.
    function leaveFocus() {
        const chain = []
        for (let item = root.Window.activeFocusItem; item; item = item.parent) {
            chain.push(item)
            if (item === root && !visible) {
                chain.forEach(one => one.focus = false)
                return
            }
        }
    }

    // The arrow keys work at once; the ring only shows once one is pressed.
    function takeFocus() {
        if (visible && tiles.count > 0 && tiles.itemAt(0) !== null) {
            tiles.itemAt(0).forceActiveFocus(Qt.OtherFocusReason)
        }
    }

    Timer {
        id: later

        interval: 120
        onTriggered: root.complete = true
    }

    color: Theme.chrome
    Accessible.name: qsTr("Start")

    component Heading: Column {
        property string title
        property string sentence

        width: parent.width
        spacing: 2

        Txt {
            text: parent.title
            color: Theme.fg
            font.weight: Font.DemiBold
        }
        Txt {
            visible: text !== ""
            width: parent.width
            text: parent.sentence
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
        }
    }

    // Behind the tiles nothing of the 3D view is hit.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onWheel: wheel => wheel.accepted = true
    }

    Flickable {
        id: scroll

        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight + 64
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        Column {
            id: column

            x: 40
            y: 32
            width: parent.width - 80
            spacing: 18

            Item {
                width: parent.width
                height: 40

                Txt {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - buttons.width - 16
                    text: qsTr("What do you want to build?")
                    color: Theme.fg
                    font.pixelSize: Theme.fontSizeLarge + 6
                    font.weight: Font.DemiBold
                }

                Row {
                    id: buttons

                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    Btn {
                        objectName: "startClose"
                        text: qsTr("Back to the project")
                        onClicked: root.closeRequested()
                    }
                    Btn {
                        objectName: "startOpenFile"
                        iconName: "folder"
                        text: qsTr("Open …")
                        onClicked: root.askOpenRequested()
                    }
                    Btn {
                        objectName: "startNew"
                        iconName: "plus"
                        variant: "primary"
                        text: qsTr("New project")
                        onClicked: root.newRequested()
                    }
                }
            }

            Flow {
                width: parent.width
                spacing: 14

                Repeater {
                    id: tiles

                    model: Start.tiles

                    StartTile {
                        required property var modelData

                        objectName: "startTile_" + modelData.id
                        targetPrefix: "startTarget_" + modelData.id + "_"
                        page: scroll
                        title: modelData.name
                        sentence: modelData.text
                        picture: modelData.picture
                        targets: modelData.targets
                        opened: root.openTile === modelData.id
                        onClicked: {
                            if (several) {
                                root.openTile = opened ? "" : modelData.id
                            } else {
                                root.targetRequested(modelData.targets[0])
                            }
                        }
                        onTargetChosen: target => root.targetRequested(target)
                        onArrow: key => root.goFrom(this, key)
                    }
                }
            }

            // In the browser version (AP-6.7b3): what saving and opening mean there. On the
            // desktop this card is not shown at all.
            Rectangle {
                visible: Platform.browser
                width: parent.width
                height: browserHint.implicitHeight + 24
                radius: Theme.radiusCard
                color: Theme.panel
                border.width: 1
                border.color: Theme.line

                Txt {
                    id: browserHint

                    x: 16
                    y: 12
                    width: parent.width - 32
                    text: qsTr("You are using the browser version: saving downloads the file, opening fetches it from your computer. Your work is also kept safe in the browser.")
                    color: Theme.fg
                    wrapMode: Text.WordWrap
                }
            }

            Heading {
                visible: recentFlow.visible
                title: qsTr("Opened recently")
            }

            Flow {
                id: recentFlow

                visible: root.complete && !Platform.browser && Start.recent.length > 0
                width: parent.width
                spacing: 14

                Repeater {
                    model: root.complete && !Platform.browser ? Start.recent : []

                    StartTile {
                        id: file

                        required property var modelData
                        required property int index
                        property var info: ({ state: "waiting", picture: "" })
                        readonly property bool gone: info.state === "missing"

                        objectName: "startRecent_" + index
                        page: scroll
                        cropped: true
                        title: modelData.name
                        picture: info.picture
                        waiting: info.state === "waiting"
                        faded: gone
                        lifted: gone
                        symbol: gone || info.state === "damaged" ? "warn" : "cube"
                        sentence: gone ? qsTr("Not there any more: moved, renamed or deleted?")
                            : info.state === "damaged" ? qsTr("Damaged. Click to see what can be saved.") : modelData.folder
                        sentenceColor: gone || info.state === "damaged" ? Theme.amber : Theme.fg3
                        onSeenChanged: info = Start.look(modelData.path)
                        onClicked: root.openRequested(modelData.path)
                        onArrow: key => root.goFrom(this, key)

                        Connections {
                            target: Start
                            enabled: file.seen

                            function onLooked(path) {
                                if (path === file.modelData.path) { file.info = Start.look(path) }
                            }
                        }

                        TooltipCard {
                            visible: fileHover.hovered && file.sentence !== file.modelData.folder
                            y: file.height + 6
                            title: file.title
                            sentence: file.sentence + " " + file.modelData.path
                        }
                        HoverHandler {
                            id: fileHover
                        }

                        Btn {
                            objectName: "startForget_" + file.index
                            visible: file.gone
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 94
                            small: true
                            text: qsTr("Take off the list")
                            onClicked: Start.forget(file.modelData.path)
                        }
                    }
                }
            }

            Heading {
                visible: root.complete && (Start.combinations.length > 0 || Start.unreadableCombinations.length > 0)
                title: qsTr("My combinations")
                sentence: qsTr("What you kept in a kit. A click starts a new project with it.")
            }

            Flow {
                visible: root.complete && Start.combinations.length > 0
                width: parent.width
                spacing: 14

                Repeater {
                    model: root.complete ? Start.combinations : []

                    StartTile {
                        id: kept

                        required property var modelData
                        required property int index
                        property var info: ({ state: "waiting", picture: "" })
                        readonly property bool usable: modelData.kit !== ""

                        objectName: "startCombination_" + index
                        page: scroll
                        title: modelData.name
                        picture: info.picture
                        waiting: usable && info.state === "waiting"
                        faded: !usable
                        symbol: usable ? "kit" : "warn"
                        sentence: usable ? modelData.kit : qsTr("Its kit is not in this program.")
                        sentenceColor: usable ? Theme.fg3 : Theme.amber
                        onSeenChanged: info = Start.pictureOf(modelData.id)
                        onClicked: if (usable) { root.combinationRequested(modelData.id) }
                        onArrow: key => root.goFrom(this, key)

                        Connections {
                            target: Start
                            enabled: kept.seen

                            function onDrawn(id) {
                                if (id === kept.modelData.id) { kept.info = Start.pictureOf(id) }
                            }
                        }
                    }
                }
            }

            Row {
                visible: root.complete && Start.unreadableCombinations.length > 0
                spacing: 6

                Icon {
                    name: "warn"
                    size: 14
                    color: Theme.amber
                }
                Txt {
                    objectName: "startUnreadable"
                    text: qsTr("%n combination(s) cannot be read. The files were left alone: %1", "", Start.unreadableCombinations.length)
                        .arg(Start.unreadableCombinations.join(", "))
                    color: Theme.fg2
                    font.pixelSize: Theme.fontSizeSmall
                }
            }

            Column {
                id: missionsTitle

                visible: root.complete && Preferences.missionGuide && Missions.list.length > 0
                width: parent.width
                spacing: 2

                Txt {
                    text: qsTr("Missions")
                    color: Theme.fg
                    font.weight: Font.DemiBold
                }
                Txt {
                    width: parent.width
                    text: qsTr("Short tasks on a real model. The guide checks whether it worked.")
                    color: Theme.fg3
                    font.pixelSize: Theme.fontSizeSmall
                    wrapMode: Text.WordWrap
                }
            }

            Flow {
                visible: missionsTitle.visible
                width: parent.width
                spacing: 14

                Repeater {
                    model: root.complete ? Missions.list : []

                    MissionTile {
                        required property var modelData

                        objectName: "mission_" + modelData.id
                        mission: modelData
                        onStartRequested: root.missionRequested(modelData.id, false)
                        onRestartRequested: root.missionRequested(modelData.id, true)
                    }
                }
            }

            Heading {
                visible: root.complete && Start.gallery.length > 0
                title: qsTr("Made like this")
                sentence: qsTr("Finished things to look at, change and print. You get a copy; the example stays as it is.")
            }

            Flow {
                visible: root.complete
                width: parent.width
                spacing: 14

                Repeater {
                    model: root.complete ? Start.gallery : []

                    StartTile {
                        required property var modelData

                        objectName: "startExample_" + modelData.id
                        page: scroll
                        title: modelData.name
                        sentence: modelData.text
                        picture: modelData.picture
                        onClicked: root.exampleRequested(modelData.id)
                        onArrow: key => root.goFrom(this, key)
                    }
                }
            }
        }
    }
}
