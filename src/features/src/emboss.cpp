// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Lettering or a logo (AP-4.4e) on one flat (AP-4.4b) or evenly round face (AP-4.4c) of a body:
// raised ("emboss") or cut in ("engrave"). The text stands on the face in the face's own system, so
// it follows the body.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/features/lettering.h"
#include "fission/features/surface_lettering.h"
#include "fission/geo/error.h"
#include "fission/io/svg_logo.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr const char* kEngraved = "derived.engraved";   // 1 when the text is cut in
constexpr const char* kLogoRatio = "derived.ratio";     // height / width; only there for a logo
constexpr const char* kLogoContent = "derived.content"; // which drawing it is

// A value that files from before it do not have.
double numberOf(const ResolvedParams& params, const char* name) {
    const auto found = params.find(name);
    return found != params.end() ? found->second.value : 0.0;
}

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

// Drawings that were read lately, by the content of their file. A drawing near the limit takes
// about 60 ms, and every change of a value asks for it more than once.
class LogoShelf {
public:
    struct Read {
        io::SvgLogoError error = io::SvgLogoError::none;
        io::SvgLogo logo;
    };

    std::shared_ptr<const Read> read(const core::Bytes& file) {
        {
            const std::scoped_lock lock(guard_);
            for (auto at = books_.begin(); at != books_.end(); ++at) {
                if (at->file == file) {
                    books_.splice(books_.begin(), books_, at);
                    return books_.front().read;
                }
            }
        }
        auto made = std::make_shared<Read>();
        made->error = io::readSvgLogo(file, made->logo);
        const std::scoped_lock lock(guard_);
        books_.push_front({file, made});
        if (books_.size() > kKept) {
            books_.pop_back();
        }
        return made;
    }

private:
    static constexpr std::size_t kKept = 4;
    struct Book {
        core::Bytes file;
        std::shared_ptr<const Read> read;
    };
    std::mutex guard_; // the interface and the calculation both ask
    std::list<Book> books_;
};

// The drawing the step raises instead of words; says why when the file has none.
io::SvgLogo readLogo(LogoShelf& shelf, const core::Bytes& file) {
    const auto read = shelf.read(file);
    switch (read->error) {
    case io::SvgLogoError::none:
        break;
    case io::SvgLogoError::unreadable:
        refuse("emboss: the drawing cannot be read", "logoUnreadable");
    case io::SvgLogoError::nothingFilled:
        refuse("emboss: nothing in the drawing is filled", "logoEmpty");
    case io::SvgLogoError::tooDetailed:
        refuse("emboss: the drawing has too many curves", "logoDetailed");
    }
    return read->logo;
}

class EmbossType final : public FeatureType {
public:
    std::string_view id() const override { return "emboss"; }
    int version() const override { return 1; }

