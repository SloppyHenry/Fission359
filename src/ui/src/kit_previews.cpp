// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/kit_previews.h"

#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QEvent>
#include <QMetaObject>
#include <QMouseEvent>

#include <algorithm>
#include <exception>
#include <set>

#include "fission/core/commands.h"
#include "fission/core/element_names.h"
#include "fission/core/history.h"
#include "fission/ui/document_model.h"
#include "fission/ui/shape_previews.h"

namespace fission::ui {

namespace {

constexpr std::size_t kStates = 24; ///< As far back as undo finds its pictures again.
constexpr int kRest = 200;          ///< ms after the last key or movement

QColor colorOf(const core::Color& color) {
    return {color.red, color.green, color.blue};
}

QString asUrl(const QImage& picture) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    picture.save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
}

/// Measures how long the interface thread is kept.
class InterfaceTime {
public:
    explicit InterfaceTime(double& longest) : longest_(longest) { timer_.start(); }
    ~InterfaceTime() {
        longest_ = std::max(longest_, static_cast<double>(timer_.nsecsElapsed()) / 1e6);
    }
    InterfaceTime(const InterfaceTime&) = delete;
    InterfaceTime& operator=(const InterfaceTime&) = delete;

private:
    double& longest_;
    QElapsedTimer timer_;
};

/// Steps the group does not need: they are not calculated for a picture.
std::set<core::FeatureId> notNeeded(const core::Document& document, const core::StepGroup& group) {
    const std::set<core::FeatureId> own(group.steps.begin(), group.steps.end());
    std::set<core::FeatureId> skip;
    for (const core::Feature& feature : document.features()) {
        if (own.contains(feature.id)) {
            continue;
        }
        const auto users = document.dependentsOf(feature.id);
        if (std::ranges::none_of(users, [&](const auto& user) { return own.contains(user); })) {
            skip.insert(feature.id);
        }
    }
    return skip;
}

/// The finished thing: what the last step of the kit makes.
std::optional<core::BodyId> wholeOf(const core::Document& document, const core::StepGroup& group) {
    for (const core::KitRole& role : group.kit->roles) {
        if (role.what != "place" || role.steps.empty()) {
            continue;
        }
        const core::Feature* step = document.findFeature(role.steps.back());
        if (step != nullptr && !step->outputs.empty()) {
            return step->outputs.front();
        }
    }
    return std::nullopt;
}

} // namespace

KitPreviews::KitPreviews(QObject* parent) : QObject(parent) {
    m_pool.setMaxThreadCount(1);
    m_pool.setThreadPriority(QThread::LowPriority);
    m_rest.setSingleShot(true);
    m_rest.setInterval(kRest);
    connect(&m_rest, &QTimer::timeout, this, [this] { next(); });
}

KitPreviews::~KitPreviews() {
    m_waiting.clear();
    m_cancel.request_stop();
    m_pool.waitForDone();
}

KitPreviews::State KitPreviews::stateOf(const Subject& subject) {
    State state;
    const core::Document& document = *subject.document;
    const core::StepGroup* group = document.findGroup(subject.group);
    if (group == nullptr) {
        return state;
    }
    state.group = *group;
    state.language = subject.language;
    state.kit = subject.kit->key;
    std::size_t end = 0;
    for (const core::FeatureId& step : group->steps) {
        end = std::max(end, document.indexOf(step).value_or(0) + 1);
    }
    std::set<core::BodyId> made;
    const auto& features = document.features();
    state.features.assign(features.begin(), features.begin() + static_cast<std::ptrdiff_t>(end));
    for (const core::Feature& feature : state.features) {
        made.insert(feature.outputs.begin(), feature.outputs.end());
    }
    for (const core::Body& body : document.bodies()) {
        if (made.contains(body.id)) {
            state.bodies.push_back(body);
        }
    }
    state.parameters = document.parameters();
    return state;
}

void KitPreviews::want(Subject subject, std::vector<Wanted> wanted) {
    const InterfaceTime kept(m_longest);
    watch(true);
    State state = stateOf(subject);
    const auto known =
        std::ranges::find_if(m_states, [&](const auto& entry) { return entry.second == state; });
    const std::uint64_t before = m_state;
    if (known != m_states.end()) {
        m_state = known->first;
        std::rotate(known, known + 1, m_states.end());
    } else {
        m_state = m_nextState++;
        m_states.emplace_back(m_state, std::move(state));
        if (m_states.size() > kStates) {
            const std::uint64_t old = m_states.front().first;
            std::erase_if(m_pictures, [&](const auto& entry) { return entry.first.first == old; });
            m_states.erase(m_states.begin());
        }
    }
    if (m_state != before) {
        m_cancel.request_stop(); // of a model that is no more
        m_since.start();
        m_first = 0.0;
        m_started = 0.0;
        m_worked = 0.0;
        m_all = 0.0;
    }
    m_subject = std::move(subject);
    std::erase_if(wanted, [&](const Wanted& entry) {
        return m_pictures.contains(std::pair{m_state, entry.id});
    });
    m_waiting = std::move(wanted);
    next();
}

