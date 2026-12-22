// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The generators (AP-4.8): steps that make something finished from a few values. Each has a name, a
// sentence for its tooltip, a hint and the words the command search finds it by.
QtObject {
    id: root

    readonly property var generators: []

    function find(type) {
        return root.generators.find(g => g.type === type) ?? null
    }
    function nameOf(type) {
        return find(type)?.name ?? ""
    }
}
