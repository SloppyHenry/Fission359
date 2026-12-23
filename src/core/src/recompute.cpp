// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/recompute.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#include <exception>
#include <tuple>

#include "fission/core/body_looks.h"
#include "fission/core/datum_ref.h"
#include "fission/core/docking.h"
#include "fission/core/resolve.h"
#include "fission/geo/error.h"

namespace fission::core {

namespace {

FeatureIssue issueOf(FeatureIssueCode code, std::string subject = {}, std::string detail = {}) {
    FeatureIssue issue;
    issue.code = code;
    issue.subject = std::move(subject);
    issue.detail = std::move(detail);
    return issue;
}

// Works out every value of a step: formulas, named measures, units.
std::optional<FeatureIssue> resolveValues(const Feature& feature, const FeatureType& type,
                                          const MeasureResolution& measures,
                                          const MeasureLookup& lookup, double defaultUnit,
                                          ResolvedParams& out) {
    for (const ParamSpec& spec : type.parameters()) {
        const auto given = feature.params.find(spec.name);
        const std::string& text =
            given != feature.params.end() ? given->second.expression : spec.defaultExpression;

        const Outcome<Expression> parsed = Expression::parse(text);
        if (!parsed) {
            FeatureIssue issue = issueOf(FeatureIssueCode::parameterInvalid, spec.name);
            issue.expression = parsed.error();
            return issue;
        }
        // A measure that has an error itself: say so, instead of "unknown name".
        for (const NameReference& reference : parsed.value().references()) {
            const MeasureResult* measure = measures.find(reference.name);
            if (measure != nullptr && measure->error) {
                FeatureIssue issue = issueOf(FeatureIssueCode::parameterInvalid, spec.name);
                issue.expression = ExpressionError{
                    ExpressionErrorCode::brokenDependency, reference.where, measure->name, {}};
                return issue;
            }
        }
        EvaluationContext context;
        context.kind = spec.kind;
        context.defaultUnitMillimetres = defaultUnit;
        context.lookup = lookup;
        const Outcome<Quantity> value = parsed.value().evaluate(context);
        if (!value) {
            FeatureIssue issue = issueOf(FeatureIssueCode::parameterInvalid, spec.name);
            issue.expression = value.error();
            return issue;
        }
        out[spec.name] = value.value();
    }
    return std::nullopt;
}

// Works out every measure of a sketch step, the same way as its values: formulas, named measures,
// units. A length measure takes lengths, an angle measure angles.
std::optional<FeatureIssue> resolveSketchMeasures(const Feature& feature,
                                                  const MeasureResolution& measures,
                                                  const MeasureLookup& lookup, double defaultUnit,
                                                  SketchMeasureValues& out) {
    if (!feature.sketch) {
        return std::nullopt;
    }
    for (const SketchMeasure& measure : feature.sketch->measures) {
        const Outcome<Expression> parsed = Expression::parse(measure.value.expression);
        if (!parsed) {
            FeatureIssue issue = issueOf(FeatureIssueCode::parameterInvalid, measure.id);
            issue.expression = parsed.error();
            return issue;
        }
        // A measure that has an error itself: say so, instead of "unknown name".
        for (const NameReference& reference : parsed.value().references()) {
            const MeasureResult* named = measures.find(reference.name);
            if (named != nullptr && named->error) {
                FeatureIssue issue = issueOf(FeatureIssueCode::parameterInvalid, measure.id);
                issue.expression = ExpressionError{
                    ExpressionErrorCode::brokenDependency, reference.where, named->name, {}};
                return issue;
            }
        }
        const auto kind = sketchMeasureKindFromWord(measure.kind);
        const bool angle = kind && *kind == geo::SketchMeasureKind::angle;
        EvaluationContext context;
        context.kind = angle ? QuantityKind::angle : QuantityKind::length;
        context.defaultUnitMillimetres = defaultUnit;
        context.lookup = lookup;
        const Outcome<Quantity> value = parsed.value().evaluate(context);
        if (!value) {
            FeatureIssue issue = issueOf(FeatureIssueCode::parameterInvalid, measure.id);
            issue.expression = value.error();
            return issue;
        }
        out[measure.id] = value.value().value;
    }
    return std::nullopt;
}

// FNV-1a over the names and the faces they belong to.
std::uint64_t fingerprintOf(const std::vector<BodyFace>& faces) {
    std::uint64_t hash = 14695981039346656037ULL;
    const auto add = [&hash](std::uint64_t value) {
        hash ^= value;
        hash *= 1099511628211ULL;
    };
    for (const BodyFace& face : faces) {
        for (const char c : face.name) {
            add(static_cast<unsigned char>(c));
        }
        add(0x100U + face.faceId);
    }
    return hash;
}

// Everything that goes into a result, written out. Equal text, equal result.
std::string cacheKey(const Feature& feature, const FeatureType& type, const ResolvedParams& params,
                     const std::vector<const BodyResult*>& inputs,
                     const std::map<std::string, std::vector<ResolvedRef>>& refs,
                     const SketchMeasureValues& sketchMeasures,
                     const std::map<FeatureId, SketchResult>& sketches, const SketchPlane* datum) {
    std::string key(type.id());
    key += '\x1f';
    key += std::to_string(type.version());
    key += '\x1f';
    key += std::to_string(feature.outputs.size());
    for (const ParamSpec& spec : type.parameters()) {
        const Quantity& value = params.at(spec.name);
        key += '\x1f';
        key += spec.name;
        key += '=';
        key += std::to_string(std::bit_cast<std::uint64_t>(value.value));
        key += ':';
        key += std::to_string(value.dimension.length);
        key += ',';
        key += std::to_string(value.dimension.angle);
    }
    for (const auto& [name, value] : params) {
        if (name.starts_with("derived.")) { // see `FeatureType::addDerived`
            key += '\x1f';
            key += name;
            key += '=';
            key += std::to_string(std::bit_cast<std::uint64_t>(value.value));
        }
    }
    for (const TextFieldSpec& spec : type.texts()) {
        const auto given = feature.texts.find(spec.name);
        const std::string& text = given != feature.texts.end() ? given->second : spec.defaultValue;
        key += '\x1f';
        key += spec.name;
        key += '=';
        key += std::to_string(text.size()); // length first: the words may contain any character
        key += ':';
        key += text;
    }
    for (const BodyResult* input : inputs) {
        key += "\x1f#";
        key += std::to_string(input->token);
        key += '.';
        key += std::to_string(input->outputIndex);
        key += '.';
        key += std::to_string(input->names);
    }
    if (feature.sketch) {
        key += "\x1f$";
        key += feature.sketch->fingerprint();
    }
    // The evaluated sketch measures: a named measure a formula uses changes them, and the step
    // has to be calculated again (full precision, like the values above).
    for (const auto& [id, value] : sketchMeasures) {
        key += '\x1f';
        key += id;
        key += '=';
        key += std::to_string(std::bit_cast<std::uint64_t>(value));
    }
    const auto addPlane = [&](const SketchPlane& plane) {
        for (const double value : {plane.origin().x, plane.origin().y, plane.origin().z,
                                   plane.uAxis().x, plane.uAxis().y, plane.uAxis().z,
                                   plane.vAxis().x, plane.vAxis().y, plane.vAxis().z}) {
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), "%.17g", value);
            key += buffer;
            key += ',';
        }
    };
    // The helper plane the step lies on (AP-2.12c): a moved plane gives a new key.
    if (datum != nullptr) {
        key += "\x1f^";
        addPlane(*datum);
    }
    // A step that reads a sketch (AP-2.3) goes in with what the sketch is: its elements and its
    // plane, so that a changed sketch gives a new key.
    for (const FeatureId& sketchStep : type.readsSketches(feature)) {
        key += "\x1f%";
        const auto found = sketches.find(sketchStep);
        if (found != sketches.end() && found->second.plane) {
            key += found->second.data.fingerprint();
            addPlane(*found->second.plane);
        } else {
            key += "missing";
        }
    }
    // The elements the references led to are part of what goes into the result.
    for (const auto& [slot, found] : refs) {
        key += "\x1f@" + slot;
        for (const ResolvedRef& ref : found) {
            key += ',';
            key += std::to_string(static_cast<int>(ref.kind));
            key += ':';
            key += std::to_string(ref.id);
            key += ':';
            key += ref.element;
            for (const std::uint32_t side : ref.sides) {
                key += ';';
                key += std::to_string(side);
            }
        }
    }
    return key;
}

