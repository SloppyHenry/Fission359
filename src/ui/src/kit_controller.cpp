// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/kit_controller.h"

#include <QDebug>
#include <QDir>
#include <QFile>

#include <algorithm>
#include <utility>

#include "fission/io/kit_file.h"

namespace fission::ui {

namespace {

/// Whether the ops bring, take away or colour the step: then its changes are shown there.
bool owns(const core::KitChoice& choice, const std::string& role) {
    return std::ranges::any_of(choice.options, [&](const core::KitOption& option) {
        return std::ranges::any_of(option.ops, [&](const core::KitOp& op) {
            using Kind = core::KitOp::Kind;
            if (!op.measure.empty()) {
                return role == "measure:" + op.measure;
            }
            return op.role == role &&
                   (op.kind == Kind::addStep || op.kind == Kind::removeStep ||
                    op.kind == Kind::placePart || (op.kind == Kind::setColour && role == "body"));
        });
    });
}

} // namespace

KitController::KitController(DocumentModel* model, const PartController* parts, QObject* parent)
    : QObject(parent), m_model(model), m_parts(parts) {
    const QString folder = QStringLiteral(":/fission/kits");
    for (const QString& name :
         QDir(folder).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        QFile file(folder + QLatin1Char('/') + name);
        if (file.open(QIODevice::ReadOnly)) {
            addKit(file.readAll());
        }
    }
    if (m_model != nullptr) {
        connect(m_model, &DocumentModel::recipeChanged, this, [this] { refresh(); });
        connect(m_model, &DocumentModel::documentReplaced, this, [this] { close(); });
    }
}

bool KitController::addKit(const QByteArray& text) {
    auto opened = io::kitFromJson(std::string_view(text.constData(), text.size()));
    if (!opened.kit) {
        qWarning().noquote() << "a kit cannot be read:" << QString::fromStdString(opened.problem);
        return false;
    }
    const auto problems = core::kitProblems(*opened.kit, m_model->featureTypes(), tools().parts);
    for (const std::string& problem : problems) {
        qWarning().noquote() << "the kit" << QString::fromStdString(opened.kit->key)
                             << "is left out:" << QString::fromStdString(problem);
    }
    if (!problems.empty() || find(QString::fromStdString(opened.kit->key)) != nullptr) {
        return false;
    }
    m_kits.push_back(std::make_unique<core::Kit>(std::move(*opened.kit)));
    emit languageChanged();
    return true;
}

void KitController::setLanguage(const QString& language) {
    if (m_language != language) {
        m_language = language;
        emit languageChanged();
        emit changed();
    }
}

QString KitController::words(const core::LocalText& text) const {
    return QString::fromStdString(core::textIn(text, m_language.toStdString()));
}

const core::Kit* KitController::find(const QString& key) const {
    const auto found = std::ranges::find_if(
        m_kits, [&](const auto& kit) { return QString::fromStdString(kit->key) == key; });
    return found == m_kits.end() ? nullptr : found->get();
}

core::KitTools KitController::tools() const {
    return {m_model->featureTypes(),
            [this](const std::string& key) {
                return m_parts != nullptr ? m_parts->part(QString::fromStdString(key)) : nullptr;
            },
            [this](const std::string& text, const std::string& font, const std::string& style) {
                const std::string key = style + "\n" + font + "\n" + text;
                auto known = m_letterings.find(key);
                if (known == m_letterings.end()) {
                    if (m_letterings.size() > 64) {
                        m_letterings.clear();
                    }
                    known =
                        m_letterings.emplace(key, m_model->letteringOf(text, font, style)).first;
                }
                return known->second;
            },
            m_language.toStdString()};
}

QVariantList KitController::all() const {
    QVariantList list;
    for (const auto& kit : m_kits) {
        QVariantMap synonyms;
        for (const auto& [language, text] : kit->keywords) {
            synonyms[QString::fromStdString(language)] =
                QString::fromStdString(text).toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        }
        list.push_back(
            QVariantMap{{QStringLiteral("key"), QString::fromStdString(kit->key)},
                        {QStringLiteral("name"), words(kit->name)},
                        {QStringLiteral("description"), words(kit->description)},
                        {QStringLiteral("picture"), QString::fromStdString(kit->picture)},
                        {QStringLiteral("synonyms"), synonyms}});
    }
    return list;
}

QString KitController::name() const {
    return m_kit != nullptr ? words(m_kit->name) : QString();
}

QVariantList KitController::steps() const {
    QVariantList list;
    if (m_kit == nullptr) {
        return list;
    }
    for (const core::KitStep& step : m_kit->steps) {
        const bool changed = std::ranges::any_of(m_changed, [&](const std::string& role) {
            return std::ranges::any_of(
                step.choices, [&](const core::KitChoice& choice) { return owns(choice, role); });
        });
        list.push_back(QVariantMap{{QStringLiteral("key"), QString::fromStdString(step.key)},
                                   {QStringLiteral("name"), words(step.name)},
                                   {QStringLiteral("tip"), words(step.tip)},
                                   {QStringLiteral("changed"), changed}});
    }
    return list;
}

void KitController::setStep(int step) {
    if (m_kit == nullptr || step < 0 || step >= static_cast<int>(m_kit->steps.size()) ||
        step == m_step) {
        return;
    }
    m_step = step;
    m_question.reset();
    emit changed();
}

QVariantList KitController::choices() const {
    QVariantList list;
    if (m_kit == nullptr || !m_state) {
        return list;
    }
    for (const core::KitChoice& choice : m_kit->steps[static_cast<std::size_t>(m_step)].choices) {
        const bool changed = std::ranges::any_of(
            m_changed, [&](const std::string& role) { return owns(choice, role); });
        const auto chosen = m_state->choices.find(choice.key);
        QVariantList options;
        for (const core::KitOption& option : choice.options) {
            const bool isChosen = chosen != m_state->choices.end() && chosen->second == option.key;
            options.push_back(
                QVariantMap{{QStringLiteral("key"), QString::fromStdString(option.key)},
                            {QStringLiteral("name"), words(option.name)},
                            {QStringLiteral("tip"), words(option.tip)},
                            {QStringLiteral("picture"), QString::fromStdString(option.picture)},
                            {QStringLiteral("chosen"), isChosen},
                            {QStringLiteral("changed"), isChosen && changed}});
        }
        list.push_back(QVariantMap{{QStringLiteral("key"), QString::fromStdString(choice.key)},
                                   {QStringLiteral("name"), words(choice.name)},
                                   {QStringLiteral("options"), options}});
    }
    return list;
}

QVariantList KitController::texts() const {
    QVariantList list;
    if (m_kit == nullptr || !m_state) {
        return list;
    }
    for (const std::string& key : m_kit->steps[static_cast<std::size_t>(m_step)].texts) {
        const auto text = std::ranges::find(m_kit->texts, key, &core::KitText::key);
        const auto typed = m_state->texts.find(key);
        const QString standard = words(text->value);
        const QString value =
            typed != m_state->texts.end() ? QString::fromStdString(typed->second) : QString();
        list.push_back(
            QVariantMap{{QStringLiteral("key"), QString::fromStdString(key)},
                        {QStringLiteral("label"), words(text->label)},
                        {QStringLiteral("value"), value.trimmed().isEmpty() ? standard : value}});
    }
    return list;
}

QStringList KitController::measures() const {
    QStringList names;
    if (m_kit == nullptr || !m_state) {
        return names;
    }
    for (const std::string& key : m_kit->steps[static_cast<std::size_t>(m_step)].measures) {
        const auto name = m_state->measures.find(key);
        if (m_measures.contains(key) && name != m_state->measures.end()) {
            names << QString::fromStdString(name->second);
        }
    }
    return names;
}

QVariantMap KitController::question() const {
    if (m_kit == nullptr || !m_question) {
        return {};
    }
    const core::KitChoice* choice = core::findChoice(*m_kit, m_question->first);
    const core::KitOption* option =
        choice != nullptr ? core::findOption(*choice, m_question->second) : nullptr;
    if (option == nullptr) {
        return {};
    }
    return {{QStringLiteral("choice"), QString::fromStdString(choice->key)},
            {QStringLiteral("option"), QString::fromStdString(option->key)},
            {QStringLiteral("name"), words(option->name)}};
}

core::KitOutcome::State KitController::apply(const core::KitRequest& request,
                                             core::CommandDescription label) {
    const core::KitOutcome outcome = m_model->applyKit(*m_kit, tools(), request, std::move(label));
    if (outcome.state == core::KitOutcome::State::done) {
        m_group = QString::fromStdString(outcome.group.value);
        m_question.reset();
        refresh();
    } else if (outcome.state == core::KitOutcome::State::failed) {
        qWarning() << "an option of a kit does not go";
        emit failed();
    }
    return outcome.state;
}

bool KitController::start(const QString& key) {
    const core::Kit* kit = find(key);
    if (kit == nullptr) {
        return false;
    }
    close();
    m_kit = kit;
    m_step = 0;
    core::KitRequest request;
    const auto [x, y] = m_model->freePlace();
    request.at = {x, y, 0.0};
    if (apply(request, {"startKit", {{"name", words(kit->name).toStdString()}}}) !=
        core::KitOutcome::State::done) {
        m_kit = nullptr;
        emit changed();
        return false;
    }
    return true;
}

bool KitController::reopen(const QString& group) {
    const core::StepGroup* found = m_model->stepGroup(group);
    const core::Kit* kit =
        found != nullptr && found->kit ? find(QString::fromStdString(found->kit->kit)) : nullptr;
    if (kit == nullptr) {
        return false;
    }
    m_kit = kit;
    m_group = group;
    m_step = 0;
    m_question.reset();
    refresh();
    return true;
}

void KitController::close() {
    if (m_kit == nullptr) {
        return;
    }
    m_kit = nullptr;
    m_group.clear();
    m_state.reset();
    m_question.reset();
    m_changed.clear();
    m_measures.clear();
    emit changed();
}

void KitController::refresh() {
    if (m_kit == nullptr || m_group.isEmpty()) {
        return;
    }
    const core::StepGroup* group = m_model->stepGroup(m_group);
    if (group == nullptr || !group->kit) { // undone, deleted or taken apart
        close();
        return;
    }
    m_state = group->kit;
    m_changed = m_model->changedKitRoles(m_group);
    m_measures = core::planKit(*m_kit, m_state->choices, m_state->texts, m_language.toStdString(),
                               [](const auto&, const auto&, const auto&) {
                                   return core::Lettering{1.0, 1.0, {}}; // only which ones
                               })
                     .measures;
    emit changed();
}

void KitController::choose(const QString& choice, const QString& option) {
    if (m_kit == nullptr || !m_state) {
        return;
    }
    const core::KitChoice* chosen = core::findChoice(*m_kit, choice.toStdString());
    const core::KitOption* wanted =
        chosen != nullptr ? core::findOption(*chosen, option.toStdString()) : nullptr;
    if (wanted == nullptr) {
        return;
    }
    if (m_state->choices[chosen->key] == wanted->key) {
        keepMine();
        return;
    }
    core::KitRequest request;
    request.group = core::GroupId{m_group.toStdString()};
    request.choices = {{chosen->key, wanted->key}};
    const auto state = apply(request, {"kitOption",
                                       {{"name", words(chosen->name).toStdString()},
                                        {"value", words(wanted->name).toStdString()}}});
    if (state == core::KitOutcome::State::asks) {
        m_question.emplace(chosen->key, wanted->key);
        emit changed();
    }
}

void KitController::setText(const QString& key, const QString& text) {
    if (m_kit == nullptr || !m_state) {
        return;
    }
    const auto known = std::ranges::find(m_kit->texts, key.toStdString(), &core::KitText::key);
    if (known == m_kit->texts.end()) {
        return;
    }
    core::KitRequest request;
    request.group = core::GroupId{m_group.toStdString()};
    request.texts = {{known->key, text.toStdString()}};
    request.overwrite = true; // typed here and now: this is the person's own wish
    apply(request, {"kitOption",
                    {{"name", words(known->label).toStdString()}, {"value", text.toStdString()}}});
}

void KitController::takeOver() {
    if (m_kit == nullptr || !m_question) {
        return;
    }
    const core::KitChoice* choice = core::findChoice(*m_kit, m_question->first);
    const core::KitOption* option = core::findOption(*choice, m_question->second);
    core::KitRequest request;
    request.group = core::GroupId{m_group.toStdString()};
    request.choices = {{choice->key, option->key}};
    request.overwrite = true;
    apply(request, {"kitOption",
                    {{"name", words(choice->name).toStdString()},
                     {"value", words(option->name).toStdString()}}});
}

void KitController::keepMine() {
    if (m_question) {
        m_question.reset();
        emit changed();
    }
}

} // namespace fission::ui
