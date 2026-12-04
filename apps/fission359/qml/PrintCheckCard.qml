// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// The print check (AP-3.2b): a traffic light for the whole model and a list that says, for every
// problem, what it is, where, and what the printer cannot do. "Show place" takes the camera there.
// Nothing here changes the model or is saved.
Float {
    id: root

    signal closeRequested

    readonly property var findings: PrintCheck.findings
    readonly property string traffic: PrintCheck.traffic

    // The sentence for a finding: what, with the numbers, and what the printer can do.
    function title(f) {
        switch (f.code) {
        case "openMesh": return qsTr("The surface has a gap.")
        case "nonManifold": return qsTr("Two parts touch only along an edge.")
        case "selfIntersect": return qsTr("The surface cuts through itself.")
        case "thinWall": return qsTr("The wall is only %1 mm thick.").arg(Numbers.format(f.value, 2))
        case "thinSpike": return qsTr("A tip or rib is only %1 mm thick.").arg(Numbers.format(f.value, 2))
        case "tooSmallDetail": return qsTr("A detail is only %1 mm thick.").arg(Numbers.format(f.value, 2))
        case "overhang": return qsTr("An area of %1 mm² hangs in the air.").arg(Numbers.format(f.value, 0))
        case "bridge": return qsTr("A flat underside of %1 mm² spans open air.").arg(Numbers.format(f.value, 0))
        case "floating": return qsTr("A part floats %1 mm above the bed.").arg(Numbers.format(f.value, 1))
        case "tooLargeForBed": return qsTr("The model is %1 mm too big for the print bed.").arg(Numbers.format(f.value, 1))
        case "belowBed": return qsTr("Part of the model is %1 mm below the bed.").arg(Numbers.format(f.value, 1))
        }
        return ""
    }
    function explain(f) {
        switch (f.code) {
        case "openMesh": return qsTr("A printer needs a closed body. Close the gap or rebuild the part.")
        case "nonManifold": return qsTr("Slicers often cannot tell inside from outside there. Let the parts overlap a little.")
        case "selfIntersect": return qsTr("The slicer may print it wrongly. Move the pieces so they do not cut through each other.")
        case "thinWall":
            return qsTr("Your printer (%1 mm nozzle) cannot print walls under %2 mm reliably.")
                .arg(Numbers.format(PrintCheck.nozzle, 1)).arg(Numbers.format(PrintCheck.minWall, 1))
        case "thinSpike": return qsTr("Too thin for a %1 mm nozzle: it will break off or not print at all.").arg(Numbers.format(PrintCheck.nozzle, 1))
        case "tooSmallDetail": return qsTr("Too small for a %1 mm nozzle: it will be lost in the print.").arg(Numbers.format(PrintCheck.nozzle, 1))
        case "overhang": return qsTr("Steeper than %1° it prints badly without supports. Turn the part or add a bevel.").arg(45)
        case "bridge": return qsTr("Short spans work; long ones sag. Add a support or split the part.")
        case "floating": return qsTr("It would be printed in mid-air. Lower it to the bed or onto another part.")
        case "tooLargeForBed": return qsTr("It does not fit your printer. Make it smaller or split it into parts.")
        case "belowBed": return qsTr("The part below the bed would not be printed. Lift the model onto the bed.")
        }
        return ""
    }
    function trafficText() {
        if (PrintCheck.state === "checking" && PrintCheck.findings.length === 0) {
            return qsTr("Checking…")
        }
        return traffic === "red" ? qsTr("Not ready to print")
             : traffic === "yellow" ? qsTr("Printable, with warnings")
             : qsTr("Ready to print")
    }

    width: 340
    height: Math.min(content.implicitHeight + 32, 520)
    Accessible.name: qsTr("Print check")

    Column {
        id: content

        x: 16
        y: 16
        width: parent.width - 32
        spacing: 10

        Row {
            spacing: 10

            Rectangle {
                objectName: "printCheckLight"
                width: 16
                height: 16
                radius: 8
                anchors.verticalCenter: parent.verticalCenter
                color: root.traffic === "red" ? Theme.bad : root.traffic === "yellow" ? Theme.amber : Theme.ok
                opacity: PrintCheck.outdated ? 0.45 : 1
            }

            Txt {
                objectName: "printCheckSummary"
                text: root.trafficText()
                color: Theme.fg
                font.weight: Font.DemiBold
            }
        }

        Txt {
            visible: PrintCheck.outdated
            width: parent.width
            text: qsTr("Checking again…")
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
        }

        Txt {
            visible: PrintCheck.state === "done" && root.findings.length === 0
            width: parent.width
            text: qsTr("No problems found. Your printer: nozzle %1 mm, thinnest safe wall %2 mm.")
                .arg(Numbers.format(PrintCheck.nozzle, 1)).arg(Numbers.format(PrintCheck.minWall, 1))
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        ListView {
            objectName: "printCheckList"
            width: parent.width
            height: Math.min(contentHeight, 320)
            clip: true
            spacing: 8
            model: root.findings

            delegate: Rectangle {
                required property var modelData
                required property int index

                width: ListView.view.width
                height: col.implicitHeight + 16
                radius: Theme.radiusFloat
                color: PrintCheck.shown === index ? Theme.accentSoft : "transparent"
                border.width: 1
                border.color: modelData.severity === "error" ? Theme.bad : modelData.severity === "warning" ? Theme.amberLine : Theme.line2

                Column {
                    id: col

                    x: 8
                    y: 8
                    width: parent.width - 16
                    spacing: 3

                    Txt {
                        width: parent.width
                        text: root.title(modelData)
                        color: Theme.fg
                        font.pixelSize: Theme.fontSizeSmall
                        font.weight: Font.DemiBold
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                    }
                    Txt {
                        width: parent.width
                        text: root.explain(modelData)
                        color: Theme.fg2
                        font.pixelSize: Theme.fontSizeSmall
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                    }
                    Btn {
                        objectName: "printCheckShow" + index
                        text: qsTr("Show place")
                        onClicked: PrintCheck.showFinding(PrintCheck.shown === index ? -1 : index)
                    }
                }
            }
        }

        Toggle {
            objectName: "printCheckAuto"
            text: qsTr("Check again after every change")
            checked: PrintCheck.automatic
            onToggled: PrintCheck.automatic = checked
        }

        Row {
            spacing: 8

            Btn {
                objectName: "printCheckAgain"
                text: qsTr("Check again")
                onClicked: PrintCheck.run()
            }

            Btn {
                objectName: "printCheckClose"
                text: qsTr("Close")
                variant: "primary"
                onClicked: root.closeRequested()
            }
        }
    }
}
