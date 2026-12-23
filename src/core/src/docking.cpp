// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/docking.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>

#include "fission/core/sketch.h"
#include "fission/geo/error.h"

namespace fission::core {

namespace {

using geo::Point3d;

constexpr std::string_view kTipWord = "tip[";

double dot(const Point3d& a, const Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Point3d cross(const Point3d& a, const Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Point3d moved(const Point3d& a, const Point3d& way, double by) {
    return {a.x + by * way.x, a.y + by * way.y, a.z + by * way.z};
}

[[noreturn]] void refuse(const char* why) {
    throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, why, std::string(kDockSlot));
}

Point3d unit(const Point3d& v) {
    const double length = std::hypot(v.x, v.y, v.z);
    if (!(length > 1e-9)) {
        refuse("dock: the place has no direction");
    }
    return {v.x / length, v.y / length, v.z / length};
}

struct Reach {
    double from = std::numeric_limits<double>::max();
    double to = std::numeric_limits<double>::lowest();
};

// How far a face reaches along a direction. Exact for the straight borders of the faces used here.
Reach reachOf(const geo::GeometryKernel& kernel, const geo::Solid& solid, std::uint32_t face,
              const Point3d& way) {
    std::vector<std::uint32_t> owner;
    const geo::TriangleSoup soup = kernel.faceTriangles(solid, {}, owner);
    Reach reach;
    for (std::size_t t = 0; t < owner.size(); ++t) {
        if (owner[t] != face) {
            continue;
        }
        for (std::size_t c = 0; c < 3; ++c) {
            const double along = dot(soup.positions[soup.indices[3 * t + c]], way);
            reach.from = std::min(reach.from, along);
            reach.to = std::max(reach.to, along);
        }
    }
    if (reach.from > reach.to) {
        refuse("dock: the face is empty");
    }
    return reach;
}

const NamedLook* faceNamed(const BodyLooks& looks, const std::string& name) {
    const auto found = std::ranges::find(looks.faces, name, &NamedLook::name);
    return found == looks.faces.end() ? nullptr : &*found;
}

} // namespace

std::string tipName(const Feature& maker, int number) {
    return elementName(maker, std::string(kTipWord) + std::to_string(number) + "]");
}

std::optional<int> tipNumber(std::string_view name) {
    const std::size_t slash = name.rfind('/');
    if (slash == std::string_view::npos || name.empty() || name.back() != ']') {
        return std::nullopt;
    }
    std::string_view last = name.substr(slash + 1);
    if (!last.starts_with(kTipWord)) {
        return std::nullopt;
    }
    last.remove_prefix(kTipWord.size());
    last.remove_suffix(1);
    int number = 0;
    const char* const end = last.data() + last.size();
    const auto [after, error] = std::from_chars(last.data(), end, number);
    return error == std::errc() && after == end && number > 0 ? std::optional(number)
                                                              : std::nullopt;
}

std::optional<FoundTip> findTip(const Feature& maker, const FeatureType& type,
                                const ResolvedParams& params, int number, const BodyLooks& looks,
                                const PlacementFn& placement) {
    const std::vector<TipSpec> tips = type.tips(params);
    if (number < 1 || static_cast<std::size_t>(number) > tips.size()) {
        return std::nullopt;
    }
    const TipSpec& tip = tips[static_cast<std::size_t>(number) - 1];
    const NamedLook* left = faceNamed(looks, elementName(maker, tip.left));
    const NamedLook* right = faceNamed(looks, elementName(maker, tip.right));
    if (left == nullptr || right == nullptr) {
        return std::nullopt;
    }
    const std::vector<NamedLook>& list = tip.rounding.empty() ? looks.edges : looks.faces;
    const std::string rounding = tip.rounding.empty() ? "" : elementName(maker, tip.rounding);
    std::optional<std::size_t> index;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::vector<std::string>& beside = list[i].look.neighbours;
        const auto touches = [&](const NamedLook* side) {
            return std::ranges::binary_search(beside, side->name);
        };
        if (!touches(left) || !touches(right) || (!rounding.empty() && list[i].name != rounding)) {
            continue;
        }
        if (index) {
            return std::nullopt; // cut into pieces: which one is the tip?
        }
        index = i;
    }
    if (!index) {
        return std::nullopt;
    }
    const NamedLook& found = list[*index];
    FoundTip out;
    out.number = number;
    out.index = *index;
    out.target = {found.look.kind, found.name, found.id, {left->id, right->id}};
    out.ref.kind = found.look.kind;
    out.ref.name = tipName(maker, number);
    out.ref.look = toBodyFrame(found.look, placement(tipName(maker, number)));
    return out;
}

std::vector<FoundTip> tipsOf(const Document& document, const FeatureRegistry& registry,
                             const RecomputeResult& result, const BodyLooks& looks) {
    const PlacementFn placement = [&](const std::string& name) {
        return placementOf(document, registry, result.features, name);
    };
    std::vector<FoundTip> all;
    for (const Feature& maker : document.features()) {
        const FeatureType* type = registry.find(maker.type);
        const FeatureState* state = result.state(maker.id);
        if (type == nullptr || state == nullptr || state->status != FeatureStatus::ok) {
            continue;
        }
        const int count = static_cast<int>(type->tips(state->params).size());
        for (int number = 1; number <= count; ++number) {
            if (auto tip = findTip(maker, *type, state->params, number, looks, placement)) {
                all.push_back(std::move(*tip));
            }
        }
    }
    return all;
}

DockFrame dockFrame(const geo::GeometryKernel& kernel, const geo::Solid& solid,
                    const std::vector<geo::NamedFace>& faces, const ResolvedRef& target) {
    DockFrame frame;
    if (target.kind == ElementKind::face && target.sides.empty()) {
        const geo::FlatFace face = kernel.flatFace(solid, target.id); // refuses a curved one
        const SketchPlane plane = planeOnFace(face.centre, face.normal, face.longestEdge);
        frame.at = face.centre;
        frame.out = unit(face.normal);
        frame.side = plane.uAxis();
        frame.across = cross(frame.out, frame.side);
        const Reach length = reachOf(kernel, solid, target.id, frame.side);
        const Reach width = reachOf(kernel, solid, target.id, frame.across);
        frame.length = length.to - length.from;
        frame.width = width.to - width.from;
        return frame;
    }

    const geo::BodySignatures all = kernel.signatures(solid);
    const auto of = [](const std::vector<geo::ElementSignature>& list, std::uint32_t id) {
        const auto found = std::ranges::find(list, id, &geo::ElementSignature::id);
        if (found == list.end()) {
            refuse("dock: the element is not there");
        }
        return *found;
    };
    std::vector<std::uint32_t> beside = target.sides;
    if (beside.empty()) { // an edge: its two faces, in the order of their names
        beside = of(all.edges, target.id).faces;
        const auto nameOf = [&](std::uint32_t id) {
            const auto found = std::ranges::find(faces, id, &geo::NamedFace::faceId);
            return found == faces.end() ? std::string() : found->role;
        };
        std::ranges::sort(beside, {}, nameOf);
    }
    if (beside.size() != 2) {
        refuse("dock: the edge does not lie between two faces");
    }
    const geo::ElementSignature left = of(all.faces, beside[0]);
    const geo::ElementSignature right = of(all.faces, beside[1]);
    if (left.shape != geo::SignatureShape::plane || right.shape != geo::SignatureShape::plane) {
        refuse("dock: a face beside the edge is not flat");
    }
    frame.out = unit({left.direction.x + right.direction.x, left.direction.y + right.direction.y,
                      left.direction.z + right.direction.z});
    frame.side = unit(cross(right.direction, left.direction));
    frame.across = cross(frame.out, frame.side);
    if (target.kind == ElementKind::edge) {
        const geo::ElementSignature edge = of(all.edges, target.id);
        if (edge.shape != geo::SignatureShape::line) {
            refuse("dock: the edge is not straight");
        }
        frame.at = edge.centroid;
        frame.length = edge.size;
        return frame;
    }
    // The rounding of a tip: its outermost line, in the middle of its height.
    const geo::ElementSignature round = of(all.faces, target.id);
    if (round.shape != geo::SignatureShape::cylinder) {
        refuse("dock: the tip is not evenly round");
    }
    const Reach height = reachOf(kernel, solid, target.id, frame.side);
    // The rounding touches both walls, so its axis lies its radius behind each of them.
    const auto toAxis = [&](const geo::ElementSignature& wall) {
        return (dot(wall.direction, wall.centroid) - round.radius -
                dot(wall.direction, round.centroid)) /
               dot(wall.direction, frame.out);
    };
    if (std::abs(dot(left.direction, frame.out)) < 1e-6) {
        refuse("dock: the tip has no direction");
    }
    frame.at =
        moved(round.centroid, frame.out, (toAxis(left) + toAxis(right)) / 2.0 + round.radius);
    frame.at =
        moved(frame.at, frame.side, (height.from + height.to) / 2.0 - dot(frame.at, frame.side));
    frame.length = height.to - height.from;
    return frame;
}

} // namespace fission::core
