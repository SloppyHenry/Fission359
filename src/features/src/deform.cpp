// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "deform" (AP-4.3): twists, bends, tapers, waves, roughens or rounds one body, makes it
// low-poly, or distorts it. The result is always a new free-form body (ADR-0015); the body it is
// made from stays exact and can be changed in its own steps.

#include "fission/features/deform.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>

#include "fission/features/builtin.h"
#include "fission/geo/deform.h"
#include "fission/geo/error.h"
#include "fission/geo/low_poly.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr const char* kKind = "derived.kind";
constexpr const char* kPerLength = "derived.perLength";

constexpr std::array<std::pair<const char*, DeformKind>, 8> kWords{
    {{"twist", DeformKind::twist},
     {"bend", DeformKind::bend},
     {"taper", DeformKind::taper},
     {"waves", DeformKind::waves},
     {"bumps", DeformKind::bumps},
     {"sphere", DeformKind::sphere},
     {"lowPoly", DeformKind::lowPoly},
     {"distort", DeformKind::distort}}};

geo::Point3d cross(const geo::Point3d& a, const geo::Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

geo::GeometryError rejected(const char* what, const char* subject) {
    return {geo::GeometryErrorCode::invalidInput, std::string("deform: ") + what, subject};
}

class DeformType final : public FeatureType {
public:
    std::string_view id() const override { return "deform"; }
    int version() const override { return 1; }
    bool acceptsFreeBodies() const override { return true; }
    bool draftable() const override { return true; }

    std::vector<ParamSpec> parameters() const override {
        return {{"twist", QuantityKind::angle, "90"},
                {"twistRate", QuantityKind::plain, "1.5"}, // degrees for each mm
                {"bend", QuantityKind::angle, "45"},
                {"bendWay", QuantityKind::angle, "0"},
                {"bendFrom", QuantityKind::plain, "0"}, // percent of the length
                {"bendTo", QuantityKind::plain, "100"},
                {"taper", QuantityKind::plain, "50"}, // percent of the width
                {"waveHeight", QuantityKind::length, "1"},
                {"waveLength", QuantityKind::length, "10"},
                {"bumpHeight", QuantityKind::length, "1"},
                {"bumpSize", QuantityKind::length, "8"},
                {"seed", QuantityKind::plain, "1"},
                {"roundness", QuantityKind::plain, "50"}, // percent
                {"facets", QuantityKind::plain, "60"},
                {"stretchX", QuantityKind::plain, "100"}, // percent
                {"stretchY", QuantityKind::plain, "100"},
                {"stretchZ", QuantityKind::plain, "100"},
                {"pointSpacing", QuantityKind::length, "0.2", true}};
    }

    std::vector<TextFieldSpec> texts() const override {
        return {{"kind", "twist"}, {"axis", "z"}, {"sketch", ""}, {"twistBy", "total"}};
    }

    std::optional<FeatureId> readsSketch(const Feature& feature) const override {
        const std::string sketch = textOf(feature, "sketch", "");
        if (sketch.empty() || !textOf(feature, "axis", "z").starts_with("line:")) {
            return std::nullopt;
        }
        return FeatureId{sketch};
    }

    void addDerived(const Feature& feature, const AssetMap& assets,
                    ResolvedParams& params) const override {
        (void)assets;
        const auto put = [&params](const char* name, double value) {
            params[name] = Quantity{value, dimensionOf(QuantityKind::plain)};
        };
        if (const auto kind = parseDeformKind(textOf(feature, "kind", "twist"))) {
            put(kKind, static_cast<double>(*kind));
        }
        put(kPerLength, textOf(feature, "twistBy", "total") == "perLength" ? 1.0 : 0.0);
    }

    // Only the values of the kind that is chosen count: the others wait for their turn.
    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        const auto within = [&](const char* name, double low,
                                double high) -> std::optional<FeatureIssue> {
            const double value = valueOf(params, name);
            if (std::isfinite(value) && value >= low && value <= high) {
                return std::nullopt;
            }
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = name;
            issue.numbers["lowest"] = low;
            issue.numbers["highest"] = high;
            return issue;
        };
        const auto whole = [&](const char* name, double low, double high) {
            auto issue = within(name, low, high);
            const double value = valueOf(params, name);
            if (!issue && std::floor(value) != value) {
                issue = within(name, value + 1.0, value - 1.0); // never fits
                issue->numbers["lowest"] = low;
                issue->numbers["highest"] = high;
            }
            return issue;
        };
        const auto first = [](std::initializer_list<std::optional<FeatureIssue>> all) {
            for (const auto& issue : all) {
                if (issue) {
                    return issue;
                }
            }
            return std::optional<FeatureIssue>();
        };
        if (auto issue = requirePositive(params, {"pointSpacing"})) {
            return issue;
        }
        const auto kind = params.find(kKind);
        if (kind == params.end()) {
            return std::nullopt; // `execute` says that the word is not known
        }
        switch (static_cast<DeformKind>(static_cast<int>(kind->second.value))) {
        case DeformKind::twist:
            return valueOf(params, kPerLength) > 0.5
                       ? within("twistRate", -kLargestTwist, kLargestTwist)
                       : within("twist", -kLargestTwist, kLargestTwist);
        case DeformKind::bend:
            return first({within("bend", -360.0, 360.0), within("bendWay", -360.0, 360.0),
                          within("bendFrom", 0.0, 99.0),
                          within("bendTo", valueOf(params, "bendFrom") + 1.0, 100.0)});
        case DeformKind::taper:
            return within("taper", 1.0, 1000.0);
        case DeformKind::waves:
            return first({within("waveHeight", 0.0, 1000.0), within("waveLength", 0.5, 1e5)});
        case DeformKind::bumps:
            return first({within("bumpHeight", 0.0, 1000.0), within("bumpSize", 0.5, 1e5),
                          whole("seed", 0.0, 99999.0)});
        case DeformKind::sphere:
            return within("roundness", 0.0, 100.0);
        case DeformKind::lowPoly:
            return whole("facets", 4.0, 500.0);
        case DeformKind::distort:
            return first({within("stretchX", 1.0, 1000.0), within("stretchY", 1.0, 1000.0),
                          within("stretchZ", 1.0, 1000.0)});
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const auto kindFound = input.params.find(kKind);
        if (input.inputs.size() != 1 || input.feature.outputs.size() != 1 ||
            kindFound == input.params.end()) {
            throw rejected("needs one body and a known kind", "kind");
        }
        if (context.meshKernel == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "deform: there is no mesh kernel");
        }
        const geo::MeshKernel& meshes = *context.meshKernel;
        const auto kind = static_cast<DeformKind>(static_cast<int>(kindFound->second.value));
        const FeatureOutput& body = input.inputs.front();
        const geo::Bounds box =
            body.isFree() ? meshes.bounds(body.mesh) : context.kernel.exactBounds(body.solid);
        const geo::StopAsked stop = [cancel = context.cancel] { return cancel.stop_requested(); };
        geo::TriangleSoup soup = meshes.triangles(
            body.isFree() ? body.mesh : geo::meshOfSolid(context.kernel, meshes, body.solid));

        FeatureResult result;
        geo::TriangleSoup made = kind == DeformKind::lowPoly
                                     ? simplified(input, soup, stop, result.hint)
                                     : moved(input, std::move(soup), kind, box, stop, result.hint);
        if (made.indices.empty()) { // asked to stop: the recompute drops the error
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure, "deform: stopped");
        }
        FeatureOutput output;
        output.body = input.feature.outputs.front();
        output.mesh = meshes.fromTriangles(made);
        result.outputs.push_back(std::move(output));
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        const auto found = params.find(kKind);
        const auto kind = found == params.end()
                              ? DeformKind::twist
                              : static_cast<DeformKind>(static_cast<int>(found->second.value));
        const auto all = [&](std::initializer_list<const char*> names) {
            Description made{"deform", {}};
            for (const char* name : names) {
                made.values.push_back(params.at(name));
            }
            return made;
        };
        switch (kind) {
        case DeformKind::twist:
            return all({params.contains(kPerLength) && valueOf(params, kPerLength) > 0.5
                            ? "twistRate"
                            : "twist"});
        case DeformKind::bend:
            return all({"bend"});
        case DeformKind::taper:
            return all({"taper"});
        case DeformKind::waves:
            return all({"waveHeight", "waveLength"});
        case DeformKind::bumps:
            return all({"bumpHeight"});
        case DeformKind::sphere:
            return all({"roundness"});
        case DeformKind::lowPoly:
            return all({"facets"});
        case DeformKind::distort:
            return all({"stretchX", "stretchY", "stretchZ"});
        }
        return all({});
    }

    // They need to know how big the body is: the interface places them (DocumentModel).
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        (void)params;
        return {};
    }

    std::vector<std::string> sizeParameters() const override { return {}; }

