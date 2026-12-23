// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fission::services {

/// Options of a kit the person kept under a name (AP-5.8d). The words typed into the kit are not
/// part of it: they belong to the one object.
struct KitCombination {
    std::string id;   ///< stable key, also the name of the file ("combination-3")
    std::string name; ///< what the person calls it
    std::string kit;
    std::map<std::string, std::string> choices; ///< choice -> option
    std::string seed;                           ///< as shown; empty when no dice were thrown

    bool operator==(const KitCombination&) const = default;
};

/// Reads one file; on failure nullopt and, if given, a short English reason for the log.
std::optional<KitCombination> parseKitCombination(std::string_view text,
                                                  std::string* problem = nullptr);
std::string kitCombinationJson(const KitCombination& combination);

/// "My combinations": one small file each in a folder of the person (in the browser: in its
/// storage). A file that cannot be read is left out (see `unreadable`) and never touched.
class KitCombinations {
public:
    /// `folder` empty: nothing is kept.
    explicit KitCombinations(const QString& folder = {});

    /// AppDataLocation/combinations.
    static QString defaultFolder();

    /// In the order they were made.
    const std::vector<KitCombination>& all() const noexcept { return all_; }
    const KitCombination* find(std::string_view id) const;
    /// The names of the files that cannot be read.
    const std::vector<std::string>& unreadable() const noexcept { return unreadable_; }

    /// Keeps a new one under a new id, which is returned; empty when it cannot be written.
    std::string add(KitCombination combination);
    bool rename(std::string_view id, const std::string& name);
    /// Deletes the file and returns what was in it, for `restore`.
    std::optional<KitCombination> remove(std::string_view id);
    /// Brings a removed one back under its id.
    bool restore(const KitCombination& combination);

private:
    void reload();
    bool write(const KitCombination& combination);
    QString pathOf(std::string_view id) const;

    QString folder_;
    std::vector<KitCombination> all_;
    std::vector<std::string> unreadable_;
};

} // namespace fission::services
