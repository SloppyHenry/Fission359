// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Splits a body at a plane across one axis of the bed (AP-1.7e, ADR-0011): two new bodies, the
// part below the plane (A) and the part above it (B). The faces of the cut are named
// `F<n>/split/cutA` and `F<n>/split/cutB`; every other face keeps the name it had.
// With a helper plane (AP-2.12c, `datumRefOf`) the step cuts there instead: A is the part behind
// the plane, B the part in front of it (the side its normal points to).

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "fission/core/datum_ref.h"
#include "fission/features/builtin.h"
#include "fission/features/split_connectors.h"
#include "fission/geo/error.h"
#include "fission/geo/rotation.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kEdge = 1e-9;

// The axis (0 = x, 1 = y, 2 = z) as a number of the step.
int axisOf(const ResolvedParams& params) {
    return static_cast<int>(std::lround(valueOf(params, "axis")));
}

double along(const geo::Point3d& point, int axis) {
    return axis == 0 ? point.x : axis == 1 ? point.y : point.z;
}

class SplitType final : public FeatureType {
public:
    std::string_view id() const override { return "split"; }
    int version() const override { return 1; }
    int newBodies() const override { return 2; }

    std::vector<ParamSpec> parameters() const override {
        // `anchorU` and `anchorV`: where the arrow of the plane stands on it (the other two axes in
        // the order x, y, z), set when the step is made and not part of what the person edits.
        return {{"axis", QuantityKind::plain, "2"},
                {"position", QuantityKind::length, "0"},
                {"anchorU", QuantityKind::length, "0"},
                {"anchorV", QuantityKind::length, "0"},
                // Connectors (AP-3.7): used when the word `connector` is pegs or pinHoles.
                {"pegDiameter", QuantityKind::length, "6"},
                {"pegLength", QuantityKind::length, "8"},
                {"pegCount", QuantityKind::plain, "2"},
                {"clearance", QuantityKind::length, "0.2"}};
    }

