// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/kit.h"
#include "fission/ui/document_model.h"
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
    /// { key, name, tip, changed (the person changed something it made) }.
    Q_PROPERTY(QVariantList steps READ steps NOTIFY changed)
    Q_PROPERTY(int step READ step WRITE setStep NOTIFY changed)
    /// Of the step shown: { key, name, options: [{ key, name, tip, picture, chosen, changed }] }.
    Q_PROPERTY(QVariantList choices READ choices NOTIFY changed)
    /// { key, label, value (what was typed), standard }.
    Q_PROPERTY(QVariantList texts READ texts NOTIFY changed)
    /// The names of its measures in the document, the ones that count with the chosen options.
    Q_PROPERTY(QStringList measures READ measures NOTIFY changed)
    /// The option that waits for an answer because it would replace what the person changed:
    /// { choice, option, name }; empty when there is none.
    Q_PROPERTY(QVariantMap question READ question NOTIFY changed)

public:
    KitController(DocumentModel* model, const PartController* parts, QObject* parent = nullptr);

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

    /// Puts a new one on a free place of the bed and opens it.
    Q_INVOKABLE bool start(const QString& key);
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

signals:
    void changed();
    void languageChanged();
    /// Something did not work; nothing changed.
    void failed();

private:
    const core::Kit* find(const QString& key) const;
    const core::KitState* state() const;
    QString words(const core::LocalText& text) const;
    core::KitTools tools() const;
    core::KitOutcome::State apply(const core::KitRequest& request, core::CommandDescription label);
    void refresh();

    QPointer<DocumentModel> m_model;
    const PartController* m_parts;
    std::vector<std::unique_ptr<core::Kit>> m_kits;
    QString m_language = QStringLiteral("en");

    const core::Kit* m_kit = nullptr;
    QString m_group;
    int m_step = 0;
    std::optional<core::KitState> m_state; ///< Of the group, as it is now.
    std::set<std::string> m_changed;       ///< Roles.
    std::set<std::string> m_measures;      ///< Keys that count now.
    std::optional<std::pair<std::string, std::string>> m_question;
    mutable std::map<std::string, core::Lettering> m_letterings;
};

} // namespace fission::ui
