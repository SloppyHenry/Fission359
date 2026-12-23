// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A motif (AP-5.9b): a drawing in layers, each with a height and a colour of its own. It stands on
// a face of a body, lies in it, goes through it, or is a body itself. The drawing is a file in the
// project; the library it came from is not needed any more.

#include "fission/io/motif.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <numbers>
#include <numeric>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/features/builtin.h"
#include "fission/features/lettering.h"
#include "fission/features/motif_step.h"
#include "fission/features/surface_lettering.h"
#include "fission/features/surface_relief.h"
#include "fission/geo/error.h"
#include "fission/geo/relief.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr const char* kMode = "derived.mode";
constexpr const char* kRatio = "derived.ratio";      // height / width
constexpr const char* kContent = "derived.content";  // which drawing it is
constexpr const char* kLayers = "derived.layers";    // how many
constexpr const char* kLeast = "derived.leastWidth"; // narrower it cannot be printed
constexpr const char* kHeight = "derived.height";    // and the number of a layer: its height
constexpr double kLeastLayer = 0.05;                 // mm
constexpr double kMostLayer = 200.0;

double numberOf(const ResolvedParams& params, const std::string& name) {
    const auto found = params.find(name);
    return found != params.end() ? found->second.value : 0.0;
}

Quantity plain(double value) {
    return {value, dimensionOf(QuantityKind::plain)};
}

[[noreturn]] void refuse(const char* why, const char* subject = "") {
    throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, why, subject);
}

std::uint64_t hashOf(const Bytes& file) { // FNV-1a
    std::uint64_t hash = 14695981039346656037U;
    for (const std::uint8_t byte : file) {
        hash = (hash ^ byte) * 1099511628211U;
    }
    return hash;
}

// Motifs that were read lately, by the content of their file: every change of a value asks for
// them more than once.
class MotifShelf {
public:
    struct Read {
        bool good = false;
        io::Motif motif;
        std::vector<geo::LogoShape> shapes;
        std::vector<int> levels;
        std::uint64_t hash = 0;
    };

    std::shared_ptr<const Read> read(const Bytes& file) {
        const std::uint64_t hash = hashOf(file);
        {
            const std::scoped_lock lock(guard_);
            for (auto at = books_.begin(); at != books_.end(); ++at) {
                if (at->hash == hash && at->file == file) {
                    books_.splice(books_.begin(), books_, at);
                    return books_.front().read;
                }
            }
        }
        auto made = std::make_shared<Read>();
        made->hash = hash;
        made->good = io::readMotif(file, made->motif).error == io::MotifError::none;
        for (const io::MotifLayer& layer : made->motif.layers) {
            made->shapes.push_back(layer.shape);
        }
        made->levels = geo::layerLevels(made->shapes);
        const std::scoped_lock lock(guard_);
        books_.push_front({hash, file, made});
        if (books_.size() > kKept) {
            books_.pop_back();
        }
        return made;
    }

private:
    static constexpr std::size_t kKept = 6;
    struct Book {
        std::uint64_t hash;
        Bytes file;
        std::shared_ptr<const Read> read;
    };
    std::mutex guard_; // the interface and the calculation both ask
    std::list<Book> books_;
};

// Groups that hang together: `join` puts two members into one.
class Groups {
public:
    explicit Groups(std::size_t count) : up_(count) { std::iota(up_.begin(), up_.end(), 0U); }
    std::size_t of(std::size_t i) {
        while (up_[i] != i) {
            up_[i] = up_[up_[i]];
            i = up_[i];
        }
        return i;
    }
    void join(std::size_t a, std::size_t b) { up_[of(a)] = of(b); }

private:
    std::vector<std::size_t> up_;
};

struct Lump {
    double area = 0.0;
    geo::Point3d sum;
    void add(double size, const geo::Point3d& middle) {
        area += size;
        sum = {sum.x + size * middle.x, sum.y + size * middle.y, sum.z + size * middle.z};
    }
};

// The middle of the smallest part.
std::optional<geo::Point3d> smallest(const std::map<std::size_t, Lump>& lumps) {
    const auto least =
        std::ranges::min_element(lumps, {}, [](const auto& entry) { return entry.second.area; });
    if (least == lumps.end() || !(least->second.area > 0.0)) {
        return std::nullopt;
    }
    const Lump& lump = least->second;
    return geo::Point3d{lump.sum.x / lump.area, lump.sum.y / lump.area, lump.sum.z / lump.area};
}