    // `height` is how far the letters stand up or, engraved, how deep they go: always positive.
    // `u` and `v` move the middle of the text away from the middle of the face; on a round face `u`
    // runs round the axis, measured along the face, from the angle `around`.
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
                                      // On a round face: where round the axis `u` is 0. Set when
                                      // the step is made, not shown.
                                      {"around", QuantityKind::angle, "0"},
                                      // Turns the text upright, so that `angle` 0 is upright. Set
                                      // when the step is made, not shown.
                                      {"upright", QuantityKind::angle, "0"},
                                      // Where the grips stand: set when the step is made, not
                                      // shown (all 0 = no grips).
                                      {"anchorX", QuantityKind::length, "0"},
                                      {"anchorY", QuantityKind::length, "0"},
                                      {"anchorZ", QuantityKind::length, "0"},
                                      // `EmbossSpec::round` of that face
                                      {"anchorR", QuantityKind::length, "0"}};
        for (const char* way : {"D", "U", "V"}) {
            for (const char* axis : {"x", "y", "z"}) {
                params.push_back({std::string("anchor") + way + axis, QuantityKind::plain, "0"});
            }
        }
        // On a curved face or a free-form body: the place, see `InkPlace`. Set when the step is
        // made, not shown.
        for (const char* name : inkPlaceNames()) {
            params.push_back({name, QuantityKind::plain, "0"});
        }
        return params;
    }

    std::vector<TextFieldSpec> texts() const override {
        return {{"text", "Text"},
                {"font", "IBM Plex Sans"},
                {"style", "regular"},
                {"mode", "emboss"},
                {"align", "centre"},
                // A drawing (SVG) in the project instead of the words; `size` is its width then.
                {"asset", ""}};
    }

    void addDerived(const Feature& feature, const AssetMap& assets,
                    ResolvedParams& params) const override {
        params[kEngraved] = Quantity{textOf(feature, "mode", "emboss") == "engrave" ? 1.0 : 0.0,
                                     dimensionOf(QuantityKind::plain)};
        const std::string asset = textOf(feature, "asset", "");
        if (asset.empty()) {
            return;
        }
        params[kLogoRatio] = Quantity{1.0, dimensionOf(QuantityKind::plain)};
        const auto file = assets.find(asset);
        if (file == assets.end()) {
            return;
        }
        const auto read = shelf_->read(*file->second);
        if (read->error == io::SvgLogoError::none) {
            params[kLogoRatio] = Quantity{read->logo.ratio, dimensionOf(QuantityKind::plain)};
        }
        // A file of the same name can hold another drawing later (import, undo, import again).
        std::uint64_t hash = 14695981039346656037U; // FNV-1a
        for (const std::uint8_t byte : *file->second) {
            hash = (hash ^ byte) * 1099511628211U;
        }
        params[kLogoContent] = Quantity{static_cast<double>(hash >> 11U), // exact as a double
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
        if (input.inputs.size() != 1 ||
            (!input.inputs.front().isFree() &&
             (picked == input.refs.end() || picked->second.size() != 1))) {
            refuse("emboss: needs one body and one face");
        }
        const FeatureOutput& body = input.inputs.front();
        const std::uint32_t faceId = body.isFree() ? 0 : picked->second.front().id;
        const auto style = geo::parseFontStyle(textOf(input.feature, "style", "regular"));
        const auto align = geo::parseTextAlign(textOf(input.feature, "align", "centre"));
        const std::string mode = textOf(input.feature, "mode", "emboss");
        if (!style || !align || (mode != "emboss" && mode != "engrave")) {
            refuse("emboss: unknown style, alignment or mode");
        }
        io::SvgLogo logo;
        const std::string asset = textOf(input.feature, "asset", "");
        if (!asset.empty()) {
            const auto file = context.assets != nullptr ? context.assets->find(asset)
                                                        : AssetMap::const_iterator();
            if (context.assets == nullptr || file == context.assets->end()) {
                refuse("emboss: the drawing is not in the project", "logoUnreadable");
            }
            logo = readLogo(*shelf_, *file->second);
        }
        geo::EmbossSpec spec;
        spec.lettering = {.text = textOf(input.feature, "text", "Text"),
                          .font = textOf(input.feature, "font", "IBM Plex Sans"),
                          .style = *style,
                          .size = valueOf(input.params, "size"),
                          .align = *align,
                          .letterSpacing = valueOf(input.params, "letterSpacing"),
                          .lineSpacing = valueOf(input.params, "lineSpacing"),
                          .bend = valueOf(input.params, "textBend"),
                          .logo = {}};
        if (!asset.empty()) {
            spec.lettering.logo = std::make_shared<const geo::LogoDrawing>(std::move(logo.drawing));
        }
        spec.at = {valueOf(input.params, "u"), valueOf(input.params, "v")};
        spec.degrees = valueOf(input.params, "angle");
        spec.height = (mode == "engrave" ? -1.0 : 1.0) * valueOf(input.params, "height");
        spec.prefix = elementName(input.feature, "");
        spec.stop = [&context] { return context.cancel.stop_requested(); };
        FeatureResult result;
        if (!body.isFree() && takesExactLettering(context.kernel, body.solid, faceId)) {
            const LetteringPlace place =
                letteringPlace(context.kernel, body.solid, faceId, numberOf(input.params, "around"),
                               numberOf(input.params, "upright"));
            spec.frame = place.frame;
            spec.round = place.round;
            spec.degrees += place.degrees;
            geo::NamedSolid made = context.kernel.emboss({body.solid, body.faces}, faceId, spec);
            result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                                      std::move(made.faces), std::move(made.history)});
        } else {
            if (context.meshKernel == nullptr) {
                throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                         "emboss: there is no mesh kernel");
            }
            const InkGround ground =
                body.isFree() ? InkGround::onBody(*context.meshKernel, body.mesh, input.turn)
                              : InkGround::onFace(context.kernel, body.solid, faceId, input.turn);
            InkPlace kept;
            double* const numbers[] = {&kept.at.x,  &kept.at.y,  &kept.at.z,
                                       &kept.out.x, &kept.out.y, &kept.out.z,
                                       &kept.u.x,   &kept.u.y,   &kept.u.z};
            for (std::size_t i = 0; i < inkPlaceNames().size(); ++i) {
                *numbers[i] = numberOf(input.params, inkPlaceNames()[i]);
            }
            const auto frame = ground.find(kept);
            if (!frame) {
                throw geo::GeometryError(geo::GeometryErrorCode::placeLost,
                                         "emboss: the surface is not where it was", "place");
            }
            spec.frame = *frame;
            FeatureOutput output;
            output.body = input.feature.outputs.at(0);
            output.mesh = embossOnGround(context.kernel, *context.meshKernel, ground, spec);
            result.outputs.push_back(std::move(output));
        }
        FeatureIssue hint;
        hint.code = FeatureIssueCode::detailReduced;
        const double stroke = context.kernel.strokeWidth(spec.lettering);
        if (const double nozzle = valueOf(input.params, "nozzle"); stroke < nozzle) {
            hint.numbers["stroke"] = stroke;
            hint.numbers["nozzle"] = nozzle;
        }
        // What was done to the drawing, and what is missing of it.
        for (const auto& [name, count] :
             {std::pair{"closed", logo.closed}, std::pair{"lines", logo.lines},
              std::pair{"crossed", logo.crossed}, std::pair{"leftOut", logo.leftOut}}) {
            if (count > 0) {
                hint.numbers[name] = count;
            }
        }
        if (!hint.numbers.empty()) {
            result.hint = std::move(hint);
        }
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"emboss", {params.at("height"), params.at("size")}};
    }

    bool passesOnNames() const override { return true; }
    bool acceptsFreeBodies() const override { return true; }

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
        const geo::Point3d v = vector("anchorV", "xyz");
        const LetteringSeat seat =
            letteringSeat(vector("anchor", "XYZ"), out, vector("anchorU", "xyz"), v,
                          numberOf(params, "anchorR"), valueOf(params, "u"), valueOf(params, "v"));
        const geo::Point3d& u = seat.u;
        const geo::Point3d& centre = seat.middle;
        const auto derived = params.find(kEngraved);
        const bool engraved = derived != params.end() && derived->second.value > 0.5;
        const geo::Point3d way =
            engraved ? geo::Point3d{-seat.out.x, -seat.out.y, -seat.out.z} : seat.out;
        const double height = valueOf(params, "height");
        const double size = valueOf(params, "size");
        const double turn =
            (valueOf(params, "angle") +
             letteringTurn(numberOf(params, "anchorR"), numberOf(params, "upright"))) *
            std::numbers::pi / 180.0;
        const geo::Point3d up = plus(plus({0, 0, 0}, u, -std::sin(turn)), v, std::cos(turn));
        // Beside the letters, so that it does not stand on the grip for the height.
        const geo::Point3d side = plus(plus({0, 0, 0}, u, -std::cos(turn)), v, -std::sin(turn));
        const auto ratio = params.find(kLogoRatio);
        const bool logo = ratio != params.end();
        // For a logo at its left end, because there `size` is the width.
        const HandleSpec wide =
            logo ? makeHandle("size", HandleKind::distance, plus(centre, side, size / 2.0), side,
                              size, 0.5)
                 : makeHandle("size", HandleKind::distance,
                              plus(plus(centre, up, size / 2.0), side, size), up, size, 0.5);
        const double away =
            logo ? size / 2.0 * std::max(1.0, ratio->second.value) + std::max(6.0, size / 4.0)
                 : 2.2 * size;
        std::vector<HandleSpec> grips{
            makeHandle("height", HandleKind::distance, plus(centre, way, height), way, height),
            wide, makeHandle("u", HandleKind::distance, plus(centre, u, away), u, 0.0),
            makeHandle("v", HandleKind::distance, plus(centre, v, -away), {-v.x, -v.y, -v.z}, 0.0)};
        grips.back().sign = -1.0; // below the text, so that it points away from it
        return grips;
    }
    // `u` and `v` place the text, they are no sizes of it.
    std::vector<std::string> sizeParameters() const override {
        return {"height", "size", "letterSpacing"};
    }

