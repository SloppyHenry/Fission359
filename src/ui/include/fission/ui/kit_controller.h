// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/kit.h"
#include "fission/services/kit_combinations.h"
#include "fission/ui/document_model.h"
#include "fission/ui/kit_previews.h"
#include "fission/ui/part_controller.h"

namespace fission::ui {

/// The bar of the kits (AP-5.8, ADR-0018): the kits there are, and the one that is open with its
/// steps, options, words and measures. Everything it shows is read from the kit file and from the
/// group in the document; every choice is one step of the history.
class KitController : public QObject {
    Q_OBJECT
    /// { key, name, description, picture, synonyms { de: [], en: [] } }.
    Q_PROPERTY(QVariantList all READ all NOTIFY languageChanged)
    Q_PROPERTY(bool open READ isOpen NOTIFY changed)
    /// The group it works on.
    Q_PROPERTY(QString group READ group NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    /// { key, name, tip, changed (the person changed something it made), locked (against the dice)
    /// }.
    Q_PROPERTY(QVariantList steps READ steps NOTIFY changed)
    Q_PROPERTY(int step READ step WRITE setStep NOTIFY changed)
    /// Of the step shown: { key, name, options: [{ key, name, tip, picture, chosen, changed,
    /// missing: what the printer does not have for it ("bed", "height", "nozzle", "colours"),
    /// advice }] }.
    Q_PROPERTY(QVariantList choices READ choices NOTIFY changed)
    /// { key, label, value (what was typed), standard }.
    Q_PROPERTY(QVariantList texts READ texts NOTIFY changed)
    /// The names of its measures in the document, the ones that count with the chosen options.
    Q_PROPERTY(QStringList measures READ measures NOTIFY changed)
    /// The option that waits for an answer because it would replace what the person changed:
    /// { choice, option, name }; empty when there is none.
    Q_PROPERTY(QVariantMap question READ question NOTIFY changed)
    /// The option that was clicked although the printer does not suit it, waiting for "Take it
    /// anyway": { choice, option, name, missing, advice, bedX, bedY, bedZ, nozzle, colours }.
    Q_PROPERTY(QVariantMap doubt READ doubt NOTIFY changed)
    /// The pictures of the options of the step shown, by "choice/option": { url, waiting, failed,
    /// type, problem } (type and problem as `MessageCatalog.text` takes them).
    Q_PROPERTY(QVariantMap pictures READ pictures NOTIFY picturesChanged)
    /// When the finished thing is larger than the bed: { x, y, z, bedX, bedY, bedZ }; else empty.
    Q_PROPERTY(QVariantMap tooLarge READ tooLarge NOTIFY tooLargeChanged)
    /// Whether the finished thing fits the vase mode of a slicer, for a kit that asks for it:
    /// { fits, problem ("inside", "islands" or "flatRoof"), height (mm), step (that shows it) };
    /// else empty.
    Q_PROPERTY(QVariantMap vaseMode READ vaseMode NOTIFY vaseModeChanged)
    /// Of the last throw of the dice: "7K3QX2"; empty when there was none.
    Q_PROPERTY(QString seed READ seed NOTIFY changed)
    /// What the person kept for this kit: { id, name }.
    Q_PROPERTY(QVariantList combinations READ combinations NOTIFY combinationsChanged)
    /// The name of the combination that was deleted just now and can come back; else empty.
    Q_PROPERTY(QString removedCombination READ removedCombination NOTIFY combinationsChanged)

public:
    KitController(DocumentModel* model, const PartController* parts, QObject* parent = nullptr);
    /// Where "My combinations" are kept; without it there are none.
    void setCombinations(std::unique_ptr<services::KitCombinations> combinations);

    /// Adds a kit from the text of its file. False, with a line in the log, when it cannot be used.
    bool addKit(const QByteArray& text);

    void setLanguage(const QString& language);

    QVariantList all() const;
    bool isOpen() const { return m_kit != nullptr; }
    QString group() const { return m_group; }
    QString name() const;
    QVariantList steps() const;
    int step() const { return m_step; }
    void setStep(int step);
    QVariantList choices() const;
    QVariantList texts() const;
    QStringList measures() const;
    QVariantMap question() const;
    QVariantMap doubt() const;
    QVariantMap pictures() const;
    QVariantMap tooLarge() const { return m_tooLarge; }
    QVariantMap vaseMode() const { return m_vaseMode; }
    QString seed() const;
    QVariantList combinations() const;
    QString removedCombination() const;
    KitPreviews& previews() { return m_previews; }

    /// Puts a new one on a free place of the bed and opens it.
    Q_INVOKABLE bool start(const QString& key);
    /// A new one with the options of a combination, as one step of the history.
    bool startWith(const services::KitCombination& combination);
    /// The same with one the person kept, of any kit.
    Q_INVOKABLE bool startCombination(const QString& id);
    /// What the person kept, of all kits: { id, name, kit (its name, "" when the program does not
    /// have it) }.
    QVariantList everyCombination() const;
    /// Names of files with combinations that cannot be read.
    QStringList unreadableCombinations() const;
    /// The finished thing of a kept combination on an empty bed, for a picture of it.
    std::optional<KitPreviews::Subject> subjectOf(const QString& id) const;
    Q_INVOKABLE bool knows(const QString& key) const { return find(key) != nullptr; }
    /// Opens the kit a group was made with. False when it is an ordinary group.
    Q_INVOKABLE bool reopen(const QString& group);
    /// "Go on freely": the bar closes, everything stays.
    Q_INVOKABLE void close();
    Q_INVOKABLE void choose(const QString& choice, const QString& option);
    Q_INVOKABLE void setText(const QString& key, const QString& text);
    /// The answers to `question`.
    Q_INVOKABLE void takeOver();
    Q_INVOKABLE void keepMine();
    /// The answers to `doubt`.
    Q_INVOKABLE void takeAnyway();
    Q_INVOKABLE void ratherNot();

    /// "Surprise me": options by chance that suit the printer, as one step of the history. Steps
    /// that are locked or adapted by the person stay. False (with `notice`) when nothing is left.
    Q_INVOKABLE bool surprise();
    /// The same with a seed somebody typed or copied.
    Q_INVOKABLE bool surpriseWith(const QString& seed);
    Q_INVOKABLE void setLocked(const QString& step, bool locked);

    /// Keeps the chosen options (not the words) under a name. False when that did not work.
    Q_INVOKABLE bool keepCombination(const QString& name);
    Q_INVOKABLE bool useCombination(const QString& id);
    Q_INVOKABLE bool renameCombination(const QString& id, const QString& name);
    Q_INVOKABLE bool removeCombination(const QString& id);
    Q_INVOKABLE bool bringBackCombination();

signals:
    void changed();
    void languageChanged();
    /// Something did not work; nothing changed.
    void failed();
    void picturesChanged();
    void tooLargeChanged();
    void vaseModeChanged();
    void combinationsChanged();
    /// "nothingToThrow", "badSeed", "notKept" or "oldCombination" (`names`: what is not there any
    /// more; the standard was taken).
    void notice(const QString& code, const QString& names);

private:
    const core::Kit* find(const QString& key) const;
    const core::KitState* state() const;
    QString words(const core::LocalText& text) const;
    core::KitTools tools() const;
    /// What waits for an answer because it would replace something of the person's own.
    struct Pending {
        core::KitRequest request;
        core::CommandDescription label;
        QString name;
    };
    /// All options of the combination; `gone`: what the kit does not have any more.
    core::KitRequest requestOf(const core::Kit& kit, const services::KitCombination& combination,
                               QStringList& gone) const;
    bool begin(const core::Kit& kit, core::KitRequest request);
    core::KitOutcome::State apply(core::KitRequest request, core::CommandDescription label);
    /// Like `apply`; asks the person when it has to.
    bool applyOrAsk(core::KitRequest request, core::CommandDescription label, const QString& name);
    void take(const core::KitChoice& choice, const core::KitOption& option);
    bool throwWith(std::uint32_t seed);
    core::KitChoices thrown(std::uint32_t seed) const;
    core::KitPrinter printer() const;
    const core::StepGroup* openGroup() const;
    void refresh();
    /// Tells the previews what is needed now.
    void wantPictures();
    void checkSize();
    void checkVaseMode();
    void showVaseMode(QVariantMap found);
    /// The body the open kit ends in; empty when there is none.
    QString wholeBody() const;

    QPointer<DocumentModel> m_model;
    const PartController* m_parts;
    std::vector<std::shared_ptr<const core::Kit>> m_kits;
    QString m_language = QStringLiteral("en");

    const core::Kit* m_kit = nullptr;
    QString m_group;
    int m_step = 0;
    std::optional<core::KitState> m_state; ///< Of the group, as it is now.
    std::set<std::string> m_changed;       ///< Roles.
    std::set<std::string> m_measures;      ///< Keys that count now.
    std::optional<Pending> m_question;
    std::optional<std::pair<std::string, std::string>> m_doubt; ///< choice, option
    std::set<std::string> m_locked;                             ///< Steps.
    std::unique_ptr<services::KitCombinations> m_combinations;
    std::optional<services::KitCombination> m_removed;
    QVariantMap m_tooLarge;
    QVariantMap m_vaseMode;
    std::uint64_t m_vaseModeRun = 0; ///< Only the newest one counts.
    std::shared_ptr<const geo::TriangleMesh> m_vaseModeOf;
    std::map<KitPreviews::Id, QString> m_lastUrls; ///< Shown until the new picture is there.
    KitPreviews m_previews;
    mutable std::map<std::string, core::Lettering> m_letterings;
};

} // namespace fission::ui