std::optional<geo::Point3d> loosePart(const geo::BodySignatures& looks) {
    Groups groups(looks.faces.size());
    for (std::size_t i = 0; i < looks.faces.size(); ++i) {
        for (const std::uint32_t other : looks.faces[i].faces) {
            if (other >= 1 && other <= looks.faces.size()) {
                groups.join(i, other - 1);
            }
        }
    }
    std::map<std::size_t, Lump> lumps;
    for (std::size_t i = 0; i < looks.faces.size(); ++i) {
        lumps[groups.of(i)].add(looks.faces[i].size, looks.faces[i].centroid);
    }
    return smallest(lumps);
}

std::optional<geo::Point3d> loosePart(const geo::TriangleSoup& soup) {
    Groups groups(soup.positions.size());
    for (std::size_t i = 0; i + 2 < soup.indices.size(); i += 3) {
        groups.join(soup.indices[i], soup.indices[i + 1]);
        groups.join(soup.indices[i + 1], soup.indices[i + 2]);
    }
    std::map<std::size_t, Lump> lumps;
    for (std::size_t i = 0; i + 2 < soup.indices.size(); i += 3) {
        const geo::Point3d& a = soup.positions[soup.indices[i]];
        const geo::Point3d& b = soup.positions[soup.indices[i + 1]];
        const geo::Point3d& c = soup.positions[soup.indices[i + 2]];
        const geo::Point3d u{b.x - a.x, b.y - a.y, b.z - a.z};
        const geo::Point3d v{c.x - a.x, c.y - a.y, c.z - a.z};
        const double area =
            0.5 * std::hypot(u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x);
        lumps[groups.of(soup.indices[i])].add(
            area, {(a.x + b.x + c.x) / 3.0, (a.y + b.y + c.y) / 3.0, (a.z + b.z + c.z) / 3.0});
    }
    return smallest(lumps);
}

class MotifType final : public FeatureType {
public:
    std::string_view id() const override { return "motif"; }
    int version() const override { return 1; }

    // `width` is the only size: the proportions stay. `u`, `v` and `angle` as in the step
    // "emboss"; `x`, `y`, `z` and the turn are the place of a body of its own.
    std::vector<ParamSpec> parameters() const override {
        std::vector<ParamSpec> params{{"width", QuantityKind::length, "40"},
                                      {"u", QuantityKind::length, "0"},
                                      {"v", QuantityKind::length, "0"},
                                      {"angle", QuantityKind::angle, "0"},
                                      {"mirror", QuantityKind::plain, "0"}};
        for (int i = 0; i < kMostMotifLayers; ++i) { // 0: as `motifHeights` says
            params.push_back(
                {motifLayerValue(static_cast<std::size_t>(i)), QuantityKind::length, "0"});
        }
        for (const char* name : {"around", "upright"}) { // set when the step is made, not shown
            params.push_back({name, QuantityKind::angle, "0"});
        }
        for (const char* name : {"anchorX", "anchorY", "anchorZ", "anchorR"}) {
            params.push_back({name, QuantityKind::length, "0"});
        }
        for (const char* way : {"D", "U", "V"}) {
            for (const char* axis : {"x", "y", "z"}) {
                params.push_back({std::string("anchor") + way + axis, QuantityKind::plain, "0"});
            }
        }
        for (const char* name : inkPlaceNames()) {
            params.push_back({name, QuantityKind::plain, "0"});
        }
        return withPlace(std::move(params));
    }

    // `nameDe` and `nameEn`: what the motif is called, for the recipe.
    std::vector<TextFieldSpec> texts() const override {
        return {{"asset", ""}, {"mode", "raised"}, {"nameDe", ""}, {"nameEn", ""}};
    }

