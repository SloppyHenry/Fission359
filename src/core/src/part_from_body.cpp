// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/part_from_body.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <set>
#include <utility>

#include "fission/core/datum_ref.h"
#include "fission/core/loft_sections.h"
#include "fission/geo/error.h"
#include "fission/geo/rotation.h"

namespace fission::core {

namespace {

using geo::Point3d;

constexpr double kFlat = 1e-7;  ///< How far a normal may be off.
constexpr double kPlace = 1e-3; ///< How far the docking point may be off (mm).

std::string exact(double value) {
    char buffer[40];
    std::snprintf(buffer, sizeof buffer, "%.12g", std::round(value * 1e9) / 1e9 + 0.0);
    std::string text = buffer;
    std::ranges::replace(text, ',', '.'); // whatever the locale says
    return text == "-0" ? "0" : text;
}

/// The numbers of the steps a name speaks of: 3 and 5 for "edge[F3/box/top|F5/box/left]".
std::vector<int> numbersIn(const std::string& name) {
    std::vector<int> numbers;
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (name[i] != 'F' || (i > 0 && name[i - 1] != '[' && name[i - 1] != '|')) {
            continue;
        }
        int number = 0;
        std::size_t end = i + 1;
        while (end < name.size() && end - i < 9 && name[end] >= '0' && name[end] <= '9') {
            number = number * 10 + (name[end++] - '0');
        }
        if (end > i + 1 && end < name.size() && name[end] == '/') {
            numbers.push_back(number);
        }
    }
    return numbers;
}

const Feature* makerOf(const Document& document, const BodyId& body) {
    const Body* found = document.findBody(body);
    return found == nullptr ? nullptr : document.findFeature(found->createdBy);
}

std::string word(const Feature& step, const char* name) {
    const auto found = step.texts.find(name);
    return found == step.texts.end() ? std::string() : found->second;
}

struct Closure {
    PartProblem problem = PartProblem::none;
    FeatureId step;
    std::vector<const Feature*> steps; ///< In the order of the recipe.