FeatureIssue issueFromKernelCode(const geo::GeometryError& error) {
    switch (error.code()) {
    case geo::GeometryErrorCode::invalidInput:
        return issueOf(FeatureIssueCode::kernelRejected, error.subject(), error.what());
    case geo::GeometryErrorCode::blendTooLarge:
        return issueOf(FeatureIssueCode::kernelRejected, error.subject(), error.what());
    case geo::GeometryErrorCode::invalidResult:
        return issueOf(FeatureIssueCode::kernelResultInvalid, {}, error.what());
    case geo::GeometryErrorCode::textEmpty:
        return issueOf(FeatureIssueCode::parameterOutOfRange, "text", error.what());
    case geo::GeometryErrorCode::glyphsMissing:
        return issueOf(FeatureIssueCode::textGlyphsMissing, error.subject(), error.what());
    case geo::GeometryErrorCode::fontNotFound:
        return issueOf(FeatureIssueCode::fontNotFound, error.subject(), error.what());
    case geo::GeometryErrorCode::fontStyleMissing:
        return issueOf(FeatureIssueCode::fontStyleMissing, error.subject(), error.what());
    case geo::GeometryErrorCode::emptyResult:
        if (error.subject() == "picture") {
            return issueOf(FeatureIssueCode::pictureEmpty, {}, error.what());
        }
        return issueOf(FeatureIssueCode::combineEmpty, {}, error.what());
    case geo::GeometryErrorCode::noOverlap:
        return issueOf(FeatureIssueCode::combineNoOverlap, {}, error.what());
    case geo::GeometryErrorCode::importUnreadable:
        return issueOf(FeatureIssueCode::importFileUnreadable, {}, error.what());
    case geo::GeometryErrorCode::importEmpty:
        return issueOf(FeatureIssueCode::importFileEmpty, {}, error.what());
    case geo::GeometryErrorCode::placeLost:
        return issueOf(FeatureIssueCode::referenceNeedsHelp, error.subject(), error.what());
    case geo::GeometryErrorCode::kernelFailure:
        break;
    }
    return issueOf(FeatureIssueCode::kernelFailed, {}, error.what());
}