    void addDerived(const Feature& feature, const AssetMap& assets,
                    ResolvedParams& params) const override {
        const auto mode = motifModeFrom(textOf(feature, "mode", "raised"));
        params[kMode] = plain(mode ? static_cast<double>(*mode) : -1.0);
        params[kLayers] = plain(0.0);
        params[kRatio] = plain(1.0);
        const auto file = assets.find(textOf(feature, "asset", ""));
        if (file == assets.end() || !mode) {
            return;
        }
        const auto read = shelf_->read(*file->second);
        params[kContent] = plain(static_cast<double>(read->hash >> 11U)); // exact as a double
        if (!read->good) {
            return;
        }
        params[kRatio] = plain(read->motif.height / read->motif.width);
        params[kLeast] = plain(read->motif.minWidth);
        const std::vector<double> usual = motifHeights(*mode, read->levels);
        params[kLayers] = plain(static_cast<double>(usual.size()));
        for (std::size_t i = 0; i < usual.size(); ++i) {
            const double own = numberOf(params, motifLayerValue(i));
            params[kHeight + std::to_string(i + 1)] = plain(own != 0.0 ? own : usual[i]);
        }
    }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        const auto outside = [&params](const std::string& name, double lowest,
                                       double highest) -> std::optional<FeatureIssue> {
            const double value = numberOf(params, name);
            if (value >= lowest - 1e-9 && value <= highest + 1e-9) {
                return std::nullopt;
            }
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = name;
            issue.numbers["lowest"] = lowest;
            issue.numbers["highest"] = highest;
            return issue;
        };
        if (auto issue = outside("width", 1.0, 1000.0)) {
            return issue;
        }
        if (auto issue = outside("angle", -360.0, 360.0)) {
            return issue;
        }
        for (int i = 0; i < kMostMotifLayers; ++i) {
            const std::string name = motifLayerValue(static_cast<std::size_t>(i));
            if (numberOf(params, name) != 0.0) {
                if (auto issue = outside(name, kLeastLayer, kMostLayer)) {
                    return issue;
                }
            }
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const auto mode = motifModeFrom(textOf(input.feature, "mode", "raised"));
        if (!mode) {
            refuse("motif: unknown mode");
        }
        const auto file = context.assets != nullptr
                              ? context.assets->find(textOf(input.feature, "asset", ""))
                              : AssetMap::const_iterator();
        if (context.assets == nullptr || file == context.assets->end()) {
            refuse("motif: the drawing is not in the project", "motifUnreadable");
        }
        const auto read = shelf_->read(*file->second);
        if (!read->good) {
            refuse("motif: the drawing cannot be read", "motifUnreadable");
        }
        if (read->shapes.size() > static_cast<std::size_t>(kMostMotifLayers)) {
            refuse("motif: too many layers", "motifLayers");
        }
        geo::ReliefSpec spec;
        spec.layers = read->shapes;
        for (std::size_t i = 0; i < spec.layers.size(); ++i) {
            const double height = numberOf(input.params, kHeight + std::to_string(i + 1));
            spec.heights.push_back(*mode == MotifMode::through    ? 1.0
                                   : *mode == MotifMode::engraved ? -height
                                                                  : height);
        }
        spec.width = valueOf(input.params, "width");
        spec.mirrored = numberOf(input.params, "mirror") > 0.5;
        spec.stop = [&context] { return context.cancel.stop_requested(); };

        FeatureResult result;
        FeatureIssue hint;
        hint.code = FeatureIssueCode::detailReduced;
        try {
            if (*mode == MotifMode::body) {
                if (!input.inputs.empty()) {
                    refuse("motif: a body of its own stands on nothing");
                }
                spec.prefix = elementName(input.feature, "");
                spec.frame.origin = {valueOf(input.params, "x"), valueOf(input.params, "y"),
                                     valueOf(input.params, "z")};
                geo::NamedSolid made = turnedBody(input, context, context.kernel.reliefBody(spec),
                                                  bodyCentre(input.params));
                result.outputs.push_back(
                    {input.feature.outputs.at(0), std::move(made.solid), std::move(made.faces)});
            } else {
                result.outputs.push_back(onBody(input, context, *mode, spec, hint));
            }
        } catch (const geo::GeometryError& error) {
            if (error.subject() != "size") {
                throw;
            }
            geo::GeometryError named(error.code(), error.what(), "width"); // as it is called here
            for (const auto& [name, value] : error.numbers()) {
                named.withNumber(name, value);
            }
            throw named;
        }
        if (spec.width < read->motif.minWidth - 1e-6) {
            hint.numbers["leastWidth"] = read->motif.minWidth;
        }
        if (!hint.numbers.empty()) {
            result.hint = std::move(hint);
        }
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"motif", {params.at("width")}};
    }

    bool passesOnNames() const override { return true; }
    bool acceptsFreeBodies() const override { return true; }

    // `width` at a corner, and two arrows that move the motif on its face. The ring that turns it
    // is drawn by the interface.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const bool alone = numberOf(params, kMode) == static_cast<double>(MotifMode::body);
        const double width = valueOf(params, "width");
        const double ratio = numberOf(params, kRatio);
        // The corner moves this much along its diagonal when the width grows by 1.
        const double travel = 0.5 * std::hypot(1.0, ratio);
        const auto corner = [&](const geo::Point3d& middle, const geo::Point3d& u,
                                const geo::Point3d& v, const char* id, double side) {
            const double a = side * 0.5 / travel;
            const double b = 0.5 * ratio / travel;
            const geo::Point3d way{a * u.x + b * v.x, a * u.y + b * v.y, a * u.z + b * v.z};
            const double reach = travel * width;
            HandleSpec handle = makeHandle(
                "width", HandleKind::distance,
                {middle.x + reach * way.x, middle.y + reach * way.y, middle.z + reach * way.z}, way,
                0.0, travel);
            handle.id = id;
            return handle;
        };
        if (alone) {
            const geo::Point3d top{valueOf(params, "x"), valueOf(params, "y"),
                                   valueOf(params, "z") + tallest(params)};
            return {corner(top, {1, 0, 0}, {0, 1, 0}, "width", 1.0)};
        }
        const auto vector = [&](const std::string& prefix, const char* names) {
            return geo::Point3d{numberOf(params, prefix + names[0]),
                                numberOf(params, prefix + names[1]),
                                numberOf(params, prefix + names[2])};
        };
        const geo::Point3d out = vector("anchorD", "xyz");
        if (std::hypot(out.x, out.y, out.z) < 1e-9) {
            return {};
        }
        const geo::Point3d v = vector("anchorV", "xyz");
        const double round = numberOf(params, "anchorR");
        const LetteringSeat seat =
            letteringSeat(vector("anchor", "XYZ"), out, vector("anchorU", "xyz"), v, round,
                          valueOf(params, "u"), valueOf(params, "v"));
        const double turn =
            (valueOf(params, "angle") + letteringTurn(round, numberOf(params, "upright"))) *
            std::numbers::pi / 180.0;
        const auto mix = [&](double a, double b) {
            return geo::Point3d{a * seat.u.x + b * v.x, a * seat.u.y + b * v.y,
                                a * seat.u.z + b * v.z};
        };
        const double lift = numberOf(params, kMode) == static_cast<double>(MotifMode::raised)
                                ? tallest(params)
                                : 0.0;
        const geo::Point3d middle{seat.middle.x + lift * seat.out.x,
                                  seat.middle.y + lift * seat.out.y,
                                  seat.middle.z + lift * seat.out.z};
        const double away = travel * width + std::max(6.0, width / 8.0);
        const auto beside = [&](const geo::Point3d& way) {
            return geo::Point3d{seat.middle.x + away * way.x, seat.middle.y + away * way.y,
                                seat.middle.z + away * way.z};
        };
        const geo::Point3d down = mix(0.0, -1.0);
        std::vector<HandleSpec> grips{
            corner(middle, mix(std::cos(turn), std::sin(turn)),
                   mix(-std::sin(turn), std::cos(turn)), "width", 1.0),
            makeHandle("u", HandleKind::distance, beside(seat.u), seat.u, 0.0),
            makeHandle("v", HandleKind::distance, beside(down), down, 0.0)};
        grips.back().sign = -1.0; // below the motif, so that it points away from it
        return grips;
    }

    geo::Point3d bodyCentre(const ResolvedParams& params) const override {
        return {valueOf(params, "x"), valueOf(params, "y"),
                valueOf(params, "z") + tallest(params) / 2.0};
    }

    std::vector<std::string> sizeParameters() const override {
        std::vector<std::string> names{"width"};
        for (int i = 0; i < kMostMotifLayers; ++i) {
            names.push_back(motifLayerValue(static_cast<std::size_t>(i)));
        }
        return names;
    }

