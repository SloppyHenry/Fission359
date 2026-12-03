// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fission::services {

/// What a printer can do (AP-3.1): build volume, nozzle and the values the checks start from.
/// All lengths in millimetres. No slicer settings (temperatures, speeds): the slicer does that.
struct PrinterProfile {
    std::string id;    ///< stable key ("prusa-mk4", "custom-1"); a document names it
    std::string brand; ///< empty for the generic and own profiles
    std::string model; ///< empty for the generic profile (the interface names it)
    double bedX = 256.0;
    double bedY = 256.0;
    double bedZ = 256.0; ///< how tall a part may be
    double nozzle = 0.4;
    double layerHeight = 0.2;
    double minWall = 0.8;        ///< standard: 2 x nozzle
    double holeCorrection = 0.2; ///< added to hole diameters
    double clearance = 0.2;      ///< standard fit clearance
    int colours = 1;             ///< colours without a manual change (4 with an AMS)
    std::string slicer = "orca"; ///< bambu | orca | prusa | cura
    std::string source;          ///< URL of the data sheet; may be empty
    bool custom = false;         ///< made by the person (a file in their folder), can be edited

    /// "Brand Model", or just the model (own printer), or empty (generic).
    std::string name() const;
};

/// Ids are lower case letters, digits and dashes, 1 to 64 characters.
bool validProfileId(std::string_view id);

/// Reads one profile file. Checks required fields, types and ranges (the schema in
/// resources/printers/schema.json says the same). On failure: nullopt and, if given, a short
/// English reason in `problem` (for the log, never shown as it is).
std::optional<PrinterProfile> parsePrinterProfile(std::string_view text,
                                                  std::string* problem = nullptr);

/// The file content of a profile (what `parsePrinterProfile` reads back).
std::string printerProfileJson(const PrinterProfile& profile);

/// The printers the program knows: the shipped ones (Qt resource, the same everywhere) and the
/// person's own (one file each in `userFolder`; in the browser that folder lives in the
/// browser's storage, like the recovery files). A file that cannot be read is left out and
/// listed in `problems()`.
class PrinterProfiles {
public:
    /// `userFolder` empty: no own printers (tests, the shipped list only).
    /// `shippedFolder`: where the shipped files are (default the Qt resource).
    explicit PrinterProfiles(const QString& userFolder = {},
                             const QString& shippedFolder = QStringLiteral(":/fission/printers"));

    /// The folder for own printers: AppDataLocation/printers.
    static QString defaultUserFolder();

    /// The generic printer comes first, then the shipped ones by brand and model, then own ones.
    const std::vector<PrinterProfile>& all() const noexcept { return profiles_; }
    const PrinterProfile* find(std::string_view id) const;
    /// The generic printer: always there (a built-in copy if the resource is missing).
    const PrinterProfile& generic() const;
    const std::vector<std::string>& problems() const noexcept { return problems_; }

    /// Reads everything again.
    void reload();

    /// Makes an own printer as a copy of `id` (the generic one when `id` is unknown) under
    /// `model` as its name. Returns its id; empty when there is no folder or the file cannot be
    /// written.
    std::string duplicate(std::string_view id, const std::string& model);
    /// Stores changes of an own printer (checked like a file; false for a shipped one or for
    /// values out of range).
    bool save(const PrinterProfile& profile);
    /// Deletes an own printer; false for a shipped one.
    bool remove(std::string_view id);

private:
    QString pathOf(std::string_view id) const;

    QString userFolder_;
    QString shippedFolder_;
    std::vector<PrinterProfile> profiles_;
    std::vector<std::string> problems_;
};

} // namespace fission::services