void KitPreviews::clear() {
    watch(false);
    m_cancel.request_stop();
    m_waiting.clear();
    m_pictures.clear();
    m_states.clear();
    m_subject = {};
    m_state = 0;
}

void KitPreviews::setResult(std::shared_ptr<const core::RecomputeResult> result) {
    m_subject.result = std::move(result);
}

void KitPreviews::setBlocked(bool blocked) {
    m_blocked = blocked;
    if (blocked) {
        m_cancel.request_stop();
    } else {
        next();
    }
}

void KitPreviews::rest() {
    if (busy()) {
        m_cancel.request_stop();
        m_rest.start();
    }
}

void KitPreviews::watch(bool on) {
    QCoreApplication* app = QCoreApplication::instance(); // no `qApp`: tests have no window
    if (on != m_watching && app != nullptr) {
        m_watching = on;
        if (on) {
            app->installEventFilter(this);
        } else {
            app->removeEventFilter(this);
        }
    }
}

bool KitPreviews::eventFilter(QObject* watched, QEvent* event) {
    const QEvent::Type type = event->type();
    if (type == QEvent::KeyPress || type == QEvent::Wheel ||
        (type == QEvent::MouseMove &&
         static_cast<const QMouseEvent*>(event)->buttons() != Qt::NoButton)) {
        rest();
    }
    return QObject::eventFilter(watched, event);
}

const KitPreviews::Picture* KitPreviews::picture(const Id& id) const {
    const auto found = m_pictures.find({m_state, id});
    return found == m_pictures.end() ? nullptr : &found->second.picture;
}

void KitPreviews::next() {
    if (m_running || m_blocked || m_rest.isActive() || m_waiting.empty()) {
        return;
    }
    const Wanted wanted = m_waiting.front();
    m_running = true;
    if (m_started == 0.0) {
        m_started = static_cast<double>(m_since.nsecsElapsed()) / 1e6;
    }
    m_cancel = core::CancelSource();
    const QPointer<KitPreviews> self(this);
    m_pool.start([self, wanted, state = m_state, subject = m_subject, memory = m_memory,
                  cancel = m_cancel.token()] {
        QElapsedTimer work;
        work.start();
        std::optional<Picture> picture;
        try {
            if (auto drawn = draw(subject, wanted, *memory, cancel)) {
                picture = std::move(drawn->second);
                if (!picture->failed) {
                    picture->url = asUrl(drawn->first);
                }
            }
        } catch (const std::exception& error) {
            qWarning("kits: no picture of %s.%s: %s", wanted.id.first.c_str(),
                     wanted.id.second.c_str(), error.what());
            picture = Picture{{}, true, {}, {}};
        }
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, state, id = wanted.id, picture = std::move(picture),
             worked = static_cast<double>(work.nsecsElapsed()) / 1e6]() mutable {
                if (self) {
                    self->m_worked += worked;
                    self->finished(state, id, std::move(picture));
                }
            },
            Qt::QueuedConnection);
    });
}

void KitPreviews::finished(std::uint64_t state, const Id& id, std::optional<Picture> picture) {
    m_running = false;
    const bool known =
        std::ranges::any_of(m_states, [&](const auto& entry) { return entry.first == state; });
    if (picture && known) {
        const InterfaceTime kept(m_longest);
        m_pictures[{state, id}] = {std::move(*picture), ++m_clock};
        while (m_pictures.size() > kMost) {
            m_pictures.erase(std::ranges::min_element(
                m_pictures, {}, [](const auto& entry) { return entry.second.used; }));
        }
        if (state == m_state) {
            std::erase_if(m_waiting, [&](const Wanted& wanted) { return wanted.id == id; });
            const double now = static_cast<double>(m_since.nsecsElapsed()) / 1e6;
            m_first = m_first > 0.0 ? m_first : now;
            m_all = now;
            emit changed();
        }
    }
    next();
}