FeatureIssue issueFromKernel(const geo::GeometryError& error) {
    FeatureIssue issue = issueFromKernelCode(error);
    issue.numbers = error.numbers();
    issue.where = error.where();
    issue.elements = error.elements();
    return issue;
}

bool sameState(const FeatureState& a, const FeatureState& b) {
    const auto code = [](const FeatureState& s) {
        return s.issue ? static_cast<int>(s.issue->code) : -1;
    };
    return a.id == b.id && a.status == b.status && code(a) == code(b) &&
           (a.issue ? a.issue->subject : std::string()) ==
               (b.issue ? b.issue->subject : std::string()) &&
           a.stale == b.stale;
}

} // namespace

const FeatureState* RecomputeResult::state(const FeatureId& id) const {
    const auto found = std::find_if(features.begin(), features.end(),
                                    [&](const FeatureState& s) { return s.id == id; });
    return found == features.end() ? nullptr : &*found;
}

void RecomputeCache::clear() {
    entries_.clear();
    lastGood_.clear();
    fingerprints_.clear();
    triangles_ = 0;
}

void RecomputeCache::learn(const RecomputeResult& result) {
    for (const auto& [key, mesh] : result.meshSources) {
        if (!entries_.contains(key)) {
            std::vector<Output> outputs;
            outputs.push_back({geo::Solid{}, mesh, {}, {}});
            store(key, std::move(outputs));
        }
    }
}

std::uint64_t RecomputeCache::fingerprint(const std::shared_ptr<const Bytes>& content) {
    const auto known = fingerprints_.find(content.get());
    if (known != fingerprints_.end() && known->second.first.lock() == content) {
        return known->second.second;
    }
    std::erase_if(fingerprints_, [](const auto& entry) { return entry.second.first.expired(); });
    // FNV-1a, eight bytes at a time.
    std::uint64_t hash = 14695981039346656037ULL;
    const auto mix = [&hash](std::uint64_t word) {
        hash = (hash ^ word) * 1099511628211ULL;
        hash ^= hash >> 32U;
    };
    std::size_t i = 0;
    for (; i + 8 <= content->size(); i += 8) {
        std::uint64_t word = 0;
        std::memcpy(&word, content->data() + i, 8);
        mix(word);
    }
    for (; i < content->size(); ++i) {
        mix((*content)[i]);
    }
    mix(content->size());
    fingerprints_[content.get()] = {content, hash};
    return hash;
}

const RecomputeCache::Entry* RecomputeCache::find(const std::string& key) {
    const auto found = entries_.find(key);
    if (found == entries_.end()) {
        return nullptr;
    }
    found->second.lastUsed = clock_;
    return &found->second;
}

const RecomputeCache::Entry&
RecomputeCache::store(const std::string& key, std::vector<Output> outputs,
                      std::optional<SketchResult> sketch, std::optional<FeatureIssue> hint,
                      std::vector<DecidedPlace> places, std::vector<HandleSpec> handles) {
    Entry entry;
    entry.token = nextToken_++;
    entry.outputs = std::move(outputs);
    entry.sketch = std::move(sketch);
    entry.hint = std::move(hint);
    entry.places = std::move(places);
    entry.handles = std::move(handles);
    entry.lastUsed = clock_;
    for (const Output& output : entry.outputs) {
        entry.triangles += output.mesh.triangleCount();
    }
    if (const auto before = entries_.find(key); before != entries_.end()) {
        triangles_ -= before->second.triangles;
    }
    triangles_ += entry.triangles;
    const auto [position, inserted] = entries_.insert_or_assign(key, std::move(entry));
    trim();
    return position->second;
}

// Drops the entries that were not used for the longest time (never the ones of this run). Free-form
// bodies can have millions of triangles, so far fewer of them are remembered.
void RecomputeCache::trim() {
    while (entries_.size() > capacity_ && dropOldest(false)) {
    }
    while (triangles_ > kMostTriangles && dropOldest(true)) {
    }
}