    bool has(const FeatureId& id) const {
        return std::ranges::any_of(steps, [&](const Feature* other) { return other->id == id; });
    }
};

/// The steps `body` comes from, or why it cannot stand alone.
Closure closureOf(const Document& document, const FeatureRegistry& registry, const BodyId& body) {
    Closure closure;
    const Feature* last = makerOf(document, body);
    if (last == nullptr) {
        closure.problem = PartProblem::notABody;
        return closure;
    }
    std::set<FeatureId> wanted;
    std::vector<const Feature*> open{last};
    while (!open.empty()) {
        const Feature* step = open.back();
        open.pop_back();
        if (step == nullptr || !wanted.insert(step->id).second) {
            continue;
        }
        for (const BodyId& input : step->inputs) {
            open.push_back(makerOf(document, input));
        }
        for (const char* name : {"sketch", "path"}) {
            open.push_back(document.findFeature(FeatureId{word(*step, name)}));
        }
        if (const auto sections = decodeLoftSections(word(*step, "sections"))) {
            for (const LoftSection& section : *sections) {
                open.push_back(document.findFeature(section.sketch));
            }
        }
    }
    std::set<int> numbers;
    for (const Feature& step : document.features()) {
        if (wanted.contains(step.id)) {
            closure.steps.push_back(&step);
            numbers.insert(step.number);
        }
    }
    const auto refuse = [&](PartProblem problem, const Feature& step) {
        closure.problem = problem;
        closure.step = step.id;
        return closure;
    };
    for (const Feature* step : closure.steps) {
        const FeatureType* type = registry.find(step->type);
        for (const auto& [slot, refs] : step->refs) {
            for (std::size_t i = 0; i < refs.size(); ++i) {
                if (type != nullptr && slot != kDatumSlot && !type->refInput(*step, slot, i)) {
                    continue; // nobody uses it (any more)
                }
                for (const int number : numbersIn(refs[i].name)) {
                    if (numbers.contains(number)) {
                        continue;
                    }
                    const auto named =
                        std::ranges::find(document.features(), number, &Feature::number);
                    const bool helper = slot == kDatumSlot || (named != document.features().end() &&
                                                               named->type.starts_with("helper"));
                    return refuse(helper ? PartProblem::helperPlane : PartProblem::onOtherBody,
                                  *step);
                }
            }
        }
    }
    // Every other body has to be used up inside: whatever is only looked at stands outside.
    for (const Feature* step : closure.steps) {
        for (const BodyId& made : step->outputs) {
            if (made == body) {
                continue;
            }
            const Feature* looks = nullptr;
            bool used = false;
            for (const Feature* other : closure.steps) {
                const auto at = std::ranges::find(other->inputs, made);
                if (at == other->inputs.end()) {
                    continue;
                }
                if (other->sketch || (other->type == kDockType && at != other->inputs.begin())) {
                    looks = other;
                } else {
                    used = true;
                }
            }
            if (!used) {
                return refuse(looks == nullptr ? PartProblem::severalBodies
                              : looks->sketch  ? PartProblem::sketchOnOther
                                               : PartProblem::onOtherBody,
                              looks == nullptr ? *step : *looks);
            }
        }
    }
    return closure;
}

geo::Bounds boundsOf(const PartTools& tools, const BodyResult& body) {
    if (!body.isFree()) {
        return tools.kernel.exactBounds(body.solid);
    }
    return tools.meshes != nullptr ? tools.meshes->bounds(body.mesh) : geo::Bounds{};
}

double volumeOf(const PartTools& tools, const BodyResult& body) {
    if (!body.isFree()) {
        return tools.kernel.measure(body.solid).volume;
    }
    return tools.meshes != nullptr ? tools.meshes->report(body.mesh).volume : 0.0;
}

/// The step that is not calculated without a problem, among those of the closure.
const Feature* brokenStep(const Closure& closure, const RecomputeResult& result) {
    for (const Feature* step : closure.steps) {
        const FeatureState* state = result.state(step->id);
        if (state == nullptr || state->status != FeatureStatus::ok || state->stale) {
            return step;
        }
    }
    return nullptr;
}

/// A hole that goes all the way through is made longer by the step that cuts with it, as long as it
/// is a hole of the document. In a part it is an ordinary body, so its step makes it long.
bool cutsThrough(const Document& document, const FeatureRegistry& registry,
                 const RecomputeResult& result, const Closure& closure, const Feature& step) {
    const FeatureType* type = registry.find(step.type);
    const FeatureState* state = result.state(step.id);
    if (type == nullptr || state == nullptr || !type->throughParams(state->params, 1.0)) {
        return false;
    }
    return std::ranges::any_of(closure.steps, [&](const Feature* cut) {
        return cut->type == "combine" && word(*cut, "auto") == "yes" &&
               word(*cut, "mode") == "subtract" &&
               std::any_of(cut->inputs.begin() + 1, cut->inputs.end(), [&](const BodyId& tool) {
                   const Feature* maker = makerOf(document, tool);
                   return maker != nullptr && maker->id == step.id;
               });
    });
}

bool isLiteral(const std::string& expression) {
    const auto parsed = Expression::parse(expression);
    return parsed.ok() && parsed.value().references().empty();
}

/// The measures the formulas of the steps use, directly or through others (folded names).
std::set<std::string> usedMeasures(const Document& document, const Closure& closure) {
    std::set<std::string> used;
    std::vector<std::string> open;
    const auto note = [&](const std::string& expression) {
        const auto parsed = Expression::parse(expression);
        if (!parsed) {
            return;
        }
        for (const NameReference& reference : parsed.value().references()) {
            const std::string name = foldMeasureName(reference.name);
            if (used.insert(name).second) {
                open.push_back(name);
            }
        }
    };
    for (const Feature* step : closure.steps) {
        for (const auto& [name, value] : step->params) {
            note(value.expression);
        }
        if (step->sketch) {
            for (const SketchMeasure& measure : step->sketch->measures) {
                note(measure.value.expression);
            }
        }
    }
    while (!open.empty()) {
        const std::string name = open.back();
        open.pop_back();
        if (const Parameter* parameter = document.findParameter(name)) {
            note(parameter->expression);
        } else {
            for (const Parameter& other : document.parameters()) {
                if (foldMeasureName(other.name) == name) {
                    note(other.expression);
                }
            }
        }
    }
    return used;
}

/// The body's own document: only its steps, counting in millimetres.
Document standalone(const Document& document, const FeatureRegistry& registry,
                    const RecomputeResult& result, const PartTools& tools, const Closure& closure,
                    const BodyId& body) {
    DocumentParts parts;
    const std::set<std::string> used = usedMeasures(document, closure);
    const MeasureLookup lookup = result.measures.lookup();
    const double unit = document.settings().defaultUnitMillimetres;
    const auto inMillimetres = [&](const std::string& expression, QuantityKind kind) {
        return unit == 1.0 ? expression : withUnitsWritten(expression, {kind, unit, lookup});
    };
    for (Parameter parameter : document.parameters()) {
        if (used.contains(foldMeasureName(parameter.name))) {
            parameter.expression = inMillimetres(parameter.expression, parameter.kind);
            parts.parameters.push_back(std::move(parameter));
        }
    }
    double reach = 0.0;
    for (const Feature* step : closure.steps) {
        for (const BodyId& made : step->outputs) {
            if (const auto found = result.bodies.find(made); found != result.bodies.end()) {
                reach = std::max(reach, boundsOf(tools, found->second).diagonal());
            }
        }
    }
    reach = std::ceil(4.0 * reach); // enough at double the size too
    std::set<std::string> files;
    for (const Feature* original : closure.steps) {
        Feature step = *original;
        for (auto& [name, value] : step.params) {
            value.expression = inMillimetres(value.expression, value.kind);
        }
        if (step.sketch) {
            for (SketchMeasure& measure : step.sketch->measures) {
                measure.value.expression = inMillimetres(
                    measure.value.expression,
                    measure.kind == "angle" ? QuantityKind::angle : QuantityKind::length);
            }
        }
        if (cutsThrough(document, registry, result, closure, step)) {
            const ResolvedParams& now = result.state(step.id)->params;
            const auto longer = registry.find(step.type)->throughParams(now, reach);
            for (const auto& [name, value] : *longer) {
                const double more = value.value - now.at(name).value;
                if (more != 0.0) {
                    std::string& text = step.params.at(name).expression;
                    text = "(" + text + ") + (" + exact(more) + ")";
                }
            }
        }
        if (step.type == "combine") {
            for (const char* name : {"auto", "keepTools"}) {
                if (const auto found = step.texts.find(name); found != step.texts.end()) {
                    found->second = "no";
                }
            }
        }
        if (const std::string file = word(step, "asset"); !file.empty()) {
            files.insert(file);
        }
        for (const BodyId& made : step.outputs) {
            Body copy = *document.findBody(made);
            copy.hole = false;
            copy.visible = true;
            copy.cutExceptions.clear();
            if (made == body) {
                copy.name.clear();
            }
            parts.bodies.push_back(std::move(copy));
        }
        parts.lastFeatureNumber = std::max(parts.lastFeatureNumber, step.number);
        parts.features.push_back(std::move(step));
    }
    for (const auto& [name, content] : document.assets()) {
        if (files.contains(name)) {
            parts.assets[name] = content;
        }
    }
    return Document::fromParts(std::move(parts));
}

/// Where a body would be docked.
struct Side {
    Point3d at;
    Point3d out;
    std::optional<Point3d> edge;
};

std::optional<Side> sideOf(const PartTools& tools, const BodyResult& body,
                           const std::string& name) {
    if (name.empty()) {
        const geo::Bounds box = boundsOf(tools, body);
        return Side{{(box.min.x + box.max.x) / 2.0, (box.min.y + box.max.y) / 2.0, box.min.z},
                    {0.0, 0.0, -1.0},
                    std::nullopt};
    }
    const auto found = std::ranges::find(body.faces, name, &BodyFace::name);
    if (found == body.faces.end() || body.isFree()) {
        return std::nullopt;
    }
    try {
        const geo::FlatFace face = tools.kernel.flatFace(body.solid, found->faceId);
        return Side{face.centre, face.normal, face.longestEdge};
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

bool near(const Point3d& a, const Point3d& b, double tolerance) {
    return std::abs(a.x - b.x) < tolerance && std::abs(a.y - b.y) < tolerance &&
           std::abs(a.z - b.z) < tolerance;
}

/// The turn after which the side looks down.
geo::Angles turnFor(const Side& side) {
    if (near(side.out, {0.0, 0.0, -1.0}, kFlat)) {
        return {};
    }
    const Point3d u = planeOnFace(side.at, side.out, side.edge).uAxis();
    const Point3d up{-side.out.x, -side.out.y, -side.out.z};
    const Point3d w{up.y * u.z - up.z * u.y, up.z * u.x - up.x * u.z, up.x * u.y - up.y * u.x};
    geo::Matrix3 turn;
    turn.m = {{{u.x, u.y, u.z}, {w.x, w.y, w.z}, {up.x, up.y, up.z}}};
    return geo::anglesOf(turn);
}

class Maker {
public:
    Maker(const Document& document, const PartTools& tools, const PartWish& wish,
          CancelToken cancel)
        : document_(document), tools_(tools), wish_(wish), cancel_(std::move(cancel)) {}

    PartMaking run() {
        if (!prepare()) {
            return std::move(out_);
        }
        for (const PartWish::Release& release : wish_.release) {
            released_.push_back({release, release.size.range, {}, {}});
        }
        if (!build() || !slopes() || !build()) {
            return std::move(out_);
        }
        for (Released& entry : released_) {
            for (const bool upper : {false, true}) {
                shrink(entry, upper);
                if (cancel_.stop_requested()) {
                    return stop(PartProblem::cancelled);
                }
            }
        }
        std::erase_if(released_, [&](const Released& entry) {
            if (!(entry.range.min < entry.range.max)) {
                out_.dropped.push_back(entry.wish.name);
                return true;
            }
            return false;
        });
        // Two measures together may move the side in a way one alone does not.
        while (build() && !released_.empty() && !(standsAt(true) && standsAt(false))) {
            out_.dropped.push_back(released_.back().wish.name);
            released_.pop_back();
        }
        if (cancel_.stop_requested()) {
            return stop(PartProblem::cancelled);
        }
        if (out_.problem != PartProblem::none) {
            return std::move(out_);
        }
        for (const Released& entry : released_) {
            const SliderRange& asked = entry.wish.size.range;
            if (entry.range.min > asked.min || entry.range.max < asked.max) {
                out_.narrowed.push_back(entry.wish.name);
            }
        }
        finish();
        return std::move(out_);
    }

private:
    struct Released {
        PartWish::Release wish;
        SliderRange range;
        Point3d slope;    ///< How the docking point moves with the measure.
        std::string name; ///< In the document of the part.
    };

    PartMaking stop(PartProblem problem, FeatureId step = {}) {
        out_ = {};
        out_.problem = problem;
        out_.step = std::move(step);
        return std::move(out_);
    }
    bool refuse(PartProblem problem, FeatureId step = {}) {
        out_.problem = problem;
        out_.step = std::move(step);
        return false;
    }

    std::optional<RecomputeResult> calculate(const Document& document) {
        return recompute(document, tools_.registry, tools_.kernel, cache_, cancel_, tools_.solver,
                         tools_.meshes);
    }

    bool prepare() {
        const Closure closure = closureOf(document_, tools_.registry, wish_.body);
        if (closure.problem != PartProblem::none) {
            return refuse(closure.problem, closure.step);
        }
        std::set<FeatureId> others; // they do not matter here
        for (const Feature& step : document_.features()) {
            if (!closure.has(step.id)) {
                others.insert(step.id);
            }
        }
        RecomputeCache cache; // the ids are the same in both documents, the steps may not be
        const auto before = recompute(document_, tools_.registry, tools_.kernel, cache, cancel_,
                                      tools_.solver, tools_.meshes, &others);
        if (!before) {
            return refuse(PartProblem::cancelled);
        }
        if (const Feature* broken = brokenStep(closure, *before)) {
            return refuse(PartProblem::broken, broken->id);
        }
        plain_ = standalone(document_, tools_.registry, *before, tools_, closure, wish_.body);
        const auto alone = calculate(plain_);
        if (!alone) {
            return refuse(PartProblem::cancelled);
        }
        const auto was = before->bodies.find(wish_.body);
        const auto is = alone->bodies.find(wish_.body);
        if (was == before->bodies.end() || is == alone->bodies.end() || !sound(*alone, plain_)) {
            return refuse(PartProblem::notTheSame);
        }
        const double volume = volumeOf(tools_, was->second);
        const geo::Bounds boxWas = boundsOf(tools_, was->second);
        const geo::Bounds boxIs = boundsOf(tools_, is->second);
        if (!(volume > 0.0) || std::abs(volumeOf(tools_, is->second) - volume) > 1e-5 * volume ||
            !near(boxWas.min, boxIs.min, kPlace) || !near(boxWas.max, boxIs.max, kPlace)) {
            return refuse(PartProblem::notTheSame);
        }
        const auto side = sideOf(tools_, is->second, wish_.side);
        if (!side) {
            return refuse(PartProblem::sideNotFlat);
        }
        side_ = *side;
        turn_ = turnFor(*side);
        return true;
    }

    static bool sound(const RecomputeResult& result, const Document& document) {
        return std::ranges::all_of(document.features(), [&](const Feature& step) {
            const FeatureState* state = result.state(step.id);
            return state != nullptr && state->status == FeatureStatus::ok && !state->stale;
        });
    }

    /// The document of the part with everything that is released now.
    bool build() {
        made_ = plain_;
        for (Released& entry : released_) {
            const PartSize& size = entry.wish.size;
            if (!size.measure.empty()) {
                const Parameter* parameter = made_.findParameter(size.measure);
                if (parameter == nullptr) {
                    return refuse(PartProblem::notTheSame);
                }
                entry.name = parameter->name;
                continue;
            }
            const Feature* step = made_.findFeature(size.step);
            if (step == nullptr || !step->params.contains(size.value)) {
                return refuse(PartProblem::notTheSame);
            }
            entry.name = freeMeasureName(
                made_, isValidMeasureName(entry.wish.name) ? entry.wish.name : size.value);
            const Value value = step->params.at(size.value);
            made_.addParameter({entry.name, value.expression, value.kind, ""});
            made_.setFeatureValue(size.step, size.value, entry.name);
        }
        body_ = wish_.body;
        const Point3d nothing;
        const bool stands = turn_.isZero() && near(side_.at, nothing, 1e-9) &&
                            std::ranges::all_of(released_, [&](const Released& entry) {
                                return near(entry.slope, nothing, 1e-9);
                            });
        if (stands) {
            return true;
        }
        const FeatureType* type = tools_.registry.find("place");
        if (type == nullptr) {
            return refuse(PartProblem::notTheSame);
        }
        FeatureDraft draft = defaultDraft(*type);
        draft.inputs = {wish_.body};
        const auto put = [&](const char* way, const char* anchor, double Point3d::* axis) {
            std::string text = exact(side_.at.*axis);
            for (const Released& entry : released_) {
                const double slope = entry.slope.*axis;
                if (std::abs(slope) < 1e-9) {
                    continue;
                }
                const bool angle = entry.wish.size.kind == QuantityKind::angle;
                text += " + (" + exact(slope) + ") * (" + entry.name + " - (" +
                        exact(entry.wish.size.now) + "))" + (angle ? " / 1 deg" : "");
            }
            const bool number = isLiteral(text) && text.find(' ') == std::string::npos;
            draft.params.at(way).expression = number ? exact(-(side_.at.*axis)) : "-(" + text + ")";
            if (!turn_.isZero()) {
                draft.params.at(anchor).expression = text;
            }
        };
        put("x", "anchorX", &Point3d::x);
        put("y", "anchorY", &Point3d::y);
        put("z", "anchorZ", &Point3d::z);
        draft.params.at("rotX").expression = exact(turn_.x);
        draft.params.at("rotY").expression = exact(turn_.y);
        draft.params.at("rotZ").expression = exact(turn_.z);
        draft.newBodies = 1;
        const Color color = made_.findBody(wish_.body)->color;
        const std::vector<FaceColor> faces = made_.findBody(wish_.body)->faceColors;
        const auto placed = made_.addFeature(std::move(draft));
        if (!placed) {
            return refuse(PartProblem::notTheSame);
        }
        body_ = made_.findFeature(*placed)->outputs.front();
        made_.setBodyColor(body_, color);
        for (const FaceColor& face : faces) {
            made_.setFaceColor(body_, face.face, face.color);
        }
        return true;
    }

    /// The side with some measures at other values; nullopt when the body does not come out well.
    std::optional<Side> sideWith(const std::vector<std::pair<std::string, double>>& values) {
        Document trial = made_;
        for (const auto& [name, value] : values) {
            trial.setParameterExpression(name, exact(value));
        }
        const auto result = calculate(trial);
        if (!result || !sound(*result, trial)) {
            return std::nullopt;
        }
        const auto body = result->bodies.find(body_);
        if (body == result->bodies.end() || !(volumeOf(tools_, body->second) > 0.0)) {
            return std::nullopt;
        }
        last_ = body->second;
        return sideOf(tools_, body->second, wish_.side);
    }

    /// How the docking point moves with each measure, taken from a small change of it.
    bool slopes() {
        // Calculated without a step at the end: the side as the body has it.
        const geo::Angles turn = std::exchange(turn_, geo::Angles{});
        const Point3d at = std::exchange(side_.at, Point3d{});
        const bool built = build();
        for (Released& entry : released_) {
            const double now = entry.wish.size.now;
            for (const double sign : {1.0, -1.0}) {
                const double other = now + sign * entry.wish.size.range.step;
                const auto side = sideWith({{entry.name, other}});
                if (side) {
                    const double way = other - now;
                    entry.slope = {(side->at.x - at.x) / way, (side->at.y - at.y) / way,
                                   (side->at.z - at.z) / way};
                    break;
                }
            }
        }
        turn_ = turn;
        side_.at = at;
        return built;
    }

    bool works(const std::vector<std::pair<std::string, double>>& values) {
        const auto side = sideWith(values);
        return side && near(side->at, {}, kPlace) && near(side->out, {0.0, 0.0, -1.0}, 1e-6);
    }

    /// Moves one end of a range towards the value of now until the body comes out well there.
    void shrink(Released& entry, bool upper) {
        SliderRange& range = entry.range;
        double& end = upper ? range.max : range.min;
        const double now = entry.wish.size.now;
        if (upper ? end <= now : end >= now) {
            end = now;
            return;
        }
        if (works({{entry.name, end}})) {
            return;
        }
        // Between a value that works and one that does not, in steps of the range from its end.
        const double way = upper ? -range.step : range.step;
        int bad = 0;
        int good = static_cast<int>(std::floor(std::min(std::abs(now - end) / range.step, 1e6)));
        if (good == 0 || !works({{entry.name, end + way * good}})) {
            end = now;
            return;
        }
        while (good - bad > 1 && !cancel_.stop_requested()) {
            const int middle = bad + (good - bad) / 2;
            (works({{entry.name, end + way * middle}}) ? good : bad) = middle;
        }
        end = std::round((end + way * good) * 1e9) / 1e9;
    }

    /// With all measures at one end. A body that does not come out then says so by itself; one
    /// that stands wrong would not.
    bool standsAt(bool upper) {
        std::vector<std::pair<std::string, double>> values;
        for (const Released& entry : released_) {
            values.emplace_back(entry.name, upper ? entry.range.max : entry.range.min);
        }
        const auto side = sideWith(values);
        return !side || (near(side->at, {}, kPlace) && near(side->out, {0.0, 0.0, -1.0}, 1e-6));
    }

    void finish() {
        Part part;
        part.info = wish_.info;
        part.info.measures.clear();
        for (const Released& entry : released_) {
            const Parameter* parameter = made_.findParameter(entry.name);
            PartMeasure measure;
            measure.name = entry.name;
            measure.label = {{wish_.language, entry.wish.name}};
            if (!parameter->comment.empty()) {
                measure.comment = {{wish_.language, parameter->comment}};
            }
            measure.range = entry.range;
            part.info.measures.push_back(std::move(measure));
        }
        part.info.docks = {{{PartDock::On::face, PartDock::On::edge}, {}, "middle"}};
        part.document = std::move(made_);
        if (!partIsUsable(part) || !works(part.document)) {
            stopWith(PartProblem::notTheSame);
            return;
        }
        out_.part = std::move(part);
        out_.body = std::move(last_);
    }
    void stopWith(PartProblem problem) {
        out_ = {};
        out_.problem = problem;
    }
    /// The finished part once more, as it will be saved.
    bool works(const Document& document) {
        made_ = document;
        return works(std::vector<std::pair<std::string, double>>{});
    }

    const Document& document_;
    const PartTools& tools_;
    const PartWish& wish_;
    CancelToken cancel_;
    RecomputeCache cache_;
    Document plain_; ///< The steps of the body, nothing released.
    Document made_;
    BodyId body_; ///< The body of `made_`.
    std::optional<BodyResult> last_;
    Side side_;
    geo::Angles turn_;
    std::vector<Released> released_;
    PartMaking out_;
};

} // namespace

SliderRange suggestedRange(double value, QuantityKind kind) {
    double step = 1.0;
    if (kind != QuantityKind::plain || value != std::round(value)) {
        // 0.1, 0.2, 0.5, 1, 2, 5, ... about a twentieth of the value.
        const double wanted = std::max(value / 20.0, 0.05);
        const double tens = std::pow(10.0, std::floor(std::log10(wanted) + 1e-9));
        step = tens;
        for (const double times : {1.0, 2.0, 5.0, 10.0}) {
            if (tens * times <= wanted * (1.0 + 1e-9)) {
                step = tens * times;
            }
        }
        step = std::max(step, 0.05);
    }
    const auto tidy = [](double number) { return std::round(number * 1e6) / 1e6; };
    SliderRange range{tidy(std::ceil(value / 2.0 / step - 1e-9) * step),
                      tidy(std::floor(value * 2.0 / step + 1e-9) * step), tidy(step)};
    if (!(range.max > range.min)) {
        range.max = tidy(range.min + step);
    }
    return range;
}

std::optional<std::string> flatSide(const geo::GeometryKernel& kernel, const BodyResult& body,
                                    std::uint32_t number) {
    const auto found = std::ranges::find(body.faces, number, &BodyFace::faceId);
    if (body.isFree() || found == body.faces.end()) {
        return std::nullopt;
    }
    try {
        kernel.flatFace(body.solid, number);
        return found->name;
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

PartOutlook partOutlook(const Document& document, const FeatureRegistry& registry,
                        const geo::GeometryKernel& kernel, const RecomputeResult& result,
                        const BodyId& body) {
    PartOutlook out;
    const Closure closure = closureOf(document, registry, body);
    const auto made = result.bodies.find(body);
    out.problem = closure.problem;
    out.step = closure.step;
    if (out.problem != PartProblem::none) {
        return out;
    }
    if (const Feature* broken = brokenStep(closure, result);
        broken || made == result.bodies.end()) {
        out.problem = PartProblem::broken;
        out.step = broken != nullptr ? broken->id : FeatureId{};
        return out;
    }
    out.hole = document.findBody(body)->hole;
    out.free = made->second.isFree();
    if (!out.free) {
        const geo::BodySignatures looks = kernel.signatures(made->second.solid);
        const double floor = kernel.exactBounds(made->second.solid).min.z;
        std::vector<std::uint32_t> standing;
        for (const geo::ElementSignature& face : looks.faces) {
            if (face.shape == geo::SignatureShape::plane && face.direction.z < -1.0 + kFlat &&
                std::abs(face.centroid.z - floor) < kPlace) {
                standing.push_back(face.id);
            }
        }
        if (standing.size() == 1) {
            out.underside = flatSide(kernel, made->second, standing.front()).value_or("");
        }
    }
    const std::set<std::string> used = usedMeasures(document, closure);
    for (const Parameter& parameter : document.parameters()) {
        const MeasureResult* known = result.measures.find(parameter.name);
        if (!used.contains(foldMeasureName(parameter.name)) || known == nullptr || !known->value ||
            !isLiteral(parameter.expression)) {
            continue; // a measure worked out from others follows them
        }
        PartSize size;
        size.measure = parameter.name;
        size.kind = parameter.kind;
        size.now = known->value->value;
        if (parameter.slider) {
            size.range = *parameter.slider;
            size.range.min = std::min(size.range.min, size.now);
            size.range.max = std::max(size.range.max, size.now);
        } else if (size.now > 0.0) {
            size.range = suggestedRange(size.now, size.kind);
        } else {
            continue;
        }
        out.sizes.push_back(std::move(size));
    }
    for (const Feature* step : closure.steps) {
        const FeatureType* type = registry.find(step->type);
        const FeatureState* state = result.state(step->id);
        if (type == nullptr || state == nullptr) {
            continue;
        }
        const bool through = cutsThrough(document, registry, result, closure, *step);
        std::set<std::string> seen;
        for (const HandleSpec& handle : type->handles(state->params)) {
            const auto value = step->params.find(handle.parameter);
            const auto now = state->params.find(handle.parameter);
            if (handle.role != HandleRole::size || value == step->params.end() ||
                now == state->params.end() || !(now->second.value > 0.0) ||
                !isLiteral(value->second.expression) || (through && handle.parameter == "height") ||
                !seen.insert(handle.parameter).second) {
                continue;
            }
            PartSize size;
            size.step = step->id;
            size.value = handle.parameter;
            size.kind = value->second.kind;
            size.now = now->second.value;
            size.range = suggestedRange(size.now, size.kind);
            out.sizes.push_back(std::move(size));
        }
    }
    return out;
}

PartMaking makePart(const Document& document, const PartTools& tools, const PartWish& wish,
                    CancelToken cancel) {
    return Maker(document, tools, wish, std::move(cancel)).run();
}

} // namespace fission::core
