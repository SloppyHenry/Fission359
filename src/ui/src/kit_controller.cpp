// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/kit_controller.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QThreadPool>

#include <algorithm>
#include <utility>

#include "fission/analysis/vase_mode.h"
#include "fission/core/kit_dice.h"
#include "fission/io/kit_file.h"

namespace fission::ui {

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
        connect(m_model, &DocumentModel::calculatingChanged, this, [this] {
            m_previews.setResult(m_model->result());
            m_previews.setBlocked(m_model->calculating());
            checkSize();
            checkVaseMode();
        });
        connect(m_model, &DocumentModel::printerChanged, this, [this] {
            checkSize();
            emit changed();
        });
        m_previews.setBlocked(m_model->calculating());
    }
    connect(&m_previews, &KitPreviews::changed, this, &KitController::picturesChanged);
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
    m_kits.push_back(std::make_shared<const core::Kit>(std::move(*opened.kit)));
    emit languageChanged();
    return true;
}

void KitController::setLanguage(const QString& language) {
    if (m_language != language) {
        m_language = language;
        emit languageChanged();
        emit changed();
        wantPictures();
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
            return std::ranges::any_of(step.choices, [&](const core::KitChoice& choice) {
                return core::ownsRole(choice, role);
            });
        });
        list.push_back(QVariantMap{{QStringLiteral("key"), QString::fromStdString(step.key)},
                                   {QStringLiteral("name"), words(step.name)},
                                   {QStringLiteral("tip"), words(step.tip)},
                                   {QStringLiteral("note"), words(step.note)},
                                   {QStringLiteral("changed"), changed},
                                   {QStringLiteral("locked"), m_locked.contains(step.key)}});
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
    m_doubt.reset();
    emit changed();
    wantPictures();
    emit picturesChanged();
}