bool RecomputeCache::dropOldest(bool onlyMeshes) {
    auto oldest = entries_.end();
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->second.lastUsed != clock_ && (!onlyMeshes || it->second.triangles > 0) &&
            (oldest == entries_.end() || it->second.lastUsed < oldest->second.lastUsed)) {
            oldest = it;
        }
    }
    if (oldest == entries_.end()) {
        return false;
    }
    triangles_ -= oldest->second.triangles;
    entries_.erase(oldest);
    return true;
}

// What the step used up: the faces and edges of its inputs that are not in a result any more,
// together with what earlier steps used up. Only steps that report a change to face names can
// have used something up; for the others the inherited list is all there is.
std::vector<ConsumedElement> consumedBy(const Feature& feature, const FeatureType& type,
                                        const FeatureOutput& output,
                                        const std::vector<const BodyResult*>& inputBodies,
                                        const geo::GeometryKernel& kernel,
                                        const PlacementFn& placement) {
    std::vector<ConsumedElement> consumed;
    for (const BodyResult* input : inputBodies) {
        mergeConsumed(consumed, input->consumed);
    }
    if (output.history.empty()) {
        return consumed;
    }
    try {
        std::vector<BodyFace> names;
        for (const geo::NamedFace& face : output.faces) {
            names.push_back(
                {face.faceId, type.passesOnNames() ? face.role : elementName(feature, face.role)});
        }
        const BodyLooks after = describeBody(names, kernel.signatures(output.solid));
        for (const BodyResult* input : inputBodies) {
            // Saved in the coordinates of the steps that made the elements, like references are.
            const BodyLooks before =
                toBodyFrame(describeBody(input->faces, kernel.signatures(input->solid)), placement);
            mergeConsumed(consumed, consumedBetween(before, after, feature.id));
        }
    } catch (const geo::GeometryError&) {
        // A kernel that cannot describe bodies (a test double) cannot tell what was used up; the
        // OpenCASCADE kernel always can.
    }
    return consumed;
}