    std::vector<TextFieldSpec> texts() const override {
        // `without`: the connectors left out, as numbers from 1 ("1, 3"). Older files have none.
        return {{"connector", "none"}, {"without", ""}};
    }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        const double axis = valueOf(params, "axis");
        if (!std::isfinite(axis) || axis != std::round(axis) || axis < 0.0 || axis > 2.0) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = "axis";
            return issue;
        }
        const double count = valueOf(params, "pegCount");
        const double diameter = valueOf(params, "pegDiameter");
        const double length = valueOf(params, "pegLength");
        const double clearance = valueOf(params, "clearance");
        const char* bad =
            !(std::isfinite(count) && count == std::round(count) && count >= 1.0 && count <= 4.0)
                ? "pegCount"
            : !(std::isfinite(diameter) && diameter > 0.0)                        ? "pegDiameter"
            : !(std::isfinite(length) && length > 0.0)                            ? "pegLength"
            : !(std::isfinite(clearance) && clearance >= 0.0 && clearance <= 0.5) ? "clearance"
                                                                                  : nullptr;
        if (bad != nullptr) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = bad;
            return issue;
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (input.inputs.size() != 1 || input.feature.outputs.size() != 2) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "split: needs one body and makes two");
        }
        const FeatureOutput& body = input.inputs.front();
        if (datumRefOf(input.feature) != nullptr) {
            return splitAt(input, context, body);
        }
        const int axis = axisOf(input.params);
        const double at = valueOf(input.params, "position");
        const geo::Bounds box = context.kernel.bounds(body.solid);
        const double low = along(box.min, axis);
        const double high = along(box.max, axis);
        if (!(at > low + kEdge) || !(at < high - kEdge)) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "split: the plane does not cut the body", "position");
        }

        // Two blocks, one each side of the plane, large enough to hold the whole body: what the
        // body shares with each of them is a part. Only the face on the plane touches the part.
        const double margin = 1.0 + box.diagonal();
        const auto block = [&](bool lower) {
            geo::Point3d corner{box.min.x - margin, box.min.y - margin, box.min.z - margin};
            double size[3] = {box.max.x - box.min.x + 2.0 * margin,
                              box.max.y - box.min.y + 2.0 * margin,
                              box.max.z - box.min.z + 2.0 * margin};
            double* cornerAxis = axis == 0 ? &corner.x : axis == 1 ? &corner.y : &corner.z;
            if (lower) {
                size[axis] = at - *cornerAxis;
            } else {
                size[axis] = along(box.max, axis) + margin - at;
                *cornerAxis = at;
            }
            geo::NamedSolid made = context.kernel.makeBox(size[0], size[1], size[2], corner, 0.0);
            // The face of the block on the plane is the one named after the side it faces.
            const char* facing = lower ? (axis == 0   ? "right"
                                          : axis == 1 ? "back"
                                                      : "top")
                                       : (axis == 0   ? "left"
                                          : axis == 1 ? "front"
                                                      : "bottom");
            for (geo::NamedFace& face : made.faces) {
                face.role = face.role == facing
                                ? elementName(input.feature, lower ? "cutA" : "cutB")
                                : "split/block/" + face.role;
            }
            return made;
        };

        const geo::NamedSolid whole{body.solid, body.faces};
        FeatureResult result;
        for (const bool lower : {true, false}) {
            geo::NamedSolid part =
                context.kernel.boolean(geo::BooleanOp::intersect, whole, {block(lower)});
            result.outputs.push_back({input.feature.outputs.at(lower ? 0 : 1),
                                      std::move(part.solid), std::move(part.faces)});
        }
        const std::string connector = textOf(input.feature, "connector", "none");
        if (connector != "none") {
            if (connector != "pegs" && connector != "pinHoles" && connector != "dovetail") {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "split: unknown connector", "connector");
            }
            ConnectorSpec spec;
            spec.pegs = connector != "pinHoles";
            spec.dovetail = connector == "dovetail";
            spec.axis = axis;
            spec.at = at;
            spec.diameter = valueOf(input.params, "pegDiameter");
            spec.length = valueOf(input.params, "pegLength");
            spec.count = static_cast<int>(std::lround(valueOf(input.params, "pegCount")));
            spec.clearance = valueOf(input.params, "clearance");
            const auto without = parseWithout(textOf(input.feature, "without", ""));
            if (!without) {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "split: not a list of connector numbers", "without");
            }
            spec.without = *without;
            spec.name = elementName(input.feature, "connector");
            const double wide = spec.diameter + 2.0 * spec.clearance;
            const double thin =
                std::min(along(box.max, axis == 0 ? 1 : 0) - along(box.min, axis == 0 ? 1 : 0),
                         along(box.max, axis == 2 ? 1 : 2) - along(box.min, axis == 2 ? 1 : 2));
            const auto places = wide < 0.5 * thin // else `addConnectors` refuses them all
                                    ? connectorPlaces(context.kernel, body.solid, box, spec)
                                    : std::vector<std::optional<ConnectorSpot>>{};
            addConnectors(context.kernel, box, spec, places, result.outputs[0], result.outputs[1]);
            const std::vector<ConnectorSpot> usual = connectorSpots(box, axis, spec.count);
            int missing = 0;
            for (std::size_t i = 0; i < places.size(); ++i) {
                const int number = static_cast<int>(i) + 1;
                const ConnectorSpot spot = places[i].value_or(usual[i]);
                result.places.push_back({number,
                                         axis == 0   ? geo::Point3d{at, spot.c1, spot.c2}
                                         : axis == 1 ? geo::Point3d{spot.c1, at, spot.c2}
                                                     : geo::Point3d{spot.c1, spot.c2, at},
                                         places[i].has_value()});
                const bool leftOut = std::find(spec.without.begin(), spec.without.end(), number) !=
                                     spec.without.end();
                missing += !places[i] && !leftOut ? 1 : 0;
            }
            if (missing > 0) {
                FeatureIssue hint;
                hint.code = FeatureIssueCode::connectorsLeftOut;
                hint.subject = "pegDiameter";
                hint.numbers["missing"] = missing;
                hint.numbers["diameter"] = spec.diameter;
                result.hint = std::move(hint);
            }
        }
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"split", {params.at("axis"), params.at("position")}};
    }

    Description describeStep(const Feature& feature, const ResolvedParams& params) const override {
        if (datumRefOf(feature) != nullptr) {
            return {"split.datum", {}};
        }
        return describe(params);
    }

    bool passesOnNames() const override { return true; }

    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const int axis = axisOf(params);
        if (axis < 0 || axis > 2) {
            return {};
        }
        const double u = valueOf(params, "anchorU");
        const double v = valueOf(params, "anchorV");
        const double at = valueOf(params, "position");
        // The other two axes, in the order x, y, z.
        geo::Point3d origin = axis == 0   ? geo::Point3d{at, u, v}
                              : axis == 1 ? geo::Point3d{u, at, v}
                                          : geo::Point3d{u, v, at};
        geo::Point3d direction{axis == 0 ? 1.0 : 0.0, axis == 1 ? 1.0 : 0.0, axis == 2 ? 1.0 : 0.0};
        return {makeHandle("position", HandleKind::distance, origin, direction, 0.0)};
    }

    std::vector<std::string> sizeParameters() const override { return {}; }

