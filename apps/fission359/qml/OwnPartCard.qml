// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// Saves a body as a building block of one's own (AP-5.3d): its name, the measures that can be
// changed later, what it does where it is put, and the side it stands on. Blocks nothing behind
// it: the side is chosen in the 3D view, and changes to the body show here at once.
Float {
    id: root

    property var catalog
    /// function (name) -> the words for a value, and function (type) -> those for a step.
    property var valueLabel: name => name
    property var typeLabel: type => type
    /// The recipe, for the step that is in the way.
    property var recipe: []
    /// The next click on a face chooses the side.
    property bool picking: false
    property real maxHeight: 0

    readonly property var draft: MyParts.draft
    readonly property var sizes: draft.sizes || []
    readonly property string problem: draft.problem || ""
    readonly property bool blocked: problem !== "" && problem !== "partSideGone"
    property string use: "merge"
    // What the person ticked otherwise than it was: { id: bool }.
    property var ticks: ({})
    readonly property int most: 8
    readonly property int count: sizes.filter(size => isOn(size)).length

    signal closeRequested
    signal pickRequested

    function isOn(size) {
        return ticks[size.id] !== undefined ? ticks[size.id] : size.chosen
    }

    function nameOf(size) {
        return size.measure !== "" ? size.measure : root.valueLabel(size.value)
    }

    function written(size, value) {
        const text = root.catalog.mm(value)
        return size.kind === "length" ? qsTr("%1 mm").arg(text) : size.kind === "angle" ? text + "°" : text
    }

    /// Called when the card is opened for a body.
    function start(name) {
        root.ticks = {}
        root.use = root.draft.hole ? "subtract" : root.draft.freeForm ? "separate" : "merge"
        nameField.value = ""
        nameField.value = name
        authorField.value = ""
        nameField.refresh()
        authorField.refresh()
        nameField.focusAndSelect()
    }

    function save() {
        const released = {}
        for (const size of root.sizes) {
            if (root.isOn(size)) {
                released[size.id] = root.nameOf(size)
            }
        }
        MyParts.save(nameField.input.text, authorField.input.text, root.use, released)
    }

    width: 360
    height: maxHeight > 0 ? Math.min(maxHeight, content.implicitHeight + footer.implicitHeight + 44)
                          : content.implicitHeight + footer.implicitHeight + 44
    Accessible.name: qsTr("Save as building block")

    component Note: Txt {
        width: parent ? parent.width : 0
        color: Theme.fg3
        font.pixelSize: Theme.fontSizeSmall
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    // Long in a small window: the choices scroll, the buttons stay in sight.
    Flickable {
        width: parent.width
        height: root.height - footer.height - 28
        contentHeight: content.height + 16
        clip: true
        interactive: contentHeight > height + 0.5
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: content

            x: 16
            y: 16
            width: parent.width - 32
            spacing: 10

            Txt {
                text: qsTr("Save as building block")
                color: Theme.fg
                font.weight: Font.DemiBold
            }

            // What is in the way, and where (rule 5).
            Note {
                objectName: "ownPartProblem"
                visible: root.blocked
                color: Theme.bad
                text: root.blocked ? root.catalog.partNotice(root.problem) : ""
            }

            Note {
                visible: root.blocked && root.draft.step >= 0 && root.draft.step < root.recipe.length
                text: visible ? qsTr("The step in the way: “%1”.").arg(root.recipe[root.draft.step].text) : ""
            }

            WordField {
                id: nameField

                visible: !root.blocked
                objectName: "ownPartName"
                width: parent.width
                enabled: !MyParts.busy
                label: qsTr("Name")
            }

            Txt {
                visible: !root.blocked && root.sizes.length > 0
                text: qsTr("Changeable measures")
                font.pixelSize: Theme.fontSizeSmall
            }

            Column {
                visible: !root.blocked && root.sizes.length > 0
                width: parent.width
                spacing: 0

                Repeater {
                    // The rows stay when only a value changes.
                    model: root.sizes.length

                    Item {
                        id: sizeRow

                        required property int index
                        readonly property var size: index < root.sizes.length
                            ? root.sizes[index] : ({ id: "", measure: "", value: "", type: "", kind: "plain", now: 0, min: 0, max: 0, chosen: false })
                        readonly property bool on: root.isOn(size)

                        width: parent.width
                        height: 30

                        Toggle {
                            objectName: "ownPartSize_" + sizeRow.index
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.nameOf(sizeRow.size)
                            checked: sizeRow.on
                            enabled: !MyParts.busy && (sizeRow.on || root.count < root.most)
                            opacity: enabled ? 1.0 : 0.5
                            onClicked: {
                                const next = Object.assign({}, root.ticks)
                                next[sizeRow.size.id] = !sizeRow.on
                                root.ticks = next
                                checked = Qt.binding(() => sizeRow.on)
                            }
                        }

                        Txt {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.fg3
                            font.pixelSize: Theme.fontSizeSmall
                            text: sizeRow.on
                                ? qsTr("%1 (%2 to %3)").arg(root.written(sizeRow.size, sizeRow.size.now))
                                      .arg(root.catalog.mm(sizeRow.size.min)).arg(root.catalog.mm(sizeRow.size.max))
                                : root.written(sizeRow.size, sizeRow.size.now)
                        }
                    }
                }
            }

            Note {
                visible: !root.blocked && root.sizes.length > 0
                text: root.count >= root.most
                    ? qsTr("That is as many as a building block can have.")
                    : qsTr("They get a slider later. Both ends are calculated when you save.")
            }

            Txt {
                visible: !root.blocked
                text: qsTr("When it is put on a body")
                font.pixelSize: Theme.fontSizeSmall
            }

            Segmented {
                visible: !root.blocked
                enabled: !MyParts.busy
                accessibleName: qsTr("When it is put on a body")
                current: root.use
                model: (root.draft.freeForm ? [] : [{ value: "merge", text: qsTr("Merge") },
                                                    { value: "subtract", text: qsTr("Cut out") }])
                       .concat([{ value: "separate", text: qsTr("Separate") }])
                onActivated: value => root.use = value
            }

            Note {
                visible: !root.blocked && root.draft.freeForm === true
                text: qsTr("This body is free-form: as a building block it is a body of its own and cannot be merged or cut out.")
            }

            Txt {
                visible: !root.blocked
                text: qsTr("The side it stands on")
                font.pixelSize: Theme.fontSizeSmall
            }

            Row {
                visible: !root.blocked
                spacing: 8

                Btn {
                    objectName: "ownPartSide"
                    small: true
                    enabled: !MyParts.busy && root.draft.freeForm !== true
                    variant: root.picking ? "primary" : "default"
                    text: root.picking ? qsTr("Click a flat face …") : qsTr("Choose in the view")
                    onClicked: root.pickRequested()
                }

                Btn {
                    visible: root.draft.underside === false
                    small: true
                    enabled: !MyParts.busy
                    text: qsTr("Underside")
                    onClicked: MyParts.useUnderside()
                }
            }

            Note {
                visible: !root.blocked
                objectName: "ownPartSideText"
                color: root.problem === "partSideGone" ? Theme.bad : Theme.fg3
                text: root.problem === "partSideGone" ? root.catalog.partNotice(root.problem)
                    : root.draft.underside === false ? qsTr("The face you clicked. Its middle goes where you put the building block.")
                                                     : qsTr("The underside. Its middle goes where you put the building block.")
            }

            WordField {
                id: authorField

                visible: !root.blocked
                objectName: "ownPartAuthor"
                width: parent.width
                enabled: !MyParts.busy
                label: qsTr("Made by (only if you want it in the file)")
            }
        }
    }

    Column {
        id: footer

        x: 16
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        width: parent.width - 32
        spacing: 8

        Note {
            visible: MyParts.busy
            text: qsTr("Calculating both ends of every measure …")
        }

        Row {
            spacing: 8

            Btn {
                objectName: "ownPartSave"
                visible: !MyParts.busy && !root.blocked
                variant: "primary"
                enabled: nameField.input.text.trim() !== "" && root.draft.waiting !== true && root.problem === ""
                text: qsTr("Save")
                onClicked: root.save()
            }

            Btn {
                objectName: "ownPartCancel"
                visible: MyParts.busy
                text: qsTr("Cancel")
                onClicked: MyParts.cancel()
            }

            Btn {
                objectName: "ownPartClose"
                visible: !MyParts.busy
                text: qsTr("Close")
                onClicked: root.closeRequested()
            }
        }
    }
}