private:
    static double tallest(const ResolvedParams& params) {
        double most = 0.0;
        const int layers = static_cast<int>(numberOf(params, kLayers));
        for (int i = 1; i <= layers; ++i) {
            most = std::max(most, numberOf(params, kHeight + std::to_string(i)));
        }
        return most;
    }

    static FeatureOutput onBody(const ExecuteInput& input, const ExecuteContext& context,
                                MotifMode mode, geo::ReliefSpec& spec, FeatureIssue& hint) {
        const auto picked = input.refs.find("face");
        if (input.inputs.size() != 1 ||
            (!input.inputs.front().isFree() &&
             (picked == input.refs.end() || picked->second.size() != 1))) {
            refuse("motif: needs one body and one face");
        }
        const FeatureOutput& body = input.inputs.front();
        const std::uint32_t faceId = body.isFree() ? 0 : picked->second.front().id;
        spec.at = {valueOf(input.params, "u"), valueOf(input.params, "v")};
        spec.degrees = valueOf(input.params, "angle");
        spec.prefix = elementName(input.feature, "");
        FeatureOutput output;
        output.body = input.feature.outputs.at(0);
        if (!body.isFree() && takesExactLettering(context.kernel, body.solid, faceId)) {
            const LetteringPlace place =
                letteringPlace(context.kernel, body.solid, faceId, numberOf(input.params, "around"),
                               numberOf(input.params, "upright"));
            spec.frame = place.frame;
            spec.round = place.round;
            spec.degrees += place.degrees;
            const geo::NamedSolid on{body.solid, body.faces};
            geo::NamedSolid made = mode == MotifMode::through
                                       ? context.kernel.cutThrough(on, faceId, spec)
                                       : context.kernel.relief(on, faceId, spec);
            if (mode == MotifMode::through) {
                const int parts = context.kernel.measure(made.solid).solids;
                if (parts > context.kernel.measure(body.solid).solids) {
                    hint.numbers["looseParts"] = parts;
                    hint.where = loosePart(context.kernel.signatures(made.solid));
                }
            }
            output.solid = std::move(made.solid);
            output.faces = std::move(made.faces);
            output.history = std::move(made.history);
            return output;
        }
        if (context.meshKernel == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "motif: there is no mesh kernel");
        }
        const InkGround ground =
            body.isFree() ? InkGround::onBody(*context.meshKernel, body.mesh, input.turn)
                          : InkGround::onFace(context.kernel, body.solid, faceId, input.turn);
        InkPlace kept;
        double* const numbers[] = {&kept.at.x,  &kept.at.y, &kept.at.z, &kept.out.x, &kept.out.y,
                                   &kept.out.z, &kept.u.x,  &kept.u.y,  &kept.u.z};
        for (std::size_t i = 0; i < inkPlaceNames().size(); ++i) {
            *numbers[i] = numberOf(input.params, inkPlaceNames()[i]);
        }
        const auto frame = ground.find(kept);
        if (!frame) {
            throw geo::GeometryError(geo::GeometryErrorCode::placeLost,
                                     "motif: the surface is not where it was", "place");
        }
        spec.frame = *frame;
        if (mode == MotifMode::through) {
            const int before =
                context.meshKernel
                    ->topology(context.meshKernel->fromTriangles(ground.surface().soup()))
                    .parts;
            output.mesh = cutThroughGround(context.kernel, *context.meshKernel, ground, spec);
            const int parts = context.meshKernel->topology(output.mesh).parts;
            if (parts > before) {
                hint.numbers["looseParts"] = parts;
                hint.where = loosePart(context.meshKernel->triangles(output.mesh));
            }
        } else {
            output.mesh = reliefOnGround(context.kernel, *context.meshKernel, ground, spec);
            if (spec.layers.size() > 1) {
                hint.numbers["oneColour"] = 1.0; // a free-form body has no faces to paint
            }
        }
        return output;
    }

    std::unique_ptr<MotifShelf> shelf_ = std::make_unique<MotifShelf>();
};

} // namespace