private:
    static geo::TriangleSoup simplified(const ExecuteInput& input, const geo::TriangleSoup& soup,
                                        const geo::StopAsked& stop,
                                        std::optional<FeatureIssue>& hint) {
        const auto facets = static_cast<std::size_t>(std::lround(valueOf(input.params, "facets")));
        geo::LowPolyMesh made = geo::lowPolyMesh(soup, facets, stop);
        if (geo::cutsItself(made.soup, nullptr, stop) && !geo::cutsItself(soup, nullptr, stop)) {
            throw rejected("the simple surface runs through itself", "facetsSelfCut");
        }
        if (made.pieces > facets) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::detailReduced;
            issue.subject = "facets";
            issue.numbers["facets"] = static_cast<double>(made.pieces);
            hint = std::move(issue);
        }
        return std::move(made.soup);
    }

    static geo::TriangleSoup moved(const ExecuteInput& input, geo::TriangleSoup soup,
                                   DeformKind kind, const geo::Bounds& box,
                                   const geo::StopAsked& stop, std::optional<FeatureIssue>& hint) {
        const ResolvedParams& params = input.params;
        static const std::map<FeatureId, SketchResult> kNoSketches;
        const auto axis =
            deformHasAxis(kind)
                ? deformAxisOf(input.feature, box,
                               input.sketches != nullptr ? *input.sketches : kNoSketches)
                : DeformAxis{geo::Point3d{(box.min.x + box.max.x) / 2.0,
                                          (box.min.y + box.max.y) / 2.0,
                                          (box.min.z + box.max.z) / 2.0},
                             geo::Point3d{0.0, 0.0, 1.0}};
        if (!axis) {
            throw rejected("the line of the axis is not there", "axisMissing");
        }
        const geo::DeformFrame frame = geo::deformFrame(
            soup, axis->point, axis->way, deformSide(*axis, valueOf(params, "bendWay")));
        const double length = frame.high - frame.low;

        geo::RefineSpec spec;
        bool mayCut = true; // whether the surface could run through itself
        switch (kind) {
        case DeformKind::twist: {
            const double degrees = valueOf(params, kPerLength) > 0.5
                                       ? valueOf(params, "twistRate") * length
                                       : valueOf(params, "twist");
            if (std::abs(degrees) > kLargestTwist * (1.0 + 1e-9)) {
                throw rejected("more than ten turns", "twistTooFar");
            }
            spec.map = geo::twistMap(frame, degrees);
            if (std::abs(degrees) > 60.0) {
                spec.coarsest = length * 60.0 / std::abs(degrees);
            }
            break;
        }
        case DeformKind::bend: {
            const double degrees = valueOf(params, "bend");
            const double from = valueOf(params, "bendFrom") / 100.0;
            const double to = valueOf(params, "bendTo") / 100.0;
            const double largest = geo::largestBend(frame, from, to, degrees > 0.0);
            if (std::abs(degrees) >= largest) {
                geo::GeometryError error = rejected("the inner side is folded over", "bendTooFar");
                error.withNumber("largestAngle", std::floor(largest));
                throw error;
            }
            spec.map = geo::bendMap(frame, degrees, from, to, from);
            break;
        }
        case DeformKind::taper:
            spec.map = geo::taperMap(frame, valueOf(params, "taper") / 100.0);
            mayCut = false; // the cross-sections only grow and shrink
            break;
        case DeformKind::waves: {
            const double height = valueOf(params, "waveHeight");
            if (height >= frame.reach) {
                throw rejected("the waves are deeper than the body", "wavesTooHigh");
            }
            spec.map = geo::waveMap(frame, height, valueOf(params, "waveLength"));
            spec.coarsest = valueOf(params, "waveLength") / 4.0;
            mayCut = false;
            break;
        }
        case DeformKind::bumps:
            spec.map =
                geo::noiseMap(frame, valueOf(params, "bumpHeight"), valueOf(params, "bumpSize"),
                              static_cast<std::uint32_t>(valueOf(params, "seed")));
            spec.coarsest = valueOf(params, "bumpSize") / 2.0;
            break;
        case DeformKind::sphere:
            spec.map = geo::spherizeMap(frame, valueOf(params, "roundness") / 100.0);
            break;
        case DeformKind::distort:
            spec.map = geo::distortMap({frame.point.x, frame.point.y, box.min.z},
                                       {valueOf(params, "stretchX") / 100.0,
                                        valueOf(params, "stretchY") / 100.0,
                                        valueOf(params, "stretchZ") / 100.0});
            mayCut = false;
            break;
        case DeformKind::lowPoly:
            throw rejected("not a way to move points", "kind");
        }

        // The edge length of the plan: half a nozzle, or a 200th of the way the points go.
        const double way = geo::largestWay(soup, spec.map);
        spec.finest = valueOf(params, "pointSpacing");
        spec.length = std::max(spec.finest, way / 200.0);
        const bool draft = params.contains(std::string(kDraftParameter));
        if (draft) { // keeps up with the hand
            spec.finest = std::max(spec.finest, 1.0);
            spec.length = std::max(spec.finest, way / 50.0);
            spec.tolerance = 0.05;
            spec.rough = 0.2;
            spec.maxTriangles = 60'000;
        }
        geo::RefinedMesh fine = geo::refineMesh(std::move(soup), spec, stop);
        if (fine.soup.indices.empty()) {
            return {};
        }
        geo::TriangleSoup made = fine.soup;
        for (geo::Point3d& p : made.positions) {
            p = spec.map(p);
        }
        if (mayCut && geo::cutsItself(made, &fine.soup, stop)) {
            throw rejected("the surface runs through itself", "selfCut");
        }
        if (fine.coarser && !draft) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::detailReduced;
            issue.numbers["spacing"] = fine.longest;
            hint = std::move(issue);
        }
        return made;
    }
};

} // namespace

