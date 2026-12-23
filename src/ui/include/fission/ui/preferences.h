// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

namespace fission::services {
class Settings;
}

namespace fission::ui {

class Theme;
class Language;

/// The settings of the program as QML sees them (singleton "Preferences"): what the person
/// chose for language, look, mouse, printer and units. Every property reads from the settings
/// file and writes to it when set; language, theme and accent apply at once (rule: no restart).
/// Settings are no steps of the history and are not in the document file.
class Preferences : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    /// "#rrggbb", empty for the program's own blue.
    Q_PROPERTY(QString accentColor READ accentColor WRITE setAccentColor NOTIFY accentColorChanged)
    /// Percent, 80 to 200.
    Q_PROPERTY(int uiScale READ uiScale WRITE setUiScale NOTIFY uiScaleChanged)
    Q_PROPERTY(QString mouseStyle READ mouseStyle WRITE setMouseStyle NOTIFY mouseStyleChanged)
    /// "axes" or "classic".
    Q_PROPERTY(QString handleStyle READ handleStyle WRITE setHandleStyle NOTIFY handleStyleChanged)
    Q_PROPERTY(QString printerId READ printerId WRITE setPrinterId NOTIFY printerIdChanged)
    Q_PROPERTY(double snapStep READ snapStep WRITE setSnapStep NOTIFY snapStepChanged)
    Q_PROPERTY(
        bool snapGridShown READ snapGridShown WRITE setSnapGridShown NOTIFY snapGridShownChanged)
    Q_PROPERTY(bool softShadows READ softShadows WRITE setSoftShadows NOTIFY softShadowsChanged)
    /// Widths of the side columns (0 = standard); a width outside the limits is clamped.
    Q_PROPERTY(
        int leftPanelWidth READ leftPanelWidth WRITE setLeftPanelWidth NOTIFY leftPanelWidthChanged)
    Q_PROPERTY(int rightPanelWidth READ rightPanelWidth WRITE setRightPanelWidth NOTIFY
                   rightPanelWidthChanged)
    Q_PROPERTY(bool rightPanelOpen READ rightPanelOpen WRITE setRightPanelOpen NOTIFY
                   rightPanelOpenChanged)
    Q_PROPERTY(int leftPanelMin READ leftPanelMin CONSTANT)
    Q_PROPERTY(int leftPanelMax READ leftPanelMax CONSTANT)
    Q_PROPERTY(int rightPanelMin READ rightPanelMin CONSTANT)
    Q_PROPERTY(int rightPanelMax READ rightPanelMax CONSTANT)
    /// "mm" or "in": the unit of new documents.
    Q_PROPERTY(QString units READ units WRITE setUnits NOTIFY unitsChanged)
    Q_PROPERTY(int decimals READ decimals WRITE setDecimals NOTIFY decimalsChanged)
    Q_PROPERTY(bool autosave READ autosave WRITE setAutosave NOTIFY autosaveChanged)
    Q_PROPERTY(
        int autosaveMinutes READ autosaveMinutes WRITE setAutosaveMinutes NOTIFY autosaveChanged)
    /// Saving keeps the version before in the file.
    Q_PROPERTY(bool keepVersions READ keepVersions WRITE setKeepVersions NOTIFY keepVersionsChanged)
    /// The print check runs again after every change.
    Q_PROPERTY(bool printCheckAutomatic READ printCheckAutomatic WRITE setPrintCheckAutomatic NOTIFY
                   printCheckAutomaticChanged)
    /// The guide ("Lotse") of the missions shows its card.
    Q_PROPERTY(bool missionGuide READ missionGuide WRITE setMissionGuide NOTIFY missionGuideChanged)
    Q_PROPERTY(bool firstRunDone READ firstRunDone WRITE setFirstRunDone NOTIFY firstRunDoneChanged)

public:
    /// `theme` and `language` are told at once when those settings change (either may be null in
    /// tests).
    Preferences(services::Settings* settings, Theme* theme, Language* language,
                QObject* parent = nullptr);

    QString language() const;
    QString theme() const;
    QString accentColor() const;
    int uiScale() const;
    QString mouseStyle() const;
    QString handleStyle() const;
    QString printerId() const;
    double snapStep() const;
    bool snapGridShown() const;
    bool softShadows() const;
    int leftPanelWidth() const;
    int rightPanelWidth() const;
    bool rightPanelOpen() const;
    static int leftPanelMin() noexcept;
    static int leftPanelMax() noexcept;
    static int rightPanelMin() noexcept;
    static int rightPanelMax() noexcept;
    QString units() const;
    int decimals() const;
    bool autosave() const;
    int autosaveMinutes() const;
    bool keepVersions() const;
    bool printCheckAutomatic() const;
    bool missionGuide() const;
    bool firstRunDone() const;

    void setLanguage(const QString& value);
    void setTheme(const QString& value);
    void setAccentColor(const QString& value);
    void setUiScale(int value);
    void setMouseStyle(const QString& value);
    void setHandleStyle(const QString& value);
    void setPrinterId(const QString& value);
    void setSnapStep(double value);
    void setSnapGridShown(bool value);
    void setSoftShadows(bool value);
    void setLeftPanelWidth(int value);
    void setRightPanelWidth(int value);
    void setRightPanelOpen(bool value);
    void setUnits(const QString& value);
    void setDecimals(int value);
    void setAutosave(bool value);
    void setAutosaveMinutes(int value);
    void setKeepVersions(bool value);
    void setPrintCheckAutomatic(bool value);
    void setMissionGuide(bool value);
    void setFirstRunDone(bool value);

    /// Puts language, theme and accent from the settings into the running objects (at the start;
    /// the command line may have overridden some before: pass those in `skip...`).
    void applyToInterface(bool skipLanguage = false, bool skipTheme = false);

    /// Forgets everything: the defaults again (also applied).
    Q_INVOKABLE void resetAll();

    /// A warning word for an accent colour that is easily taken for a signal colour: "red",
    /// "yellow" or "green", otherwise empty (the interface turns it into a sentence).
    Q_INVOKABLE QString accentWarning(const QString& color) const;

signals:
    void languageChanged();
    void themeChanged();
    void accentColorChanged();
    void uiScaleChanged();
    void mouseStyleChanged();
    void handleStyleChanged();
    void printerIdChanged();
    void snapStepChanged();
    void snapGridShownChanged();
    void softShadowsChanged();
    void leftPanelWidthChanged();
    void rightPanelWidthChanged();
    void rightPanelOpenChanged();
    void unitsChanged();
    void decimalsChanged();
    void autosaveChanged();
    void keepVersionsChanged();
    void printCheckAutomaticChanged();
    void missionGuideChanged();
    void firstRunDoneChanged();

private:
    services::Settings* m_settings;
    Theme* m_theme;
    Language* m_language;
};

} // namespace fission::ui