std::optional<MotifMode> motifModeFrom(std::string_view word) noexcept {
    for (const MotifMode mode :
         {MotifMode::raised, MotifMode::engraved, MotifMode::through, MotifMode::body}) {
        if (word == motifModeWord(mode)) {
            return mode;
        }
    }
    return std::nullopt;
}

const char* motifModeWord(MotifMode mode) noexcept {
    switch (mode) {
    case MotifMode::raised:
        return "raised";
    case MotifMode::engraved:
        return "engraved";
    case MotifMode::through:
        return "through";
    case MotifMode::body:
        return "body";
    }
    return "raised";
}

std::vector<double> motifHeights(MotifMode mode, const std::vector<int>& levels) {
    const int highest = levels.empty() ? 0 : *std::ranges::max_element(levels);
    std::vector<double> heights;
    heights.reserve(levels.size());
    for (const int level : levels) {
        switch (mode) {
        case MotifMode::raised:
            heights.push_back(0.6 + 0.4 * level);
            break;
        case MotifMode::engraved: // the mirror image: the lowest layer lies deepest
            heights.push_back(0.6 + 0.4 * (highest - level));
            break;
        case MotifMode::body:
            heights.push_back(2.0 + 0.6 * level);
            break;
        case MotifMode::through:
            heights.push_back(0.0);
            break;
        }
    }
    return heights;
}

std::string motifLayerValue(std::size_t layer) {
    return "layer" + std::to_string(layer + 1);
}

std::string motifLayerFaces(const Feature& step, std::size_t layer) {
    return elementName(step, "layer" + std::to_string(layer + 1) + "/*");
}

namespace detail {
std::unique_ptr<const core::FeatureType> makeMotifType() {
    return std::make_unique<MotifType>();
}
} // namespace detail

} // namespace fission::features
