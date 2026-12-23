// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// Words in several lines (a text on a face): the look of WordField. Enter starts a new line; the
// words are accepted with Ctrl/Cmd+Enter or when the field loses the keyboard; Esc drops them.
Item {
    id: root

    property string label: ""
    property string value: ""
    signal committed(string text)

    implicitWidth: 200
    implicitHeight: column.implicitHeight

    function focusAndSelect() {
        lines.forceActiveFocus()
        lines.selectAll()
    }

    function refresh() {
        lines.text = root.value
        lines.pendingEdit = false
    }

    function commit() {
        const typed = lines.text.replace(/\s+$/, "") // no empty lines at the end
        lines.pendingEdit = false
        if (typed !== root.value) {
            root.committed(typed)
        }
    }

    onValueChanged: if (!lines.pendingEdit) refresh()
    Component.onCompleted: refresh()

    Column {
        id: column

        width: parent.width
        spacing: Theme.space1

        Txt {
            width: parent.width
            text: root.label
            color: Theme.fg4
            font.pixelSize: Theme.fontSizeSmall
        }

        Rectangle {
            width: parent.width
            height: Math.max(2 * Theme.controlHeight, lines.contentHeight + 2 * Theme.space2)
            radius: Theme.radius
            color: Theme.field
            border.width: 1
            border.color: lines.activeFocus ? Theme.accentLine : Theme.line

            TextEdit {
                id: lines

                // True from the first key until the words are accepted or dropped (see NumberField).
                property bool pendingEdit: false

                anchors.fill: parent
                anchors.margins: Theme.space2
                clip: true
                selectByMouse: true
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.NoWrap // a line of the panel is a line on the body
                color: Theme.fg
                selectionColor: Theme.accent
                selectedTextColor: Theme.accentFg
                font.family: Theme.fontFamilies[0]
                font.pixelSize: Theme.fontSize
                Accessible.role: Accessible.EditableText
                Accessible.name: root.label

                onActiveFocusChanged: {
                    if (activeFocus) {
                        selectAll() // typing replaces the words
                    } else {
                        root.commit()
                    }
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape) {
                        root.refresh()
                        focus = false
                        event.accepted = true
                    } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                               && (event.modifiers & Qt.ControlModifier)) {
                        root.commit()
                        event.accepted = true
                    } else if (event.key === Qt.Key_Tab) { // to the next field, no tab in the words
                        nextItemInFocusChain().forceActiveFocus()
                        event.accepted = true
                    } else if (event.text !== "" || event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) {
                        pendingEdit = true
                    }
                }
            }
        }
    }
}