std::optional<RecomputeResult> recompute(const Document& document, const FeatureRegistry& registry,
                                         const geo::GeometryKernel& kernel, RecomputeCache& cache,
                                         CancelToken cancel, const geo::SketchSolver* sketchSolver,
                                         const geo::MeshKernel* meshKernel,
                                         const std::set<FeatureId>* skip, bool draft) {
    RecomputeResult result;
    result.draft = draft;
    result.revision = document.revision();
    result.measures =
        resolveMeasures(document.measureDefinitions(), document.settings().defaultUnitMillimetres);
    const MeasureLookup lookup = result.measures.lookup();
    ++cache.clock_;
    // What the bodies look like, for steps that hold references (by result token, output and
    // names).
    std::map<std::tuple<std::uint64_t, std::size_t, std::uint64_t>, BodyLooks> looksOfBody;

    using Entry = RecomputeCache::Entry;
    using Output = RecomputeCache::Output;

    // Puts the bodies of a calculated or remembered entry into the result.
    const auto publish = [&](const Feature& feature, const Entry& entry, bool stale) {
        const FeatureType* made = registry.find(feature.type);
        const bool passesOnNames = made != nullptr && made->passesOnNames();
        for (std::size_t i = 0; i < entry.outputs.size() && i < feature.outputs.size(); ++i) {
            BodyResult body;
            body.id = feature.outputs[i];
            body.producer = feature.id;
            body.solid = entry.outputs[i].solid;
            body.mesh = entry.outputs[i].mesh;
            body.stale = stale;
            body.consumed = entry.outputs[i].consumed;
            body.token = entry.token;
            body.outputIndex = i;
            for (const geo::NamedFace& role : entry.outputs[i].roles) {
                body.faces.push_back(
                    {role.faceId, passesOnNames ? role.role : elementName(feature, role.role)});
            }
            body.names = fingerprintOf(body.faces);
            result.bodies[body.id] = std::move(body);
        }
        if (entry.sketch) {
            result.sketches[feature.id] = *entry.sketch;
        }
    };

    // Steps behind the time marker are not calculated: they look like switched off ones, and
    // what they would have made is not there.
    const std::size_t counting = document.rollback().value_or(document.features().size());
    std::size_t position = 0;
    for (const Feature& feature : document.features()) {
        if (cancel.stop_requested()) {
            return std::nullopt;
        }

        FeatureState state;
        state.id = feature.id;

        if (position++ >= counting) {
            state.status = FeatureStatus::suppressed;
            result.features.push_back(std::move(state));
            continue;
        }

        // A step that fails: error on it, its last valid result (if it had one) stays visible.
        const auto fail = [&](FeatureIssue issue, FeatureStatus status = FeatureStatus::error) {
            state.status = status;
            state.issue = std::move(issue);
            const auto good = cache.lastGood_.find(feature.id);
            if (good != cache.lastGood_.end()) {
                publish(feature, *good->second, /*stale=*/true);
                state.stale = true;
            }
            result.features.push_back(std::move(state));
        };

        if (feature.suppressed || (skip != nullptr && skip->contains(feature.id))) {
            state.status = FeatureStatus::suppressed;
            result.features.push_back(std::move(state));
            continue;
        }
        const FeatureType* type = registry.find(feature.type);
        if (type == nullptr) {
            fail(issueOf(FeatureIssueCode::unknownType, feature.type));
            continue;
        }

        if (auto issue = resolveValues(feature, *type, result.measures, lookup,
                                       document.settings().defaultUnitMillimetres, state.params)) {
            fail(std::move(*issue));
            continue;
        }
        if (draft && type->draftable()) {
            state.params[std::string(kDraftParameter)] =
                Quantity{1.0, dimensionOf(QuantityKind::plain)};
        }
        type->addDerived(feature, document.assets(), state.params);
        // The measures of a sketch step, worked out with the named measures ("2 * width").
        if (feature.sketch) {
            if (auto issue = resolveSketchMeasures(feature, result.measures, lookup,
                                                   document.settings().defaultUnitMillimetres,
                                                   state.sketchMeasures)) {
                fail(std::move(*issue));
                continue;
            }
        }
        state.description = type->describeStep(feature, state.params);

        // Bodies it works on.
        std::vector<const BodyResult*> inputBodies;
        std::vector<FeatureOutput> inputs;
        std::vector<InputStep> producers;
        bool inputIssue = false;
        bool staleInput = false;
        for (const BodyId& id : feature.inputs) {
            const auto found = result.bodies.find(id);
            if (found == result.bodies.end()) {
                const bool known = document.findBody(id) != nullptr;
                fail(issueOf(known ? FeatureIssueCode::inputFailed
                                   : FeatureIssueCode::inputMissing));
                inputIssue = true;
                break;
            }
            if (found->second.isFree() && !type->acceptsFreeInput(inputs.size())) {
                fail(issueOf(FeatureIssueCode::inputFreeForm));
                inputIssue = true;
                break;
            }
            staleInput = staleInput || found->second.stale;
            inputBodies.push_back(&found->second);
            FeatureOutput input;
            input.body = id;
            input.solid = found->second.solid;
            input.mesh = found->second.mesh;
            for (const BodyFace& face : found->second.faces) {
                input.faces.push_back({face.faceId, face.name});
            }
            inputs.push_back(std::move(input));

            InputStep producer;
            producer.feature = document.findFeature(found->second.producer);
            if (producer.feature != nullptr) {
                producer.type = registry.find(producer.feature->type);
                if (const FeatureState* made = result.state(producer.feature->id)) {
                    producer.params = made->params;
                }
            }
            producers.push_back(std::move(producer));
        }
        if (inputIssue) {
            continue;
        }

        if (auto issue = type->validate(state.params)) {
            fail(std::move(*issue));
            continue;
        }

        // The helper plane the step lies on (AP-2.12c). Only a plane that was calculated well in
        // this run counts: a helper plane that is gone or switched off makes the step ask for
        // help, one that failed passes its problem on. Never a remembered or guessed plane.
        const SketchPlane* datum = nullptr;
        if (const PersistentRef* named = datumRefOf(feature)) {
            const Feature* helper = nullptr;
            for (const Feature& earlier : document.features()) {
                if (earlier.id == feature.id) {
                    break;
                }
                if (namesDatumOf(*named, earlier)) {
                    helper = &earlier;
                    break;
                }
            }
            if (helper == nullptr || helper->suppressed) {
                FeatureIssue help =
                    issueOf(FeatureIssueCode::referenceNeedsHelp, std::string(kDatumSlot),
                            helper == nullptr ? "the helper plane is gone"
                                              : "the helper plane is switched off");
                help.helpReason = HelpReason::notFound;
                help.refKind = named->kind;
                fail(std::move(help), FeatureStatus::warning);
                continue;
            }
            const FeatureState* made = result.state(helper->id);
            const auto plane = result.sketches.find(helper->id);
            if (made == nullptr || made->status != FeatureStatus::ok ||
                plane == result.sketches.end() || !plane->second.plane) {
                fail(issueOf(FeatureIssueCode::inputFailed));
                continue;
            }
            datum = &*plane->second.plane;
        }

        // References: found again safely, or the step is not calculated and shows its last valid
        // result with a warning (rule 6: never apply a step to guessed geometry).
        std::map<std::string, std::vector<ResolvedRef>> resolvedRefs;
        if (!feature.refs.empty()) {
            std::optional<FeatureIssue> help;
            FeatureId consumedStep;
            const auto needHelp = [&](const std::string& slot, std::size_t index, ElementKind kind,
                                      HelpReason reason, std::string detail,
                                      FeatureId consumedBy = {}) {
                if (!help) {
                    consumedStep = std::move(consumedBy);
                    help = issueOf(FeatureIssueCode::referenceNeedsHelp, slot, std::move(detail));
                    help->helpReason = reason;
                    help->refIndex = index;
                    help->refKind = kind;
                    help->consumedBy = consumedStep;
                }
            };
            // What each input body looks like, described once per run (many steps point into the
            // same body); nullptr when it could not be described.
            std::map<std::size_t, const BodyLooks*> looksOfInput;
            const auto looksOf = [&](std::size_t input) -> const BodyLooks* {
                const auto seen = looksOfInput.find(input);
                if (seen != looksOfInput.end()) {
                    return seen->second;
                }
                const BodyLooks* looks = nullptr;
                const BodyResult* target =
                    input < inputBodies.size() ? inputBodies[input] : nullptr;
                if (target != nullptr) {
                    try {
                        const auto key =
                            std::make_tuple(target->token, target->outputIndex, target->names);
                        auto known = looksOfBody.find(key);
                        if (known == looksOfBody.end()) {
                            known =
                                looksOfBody
                                    .emplace(key, describeBody(target->faces,
                                                               kernel.signatures(target->solid)))
                                    .first;
                        }
                        looks = &known->second;
                    } catch (const geo::GeometryError& error) {
                        // The slot the report points at: not the helper plane, which has no body.
                        const auto& first = *std::find_if(
                            feature.refs.begin(), feature.refs.end(),
                            [](const auto& slot) { return slot.first != kDatumSlot; });
                        needHelp(first.first, 0,
                                 first.second.empty() ? ElementKind::face
                                                      : first.second.front().kind,
                                 HelpReason::notFound, error.what());
                    }
                }
                looksOfInput[input] = looks;
                return looks;
            };
            // The place of the step that made an element, worked out once per step.
            std::map<std::string, Placement> places;
            const PlacementFn placement = [&](const std::string& name) {
                const auto known = places.find(name);
                if (known != places.end()) {
                    return known->second;
                }
                return places.emplace(name, placementOf(document, registry, result.features, name))
                    .first->second;
            };
            for (const auto& [slot, list] : feature.refs) {
                if (slot == kDatumSlot) {
                    continue; // handled above: it names a step, not an element of a body
                }
                for (std::size_t index = 0; index < list.size(); ++index) {
                    const PersistentRef& ref = list[index];
                    // A reference nobody uses (any more) is not looked up; its place stays.
                    const std::optional<std::size_t> input = type->refInput(feature, slot, index);
                    if (!input) {
                        resolvedRefs[slot].push_back({ref.kind, {}, 0});
                        continue;
                    }
                    const BodyLooks* looksPtr = looksOf(*input);
                    if (looksPtr == nullptr) {
                        needHelp(slot, index, ref.kind, HelpReason::notFound, "no body to look in");
                        resolvedRefs[slot].push_back({ref.kind, {}, 0});
                        continue;
                    }
                    // A tip is known by its number alone, never by its looks (ADR-0017).
                    if (const std::optional<int> tip = tipNumber(ref.name)) {
                        std::optional<FoundTip> found;
                        for (const Feature& maker : document.features()) {
                            const FeatureType* made = registry.find(maker.type);
                            const FeatureState* known = result.state(maker.id);
                            if (made != nullptr && known != nullptr &&
                                tipName(maker, *tip) == ref.name) {
                                found = findTip(maker, *made, known->params, *tip, *looksPtr,
                                                placement);
                                break;
                            }
                        }
                        if (!found) {
                            needHelp(slot, index, ref.kind, HelpReason::notFound,
                                     "the tip is not there");
                            resolvedRefs[slot].push_back({ref.kind, {}, 0});
                            continue;
                        }
                        resolvedRefs[slot].push_back(found->target);
                        if (!(found->ref == ref)) {
                            result.healed.push_back(
                                {feature.id, slot, index, ref, std::move(found->ref)});
                        }
                        continue;
                    }
                    const ResolveOutcome outcome =
                        resolve(ref, *looksPtr, inputBodies[*input]->consumed, placement);
                    if (outcome.state != ResolveOutcome::State::found) {
                        needHelp(slot, index, ref.kind, outcome.reason, outcome.detail,
                                 outcome.consumedBy);
                        resolvedRefs[slot].push_back({ref.kind, {}, 0});
                        continue;
                    }
                    resolvedRefs[slot].push_back({ref.kind, outcome.element, outcome.id});
                    PersistentRef healed = refreshed(ref, *looksPtr, outcome, placement);
                    if (!(healed == ref)) {
                        result.healed.push_back({feature.id, slot, index, ref, std::move(healed)});
                    }
                }
            }
            state.refs = resolvedRefs;
            if (help) {
                fail(std::move(*help), FeatureStatus::warning);
                continue;
            }
        }

        // The place of the step that made an element (for the memory of used-up elements).
        std::map<std::string, Placement> hereCache;
        const PlacementFn placementHere = [&](const std::string& name) {
            const auto known = hereCache.find(name);
            if (known != hereCache.end()) {
                return known->second;
            }
            return hereCache.emplace(name, placementOf(document, registry, result.features, name))
                .first->second;
        };

        // Remembered, or ask the kernel.
        std::string key = cacheKey(feature, *type, state.params, inputBodies, resolvedRefs,
                                   state.sketchMeasures, result.sketches, datum);
        // An embedded file counts with its content: after an undo, or in another project, the same
        // name can stand for another file.
        if (const auto named = feature.texts.find("asset"); named != feature.texts.end()) {
            if (const auto file = document.assets().find(named->second);
                file != document.assets().end() && file->second != nullptr) {
                key += "\x1f@";
                key += std::to_string(cache.fingerprint(file->second));
            }
        }
        const Entry* entry = cache.find(key);
        if (entry != nullptr) {
            ++result.remembered;
        } else {
            std::vector<Output> outputs;
            std::optional<SketchResult> sketch;
            std::optional<FeatureIssue> hint;
            std::vector<DecidedPlace> places;
            std::vector<HandleSpec> handles;
            try {
                geo::Angles turn;
                if (!feature.inputs.empty()) {
                    const auto face = resolvedRefs.find("face");
                    turn = turnOfBody(document, registry, result.features, feature.inputs.front(),
                                      face != resolvedRefs.end() && face->second.size() == 1
                                          ? face->second.front().element
                                          : std::string());
                }
                const ExecuteContext context{kernel, cancel, &document.assets(), sketchSolver,
                                             meshKernel};
                FeatureResult made = type->execute(
                    {feature, state.params, inputs, std::move(producers), resolvedRefs,
                     state.sketchMeasures.empty() ? nullptr : &state.sketchMeasures,
                     &result.sketches, datum, turn},
                    context);
                if (cancel.stop_requested()) {
                    return std::nullopt; // a step that gave up because it was asked to
                }
                if (made.outputs.size() != feature.outputs.size()) {
                    fail(issueOf(FeatureIssueCode::kernelFailed, {},
                                 "the step made " + std::to_string(made.outputs.size()) +
                                     " bodies, expected " +
                                     std::to_string(feature.outputs.size())));
                    continue;
                }
                sketch = std::move(made.sketch);
                hint = std::move(made.hint);
                places = std::move(made.places);
                handles = std::move(made.handles);
                bool violated = false;
                for (FeatureOutput& output : made.outputs) {
                    if (output.isFree()) {
                        // A free-form body has no faces to name and no B-Rep to check; the mesh
                        // kernel only hands out meshes that are closed (ADR-0015).
                        if (!output.solid.empty()) {
                            fail(issueOf(FeatureIssueCode::kernelFailed, {},
                                         "an output holds both a solid and a mesh"));
                            violated = true;
                            break;
                        }
                        outputs.push_back({geo::Solid{}, std::move(output.mesh), {}, {}});
                        continue;
                    }
                    const geo::SolidReport report = kernel.measure(output.solid);
                    if (auto issue = checkNamingContract(output, report)) {
                        fail(std::move(*issue));
                        violated = true;
                        break;
                    }
                    std::vector<ConsumedElement> consumed =
                        consumedBy(feature, *type, output, inputBodies, kernel, placementHere);
                    outputs.push_back({std::move(output.solid), geo::MeshBody{},
                                       std::move(output.faces), std::move(consumed)});
                }
                if (violated) {
                    continue;
                }
            } catch (const geo::GeometryError& error) {
                if (cancel.stop_requested()) {
                    return std::nullopt;
                }
                state.failedPreview = error.preview();
                fail(issueFromKernel(error), error.code() == geo::GeometryErrorCode::placeLost
                                                 ? FeatureStatus::warning
                                                 : FeatureStatus::error);
                continue;
            } catch (const std::exception& error) {
                if (cancel.stop_requested()) {
                    return std::nullopt;
                }
                fail(issueOf(FeatureIssueCode::kernelFailed, {}, error.what()));
                continue;
            }
            entry = &cache.store(key, std::move(outputs), std::move(sketch), std::move(hint),
                                 std::move(places), std::move(handles));
            ++result.executed;
            state.computed = true;
        }

        state.places = entry->places;
        state.handles = entry->handles;
        state.hint = entry->hint ? entry->hint : type->hint(state.params);
        publish(feature, *entry, /*stale=*/false);
        if (inputBodies.empty() && entry->triangles > 0 && entry->outputs.size() == 1) {
            result.meshSources.emplace(key, entry->outputs.front().mesh);
        }
        if (staleInput) {
            // Calculated, but from the last valid result of an earlier step: shown, with a warning.
            state.status = FeatureStatus::warning;
            state.issue = issueOf(FeatureIssueCode::inputFailed);
        } else {
            cache.lastGood_[feature.id] = std::make_shared<const Entry>(*entry);
        }
        result.features.push_back(std::move(state));
    }

    if (cancel.stop_requested()) {
        return std::nullopt;
    }
    return result;
}