private:
    std::unique_ptr<LogoShelf> shelf_ = std::make_unique<LogoShelf>();
};

} // namespace

double letteringTurn(double round, double upright) {
    return round != 0.0 && std::abs(std::cos(upright * std::numbers::pi / 180.0)) < 0.5 ? upright
                                                                                        : 0.0;
}

LetteringPlace letteringPlace(const geo::GeometryKernel& kernel, const geo::Solid& solid,
                              std::uint32_t faceId, double around, double upright) {
    std::optional<geo::RoundFace> round;
    try {
        round = kernel.roundFace(solid, faceId);
    } catch (const geo::GeometryError& error) {
        if (error.code() != geo::GeometryErrorCode::invalidInput) {
            throw;
        }
    }
    LetteringPlace place;
    // Whole quarters, so that no digits are lost.
    const auto turnFrame = [&place, upright] {
        const long quarters = ((std::lround(upright / 90.0) % 4) + 4) % 4;
        for (long i = 0; i < quarters; ++i) {
            const geo::Point3d u = place.frame.u;
            place.frame.u = place.frame.v;
            place.frame.v = {-u.x, -u.y, -u.z};
        }
    };
    if (!round) {
        const geo::FlatFace face = kernel.flatFace(solid, faceId);
        const SketchPlane plane = planeOnFace(face.centre, face.normal, face.longestEdge);
        place.frame = {plane.origin(), plane.uAxis(), plane.vAxis()};
        turnFrame();
        return place;
    }
    const geo::Point3d& axis = round->axis;
    const geo::Point3d& zero = round->reference;
    const geo::Point3d side{axis.y * zero.z - axis.z * zero.y, axis.z * zero.x - axis.x * zero.z,
                            axis.x * zero.y - axis.y * zero.x};
    const double angle = around * std::numbers::pi / 180.0;
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    const geo::Point3d way{c * zero.x + s * side.x, c * zero.y + s * side.y,
                           c * zero.z + s * side.z};
    const double half = 0.5 * round->length;
    place.frame.origin = {round->base.x + half * axis.x + round->radius * way.x,
                          round->base.y + half * axis.y + round->radius * way.y,
                          round->base.z + half * axis.z + round->radius * way.z};
    // u x v looks out of the body: from the axis on a pin, to it in a hole.
    const double sign = round->outside ? 1.0 : -1.0;
    place.frame.u = {sign * (c * side.x - s * zero.x), sign * (c * side.y - s * zero.y),
                     sign * (c * side.z - s * zero.z)};
    place.frame.v = axis;
    place.round = sign * round->radius;
    place.degrees = letteringTurn(place.round, upright);
    if (place.degrees == 0.0) {
        turnFrame();
    }
    return place;
}

