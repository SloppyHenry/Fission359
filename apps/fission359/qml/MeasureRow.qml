// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// A named measure with its field and, if it has a range, a slider: in a group of the recipe
// (AP-5.3) and behind "More" of a kit (AP-5.8).
Column {
    id: row

    /// An entry of `DocumentModel.measures`.
    property var measure: none
    /// For the names of its items: "groupMeasure_" and "groupSlider_" with this behind.
    property string nameSuffix: ""
    readonly property var none: ({ name: "", expression: "", kind: "length", unit: "", comment: "" })
    readonly property bool plainNumber: !isNaN(Numbers.evaluate(measure.expression, "plain"))

    bottomPadding: 6

    Row {
        width: parent.width
        spacing: 8

        Txt {
            width: parent.width - field.width - 8
            height: field.height
            verticalAlignment: Text.AlignVCenter
            text: row.measure.name.replace(/_/g, " ")
            color: Theme.fg2
            font.pixelSize: Theme.fontSizeSmall

            HoverHandler {
                id: over
            }

            ToolTip.visible: over.hovered && row.measure.comment !== ""
            ToolTip.delay: 600
            ToolTip.text: row.measure.comment
        }

        NumberField {
            id: field

            objectName: "groupMeasure_" + row.nameSuffix
            width: 92
            kind: row.measure.kind
            unit: row.measure.unit
            decimals: 2
            value: row.measure.value !== undefined ? row.measure.value : 0
            expression: row.plainNumber ? "" : row.measure.expression
            invalid: row.measure.error !== undefined
            onTextCommitted: text => DocumentModel.setMeasureExpression(row.measure.name, text)
        }
    }

    // One that is worked out shows its formula in the field: here is what comes out. When a limit
    // holds it back, the reason stands there too, not only under the pointer.
    Txt {
        readonly property string result: row.measure.kind !== "length" || row.measure.value === undefined ? ""
            : "= " + qsTr("%1 mm").arg(Numbers.formatLength(row.measure.value, 2))

        objectName: "groupResult_" + row.nameSuffix
        width: parent.width
        visible: !row.plainNumber && row.measure.slider === undefined && result !== ""
        text: result
        color: Theme.fg2
        font.pixelSize: Theme.fontSizeSmall
    }

    Txt {
        objectName: "groupLimit_" + row.nameSuffix
        width: parent.width
        visible: row.measure.limited === true && row.measure.comment !== ""
        text: row.measure.comment
        wrapMode: Text.WordWrap
        color: Theme.amber
        font.pixelSize: Theme.fontSizeSmall
    }

    SliderBar {
        id: slider

        objectName: "groupSlider_" + row.nameSuffix
        width: parent.width
        visible: row.measure.slider !== undefined
        from: row.measure.slider !== undefined ? row.measure.slider.min : 0
        to: row.measure.slider !== undefined ? row.measure.slider.max : 1
        stepSize: row.measure.slider !== undefined ? row.measure.slider.step : 1
        snapMode: Slider.SnapAlways
        Accessible.name: row.measure.name
        // One pull is one step to undo; the arrow keys change it at once.
        onPressedChanged: pressed ? DocumentModel.beginChange(row.measure.name)
                                  : DocumentModel.commitChange()
        onMoved: DocumentModel.setMeasureExpression(row.measure.name, String(Number(value.toFixed(6))))

        Binding on value {
            when: !slider.pressed
            restoreMode: Binding.RestoreNone
            value: row.measure.value !== undefined ? row.measure.value : 0
        }
    }
}
