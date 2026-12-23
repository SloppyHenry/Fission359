// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The card that opens when a picture is brought in. What the picture becomes is chosen at the top:
// outlines (AP-4.5c: traced, the slider "Threshold" shows them live), a relief or a lithophane
// (AP-4.6: a body whose thickness follows the brightness, changed live in the right column once it
// is there). Nothing is changed until "Import". No dialog (rule 1).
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

    // What the picture becomes: outline | relief | lithophane.
    property string use: "outline"
    readonly property bool traced: use === "outline"
    property string shape: "flat"      // flat | curved | cylinder | sphere
    property real reliefWidth: 100
    property real cylinderDiameter: 80
    // The flat face that is chosen, see `DocumentModel.reliefRoom` (AP-4.6d): a relief can lie on it.
    property var room: ({ ok: false })
    property bool wantsFace: false
    readonly property bool faceOffered: use === "relief" && room.ok === true
    readonly property bool onFace: faceOffered && wantsFace
    property string side: "raised"
    property real faceWidth: 0          // 0: as large as fits well
    readonly property real fittingWidth: {
        if (room.ok !== true || imageWidth <= 0 || imageHeight <= 0) {
            return 20
        }
        const fits = 0.8 * Math.min(room.width, room.height * imageWidth / imageHeight)
        return fits >= 10 ? Math.floor(fits) : Math.max(1, Math.floor(fits * 10) / 10)
    }

    signal importRequested(real widthMm, int threshold, bool lightInk, bool evenOut)
    signal cutterRequested(real widthMm, int threshold, bool lightInk, bool evenOut)
    signal reliefRequested(string use, string shape, real size)
    signal faceReliefRequested(string side, real size)
    signal closeRequested

    function open(name, width, height, otsu, uneven, wantedUse, wantedOnFace) {
        use = wantedUse
        wantsFace = wantedOnFace
        faceWidth = 0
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
    Accessible.name: qsTr("Import a picture")

    Column {
        id: content

        x: 16
        y: 16
        width: parent.width - 32
        spacing: 12

        Txt {
            width: parent.width
            text: qsTr("Import a picture")
            color: Theme.fg
            font.weight: Font.DemiBold
        }

        Txt {
            width: parent.width
            text: root.fileName
            color: Theme.fg2
            font.pixelSize: Theme.fontSizeSmall
        }

        Segmented {
            objectName: "pictureUse"
            accessibleName: qsTr("What the picture becomes")
            current: root.use
            model: [
                { value: "outline", text: qsTr("Outline") },
                { value: "relief", text: qsTr("Relief") },
                { value: "lithophane", text: qsTr("Lithophane") }
            ]
            onActivated: value => root.use = value
        }

        Image {
            visible: !root.traced
            width: parent.width
            height: implicitWidth > 0 ? Math.min(220, width * implicitHeight / implicitWidth) : 120
            source: root.traced ? "" : Importer.pictureUrl
            sourceSize.width: 640
            autoTransform: true
            asynchronous: true
            cache: false // the file may have been changed since
            fillMode: Image.PreserveAspectFit
            Accessible.name: qsTr("The picture")
        }

        Segmented {
            objectName: "reliefPlace"
            visible: root.faceOffered
            accessibleName: qsTr("Where the relief goes")
            current: root.onFace ? "face" : "alone"
            model: [
                { value: "alone", text: qsTr("On its own") },
                { value: "face", text: qsTr("On the chosen face") }
            ]
            onActivated: value => root.wantsFace = value === "face"
        }

        Segmented {
            objectName: "reliefSide"
            visible: root.onFace
            accessibleName: qsTr("Raised or sunk in")
            current: root.side
            model: [
                { value: "raised", text: qsTr("Raised") },
                { value: "engraved", text: qsTr("Sunk in") }
            ]
            onActivated: value => root.side = value
        }

        Segmented {
            visible: !root.traced && !root.onFace
            accessibleName: qsTr("Shape of the relief")
            current: root.shape
            model: [
                { value: "flat", text: qsTr("Flat") },
                { value: "curved", text: qsTr("Curved") },
                { value: "cylinder", text: qsTr("Cylinder") },
                { value: "sphere", text: qsTr("Dome") }
            ]
            onActivated: value => root.shape = value
        }

        Rectangle {
            visible: root.traced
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
            visible: root.traced
            width: parent.width
            text: root.found ? qsTr("%n outline(s) found.", "", root.outlineCount)
                             : qsTr("No outline found. Move the threshold.")
            color: root.found ? Theme.fg2 : Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
        }

        Txt {
            visible: root.traced
            text: qsTr("Threshold")
            font.pixelSize: Theme.fontSizeSmall
        }

        SliderBar {
            visible: root.traced
            width: parent.width
            from: 1
            to: 255
            stepSize: 1
            value: root.threshold
            Accessible.name: qsTr("Threshold")
            onMoved: {
                root.threshold = Math.round(value)
                later.restart()
            }
        }

        Toggle {
            visible: root.traced
            text: qsTr("Light lines on dark")
            checked: root.lightInk
            onToggled: {
                root.lightInk = checked
                root.refresh()
            }
        }

        Toggle {
            visible: root.traced
            text: qsTr("Even out the background")
            checked: root.evenOut
            onToggled: {
                root.evenOut = checked
                root.refresh()
            }
        }

        NumberField {
            visible: !root.traced
            width: parent.width
            label: root.shape === "cylinder" && !root.onFace ? qsTr("Diameter inside") : qsTr("Width")
            kind: "length"
            decimals: 2
            value: root.onFace ? (root.faceWidth > 0 ? root.faceWidth : root.fittingWidth)
                 : root.shape === "cylinder" ? root.cylinderDiameter : root.reliefWidth
            onTextCommitted: text => {
                const typed = Numbers.evaluate(text, "length")
                if (isNaN(typed) || typed <= 0) {
                    return
                }
                if (root.onFace) {
                    root.faceWidth = typed
                } else if (root.shape === "cylinder") {
                    root.cylinderDiameter = typed
                } else {
                    root.reliefWidth = typed
                }
            }
        }

        NumberField {
            visible: root.traced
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
            text: root.onFace ? qsTr("Bright places stand out, dark ones lie low. The relief follows the face when the body changes; what sticks out past its rim is cut off. The body becomes free-form then: do what needs exact edges, like rounding, before.")
                : root.use === "relief" ? qsTr("Bright places stand out, dark ones lie low. The height follows the proportions of the picture. Everything can be changed afterwards in the right column.")
                : root.use === "lithophane" ? qsTr("Held against the light, the print shows the picture: dark places get thick, bright ones thin. Everything can be changed afterwards in the right column.")
                : qsTr("Drag the threshold until the outline follows your drawing. Shadows on a photo: switch on “Even out the background”.")
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        Flow {
            width: parent.width
            spacing: 8

            Btn {
                text: qsTr("Import")
                variant: "primary"
                objectName: "pictureImport"
                enabled: !root.traced || root.found
                onClicked: {
                    if (root.onFace) {
                        root.faceReliefRequested(root.side, root.faceWidth > 0 ? root.faceWidth : root.fittingWidth)
                    } else if (root.traced) {
                        root.importRequested(root.targetWidth, root.threshold, root.lightInk, root.evenOut)
                    } else {
                        root.reliefRequested(root.use, root.shape,
                                             root.shape === "cylinder" ? root.cylinderDiameter : root.reliefWidth)
                    }
                }
            }

            Btn {
                id: asCutter

                objectName: "pictureCutter"
                visible: root.traced
                enabled: root.found
                text: qsTr("As a cookie cutter")
                onClicked: root.cutterRequested(root.targetWidth, root.threshold, root.lightInk, root.evenOut)

                TooltipCard {
                    visible: asCutter.hovered
                    title: qsTr("As a cookie cutter")
                    sentence: qsTr("Puts a finished cookie cutter round the outline. The width is that of the cookie; everything can be changed afterwards.")
                }
            }

            Btn {
                text: qsTr("Cancel")
                onClicked: root.closeRequested()
            }
        }
    }
}
