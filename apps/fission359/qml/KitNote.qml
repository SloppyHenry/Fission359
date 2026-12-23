// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// A few words in the bar of a kit with up to two answers: never a dialog (rule 1).
Rectangle {
    id: note

    property string iconName: "warn"
    /// Good news instead of something to look out for.
    property bool good: false
    property alias text: words.text
    property alias textName: words.objectName
    property string first: ""
    property string firstName: ""
    property string second: ""
    property string secondName: ""
    signal firstChosen
    signal secondChosen

    height: column.implicitHeight + 20
    radius: 8
    color: Theme.field
    border.width: 1
    border.color: note.good ? Theme.ok : Theme.amber

    Column {
        id: column

        x: 12
        y: 10
        width: parent.width - 24
        spacing: 10

        Row {
            width: parent.width
            spacing: 8

            Icon {
                id: sign

                name: note.iconName
                size: 14
                color: note.good ? Theme.ok : Theme.amber
            }

            Txt {
                id: words

                width: parent.width - sign.width - 8
                color: Theme.fg
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
        }

        Flow {
            visible: note.first !== ""
            width: parent.width
            spacing: 8

            Btn {
                objectName: note.firstName
                small: true
                text: note.first
                onClicked: note.firstChosen()
            }

            Btn {
                objectName: note.secondName
                visible: note.second !== ""
                small: true
                text: note.second
                onClicked: note.secondChosen()
            }
        }
    }
}
