// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Lettering on one flat face of a body (AP-4.4b): raised ("emboss") or cut in ("engrave"). The
// text stands on the face in the face's own plane, so it follows the body.

#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/geo/error.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr const char* kEngraved = "derived.engraved"; // 1 when the text is cut in

std::optional<FeatureIssue> outside(const ResolvedParams& params, const char* name, double lowest,
                                    double highest) {
    const double value = valueOf(params, name);
    if (value >= lowest - 1e-9 && value <= highest + 1e-9) {
        return std::nullopt;
    }
    FeatureIssue issue;
    issue.code = FeatureIssueCode::parameterOutOfRange;
    issue.subject = name;
    issue.numbers["lowest"] = lowest;
    issue.numbers["highest"] = highest;
    return issue;
}

[[noreturn]] void refuse(const char* why, const char* subject = "") {
    throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, why, subject);
}

class EmbossType final : public FeatureType {
public:
    std::string_view id() const override { return "emboss"; }
    int version() const override { return 1; }

    // `height` is how far the letters stand up or, engraved, how deep they go: always positive.
    // `u` and `v` move the middle of the text away from the middle of the face.
    std::vector<ParamSpec> parameters() const override {
        std::vector<ParamSpec> params{{"height", QuantityKind::length, "0.8"},
                                      {"size", QuantityKind::length, "10"},
                                      {"u", QuantityKind::length, "0"},
                                      {"v", QuantityKind::length, "0"},
                                      {"angle", QuantityKind::angle, "0"},
                                      {"textBend", QuantityKind::angle, "0"},
                                      {"letterSpacing", QuantityKind::length, "0"},
                                      {"lineSpacing", QuantityKind::plain, "1"},
                                      // The nozzle of the printer when the step was made.
                                      {"nozzle", QuantityKind::length, "0.4"},
                                      // Where the grips stand: set when the step is made, not
                                      // shown (all 0 = no grips).
                                      {"anchorX", QuantityKind::length, "0"},
                                      {"anchorY", QuantityKind::length, "0"},
                                      {"anchorZ", QuantityKind::length, "0"}};
        for (const char* way : {"D", "U", "V"}) {
            for (const char* axis : {"x", "y", "z"}) {
                params.push_back({std::string("anchor") + way + axis, QuantityKind::plain, "0"});
            }
        }
        return params;
    }

    std::vector<TextFieldSpec> texts() const override {
        return {{"text", "Text"},
                {"font", "IBM Plex Sans"},
                {"style", "regular"},
                {"mode", "emboss"},
                {"align", "centre"}};
    }

    void addDerived(const Feature& feature, const AssetMap& /*assets*/,
                    ResolvedParams& params) const override {
        params[kEngraved] = Quantity{textOf(feature, "mode", "emboss") == "engrave" ? 1.0 : 0.0,
                                     dimensionOf(QuantityKind::plain)};
    }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        if (auto issue = requirePositive(params, {"height", "size", "nozzle"})) {
            return issue;
        }
        const double size = valueOf(params, "size");
        if (auto issue = outside(params, "size", 0.1, 1000.0)) {
            return issue;
        }
        if (auto issue = outside(params, "angle", -360.0, 360.0)) {
            return issue;
        }
        if (auto issue = outside(params, "textBend", -geo::kMostTextBend, geo::kMostTextBend)) {
            return issue;
        }
        if (auto issue = outside(params, "letterSpacing", -size, 10.0 * size)) {
            return issue;
        }
        return outside(params, "lineSpacing", 0.2, 10.0);
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const auto picked = input.refs.find("face");
        if (input.inputs.size() != 1 || picked == input.refs.end() || picked->second.size() != 1) {
            refuse("emboss: needs one body and one face");
        }
        const FeatureOutput& body = input.inputs.front();
        const std::uint32_t faceId = picked->second.front().id;
        const auto style = geo::parseFontStyle(textOf(input.feature, "style", "regular"));
        const auto align = geo::parseTextAlign(textOf(input.feature, "align", "centre"));
        const std::string mode = textOf(input.feature, "mode", "emboss");
        if (!style || !align || (mode != "emboss" && mode != "engrave")) {
            refuse("emboss: unknown style, alignment or mode");
        }
        // The plane of the face, worked out from the face itself, so the text follows the body.
        const geo::FlatFace face = context.kernel.flatFace(body.solid, faceId);
        const SketchPlane plane = planeOnFace(face.centre, face.normal, face.longestEdge);
        geo::EmbossSpec spec;
        spec.lettering = {.text = textOf(input.feature, "text", "Text"),
                          .font = textOf(input.feature, "font", "IBM Plex Sans"),
                          .style = *style,
                          .size = valueOf(input.params, "size"),
                          .align = *align,
                          .letterSpacing = valueOf(input.params, "letterSpacing"),
                          .lineSpacing = valueOf(input.params, "lineSpacing"),
                          .bend = valueOf(input.params, "textBend")};
        spec.frame = {plane.origin(), plane.uAxis(), plane.vAxis()};
        spec.at = {valueOf(input.params, "u"), valueOf(input.params, "v")};
        spec.degrees = valueOf(input.params, "angle");
        spec.height = (mode == "engrave" ? -1.0 : 1.0) * valueOf(input.params, "height");
        spec.prefix = elementName(input.feature, "");
        spec.stop = [&context] { return context.cancel.stop_requested(); };
        geo::NamedSolid made = context.kernel.emboss({body.solid, body.faces}, faceId, spec);