double angleAround(const geo::RoundFace& face, const geo::Point3d& towards) {
    const geo::Point3d& axis = face.axis;
    const geo::Point3d& zero = face.reference;
    const geo::Point3d side{axis.y * zero.z - axis.z * zero.y, axis.z * zero.x - axis.x * zero.z,
                            axis.x * zero.y - axis.y * zero.x};
    const geo::Point3d way{towards.x - face.base.x, towards.y - face.base.y,
                           towards.z - face.base.z};
    return std::atan2(way.x * side.x + way.y * side.y + way.z * side.z,
                      way.x * zero.x + way.y * zero.y + way.z * zero.z) *
           180.0 / std::numbers::pi;
}

LetteringSeat letteringSeat(const geo::Point3d& anchor, const geo::Point3d& out,
                            const geo::Point3d& u, const geo::Point3d& v, double round, double x,
                            double y) {
    // On a flat face `along` and `rise` are x and 0; on a round one the seat goes round the axis.
    const double angle = round != 0.0 ? x / round : 0.0; // turns out towards u, or away from it
    const double along = round != 0.0 ? round * std::sin(angle) : x;
    const double rise = round != 0.0 ? round * (std::cos(angle) - 1.0) : 0.0;
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    LetteringSeat seat;
    seat.middle = {anchor.x + along * u.x + rise * out.x + y * v.x,
                   anchor.y + along * u.y + rise * out.y + y * v.y,
                   anchor.z + along * u.z + rise * out.z + y * v.z};
    seat.out = {c * out.x + s * u.x, c * out.y + s * u.y, c * out.z + s * u.z};
    seat.u = {c * u.x - s * out.x, c * u.y - s * out.y, c * u.z - s * out.z};
    return seat;
}

namespace detail {
std::unique_ptr<const core::FeatureType> makeEmbossType() {
    return std::make_unique<EmbossType>();
}
} // namespace detail

} // namespace fission::features
