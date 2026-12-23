// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// The cards for problems with files and for exporting, and for work that was rescued after a
// crash. Problems are a card with the way on, never a dialog (rule 5); the words and buttons
// come from the message catalogue (`MessageCatalog.fileNotice`, `exportNotice`).
Item {
    id: root

    /// The message catalogue.
    property var catalog
    /// The item the cards hang under (the tabs).
    property Item below
    // Where the cards start: a little under the tabs (this item fills the window, so its
    // coordinates are those of the window).
    // While rescued work is offered, other start cards (the first-run question) wait: they sit at
    // the same place and would hide it.
    readonly property bool rescueShown: rescueCard.visible
    readonly property real cardTop: below ? below.y + below.height + 10 : 10
    /// A problem that is only a line of text.
    signal hintRequested(string text)
    /// "Save as…" was chosen on a card: the window opens its dialog.
    signal saveAsRequested()

    function showNotice(notice, path) {
        if (notice.card) {
            fileCard.show(notice.text, notice.buttons, path)
        } else {
            root.hintRequested(notice.text)
        }
    }

    Connections {
        target: Files

        function onRescuedWork(id, savedAt, originalPath) {
            console.info("fission: rescued work offered")
            const when = new Date(savedAt)
            const today = when.toDateString() === new Date().toDateString()
            let text = qsTr("We saved your work from %1.")
                .arg(today ? Qt.formatTime(when, "HH:mm") : Qt.formatDateTime(when, Locale.ShortFormat))
            if (originalPath !== "") {
                text += " " + qsTr("It belongs to “%1”.").arg(Files.baseName(originalPath))
            }
            rescueCard.show(text, [{ id: "restore", text: qsTr("Restore"), primary: true },
                                   { id: "discard", text: qsTr("Discard") }], id)
        }

        function onFileProblem(code, path) {
            root.showNotice(root.catalog.fileNotice(code), path)
        }
    }

    Connections {
        target: Exporter

        function onFinished(code, path, bodies) {
            if (code !== "") {
                root.showNotice(root.catalog.exportNotice(code))
            }
        }
    }

    Connections {
        target: Importer

        function onImportingChanged() {
            if (Importer.readingMesh !== "") {
                readingDelay.restart()
            } else {
                readingDelay.stop()
                readingCard.dismiss()
            }
        }

        function onFinished(code, fileName, bodies, notes) {
            if (code !== "") {
                root.showNotice(root.catalog.importNotice(code, notes.count))
                return
            }
            if (notes.sketch) {
                root.hintRequested(notes.skipped > 0
                    ? qsTr("Drawing imported as a sketch. %n part(s) were too much or empty and were left out.", "", notes.skipped)
                    : qsTr("Drawing imported as a sketch, %1 × %2 mm.").arg(notes.width.toFixed(1)).arg(notes.height.toFixed(1)))
                return
            }
            if (notes.logo) {
                return // the window chooses the body and says what to do next
            }
            if (notes.logoReplaced) {
                root.hintRequested(qsTr("Logo exchanged. Its width and place stay as they were."))
                return
            }
            const notice = root.catalog.importedNotice(notes)
            if (notice.card) {
                root.showNotice(notice, notes.mesh ? notes.assets : notes.asset)
            } else {
                root.hintRequested(qsTr("%n body(ies) imported.", "", bodies))
            }
        }
    }

    // Most files are read at once; only a long wait gets a card, with the way out of it.
    Timer {
        id: readingDelay

        interval: 500
        onTriggered: {
            fileCard.dismiss()
            readingCard.show(qsTr("Reading and checking “%1” …").arg(Importer.readingMesh),
                             [{ id: "stop", text: root.catalog.buttonLabel("cancel"), primary: false }])
        }
    }

    NoticeCard {
        id: readingCard

        y: root.cardTop
        anchors.horizontalCenter: parent.horizontalCenter
        z: 0
        onChosen: Importer.cancelMesh()
    }

    NoticeCard {
        id: fileCard

        y: root.cardTop
        anchors.horizontalCenter: parent.horizontalCenter
        z: 0
        onChosen: (id, payload) => {
            if (id === "openanyway") {
                Files.openPath(payload, true)
            } else if (id === "saveas") {
                root.saveAsRequested()
            } else if (id === "inches" && typeof payload === "string") {
                Importer.setInches(payload)
            } else if (id === "inches") { // the bodies of a mesh file, by the names of their meshes
                Importer.setMeshUnit(payload, "in")
            } else if (id === "metres") {
                Importer.setMeshUnit(payload, "m")
            } else if (id === "smaller") {
                Importer.setMeshUnit(payload, "um")
            }
        }
    }

    NoticeCard {
        id: rescueCard

        y: root.cardTop
        anchors.horizontalCenter: parent.horizontalCenter
        z: 1
        onChosen: (id, payload) => {
            if (id === "restore") {
                Files.restoreRescued(payload)
            } else {
                Files.discardRescued(payload)
            }
        }
    }
}
