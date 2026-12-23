// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The values of a generator (AP-4.8): the gallery, the dice, and every value with the usual number
// field and a slider between its limits.
Column {
    id: root

    /// `DocumentModel.generatorInfo`: { valid, type, variants, limits: [{ name, min, max, step,
    /// whole, toggle, choices, active }] }.
    property var generator: ({ valid: false })
    /// name -> the entry of `DocumentModel.stepValues`, with its label.
    property var valueNamed: name => ({ name: name, label: "", kind: "length", value: 0, expression: "", error: false })
    signal valueCommitted(string name, string text)
    signal dragStarted(string name)
    signal dragFinished(bool accepted)
    signal saveMeasureRequested(string name, string suggestedName)
    signal variantChosen(int index)
    signal surpriseRequested

    readonly property bool valid: generator.valid === true
    readonly property string type: valid ? generator.type : ""
    // Only the names: the fields must not be rebuilt under the hand when a number changes.
    readonly property string nameKey: valid ? generator.limits.map(l => l.name).join("|") : ""
    readonly property var names: nameKey === "" ? [] : nameKey.split("|")

    function limitOf(name) {
        return (valid ? generator.limits.find(l => l.name === name) : undefined)
            ?? ({ name: name, min: 0, max: 1, step: 1, whole: false, toggle: false, choices: [], active: true })
    }

    // What a slider writes: the number in millimetres, whatever unit the document has.
    function written(entry, limit, value) {
        const text = limit.whole ? String(Math.round(value)) : String(Math.round(value * 1000) / 1000)
        return entry.kind === "length" && Numbers.unit !== "mm" ? text + " mm" : text
    }

    spacing: 10

    Grid {
        id: gallery

        columns: 3
        spacing: 6

        Repeater {
            model: root.valid ? root.generator.variants : 0

            delegate: AbstractButton {
                id: tile

                required property int index

                objectName: "generatorVariant_" + index
                width: (root.width - 2 * gallery.spacing) / 3
                height: 62
                hoverEnabled: true
                Accessible.name: qsTr("Suggestion %1").arg(index + 1)
                onClicked: root.variantChosen(index)

                TooltipCard {
                    visible: tile.hovered && !tile.pressed
                    y: tile.height + 6
                    title: tile.Accessible.name
                    sentence: qsTr("Takes over these values. Undo brings yours back.")
                }

                background: Rectangle {
                    radius: Theme.radius
                    color: tile.hovered ? Theme.field2 : Theme.field
                    border.width: 1
                    border.color: tile.hovered ? Theme.accentLine : Theme.line

                    Focusring {
                        visible: tile.visualFocus
                    }
                }

                contentItem: Item {
                    Icon {
                        anchors.centerIn: parent
                        visible: picture.status !== Image.Ready
                        name: "sparkle"
                        color: Theme.fg3
                    }

                    // Calculated and drawn in the background; until then the tile shows a sign.
                    Image {
                        id: picture

                        anchors.centerIn: parent
                        width: 62
                        height: 52
                        sourceSize: Qt.size(124, 104)
                        asynchronous: true
                        source: root.type !== "" ? "image://shapes/" + root.type + "@" + tile.index : ""
                    }
                }
            }
        }
    }

    Btn {
        id: surprise

        objectName: "generatorSurprise"
        iconName: "dice"
        text: qsTr("Surprise me")
        onClicked: root.surpriseRequested()

        TooltipCard {
            visible: surprise.hovered && !surprise.pressed
            y: surprise.height + 6
            title: surprise.text
            sentence: qsTr("Throws the dice for new values that can be printed. Undo brings yours back.")
        }
    }

    Repeater {
        model: root.names

        delegate: Column {
            id: line

            required property string modelData
            readonly property var limit: root.limitOf(modelData)
            readonly property var entry: root.valueNamed(modelData)

            width: root.width
            spacing: 2
            visible: limit.active

            Toggle {
                objectName: "switch_" + line.modelData
                visible: line.limit.toggle
                text: line.entry.label
                checked: line.entry.value >= 0.5
                onToggled: root.valueCommitted(line.modelData, checked ? "1" : "0")
            }

            NumberField {
                id: field

                objectName: "field_" + line.modelData
                visible: !line.limit.toggle
                width: parent.width
                label: line.entry.label
                kind: line.entry.kind
                unit: line.entry.kind === "plain" ? "" : line.entry.kind === "angle" ? "°" : Numbers.unit
                invalid: line.entry.error
                onTextCommitted: text => root.valueCommitted(line.modelData, text)
                saveName: line.entry.label
                onSaveAsMeasureRequested: name => root.saveMeasureRequested(line.modelData, name)
                draggable: line.limit.choices.length === 0
                onDragStarted: root.dragStarted(line.modelData)
                onDragFinished: accepted => root.dragFinished(accepted)

                Binding {
                    target: field
                    property: "value"
                    value: line.entry.value
                }

                Binding {
                    target: field
                    property: "expression"
                    value: line.entry.expression
                }
            }

            SliderBar {
                id: slider

                // A value with a list of its own (the module): the slider goes through the list.
                readonly property var choices: line.limit.choices
                readonly property bool listed: choices.length > 0
                // Until the body is calculated the knob stays where it was put.
                property real wanted: NaN

                objectName: "slider_" + line.modelData
                visible: !line.limit.toggle
                width: parent.width
                from: listed ? 0 : line.limit.min
                to: listed ? choices.length - 1 : line.limit.max
                stepSize: listed ? 1 : line.limit.step
                snapMode: Slider.SnapAlways
                Accessible.name: line.entry.label
                // One pull is one step to undo; the arrow keys change it at once.
                onPressedChanged: pressed ? root.dragStarted(line.modelData) : root.dragFinished(true)
                onMoved: {
                    wanted = value
                    root.valueCommitted(line.modelData, listed ? String(choices[Math.round(value)])
                                                               : root.written(line.entry, line.limit, value))
                }

                function placeOf(number) {
                    if (!listed) {
                        return Math.max(from, Math.min(to, number))
                    }
                    let best = 0
                    for (let i = 1; i < choices.length; ++i) {
                        if (Math.abs(choices[i] - number) < Math.abs(choices[best] - number)) { best = i }
                    }
                    return best
                }

                Connections {
                    target: DocumentModel
                    function onCalculatingChanged() {
                        if (!DocumentModel.calculating && !slider.pressed) {
                            slider.wanted = NaN
                        }
                    }
                }

                Binding {
                    target: slider
                    property: "value"
                    value: isNaN(slider.wanted) ? slider.placeOf(line.entry.value) : slider.wanted
                    when: !slider.pressed
                    restoreMode: Binding.RestoreNone
                }
            }
        }
    }
}
