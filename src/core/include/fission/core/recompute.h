// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "fission/core/cancel.h"
#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/measures.h"
#include "fission/core/persistent_ref.h"

namespace fission::core {

enum class FeatureStatus {
    ok,
    warning,   ///< Calculated, but from the last valid result of an earlier step (see `issue`).
    error,     ///< Could not be calculated; `issue` says why.
    suppressed ///< Switched off by the person.
};

/// What the recompute knows about one step. Not saved in the file: it is derived.
struct FeatureState {
    FeatureId id;
    FeatureStatus status = FeatureStatus::ok;
    std::optional<FeatureIssue> issue;
    std::optional<FeatureIssue> hint;       ///< Worth knowing, no problem (`FeatureType::hint`).
    std::vector<DecidedPlace> places;       ///< `FeatureResult::places`
    std::vector<HandleSpec> handles;        ///< `FeatureResult::handles`
    std::optional<Description> description; ///< Set when the values could be worked out.
    ResolvedParams params;                  ///< The values as worked out (mm, degrees).
    /// The evaluated sketch measures of the step, by measure id; empty without a sketch.
    SketchMeasureValues sketchMeasures;
    bool computed = false; ///< The kernel was asked in this run (not remembered).
    bool stale = false;    ///< Its bodies show the last valid result.
    /// The result that failed, as a rough mesh, only when the kernel could still make one. It is
    /// drawn red and see-through next to the last valid result and never used for computing.
    std::shared_ptr<const geo::TriangleMesh> failedPreview;
    /// What the references of the step led to in this run, by slot, in the order of the step's
    /// own list (id 0: not found or not used). For showing and editing only.
    std::map<std::string, std::vector<ResolvedRef>> refs;
};

struct BodyFace {
    std::uint32_t faceId = 0; ///< Number of the face in the body (as in the tessellation).
    std::string name;         ///< "F1/box/top"
};

/// An element that a step used up (a covered face, a rounded edge): the body remembers what it
/// looked like so a reference to it is not mistaken for a look-alike (ADR-0003 point 5).
struct ConsumedElement {
    ElementKind kind = ElementKind::face;
    std::string name;
    ElementLook look;
    FeatureId step; ///< The step after which it was gone.
};

/// The geometry of one body after the last step that made or changed it.
struct BodyResult {
    BodyId id;
    FeatureId producer;
    geo::Solid solid;
    geo::MeshBody mesh; ///< Instead of `solid` for a free-form body (ADR-0015).
    std::vector<BodyFace> faces;
    /// Faces and edges that steps up to here used up, with what they looked like. Only steps that
    /// combine bodies fill it (they are the ones that can use elements up).
    std::vector<ConsumedElement> consumed;
    bool stale = false;
    /// Which names the faces have. Equal steps (two boxes of the same size) share a token, but
    /// their faces are named after the step each: what depends on names has to look at both.
    std::uint64_t names = 0;
    std::uint64_t token = 0;     ///< Identity of the result in the memory (for cache keys) ...
    std::size_t outputIndex = 0; ///< ... together with the number of the output.

    bool isFree() const noexcept { return !mesh.empty(); }
};

/// A reference that was found again safely and now looks different from what is saved: the
/// refreshed copy ("heals" the reference, ADR-0003 point 3). The recompute runs in a worker
/// thread and must not write the document, so it reports; `applyHealedRefs` writes (technical
/// upkeep, not a command of the person: no undo step).
struct HealedRef {
    FeatureId feature;
    std::string slot;
    std::size_t index = 0; ///< Position in `Feature::refs[slot]`.
    PersistentRef before;  ///< What was saved: only applied if it still is.
    PersistentRef after;
};

struct RecomputeResult {
    std::uint64_t revision = 0; ///< Revision of the document this was calculated from.
    MeasureResolution measures;
    std::vector<FeatureState> features;         ///< In recipe order.
    std::map<BodyId, BodyResult> bodies;        ///< Only bodies that have geometry.
    std::map<FeatureId, SketchResult> sketches; ///< Sketch steps that were calculated.
    std::size_t executed = 0;                   ///< Steps the kernel was asked for.
    std::size_t remembered = 0;                 ///< Steps taken from the memory.
    std::vector<HealedRef> healed;              ///< References whose saved look is out of date.
    bool draft = false;                         ///< Made for a drag, see `recompute`.
    /// The free-form bodies that came straight from a file, by what they were made from: for
    /// `RecomputeCache::learn`.
    std::map<std::string, geo::MeshBody> meshSources;

    const FeatureState* state(const FeatureId& id) const;
};

/// Remembers results between recomputes, so an unchanged step costs nothing and an undo usually
/// needs no kernel call. The key of a result is everything that went into it: type, version,
/// every value, and which results of earlier steps it was made from. Equal key, equal result.
///
/// Also remembers the last valid result of every step, for steps that start to fail.
/// Not thread safe: one memory belongs to one recompute at a time.
class RecomputeCache {
public:
    explicit RecomputeCache(std::size_t capacity = 512) : capacity_(capacity) {}

    std::size_t size() const noexcept { return entries_.size(); }
    void clear();
    /// Takes over the large meshes another recompute read from files, so that this one does not
    /// have to read them again.
    void learn(const RecomputeResult& result);

    /// Results are forgotten early when their free-form bodies have more triangles than this in
    /// all: every position of a hole dragged through a large mesh is a mesh of its own.
    static constexpr std::size_t kMostTriangles = 8'000'000;

private:
    friend std::optional<RecomputeResult> recompute(const Document&, const FeatureRegistry&,
                                                    const geo::GeometryKernel&, RecomputeCache&,
                                                    CancelToken, const geo::SketchSolver*,
                                                    const geo::MeshKernel*,
                                                    const std::set<FeatureId>*, bool);