bool KitPreviews::waitUntilIdle(int milliseconds) {
    const QDeadlineTimer deadline(milliseconds, Qt::PreciseTimer);
    while (busy() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    return !busy();
}

// In the thread of the calculation.
std::optional<std::pair<QImage, KitPreviews::Picture>>
KitPreviews::draw(const Subject& subject, const Wanted& wanted, Memory& memory,
                  const core::CancelToken& cancel) {
    const auto failed = [](QString type = {}, QVariantMap problem = {}) {
        return std::pair{QImage(), Picture{{}, true, std::move(type), std::move(problem)}};
    };
    core::History history(*subject.document);
    if (history.document().rollback()) {
        history.execute(core::makeSetRollback(std::nullopt));
    }
    if (!wanted.chosen) {
        const core::KitTools tools{
            *subject.registry,
            [&](const std::string& key) -> const core::Part* {
                const auto found = subject.parts->find(key);
                return found == subject.parts->end() ? nullptr : &found->second;
            },
            [&](const std::string& text, const std::string& font, const std::string& style) {
                const std::string key = style + "\n" + font + "\n" + text;
                auto known = memory.letterings.find(key);
                if (known == memory.letterings.end()) {
                    if (memory.letterings.size() > 64) {
                        memory.letterings.clear();
                    }
                    known = memory.letterings
                                .emplace(key, core::letteringOf(*subject.kernel, text, font, style))
                                .first;
                }
                return known->second;
            },
            subject.language};
        core::KitRequest request;
        request.group = subject.group;
        request.choices = {{wanted.id.first, wanted.id.second}};
        request.overwrite = true; // what it would be like, also where it has to ask first
        if (core::applyKit(history, *subject.kit, tools, request, {"kitOption", {}}).state !=
            core::KitOutcome::State::done) {
            return failed();
        }
    }
    const core::Document& document = history.document();
    const core::StepGroup* group = document.findGroup(subject.group);
    if (group == nullptr || !group->kit || cancel.stop_requested()) {
        return std::nullopt;
    }
    const auto whole = wholeOf(document, *group);
    if (!whole) {
        return failed();
    }
    const auto skip = notNeeded(document, *group);
    // The result holds the bodies as they are after the last step: usable when that is the kit's.
    const auto isLast = [&] {
        const auto& last = document.features().back().id;
        return std::ranges::find(group->steps, last) != group->steps.end();
    };
    std::shared_ptr<const core::RecomputeResult> result;
    if (wanted.chosen && subject.result && !subject.result->draft &&
        subject.result->revision == subject.document->revision() && !subject.document->rollback() &&
        isLast()) {
        result = subject.result;
    } else if (auto made = core::recompute(document, *subject.registry, *subject.kernel,
                                           memory.results, cancel, nullptr, nullptr, &skip)) {
        result = std::make_shared<const core::RecomputeResult>(std::move(*made));
    } else {
        return std::nullopt;
    }
    for (const core::FeatureState& state : result->features) {
        if (state.issue && (state.status == core::FeatureStatus::error ||
                            state.status == core::FeatureStatus::warning)) {
            QVariantMap numbers;
            for (const auto& [name, value] : state.issue->numbers) {
                numbers[QString::fromStdString(name)] = value;
            }
            return failed(QString::fromStdString(document.findFeature(state.id)->type),
                          {{QStringLiteral("code"), DocumentModel::issueCode(state.issue->code)},
                           {QStringLiteral("field"), QString::fromStdString(state.issue->subject)},
                           {QStringLiteral("numbers"), numbers},
                           {QStringLiteral("elements"), QStringList()}});
        }
    }
    const auto made = result->bodies.find(*whole);
    const core::Body* body = document.findBody(*whole);
    if (made == result->bodies.end() || body == nullptr || made->second.isFree()) {
        return failed();
    }
    const double size = subject.kernel->bounds(made->second.solid).diagonal();
    const geo::TriangleMesh mesh =
        subject.kernel->tessellate(made->second.solid, {std::max(size / 600.0, 1e-3), 0.35});
    if (cancel.stop_requested()) {
        return std::nullopt;
    }
    std::map<std::uint32_t, QColor> painted;
    const auto names = core::ElementNames::build(made->second.faces, mesh);
    for (const core::FaceColor& face : body->faceColors) {
        if (const auto number = names.findFace(face.face)) {
            painted[*number] = colorOf(face.color);
        }
    }
    return std::pair{drawModelPicture(mesh, colorOf(body->color), painted, subject.size),
                     Picture{}};
}

} // namespace fission::ui