QVariantList KitController::choices() const {
    QVariantList list;
    if (m_kit == nullptr || !m_state) {
        return list;
    }
    for (const core::KitChoice& choice : m_kit->steps[static_cast<std::size_t>(m_step)].choices) {
        const bool changed = std::ranges::any_of(
            m_changed, [&](const std::string& role) { return core::ownsRole(choice, role); });
        const auto chosen = m_state->choices.find(choice.key);
        QVariantList options;
        for (const core::KitOption& option : choice.options) {
            QStringList lacks;
            for (const std::string& what : core::missing(option.needs, printer())) {
                lacks << QString::fromStdString(what);
            }
            const bool isChosen = chosen != m_state->choices.end() && chosen->second == option.key;
            options.push_back(
                QVariantMap{{QStringLiteral("key"), QString::fromStdString(option.key)},
                            {QStringLiteral("name"), words(option.name)},
                            {QStringLiteral("tip"), words(option.tip)},
                            {QStringLiteral("picture"), QString::fromStdString(option.picture)},
                            {QStringLiteral("missing"), lacks},
                            {QStringLiteral("advice"), words(option.needs.tip)},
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
    return m_question ? QVariantMap{{QStringLiteral("name"), m_question->name}} : QVariantMap();
}

core::KitPrinter KitController::printer() const {
    const services::PrinterProfile& now = m_model->currentPrinter();
    return {now.bedX, now.bedY, now.bedZ, now.nozzle, now.colours};
}

QVariantMap KitController::doubt() const {
    const core::KitChoice* choice =
        m_kit != nullptr && m_doubt ? core::findChoice(*m_kit, m_doubt->first) : nullptr;
    const core::KitOption* option =
        choice != nullptr ? core::findOption(*choice, m_doubt->second) : nullptr;
    if (option == nullptr) {
        return {};
    }
    const core::KitPrinter now = printer();
    QStringList lacks;
    for (const std::string& what : core::missing(option->needs, now)) {
        lacks << QString::fromStdString(what);
    }
    return {{QStringLiteral("choice"), QString::fromStdString(choice->key)},
            {QStringLiteral("option"), QString::fromStdString(option->key)},
            {QStringLiteral("name"), words(option->name)},
            {QStringLiteral("missing"), lacks},
            {QStringLiteral("advice"), words(option->needs.tip)},
            {QStringLiteral("bedX"), now.bedX},
            {QStringLiteral("bedY"), now.bedY},
            {QStringLiteral("bedZ"), now.bedZ},
            {QStringLiteral("nozzle"), now.nozzle},
            {QStringLiteral("colours"), now.colours}};
}

QVariantMap KitController::pictures() const {
    QVariantMap all;
    if (m_kit == nullptr) {
        return all;
    }
    for (const core::KitChoice& choice : m_kit->steps[static_cast<std::size_t>(m_step)].choices) {
        for (const core::KitOption& option : choice.options) {
            const KitPreviews::Id id{choice.key, option.key};
            const KitPreviews::Picture* picture = m_previews.picture(id);
            const auto last = m_lastUrls.find(id);
            const QString url = picture != nullptr         ? picture->url
                                : last != m_lastUrls.end() ? last->second
                                                           : QString();
            all[QString::fromStdString(choice.key + "/" + option.key)] = QVariantMap{
                {QStringLiteral("url"), url},
                {QStringLiteral("waiting"), picture == nullptr},
                {QStringLiteral("failed"), picture != nullptr && picture->failed},
                {QStringLiteral("type"), picture != nullptr ? picture->type : QString()},
                {QStringLiteral("problem"), picture != nullptr ? picture->problem : QVariantMap()}};
        }
    }
    return all;
}

void KitController::wantPictures() {
    if (m_kit == nullptr || m_group.isEmpty() || !m_state) {
        m_previews.clear();
        m_lastUrls.clear();
        return;
    }
    // What is shown now stays until the new picture is there: the tiles do not flicker.
    for (const core::KitStep& step : m_kit->steps) {
        for (const core::KitChoice& choice : step.choices) {
            for (const core::KitOption& option : choice.options) {
                const KitPreviews::Id id{choice.key, option.key};
                if (const auto* picture = m_previews.picture(id)) {
                    m_lastUrls[id] = picture->url;
                }
            }
        }
    }
    // The step that is shown first, the chosen options first in it, then the steps after it.
    std::vector<KitPreviews::Wanted> wanted;
    const std::size_t count = m_kit->steps.size();
    for (std::size_t i = 0; i < count; ++i) {
        const core::KitStep& step = m_kit->steps[(static_cast<std::size_t>(m_step) + i) % count];
        for (const bool chosenOnes : {true, false}) {
            for (const core::KitChoice& choice : step.choices) {
                for (const core::KitOption& option : choice.options) {
                    const bool chosen = m_state->choices[choice.key] == option.key;
                    if (chosen == chosenOnes) {
                        wanted.push_back({{choice.key, option.key}, chosen});
                    }
                }
            }
        }
    }
    const auto kit =
        std::ranges::find_if(m_kits, [&](const auto& entry) { return entry.get() == m_kit; });
    auto parts = std::make_shared<std::map<std::string, core::Part>>();
    const auto collect = [&](const std::vector<core::KitOp>& ops) {
        for (const core::KitOp& op : ops) {
            const core::Part* part = op.kind == core::KitOp::Kind::placePart && m_parts != nullptr
                                         ? m_parts->part(QString::fromStdString(op.type))
                                         : nullptr;
            if (part != nullptr) {
                parts->emplace(op.type, *part);
            }
        }
    };
    collect(m_kit->start);
    for (const core::KitStep& step : m_kit->steps) {
        for (const core::KitChoice& choice : step.choices) {
            for (const core::KitOption& option : choice.options) {
                collect(option.ops);
            }
        }
    }
    m_previews.want({std::make_shared<const core::Document>(m_model->document()),
                     core::GroupId{m_group.toStdString()}, *kit, std::move(parts),
                     &m_model->featureTypes(), m_model->sketchKernelShared(),
                     m_language.toStdString(), m_model->result()},
                    std::move(wanted));
}

const core::StepGroup* KitController::openGroup() const {
    const core::StepGroup* group =
        m_kit != nullptr && m_model != nullptr ? m_model->stepGroup(m_group) : nullptr;
    return group != nullptr && group->kit ? group : nullptr;
}

void KitController::checkSize() {
    QVariantMap now;
    if (const core::StepGroup* group = openGroup(); group != nullptr && !m_model->calculating()) {
        for (const core::KitRole& role : group->kit->roles) {
            const core::Feature* step = role.what == "place" && !role.steps.empty()
                                            ? m_model->document().findFeature(role.steps.back())
                                            : nullptr;
            const auto bounds =
                step != nullptr && !step->outputs.empty()
                    ? m_model->bodyBounds(QString::fromStdString(step->outputs.front().value))
                    : std::nullopt;
            if (!bounds) {
                continue;
            }
            const double x = bounds->max.x - bounds->min.x;
            const double y = bounds->max.y - bounds->min.y;
            const double z = bounds->max.z - bounds->min.z;
            const core::KitPrinter bed = printer();
            constexpr double kSlack = 0.01;
            const auto fits = [&](double a, double b) {
                return a <= bed.bedX + kSlack && b <= bed.bedY + kSlack;
            };
            if ((!fits(x, y) && !fits(y, x)) || z > bed.bedZ + kSlack) {
                now = {{QStringLiteral("x"), x},           {QStringLiteral("y"), y},
                       {QStringLiteral("z"), z},           {QStringLiteral("bedX"), bed.bedX},
                       {QStringLiteral("bedY"), bed.bedY}, {QStringLiteral("bedZ"), bed.bedZ}};
            }
        }
    } else if (group != nullptr) {
        return; // as it was, until the new size is known
    }
    if (now != m_tooLarge) {
        m_tooLarge = now;
        emit tooLargeChanged();
    }
}

QString KitController::wholeBody() const {
    const core::StepGroup* group = openGroup();
    if (group == nullptr) {
        return {};
    }
    for (const core::KitRole& role : group->kit->roles) {
        const core::Feature* step = role.what == "place" && !role.steps.empty()
                                        ? m_model->document().findFeature(role.steps.back())
                                        : nullptr;
        if (step != nullptr && !step->outputs.empty()) {
            return QString::fromStdString(step->outputs.front().value);
        }
    }
    return {};
}

void KitController::showVaseMode(QVariantMap found) {
    if (found != m_vaseMode) {
        m_vaseMode = std::move(found);
        emit vaseModeChanged();
    }
}

void KitController::checkVaseMode() {
    int shownIn = -1;
    for (std::size_t i = 0; m_kit != nullptr && i < m_kit->steps.size(); ++i) {
        if (m_kit->steps[i].check == core::kVaseModeCheck) {
            shownIn = static_cast<int>(i);
        }
    }
    if (shownIn >= 0 && m_model->calculating()) {
        return; // as it was, until the new shape is there
    }
    const QString body = shownIn >= 0 ? wholeBody() : QString();
    const auto bodies =
        body.isEmpty() ? std::vector<DocumentModel::ExportBody>{} : m_model->exportBodies({body});
    const auto mesh = bodies.empty() || bodies.front().stale
                          ? std::shared_ptr<const geo::TriangleMesh>()
                          : bodies.front().shown;
    if (mesh != nullptr && mesh == m_vaseModeOf) {
        return;
    }
    m_vaseModeOf = mesh;
    const std::uint64_t run = ++m_vaseModeRun;
    if (mesh == nullptr) {
        showVaseMode({});
        return;
    }
    const QPointer<KitController> self(this);
    QThreadPool::globalInstance()->start([self, run, mesh, shownIn] {
        const analysis::VaseModeReport report = analysis::checkVaseMode(*mesh);
        const QString problem =
            report.problem == analysis::VaseModeProblem::inside     ? QStringLiteral("inside")
            : report.problem == analysis::VaseModeProblem::islands  ? QStringLiteral("islands")
            : report.problem == analysis::VaseModeProblem::flatRoof ? QStringLiteral("flatRoof")
                                                                    : QString();
        QVariantMap found{{QStringLiteral("fits"), report.fits()},
                          {QStringLiteral("problem"), problem},
                          {QStringLiteral("height"), report.height},
                          {QStringLiteral("step"), shownIn}};
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, run, found = std::move(found)] {
                if (self && self->m_vaseModeRun == run) {
                    self->showVaseMode(found);
                }
            },
            Qt::QueuedConnection);
    });
}

core::KitOutcome::State KitController::apply(core::KitRequest request,
                                             core::CommandDescription label) {
    const core::KitOutcome outcome = m_model->applyKit(*m_kit, tools(), request, std::move(label));
    if (outcome.state == core::KitOutcome::State::done) {
        m_group = QString::fromStdString(outcome.group.value);
        m_question.reset();
        m_doubt.reset();
        refresh();
    } else if (outcome.state == core::KitOutcome::State::failed) {
        qWarning() << "an option of a kit does not go";
        emit failed();
    }
    return outcome.state;
}

bool KitController::applyOrAsk(core::KitRequest request, core::CommandDescription label,
                               const QString& name) {
    const auto state = apply(request, label);
    if (state == core::KitOutcome::State::asks) {
        m_doubt.reset();
        m_question = Pending{std::move(request), std::move(label), name};
        emit changed();
    }
    return state == core::KitOutcome::State::done;
}

bool KitController::start(const QString& key) {
    const core::Kit* kit = find(key);
    if (kit == nullptr) {
        return false;
    }
    return begin(*kit, {});
}

bool KitController::begin(const core::Kit& kit, core::KitRequest request) {
    close();
    m_kit = &kit;
    m_step = 0;
    const auto [x, y] = m_model->freePlace();
    request.at = {x, y, 0.0};
    if (apply(std::move(request), {"startKit", {{"name", words(kit.name).toStdString()}}}) !=
        core::KitOutcome::State::done) {
        m_kit = nullptr;
        emit changed();
        return false;
    }
    emit combinationsChanged();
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
    m_doubt.reset();
    m_locked.clear();
    refresh();
    emit combinationsChanged();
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
    m_doubt.reset();
    m_locked.clear();
    m_removed.reset();
    m_changed.clear();
    m_measures.clear();
    wantPictures();
    checkSize();
    checkVaseMode();
    emit changed();
    emit picturesChanged();
    emit combinationsChanged();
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
    wantPictures();
    checkSize();
    checkVaseMode();
    emit picturesChanged();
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
        ratherNot();
        keepMine();
        return;
    }
    if (!core::missing(wanted->needs, printer()).empty()) {
        m_question.reset();
        m_doubt.emplace(chosen->key, wanted->key);
        emit changed();
        return;
    }
    take(*chosen, *wanted);
}

void KitController::take(const core::KitChoice& choice, const core::KitOption& option) {
    core::KitRequest request;
    request.group = core::GroupId{m_group.toStdString()};
    request.choices = {{choice.key, option.key}};
    applyOrAsk(
        std::move(request),
        {"kitOption",
         {{"name", words(choice.name).toStdString()}, {"value", words(option.name).toStdString()}}},
        words(option.name));
}

void KitController::takeAnyway() {
    if (m_kit == nullptr || !m_doubt) {
        return;
    }
    const core::KitChoice* choice = core::findChoice(*m_kit, m_doubt->first);
    const core::KitOption* option = core::findOption(*choice, m_doubt->second);
    m_doubt.reset();
    take(*choice, *option);
    emit changed();
}

void KitController::ratherNot() {
    if (m_doubt) {
        m_doubt.reset();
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
    apply(request, {"kitOption",
                    {{"name", words(known->label).toStdString()}, {"value", text.toStdString()}}});
}

void KitController::takeOver() {
    if (m_kit == nullptr || !m_question) {
        return;
    }
    Pending pending = std::move(*m_question);
    m_question.reset();
    pending.request.overwrite = true;
    if (apply(std::move(pending.request), std::move(pending.label)) !=
        core::KitOutcome::State::done) {
        emit changed();
    }
}

void KitController::keepMine() {
    if (m_question) {
        m_question.reset();
        emit changed();
    }
}

// --- the dice --------------------------------------------------------------------------------

QString KitController::seed() const {
    return m_state && m_state->seed != 0 ? QString::fromStdString(core::seedText(m_state->seed))
                                         : QString();
}

void KitController::setLocked(const QString& step, bool locked) {
    if (locked) {
        m_locked.insert(step.toStdString());
    } else {
        m_locked.erase(step.toStdString());
    }
    emit changed();
}

core::KitChoices KitController::thrown(std::uint32_t seed) const {
    const core::KitPrinter now = printer();
    return core::throwDice(m_model->document(), *m_kit, tools(),
                           core::GroupId{m_group.toStdString()}, {&now, m_locked, seed});
}

bool KitController::throwWith(std::uint32_t seed) {
    core::KitRequest request;
    request.group = core::GroupId{m_group.toStdString()};
    request.choices = thrown(seed);
    request.seed = seed;
    if (request.choices.empty()) {
        emit notice(QStringLiteral("nothingToThrow"), {});
        return false;
    }
    return apply(std::move(request), {"kitThrow", {{"value", core::seedText(seed)}}}) ==
           core::KitOutcome::State::done;
}

bool KitController::surprise() {
    if (m_kit == nullptr || !m_state) {
        return false;
    }
    std::uint32_t seed = 1;
    for (int attempt = 0; attempt < 8; ++attempt) {
        // Six characters are 30 bits.
        seed = QRandomGenerator::global()->bounded(1U, 1U << 30U);
        const core::KitChoices choices = thrown(seed);
        if (std::ranges::any_of(choices, [&](const auto& choice) {
                return m_state->choices[choice.first] != choice.second;
            })) {
            break; // something changes, or it would be no surprise
        }
    }
    return throwWith(seed);
}

bool KitController::surpriseWith(const QString& seed) {
    if (m_kit == nullptr || !m_state) {
        return false;
    }
    const auto known = core::seedFrom(seed.toStdString());
    if (!known) {
        emit notice(QStringLiteral("badSeed"), {});
        return false;
    }
    return throwWith(*known);
}

// --- my combinations -------------------------------------------------------------------------

void KitController::setCombinations(std::unique_ptr<services::KitCombinations> combinations) {
    m_combinations = std::move(combinations);
    emit combinationsChanged();
}

QVariantList KitController::combinations() const {
    QVariantList list;
    if (m_kit == nullptr || m_combinations == nullptr) {
        return list;
    }
    for (const services::KitCombination& kept : m_combinations->all()) {
        if (kept.kit == m_kit->key) {
            list.push_back(
                QVariantMap{{QStringLiteral("id"), QString::fromStdString(kept.id)},
                            {QStringLiteral("name"), QString::fromStdString(kept.name)}});
        }
    }
    return list;
}

QString KitController::removedCombination() const {
    return m_removed && m_kit != nullptr && m_removed->kit == m_kit->key
               ? QString::fromStdString(m_removed->name)
               : QString();
}

bool KitController::keepCombination(const QString& name) {
    if (m_kit == nullptr || !m_state || m_combinations == nullptr || name.trimmed().isEmpty()) {
        return false;
    }
    const std::string id = m_combinations->add(
        {{}, name.trimmed().toStdString(), m_kit->key, m_state->choices, seed().toStdString()});
    if (id.empty()) {
        emit notice(QStringLiteral("notKept"), {});
        return false;
    }
    m_removed.reset();
    emit combinationsChanged();
    return true;
}

core::KitRequest KitController::requestOf(const core::Kit& kit,
                                          const services::KitCombination& combination,
                                          QStringList& gone) const {
    core::KitRequest request;
    for (const auto& [choice, option] : combination.choices) { // of an older version of the kit
        const core::KitChoice* known = core::findChoice(kit, choice);
        if (known == nullptr) {
            gone << QString::fromStdString(choice);
        } else if (core::findOption(*known, option) == nullptr) {
            gone << words(known->name);
        }
    }
    for (const core::KitStep& step : kit.steps) {
        for (const core::KitChoice& choice : step.choices) {
            const auto wanted = combination.choices.find(choice.key);
            const bool there = wanted != combination.choices.end() &&
                               core::findOption(choice, wanted->second) != nullptr;
            request.choices[choice.key] = there ? wanted->second : choice.standard;
        }
    }
    request.seed = core::seedFrom(combination.seed).value_or(0);
    return request;
}

bool KitController::startWith(const services::KitCombination& combination) {
    const core::Kit* kit = find(QString::fromStdString(combination.kit));
    if (kit == nullptr) {
        return false;
    }
    QStringList gone;
    const bool done = begin(*kit, requestOf(*kit, combination, gone));
    if (done && !gone.isEmpty()) {
        emit notice(QStringLiteral("oldCombination"), gone.join(QStringLiteral(", ")));
    }
    return done;
}

bool KitController::startCombination(const QString& id) {
    const services::KitCombination* kept =
        m_combinations != nullptr ? m_combinations->find(id.toStdString()) : nullptr;
    return kept != nullptr && startWith(services::KitCombination(*kept));
}

QVariantList KitController::everyCombination() const {
    QVariantList list;
    if (m_combinations == nullptr) {
        return list;
    }
    for (const services::KitCombination& kept : m_combinations->all()) {
        const core::Kit* kit = find(QString::fromStdString(kept.kit));
        list.push_back(
            QVariantMap{{QStringLiteral("id"), QString::fromStdString(kept.id)},
                        {QStringLiteral("name"), QString::fromStdString(kept.name)},
                        {QStringLiteral("kit"), kit != nullptr ? words(kit->name) : QString()}});
    }
    return list;
}

QStringList KitController::unreadableCombinations() const {
    QStringList names;
    if (m_combinations != nullptr) {
        for (const std::string& name : m_combinations->unreadable()) {
            names << QString::fromStdString(name);
        }
    }
    return names;
}

std::optional<KitPreviews::Subject> KitController::subjectOf(const QString& id) const {
    const services::KitCombination* kept =
        m_combinations != nullptr ? m_combinations->find(id.toStdString()) : nullptr;
    const auto kit = std::ranges::find_if(
        m_kits, [&](const auto& entry) { return kept != nullptr && entry->key == kept->kit; });
    if (kit == m_kits.end()) {
        return std::nullopt;
    }
    core::History history{core::Document()};
    QStringList gone;
    const core::KitOutcome made =
        core::applyKit(history, **kit, tools(), requestOf(**kit, *kept, gone), {"startKit", {}});
    if (made.state != core::KitOutcome::State::done) {
        return std::nullopt;
    }
    return KitPreviews::Subject{std::make_shared<const core::Document>(history.document()),
                                made.group,
                                *kit,
                                std::make_shared<const std::map<std::string, core::Part>>(),
                                &m_model->featureTypes(),
                                m_model->sketchKernelShared(),
                                m_language.toStdString(),
                                nullptr};
}

bool KitController::useCombination(const QString& id) {
    const services::KitCombination* kept =
        m_combinations != nullptr ? m_combinations->find(id.toStdString()) : nullptr;
    if (m_kit == nullptr || !m_state || kept == nullptr || kept->kit != m_kit->key) {
        return false;
    }
    QStringList gone;
    core::KitRequest request = requestOf(*m_kit, *kept, gone);
    request.group = core::GroupId{m_group.toStdString()};
    const QString name = QString::fromStdString(kept->name);
    const bool done =
        applyOrAsk(std::move(request), {"kitCombination", {{"name", kept->name}}}, name);
    if (!gone.isEmpty()) {
        emit notice(QStringLiteral("oldCombination"), gone.join(QStringLiteral(", ")));
    }
    return done;
}

bool KitController::renameCombination(const QString& id, const QString& name) {
    if (m_combinations == nullptr || name.trimmed().isEmpty() ||
        m_combinations->find(id.toStdString()) == nullptr) {
        return false;
    }
    if (!m_combinations->rename(id.toStdString(), name.trimmed().toStdString())) {
        emit notice(QStringLiteral("notKept"), {});
        return false;
    }
    emit combinationsChanged();
    return true;
}

bool KitController::removeCombination(const QString& id) {
    auto gone = m_combinations != nullptr ? m_combinations->remove(id.toStdString()) : std::nullopt;
    if (!gone) {
        return false;
    }
    m_removed = std::move(gone);
    emit combinationsChanged();
    return true;
}

bool KitController::bringBackCombination() {
    if (!m_removed || m_combinations == nullptr) {
        return false;
    }
    if (!m_combinations->restore(*m_removed)) {
        emit notice(QStringLiteral("notKept"), {});
        return false;
    }
    m_removed.reset();
    emit combinationsChanged();
    return true;
}

} // namespace fission::ui
