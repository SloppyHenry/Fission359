// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>

#include "fission/services/settings.h"
#include "fission/ui/preferences.h"

using fission::ui::Preferences;
using namespace fission::services;

namespace {
int changes = 0;
}

TEST_CASE("preferences keep what is set and tell about it", "[preferences]") {
    QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("s.ini"));
    {
        Settings settings(file);
        Preferences prefs(&settings, nullptr, nullptr);
        changes = 0;
        QObject::connect(&prefs, &Preferences::mouseStyleChanged, &prefs, [] { ++changes; });
        CHECK(prefs.mouseStyle() == QStringLiteral("fission"));
        prefs.setMouseStyle(QStringLiteral("blender"));
        prefs.setMouseStyle(QStringLiteral("blender"));  // the same again: no change to tell
        prefs.setMouseStyle(QStringLiteral("nonsense")); // refused
        CHECK(changes == 1);
        CHECK(prefs.mouseStyle() == QStringLiteral("blender"));
        prefs.setUiScale(150);
        prefs.setUiScale(9999); // refused
        CHECK(prefs.uiScale() == 150);
        prefs.setHandleStyle(QStringLiteral("classic"));
        prefs.setSoftShadows(false);
        prefs.setSnapStep(0.5);
    }
    Settings again(file);
    Preferences next(&again, nullptr, nullptr);
    CHECK(next.mouseStyle() == QStringLiteral("blender"));
    CHECK(next.uiScale() == 150);
    CHECK(next.handleStyle() == QStringLiteral("classic"));
    CHECK_FALSE(next.softShadows());
    CHECK(next.snapStep() == 0.5);

    next.resetAll();
    CHECK(next.mouseStyle() == QStringLiteral("fission"));
    CHECK(next.uiScale() == 100);
}

TEST_CASE("an accent colour close to a signal colour is warned about", "[preferences]") {
    QTemporaryDir folder;
    Settings settings(folder.filePath(QStringLiteral("s.ini")));
    const Preferences prefs(&settings, nullptr, nullptr);
    CHECK(prefs.accentWarning(QStringLiteral("#e02020")) == QStringLiteral("red"));
    CHECK(prefs.accentWarning(QStringLiteral("#f0c000")) == QStringLiteral("yellow"));
    CHECK(prefs.accentWarning(QStringLiteral("#20b040")) == QStringLiteral("green"));
    CHECK(prefs.accentWarning(QStringLiteral("#2563d9")).isEmpty()); // the program's blue
    CHECK(prefs.accentWarning(QStringLiteral("#8844cc")).isEmpty()); // violet
    CHECK(prefs.accentWarning(QStringLiteral("#808080")).isEmpty()); // grey is no signal
    CHECK(prefs.accentWarning(QStringLiteral("nonsense")).isEmpty());
}

// Side columns (pflege P24): a dragged width is kept within the limits, 0 is the standard width,
// and the folded right column is remembered for the next start.
TEST_CASE("preferences keep the widths of the side columns within the limits", "[preferences]") {
    QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("s.ini"));
    {
        Settings settings(file);
        Preferences prefs(&settings, nullptr, nullptr);
        CHECK(prefs.leftPanelWidth() == 0);
        CHECK(prefs.rightPanelWidth() == 0);
        CHECK(prefs.rightPanelOpen());
        prefs.setLeftPanelWidth(10); // too narrow: the smallest width
        CHECK(prefs.leftPanelWidth() == Preferences::leftPanelMin());
        prefs.setLeftPanelWidth(5000); // too wide: the largest
        CHECK(prefs.leftPanelWidth() == Preferences::leftPanelMax());
        prefs.setLeftPanelWidth(300);
        CHECK(prefs.leftPanelWidth() == 300);
        prefs.setRightPanelWidth(100);
        CHECK(prefs.rightPanelWidth() == Preferences::rightPanelMin());
        prefs.setRightPanelWidth(360);
        prefs.setRightPanelOpen(false);
    }
    Settings again(file);
    Preferences next(&again, nullptr, nullptr);
    CHECK(next.leftPanelWidth() == 300);
    CHECK(next.rightPanelWidth() == 360);
    CHECK_FALSE(next.rightPanelOpen());
    next.setLeftPanelWidth(0); // double click on the grip: the standard width again
    CHECK(next.leftPanelWidth() == 0);
    // A width written by hand outside the limits is not taken.
    CHECK_FALSE(again.set(keys::rightPanelWidth, 9000));
    CHECK(Preferences::leftPanelMin() < Preferences::leftPanelMax());
    CHECK(Preferences::rightPanelMin() < Preferences::rightPanelMax());
}

TEST_CASE("panel width: the standard width and the limits", "[preferences]") {
    CHECK(panelWidth(0, 200, 400) == 0);
    CHECK(panelWidth(-5, 200, 400) == 0);
    CHECK(panelWidth(150, 200, 400) == 200);
    CHECK(panelWidth(250, 200, 400) == 250);
    CHECK(panelWidth(401, 200, 400) == 400);
}