    struct Output {
        geo::Solid solid;
        geo::MeshBody mesh;
        std::vector<geo::NamedFace> roles;
        std::vector<ConsumedElement> consumed;
    };
    struct Entry {
        std::uint64_t token = 0;
        std::size_t triangles = 0; ///< Of its free-form bodies.
        std::vector<Output> outputs;
        std::optional<SketchResult> sketch;
        std::optional<FeatureIssue> hint; ///< `FeatureResult::hint`
        std::vector<DecidedPlace> places; ///< `FeatureResult::places`
        std::vector<HandleSpec> handles;  ///< `FeatureResult::handles`
        std::uint64_t lastUsed = 0;
    };

    const Entry* find(const std::string& key);
    const Entry& store(const std::string& key, std::vector<Output> outputs,
                       std::optional<SketchResult> sketch = std::nullopt,
                       std::optional<FeatureIssue> hint = std::nullopt,
                       std::vector<DecidedPlace> places = {}, std::vector<HandleSpec> handles = {});
    void trim();
    bool dropOldest(bool onlyMeshes);
    /// Tells contents of embedded files apart; worked out once for each.
    std::uint64_t fingerprint(const std::shared_ptr<const Bytes>& content);

    std::size_t capacity_;
    std::size_t triangles_ = 0; ///< Of all entries.
    std::map<const Bytes*, std::pair<std::weak_ptr<const Bytes>, std::uint64_t>> fingerprints_;
    std::map<std::string, Entry> entries_;
    std::map<FeatureId, std::shared_ptr<const Entry>> lastGood_;
    std::uint64_t nextToken_ = 1;
    std::uint64_t clock_ = 0;
};

/// Calculates every step of `document` in recipe order. Returns nothing when `cancel` was asked
/// to stop (checked between steps and handed to the steps themselves).
///
/// Mistakes stay local (docs/03-architektur.md §3.3): a step that fails gets an error, steps that
/// do not depend on it are unaffected, and steps that do continue from its last valid result,
/// marked as warning.
///
/// Steps in `skip` are left out like ones that are switched off.
///
/// `draft`: for the moments of a drag. Steps that know a quicker, coarser way
/// (`FeatureType::draftable`) take it; the result must be replaced by a full one afterwards.
std::optional<RecomputeResult> recompute(const Document& document, const FeatureRegistry& registry,
                                         const geo::GeometryKernel& kernel, RecomputeCache& cache,
                                         CancelToken cancel = {},
                                         const geo::SketchSolver* sketchSolver = nullptr,
                                         const geo::MeshKernel* meshKernel = nullptr,
                                         const std::set<FeatureId>* skip = nullptr,
                                         bool draft = false);

/// Writes the refreshed references of `result` into `document`, as far as they still are what
/// the recompute started from. No command, no undo step. Returns how many were written.
std::size_t applyHealedRefs(Document& document, const RecomputeResult& result);

// --- the worker --------------------------------------------------------------------------

enum class RecomputeEventType {
    started,              ///< A calculation for `revision` began.
    featureStatusChanged, ///< `state` differs from the previous result (or is new).
    finished,             ///< `result` is complete.
    cancelled             ///< Replaced by a newer request before it was done.
};

struct RecomputeEvent {
    RecomputeEventType type = RecomputeEventType::started;
    std::uint64_t revision = 0;
    std::optional<FeatureState> state;
    std::shared_ptr<const RecomputeResult> result;
};

/// Called from the worker thread. The user interface hands the event over to its own thread.
using RecomputeObserver = std::function<void(const RecomputeEvent&)>;

/// Recomputes one document in a worker thread. A new request replaces a running calculation:
/// the old one is asked to stop at once and its result is thrown away.
///
/// The registry, the kernel, the sketch solver and the mesh kernel (both may be null; without a
/// mesh kernel steps that make free-form bodies fail) must outlive the engine. The engine
/// works on a copy of the document, so the caller can keep editing.
class RecomputeEngine {
public:
    RecomputeEngine(const FeatureRegistry& registry, const geo::GeometryKernel& kernel,
                    RecomputeObserver observer = {},
                    const geo::SketchSolver* sketchSolver = nullptr,
                    const geo::MeshKernel* meshKernel = nullptr);
    ~RecomputeEngine();
    RecomputeEngine(const RecomputeEngine&) = delete;
    RecomputeEngine& operator=(const RecomputeEngine&) = delete;

    /// Calculates `snapshot` (newest request wins). A running draft is finished before the next
    /// draft begins, so that something is seen while a drag goes on; a full request stops it.
    void request(Document snapshot, bool draft = false);

    /// The last complete result, or nothing before the first one.
    std::shared_ptr<const RecomputeResult> latest() const;

    /// Blocks until nothing is running or waiting (for tests and for closing a document).
    void waitIdle();

private:
    void run();

    const FeatureRegistry& registry_;
    const geo::GeometryKernel& kernel_;
    const geo::SketchSolver* sketchSolver_;
    const geo::MeshKernel* meshKernel_;
    RecomputeObserver observer_;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::condition_variable idle_;
    std::optional<Document> pending_;
    bool pendingDraft_ = false;
    bool runningDraft_ = false;
    CancelSource running_;
    bool quit_ = false;
    bool busy_ = false;
    std::shared_ptr<const RecomputeResult> latest_;
    RecomputeCache cache_;
    std::thread worker_;
};

} // namespace fission::core
