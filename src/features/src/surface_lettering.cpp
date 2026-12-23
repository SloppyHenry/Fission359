// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/features/surface_lettering.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/mesh_repair.h"

namespace fission::features {

namespace {

// A free-form surface that moved by more than this (mm), or turned by more, is not the same place.
constexpr double kSamePlace = 0.05;
constexpr double kSameWay = 0.9986; // cosine of 3 degrees

double dot(const geo::Point3d& a, const geo::Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
geo::Point3d cross(const geo::Point3d& a, const geo::Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double lengthOf(const geo::Point3d& a) {
    return std::hypot(a.x, a.y, a.z);
}

// The frame at a spot whose u runs as nearly along `way` as the surface lets it.
std::optional<geo::SketchFrame> frameAlong(const geo::SurfaceSpot& spot, const geo::Point3d& way) {
    const double lean = dot(way, spot.out);
    geo::Point3d u{way.x - lean * spot.out.x, way.y - lean * spot.out.y, way.z - lean * spot.out.z};
    const double length = lengthOf(u);
    if (!(length > 0.05)) {
        return std::nullopt;
    }
    u = {u.x / length, u.y / length, u.z / length};
    return geo::SketchFrame{spot.at, u, cross(spot.out, u)};
}

geo::TriangleSoup closedSoup(const geo::TriangleSoup& loose, std::vector<std::uint32_t>& kept) {
    geo::TriangleSoup soup = geo::weldedMesh(loose, &kept);
    if (geo::openSides(soup) != 0) { // the same corner, but for the last digits
        geo::TriangleSoup rounded = loose;
        for (geo::Point3d& p : rounded.positions) {
            p = {std::round(p.x * 1e7) / 1e7, std::round(p.y * 1e7) / 1e7,
                 std::round(p.z * 1e7) / 1e7};
        }
        soup = geo::weldedMesh(rounded, &kept);
    }
    return soup;
}

} // namespace

const std::array<const char*, 9>& inkPlaceNames() {
    static constexpr std::array<const char*, 9> names{
        "spotX", "spotY", "spotZ", "spotNx", "spotNy", "spotNz", "spotUx", "spotUy", "spotUz"};
    return names;
}

std::map<std::string, double> valuesOf(const InkPlace& place) {
    const double values[] = {place.at.x,  place.at.y, place.at.z, place.out.x, place.out.y,
                             place.out.z, place.u.x,  place.u.y,  place.u.z};
    std::map<std::string, double> out;
    for (std::size_t i = 0; i < inkPlaceNames().size(); ++i) {
        out[inkPlaceNames()[i]] = values[i];
    }
    return out;
}

InkGround::InkGround(geo::InkSurface surface, bool free, const geo::Angles& turn)
    : surface_(std::move(surface)), free_(free) {
    const geo::Matrix3 matrix = geo::rotationOf(turn);
    axes_ = {matrix.apply({1, 0, 0}), matrix.apply({0, 1, 0}), matrix.apply({0, 0, 1})};
    box_ = surface_.box(axes_);
}

InkGround InkGround::onFace(const geo::GeometryKernel& kernel, const geo::Solid& solid,
                            std::uint32_t faceId, const geo::Angles& turn) {
    std::vector<std::uint32_t> faces;
    const geo::TriangleSoup loose = kernel.faceTriangles(solid, geo::TessellationParams{}, faces);
    std::vector<std::uint32_t> kept;
    geo::TriangleSoup soup = closedSoup(loose, kept);
    std::vector<std::uint8_t> on;
    on.reserve(kept.size());
    for (const std::uint32_t triangle : kept) {
        on.push_back(faces.at(triangle) == faceId ? 1 : 0);
    }
    return {geo::InkSurface(std::move(soup), std::move(on)), false, turn};
}

InkGround InkGround::onBody(const geo::MeshKernel& meshes, const geo::MeshBody& body,
                            const geo::Angles& turn) {
    return {geo::InkSurface(meshes.triangles(body), {}), true, turn};
}

geo::Point3d InkGround::inBody(const geo::Point3d& way) const {
    return {dot(way, axes_[0]), dot(way, axes_[1]), dot(way, axes_[2])};
}

geo::Point3d InkGround::inSpace(const geo::Point3d& way) const {
    return {way.x * axes_[0].x + way.y * axes_[1].x + way.z * axes_[2].x,
            way.x * axes_[0].y + way.y * axes_[1].y + way.z * axes_[2].y,
            way.x * axes_[0].z + way.y * axes_[1].z + way.z * axes_[2].z};
}

std::optional<geo::SketchFrame>
InkGround::uprightAt(const std::optional<geo::Point3d>& point) const {
    std::optional<geo::SurfaceSpot> spot;
    if (point) {
        spot = surface_.nearest(*point);
    } else {
        const geo::Bounds box = surface_.box({{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}});
        const geo::Point3d middle{(box.min.x + box.max.x) / 2.0, (box.min.y + box.max.y) / 2.0,
                                  (box.min.z + box.max.z) / 2.0};
        spot = surface_.along({middle.x, box.min.y, middle.z}, {0, -1, 0});
        if (!spot) {
            spot = surface_.nearest({middle.x, box.min.y, middle.z});
        }
    }
    if (!spot) {
        return std::nullopt;
    }
    const geo::Point3d up =
        std::abs(spot->out.z) > 0.7 ? geo::Point3d{0, 1, 0} : geo::Point3d{0, 0, 1};
    return frameAlong(*spot, cross(up, spot->out));
}

InkPlace InkGround::placeOf(const geo::SketchFrame& frame) const {
    const geo::Point3d p = inBody(frame.origin);
    const auto share = [](double value, double low, double high) {
        return high - low > 1e-6 ? (value - low) / (high - low) : 0.0;
    };
    return {{share(p.x, box_.min.x, box_.max.x), share(p.y, box_.min.y, box_.max.y),
             share(p.z, box_.min.z, box_.max.z)},
            inBody(cross(frame.u, frame.v)),
            inBody(frame.u)};
}

std::optional<geo::SketchFrame> InkGround::find(const InkPlace& place, bool unsure) const {
    if (!(lengthOf(place.out) > 0.5)) {
        return unsure ? uprightAt(std::nullopt) : std::nullopt;
    }
    const geo::Point3d kept = inSpace({box_.min.x + place.at.x * (box_.max.x - box_.min.x),
                                       box_.min.y + place.at.y * (box_.max.y - box_.min.y),
                                       box_.min.z + place.at.z * (box_.max.z - box_.min.z)});
    const geo::Point3d out = inSpace(place.out);
    std::optional<geo::SurfaceSpot> spot = surface_.along(kept, out);
    if (free_) {
        const bool same = spot &&
                          lengthOf({spot->at.x - kept.x, spot->at.y - kept.y,
                                    spot->at.z - kept.z}) <= kSamePlace &&
                          dot(spot->out, out) >= kSameWay;
        if (!same && !unsure) {
            return std::nullopt;
        }
    }
    if (!spot && unsure) {
        spot = surface_.nearest(kept);
    }
    if (!spot) {
        return std::nullopt;
    }
    if (auto frame = frameAlong(*spot, inSpace(place.u))) {
        return frame;
    }
    return unsure ? uprightAt(spot->at) : std::nullopt;
}

geo::MeshBody embossOnGround(const geo::GeometryKernel& kernel, const geo::MeshKernel& meshes,
                             const InkGround& ground, const geo::EmbossSpec& spec) {
    const auto patch = ground.surface().patch(spec.frame);
    const auto refuse = [](const char* why, const char* subject) {
        return geo::GeometryError(geo::GeometryErrorCode::invalidInput, why, subject);
    };
    if (patch->area().empty()) {
        throw refuse("emboss: no surface at this place", "outside");
    }
    const std::vector<geo::AreaLoops> ink = kernel.inkOutlines(patch->area(), spec);
    const geo::MeshBody slab = meshes.extruded(ink, 1.0);
    const geo::InkResult made =
        geo::inkOnSurface(ground.surface(), *patch, meshes.triangles(slab), spec.height, spec.stop);
    if (made.stopped) {
        throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure, "emboss: asked to stop");
    }
    if (made.missed) {
        throw refuse("emboss: part of the ink has no surface below it", "outside");
    }
    if (made.largest) {
        geo::GeometryError error = refuse("emboss: too high or too deep here", "height");
        if (*made.largest >= 0.01) {
            error.withNumber("maxValue", *made.largest);
        }
        throw error;
    }
    return meshes.boolean(spec.height > 0.0 ? geo::BooleanOp::merge : geo::BooleanOp::subtract,
                          meshes.fromTriangles(ground.surface().soup()),
                          meshes.fromTriangles(made.tool));
}

geo::TextRoom textRoomOnGround(const geo::GeometryKernel& kernel, const InkGround& ground,
                               const geo::EmbossSpec& spec, double margin, bool anywhere) {
    const auto patch = ground.surface().patch(spec.frame);
    return patch->area().empty() ? geo::TextRoom{}
                                 : kernel.textRoomIn(patch->area(), spec, margin, anywhere);
}

bool takesExactLettering(const geo::GeometryKernel& kernel, const geo::Solid& solid,
                         std::uint32_t faceId) {
    const auto works = [](const auto& ask) {
        try {
            ask();
            return true;
        } catch (const geo::GeometryError& error) {
            if (error.code() != geo::GeometryErrorCode::invalidInput) {
                throw;
            }
            return false;
        }
    };
    return works([&] { kernel.flatFace(solid, faceId); }) ||
           works([&] { kernel.roundFace(solid, faceId); });
}

} // namespace fission::features
