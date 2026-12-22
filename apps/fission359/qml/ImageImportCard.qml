// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The card that opens when a picture is brought in (AP-4.5c): a drawing or a photo of one is
// traced into outlines. The slider "Threshold" shows the outline live; nothing is changed until
// "Import". No dialog (rule 1).
Float {
    id: root

    property string fileName: ""
    property int imageWidth: 0
    property int imageHeight: 0
    property int threshold: 128
    property bool lightInk: false
    property bool evenOut: false
    property real targetWidth: 80
    property var polylines: []
    property int outlineCount: 0
    property bool found: true

    signal importRequested(real widthMm, int threshold, bool lightInk, bool evenOut)
    signal closeRequested

    function open(name, width, height, otsu, uneven) {
        fileName = name
        imageWidth = width
        imageHeight = height
        threshold = otsu
        lightInk = false
        evenOut = uneven
        refresh()
    }

    function refresh() {
        const traced = Importer.traceOutline(threshold, lightInk, evenOut)
        found = traced.ok
        polylines = traced.ok ? traced.polylines : []
        outlineCount = traced.ok ? traced.count : 0
        preview.requestPaint()
    }

    Timer {
        id: later

        interval: 60
        onTriggered: root.refresh()
    }

    width: 320
    height: content.implicitHeight + 32
    Accessible.name: qsTr("Trace a picture")

    Column {
        id: content

        x: 16
        y: 16
        width: parent.width - 32
        spacing: 12

        Txt {
            width: parent.width
            text: qsTr("Trace a picture")
            color: Theme.fg
            font.weight: Font.DemiBold
        }

        Txt {
            width: parent.width
            text: root.fileName
            color: Theme.fg2
            font.pixelSize: Theme.fontSizeSmall
        }

        Rectangle {
            width: parent.width
            height: root.imageWidth > 0 ? Math.min(220, width * root.imageHeight / root.imageWidth) : 120
            color: Theme.field
            border.width: 1
            border.color: Theme.line

            Canvas {
                id: preview

                anchors.fill: parent
                Accessible.name: qsTr("Outline preview")
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.reset()
                    if (root.imageWidth <= 0) {
                        return
                    }
                    const scale = Math.min(width / root.imageWidth, height / root.imageHeight)
                    ctx.lineWidth = 1.5
                    ctx.strokeStyle = Theme.accent
                    ctx.lineJoin = "round"
                    for (let i = 0; i < root.polylines.length; ++i) {
                        const line = root.polylines[i]
                        ctx.beginPath()
                        ctx.moveTo(line[0] * scale, line[1] * scale)
                        for (let k = 2; k + 1 < line.length; k += 2) {
                            ctx.lineTo(line[k] * scale, line[k + 1] * scale)
                        }
                        ctx.closePath()
                        ctx.stroke()
                    }
                }
            }
        }

        Txt {
            width: parent.width
            text: root.found ? qsTr("%n outline(s) found.", "", root.outlineCount)
                             : qsTr("No outline found. Move the threshold.")
            color: root.found ? Theme.fg2 : Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
        }

        Txt {
            text: qsTr("Threshold")
            font.pixelSize: Theme.fontSizeSmall
        }

        Slider {
            id: slider

            width: parent.width
            height: 22
            from: 1
            to: 255
            stepSize: 1
            value: root.threshold
            Accessible.name: qsTr("Threshold")
            hoverEnabled: true
            onMoved: {
                root.threshold = Math.round(value)
                later.restart()
            }

            background: Rectangle {
                x: slider.leftPadding
                y: slider.topPadding + slider.availableHeight / 2 - height / 2
                width: slider.availableWidth
                height: 3
                radius: 2
                color: Theme.line2
            }

            handle: Rectangle {
                x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
                y: slider.topPadding + slider.availableHeight / 2 - height / 2
                width: 14
                height: 14
                radius: 7
                color: Theme.accent
            }
        }

        Toggle {
            text: qsTr("Light lines on dark")
            checked: root.lightInk
            onToggled: {
                root.lightInk = checked
                root.refresh()
            }
        }

        Toggle {
            text: qsTr("Even out the background")
            checked: root.evenOut
            onToggled: {
                root.evenOut = checked
                root.refresh()
            }
        }

        NumberField {
            width: parent.width
            label: qsTr("Width")
            kind: "length"
            decimals: 2
            value: root.targetWidth
            onTextCommitted: text => {
                const typed = Numbers.evaluate(text, "length")
                if (!isNaN(typed) && typed > 0) {
                    root.targetWidth = typed
                }
            }
        }

        Txt {
            width: parent.width
            text: qsTr("Drag the threshold until the outline follows your drawing. Shadows on a photo: switch on “Even out the background”.")
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        Row {
            spacing: 8

            Btn {
                text: qsTr("Import")
                variant: "primary"
                enabled: root.found
                onClicked: root.importRequested(root.targetWidth, root.threshold, root.lightInk, root.evenOut)
            }

            Btn {
                text: qsTr("Cancel")
                onClicked: root.closeRequested()
            }
        }
    }
}