std::size_t applyHealedRefs(Document& document, const RecomputeResult& result) {
    std::size_t written = 0;
    for (const HealedRef& healed : result.healed) {
        const Feature* feature = document.findFeature(healed.feature);
        if (feature == nullptr) {
            continue;
        }
        const auto slot = feature->refs.find(healed.slot);
        if (slot == feature->refs.end() || healed.index >= slot->second.size() ||
            !(slot->second[healed.index] == healed.before)) {
            continue; // changed since: the recompute's answer is out of date
        }
        std::vector<PersistentRef> list = slot->second;
        list[healed.index] = healed.after;
        if (document.setFeatureRefs(healed.feature, healed.slot, std::move(list))) {
            ++written;
        }
    }
    // Elements taken over from a body follow it (AP-2.1f): the document keeps the points they last
    // had, so that a step that later cannot find its edge still shows them. Only a sketch that
    // was calculated without a warning counts, and only an element that still has the same link.
    for (const auto& [id, sketch] : result.sketches) {
        const FeatureState* state = result.state(id);
        const Feature* feature = document.findFeature(id);
        if (state == nullptr || state->status != FeatureStatus::ok || feature == nullptr ||
            !feature->sketch) {
            continue;
        }
        for (const SketchElement& followed : sketch.data.elements) {
            const SketchElement* saved = feature->sketch->find(followed.id);
            if (!followed.link || saved == nullptr || saved->link != followed.link ||
                saved->kind != followed.kind || saved->points == followed.points) {
                continue;
            }
            if (document.setSketchPoints(id, followed.id, followed.points)) {
                ++written;
            }
        }
    }
    return written;
}