std::optional<DeformKind> parseDeformKind(const std::string& word) {
    for (const auto& [name, kind] : kWords) {
        if (word == name) {
            return kind;
        }
    }
    return std::nullopt;
}

bool deformHasAxis(DeformKind kind) {
    return kind == DeformKind::twist || kind == DeformKind::bend || kind == DeformKind::taper ||
           kind == DeformKind::waves;
}

std::optional<DeformAxis> deformAxisOf(const Feature& step, const geo::Bounds& body,
                                       const std::map<FeatureId, SketchResult>& sketches) {
    const std::string word = textOf(step, "axis", "z");
    const geo::Point3d middle{(body.min.x + body.max.x) / 2.0, (body.min.y + body.max.y) / 2.0,
                              (body.min.z + body.max.z) / 2.0};
    if (word == "x") {
        return DeformAxis{middle, {1.0, 0.0, 0.0}};
    }
    if (word == "y") {
        return DeformAxis{middle, {0.0, 1.0, 0.0}};
    }
    if (word == "z") {
        return DeformAxis{middle, {0.0, 0.0, 1.0}};
    }
    const auto sketch = sketches.find(FeatureId{textOf(step, "sketch", "")});
    if (!word.starts_with("line:") || sketch == sketches.end() || !sketch->second.plane) {
        return std::nullopt;
    }
    const std::string id = word.substr(5);
    const SketchData& data = sketch->second.data;
    const auto line = std::ranges::find_if(data.elements, [&](const SketchElement& element) {
        return element.id == id && element.kind == SketchElementKind::line &&
               element.points.size() == 2;
    });
    if (line == data.elements.end()) {
        return std::nullopt;
    }
    const geo::Point3d a = sketch->second.plane->toWorld(line->points[0]);
    const geo::Point3d b = sketch->second.plane->toWorld(line->points[1]);
    const double length = std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
    if (!(length > 1e-9)) {
        return std::nullopt;
    }
    return DeformAxis{a, {(b.x - a.x) / length, (b.y - a.y) / length, (b.z - a.z) / length}};
}

geo::Point3d deformSide(const DeformAxis& axis, double degrees) {
    const geo::Point3d& a = axis.way;
    const geo::Point3d rough = std::abs(a.z) > 0.9 ? geo::Point3d{1, 0, 0} : geo::Point3d{0, 0, 1};
    const double along = rough.x * a.x + rough.y * a.y + rough.z * a.z;
    geo::Point3d side{rough.x - along * a.x, rough.y - along * a.y, rough.z - along * a.z};
    const double length = std::hypot(side.x, side.y, side.z);
    side = {side.x / length, side.y / length, side.z / length};
    const geo::Point3d third = cross(a, side);
    const double turn = degrees * 3.14159265358979323846 / 180.0;
    const double c = std::cos(turn);
    const double s = std::sin(turn);
    return {c * side.x + s * third.x, c * side.y + s * third.y, c * side.z + s * third.z};
}

namespace detail {
std::unique_ptr<const core::FeatureType> makeDeformType() {
    return std::make_unique<DeformType>();
}
} // namespace detail

} // namespace fission::features
