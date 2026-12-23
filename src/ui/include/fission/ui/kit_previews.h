// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QThreadPool>
#include <QTimer>
#include <QVariantMap>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/cancel.h"
#include "fission/core/kit.h"
#include "fission/core/recompute.h"
#include "fission/geo/kernel.h"

namespace fission::ui {

/// The pictures on the tiles of a kit (AP-5.8c): the person's own model with each option, worked
/// out on a copy of the document. One calculation at a time in one thread of low priority. While
/// the model itself is calculated, or the person drags or types, it rests (rule 9).
class KitPreviews : public QObject {
    Q_OBJECT

public:
    static constexpr QSize kSize{176, 112};

    /// Choice and option.
    using Id = std::pair<std::string, std::string>;

    struct Wanted {
        Id id;
        bool chosen = false; ///< Then the model as it is.
    };
    /// What the pictures are of. The registry has to outlive this object.
    struct Subject {
        std::shared_ptr<const core::Document> document;
        core::GroupId group;
        std::shared_ptr<const core::Kit> kit;
        std::shared_ptr<const std::map<std::string, core::Part>> parts;
        const core::FeatureRegistry* registry = nullptr;
        std::shared_ptr<const geo::GeometryKernel> kernel;
        std::string language;
        /// What the program calculated for this very document, see `setResult`.
        std::shared_ptr<const core::RecomputeResult> result;
        QSize size = kSize;
    };
    struct Picture {
        QString url; ///< Empty when there is none.
        bool failed = false;
        QString type; ///< Of the step that failed, with its problem as the messages take it.
        QVariantMap problem;
    };

    static constexpr std::size_t kMost = 200;

    explicit KitPreviews(QObject* parent = nullptr);
    ~KitPreviews() override;

    /// The pictures that are wanted now, the most urgent first. What is not on the list any more
    /// is not calculated; what is there already is kept.
    void want(Subject subject, std::vector<Wanted> wanted);
    /// Nothing is wanted; the pictures are forgotten.
    void clear();
    /// The model as the program calculated it: the chosen option is drawn from it at once instead
    /// of calculating it a second time. One of another revision of the document is left aside.
    void setResult(std::shared_ptr<const core::RecomputeResult> result);
    /// The model itself is being calculated.
    void setBlocked(bool blocked);
    /// The person is busy with a handle or a field: a moment of rest.
    void rest();

    /// The picture for the present state of the group; null while it is not there.
    const Picture* picture(const Id& id) const;
    bool busy() const { return m_running || !m_waiting.empty(); }
    std::size_t count() const { return m_pictures.size(); }

    /// Blocks (processing events) until every picture is there. For tests and `--simulate`.
    bool waitUntilIdle(int milliseconds);
    /// From asking to the first picture and to the last one, and the longest time the interface
    /// thread was kept; milliseconds, of the present state of the group.
    double firstMilliseconds() const { return m_first; }
    double allMilliseconds() const { return m_all; }
    /// When the first one could be begun: the model itself is calculated before.
    double startedMilliseconds() const { return m_started; }
    /// What the pictures took in their thread; the rest is waiting for the interface.
    double workedMilliseconds() const { return m_worked; }
    double longestOnInterface() const { return m_longest; }

signals:
    /// One more picture is there.
    void changed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// Everything of the document that the group can depend on.
    struct State {
        std::vector<core::Feature> features;
        std::vector<core::Parameter> parameters;
        std::vector<core::Body> bodies;
        core::StepGroup group;
        std::string language;
        std::string kit;

        bool operator==(const State&) const = default;
    };
    struct Kept {
        Picture picture;
        std::uint64_t used = 0;
    };
    /// Belongs to the thread of the calculation.
    struct Memory {
        core::RecomputeCache results{256};
        std::map<std::string, core::Lettering> letterings;
    };

    static State stateOf(const Subject& subject);
    static std::optional<std::pair<QImage, Picture>> draw(const Subject& subject,
                                                          const Wanted& wanted, Memory& memory,
                                                          const core::CancelToken& cancel);
    void next();
    void finished(std::uint64_t state, const Id& id, std::optional<Picture> picture);
    void watch(bool on);

    QThreadPool m_pool;
    std::shared_ptr<Memory> m_memory = std::make_shared<Memory>();
    core::CancelSource m_cancel;
    QTimer m_rest;
    Subject m_subject;
    std::vector<Wanted> m_waiting;
    bool m_running = false;
    bool m_blocked = false;
    bool m_watching = false;

    std::vector<std::pair<std::uint64_t, State>> m_states; ///< The last ones, newest at the end.
    std::uint64_t m_state = 0;                             ///< The present one.
    std::uint64_t m_nextState = 1;
    std::map<std::pair<std::uint64_t, Id>, Kept> m_pictures;
    mutable std::uint64_t m_clock = 0;

    QElapsedTimer m_since;
    double m_started = 0.0;
    double m_worked = 0.0;
    double m_first = 0.0;
    double m_all = 0.0;
    double m_longest = 0.0;
};

} // namespace fission::ui