// --- worker ------------------------------------------------------------------------------

RecomputeEngine::RecomputeEngine(const FeatureRegistry& registry, const geo::GeometryKernel& kernel,
                                 RecomputeObserver observer, const geo::SketchSolver* sketchSolver,
                                 const geo::MeshKernel* meshKernel)
    : registry_(registry), kernel_(kernel), sketchSolver_(sketchSolver), meshKernel_(meshKernel),
      observer_(std::move(observer)), worker_([this] { run(); }) {}

RecomputeEngine::~RecomputeEngine() {
    {
        const std::lock_guard lock(mutex_);
        quit_ = true;
        running_.request_stop(); // a long calculation gives up
    }
    wake_.notify_all();
    worker_.join();
}

void RecomputeEngine::request(Document snapshot, bool draft) {
    {
        const std::lock_guard lock(mutex_);
        pending_ = std::move(snapshot);
        pendingDraft_ = draft;
        if (!draft || !runningDraft_) {
            running_.request_stop(); // whatever runs now is out of date
        }
    }
    wake_.notify_one();
}

std::shared_ptr<const RecomputeResult> RecomputeEngine::latest() const {
    const std::lock_guard lock(mutex_);
    return latest_;
}

void RecomputeEngine::waitIdle() {
    std::unique_lock lock(mutex_);
    idle_.wait(lock, [this] { return !busy_ && !pending_.has_value(); });
}