        FeatureResult result;
        result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                                  std::move(made.faces), std::move(made.history)});
        const double stroke = context.kernel.strokeWidth(spec.lettering);
        if (const double nozzle = valueOf(input.params, "nozzle"); stroke < nozzle) {
            FeatureIssue hint;
            hint.code = FeatureIssueCode::detailReduced;
            hint.numbers["stroke"] = stroke;
            hint.numbers["nozzle"] = nozzle;
            result.hint = std::move(hint);
        }
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"emboss", {params.at("height"), params.at("size")}};
    }

    bool passesOnNames() const override { return true; }

    // On the text: how high or deep, its size at the top of the letters, and two arrows that move
    // it. The ring that turns it is drawn by the interface.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const auto vector = [&](const std::string& prefix, const char* names) {
            return geo::Point3d{valueOf(params, (prefix + names[0]).c_str()),
                                valueOf(params, (prefix + names[1]).c_str()),
                                valueOf(params, (prefix + names[2]).c_str())};
        };
        const auto plus = [](const geo::Point3d& p, const geo::Point3d& way, double by) {
            return geo::Point3d{p.x + by * way.x, p.y + by * way.y, p.z + by * way.z};
        };
        const geo::Point3d out = vector("anchorD", "xyz");
        if (std::hypot(out.x, out.y, out.z) < 1e-9) {
            return {};
        }
        const geo::Point3d u = vector("anchorU", "xyz");
        const geo::Point3d v = vector("anchorV", "xyz");
        const geo::Point3d centre =
            plus(plus(vector("anchor", "XYZ"), u, valueOf(params, "u")), v, valueOf(params, "v"));
        const auto derived = params.find(kEngraved);
        const bool engraved = derived != params.end() && derived->second.value > 0.5;
        const geo::Point3d way = engraved ? geo::Point3d{-out.x, -out.y, -out.z} : out;
        const double height = valueOf(params, "height");
        const double size = valueOf(params, "size");
        const double turn = valueOf(params, "angle") * 3.14159265358979323846 / 180.0;
        const geo::Point3d up = plus(plus({0, 0, 0}, u, -std::sin(turn)), v, std::cos(turn));
        // Beside the letters, so that it does not stand on the grip for the height.
        const geo::Point3d side = plus(plus({0, 0, 0}, u, -std::cos(turn)), v, -std::sin(turn));
        std::vector<HandleSpec> grips{
            makeHandle("height", HandleKind::distance, plus(centre, way, height), way, height),
            makeHandle("size", HandleKind::distance, plus(plus(centre, up, size / 2.0), side, size),
                       up, size, 0.5),
            makeHandle("u", HandleKind::distance, plus(centre, u, 2.2 * size), u, 0.0),
            makeHandle("v", HandleKind::distance, plus(centre, v, -2.2 * size), {-v.x, -v.y, -v.z},
                       0.0)};
        grips.back().sign = -1.0; // below the text, so that it points away from it
        return grips;
    }
    // `u` and `v` place the text, they are no sizes of it.
    std::vector<std::string> sizeParameters() const override {
        return {"height", "size", "letterSpacing"};
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeEmbossType() {
    return std::make_unique<EmbossType>();
}
} // namespace detail

} // namespace fission::features