private:
    // Cuts at the plane of a helper plane, which may lie in any direction: a block on each side,
    // pulled from a rectangle of the plane that covers the whole body.
    static FeatureResult splitAt(const ExecuteInput& input, const ExecuteContext& context,
                                 const FeatureOutput& body) {
        if (input.datum == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "split: the helper plane is not there",
                                     std::string(kDatumSlot));
        }
        const SketchPlane& plane = *input.datum;
        const geo::Bounds box = context.kernel.bounds(body.solid);
        constexpr double kFar = std::numeric_limits<double>::infinity();
        double uMin = kFar;
        double uMax = -kFar;
        double vMin = kFar;
        double vMax = -kFar;
        double behind = kFar;
        double inFront = -kFar;
        for (int i = 0; i < 8; ++i) {
            const geo::Point3d corner{(i & 1) != 0 ? box.max.x : box.min.x,
                                      (i & 2) != 0 ? box.max.y : box.min.y,
                                      (i & 4) != 0 ? box.max.z : box.min.z};
            const SketchPoint at = plane.toPlane(corner);
            const double height = plane.heightOf(corner);
            uMin = std::min(uMin, at.u);
            uMax = std::max(uMax, at.u);
            vMin = std::min(vMin, at.v);
            vMax = std::max(vMax, at.v);
            behind = std::min(behind, height);
            inFront = std::max(inFront, height);
        }
        const auto misses = [] {
            return geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                      "split: the helper plane does not cut the body",
                                      std::string(kDatumSlot));
        };
        if (!(behind < -kEdge) || !(inFront > kEdge)) {
            throw misses();
        }
        const double margin = 1.0 + box.diagonal();
        const geo::Point2d a{uMin - margin, vMin - margin};
        const geo::Point2d b{uMax + margin, vMin - margin};
        const geo::Point2d c{uMax + margin, vMax + margin};
        const geo::Point2d d{uMin - margin, vMax + margin};
        const std::vector<geo::SketchCurve> outline{{geo::SketchCurveKind::line, {a, b}},
                                                    {geo::SketchCurveKind::line, {b, c}},
                                                    {geo::SketchCurveKind::line, {c, d}},
                                                    {geo::SketchCurveKind::line, {d, a}}};
        const geo::Point2d middle{(a.x + c.x) / 2.0, (a.y + c.y) / 2.0};
        const geo::SketchFrame frame{plane.origin(), plane.uAxis(), plane.vAxis()};

        const geo::NamedSolid whole{body.solid, body.faces};
        FeatureResult result;
        for (const bool lower : {true, false}) {
            geo::ExtrudeSpec pull;
            pull.distance = lower ? behind - margin : inFront + margin;
            geo::NamedSolid block = context.kernel.extrudeRegion(outline, middle, frame, pull);
            for (geo::NamedFace& face : block.faces) {
                face.role = face.role == "capStart"
                                ? elementName(input.feature, lower ? "cutA" : "cutB")
                                : "split/block/" + face.role;
            }
            geo::NamedSolid part;
            try {
                part = context.kernel.boolean(geo::BooleanOp::intersect, whole, {std::move(block)});
            } catch (const geo::GeometryError& error) {
                if (error.code() == geo::GeometryErrorCode::emptyResult) {
                    throw misses(); // the box of the body is cut, the body itself is not
                }
                throw;
            }
            result.outputs.push_back({input.feature.outputs.at(lower ? 0 : 1),
                                      std::move(part.solid), std::move(part.faces)});
        }
        return result;
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeSplitType() {
    return std::make_unique<SplitType>();
}
} // namespace detail

} // namespace fission::features