void RecomputeEngine::run() {
    const auto emit = [this](const RecomputeEvent& event) {
        if (!observer_) {
            return;
        }
        try {
            observer_(event);
        } catch (...) { // a faulty listener must not stop the worker
        }
    };

    for (;;) {
        Document snapshot;
        CancelSource mine;
        bool draft = false;
        {
            std::unique_lock lock(mutex_);
            busy_ = false;
            idle_.notify_all();
            wake_.wait(lock, [this] { return pending_.has_value() || quit_; });
            if (quit_) {
                return;
            }
            snapshot = std::move(*pending_);
            pending_.reset();
            draft = pendingDraft_;
            runningDraft_ = draft;
            running_ = CancelSource();
            mine = running_;
            busy_ = true;
        }

        RecomputeEvent started;
        started.type = RecomputeEventType::started;
        started.revision = snapshot.revision();
        emit(started);

        std::optional<RecomputeResult> result =
            recompute(snapshot, registry_, kernel_, cache_, mine.token(), sketchSolver_,
                      meshKernel_, nullptr, draft);
        if (!result || mine.stop_requested()) {
            RecomputeEvent cancelled;
            cancelled.type = RecomputeEventType::cancelled;
            cancelled.revision = snapshot.revision();
            emit(cancelled);
            continue;
        }

        const auto finished = std::make_shared<const RecomputeResult>(std::move(*result));
        const std::shared_ptr<const RecomputeResult> before = latest();
        for (const FeatureState& state : finished->features) {
            const FeatureState* old = before ? before->state(state.id) : nullptr;
            if (old == nullptr || !sameState(*old, state)) {
                RecomputeEvent changed;
                changed.type = RecomputeEventType::featureStatusChanged;
                changed.revision = finished->revision;
                changed.state = state;
                emit(changed);
            }
        }
        {
            const std::lock_guard lock(mutex_);
            latest_ = finished;
        }
        RecomputeEvent done;
        done.type = RecomputeEventType::finished;
        done.revision = finished->revision;
        done.result = finished;
        emit(done);
    }
}

} // namespace fission::core
