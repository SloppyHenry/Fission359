// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// A thin slider in the look of the program. The owner sets `value` and listens to `moved`.
Slider {
    id: slider

    // The arrow keys are for the slider while it has the keyboard; they do not move the body then.
    readonly property bool takesArrowKeys: true
    // On macOS Qt gives a slider the keyboard by Tab only, not by a click.
    focusPolicy: Qt.StrongFocus

    implicitHeight: 22
    hoverEnabled: true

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

        Focusring {
            visible: slider.visualFocus
        }
    }
}
