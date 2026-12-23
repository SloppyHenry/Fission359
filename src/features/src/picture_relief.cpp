// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/features/picture_relief.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <set>
#include <utility>

namespace fission::features {

namespace {

using std::numbers::pi;

// Between the frame and the picture the thickness jumps: the wall between them is this wide.
constexpr double kFrameStep = 0.01;

// Points along one side of the relief: the frame, the picture, the frame.
struct Side {
    std::size_t frameCells = 0; ///< On each side; 0 = no frame.
    std::size_t picturePoints = 0;
    std::size_t points() const {
        return picturePoints + (frameCells > 0 ? 2 * (frameCells + 1) : 0);
    }
};

Side sideOf(double length, double frame, double spacing) {
    Side side;
    if (frame > 0.0) {
        side.frameCells =
            static_cast<std::size_t>(std::max(1.0, std::ceil(frame / spacing - 1e-9)));
    }
    const double inner = std::max(length - 2.0 * frame, 0.0);
    side.picturePoints =
        static_cast<std::size_t>(std::max(1.0, std::ceil(inner / spacing - 1e-9))) + 1;
    return side;
}

std::size_t roundColumns(double width, double spacing) {
    return static_cast<std::size_t>(std::max(24.0, std::ceil(width / spacing - 1e-9)));
}

// The places along a side (mm from its start) and where each lies in the picture (0..1), or -1 on
// the frame.
struct Places {
    std::vector<double> at;
    std::vector<double> inPicture;
};

Places placesOf(double length, double frame, const Side& side) {
    Places places;
    const auto addFrame = [&](double start) {
        for (std::size_t i = 0; i <= side.frameCells; ++i) {
            places.at.push_back(start + frame * static_cast<double>(i) /
                                            static_cast<double>(side.frameCells));
            places.inPicture.push_back(-1.0);
        }
    };
    const double inner = length - 2.0 * frame;
    const double step = side.frameCells > 0 ? std::min(kFrameStep, inner / 10.0) : 0.0;
    if (side.frameCells > 0) {
        addFrame(0.0);
    }
    for (std::size_t i = 0; i < side.picturePoints; ++i) {
        const double part = static_cast<double>(i) / static_cast<double>(side.picturePoints - 1);
        const double along = step + (inner - 2.0 * step) * part;
        places.at.push_back(frame + along);
        places.inPicture.push_back(along / inner);
    }
    if (side.frameCells > 0) {
        addFrame(length - frame);
    }
    return places;
}

// What one place takes from the pixels along one direction: an average over the distance of the
// places when the picture is finer than the grid, else a mix of the two nearest pixels.
struct Mix {
    int first = 0;
    std::vector<float> weights;
};

std::vector<Mix> mixes(const std::vector<double>& inPicture, int pixels, double pixelsPerPlace) {
    const double reach = std::max(1.0, pixelsPerPlace);
    std::vector<Mix> all;
    all.reserve(inPicture.size());
    for (const double place : inPicture) {
        Mix mix;
        if (place >= 0.0) {
            const double x = std::clamp(place * pixels - 0.5, 0.0, pixels - 1.0);
            mix.first = std::max(0, static_cast<int>(std::ceil(x - reach)));
            const int last = std::min(pixels - 1, static_cast<int>(std::floor(x + reach)));
            double sum = 0.0;
            for (int k = mix.first; k <= last; ++k) {
                sum += std::max(0.0, 1.0 - std::abs(k - x) / reach);
            }
            for (int k = mix.first; k <= last; ++k) {
                mix.weights.push_back(
                    static_cast<float>(std::max(0.0, 1.0 - std::abs(k - x) / reach) / sum));
            }
        }
        all.push_back(std::move(mix));
    }
    return all;
}

} // namespace

std::optional<ReliefShape> parseReliefShape(std::string_view word) {
    if (word == "flat") {
        return ReliefShape::flat;
    }
    if (word == "curved") {
        return ReliefShape::curved;
    }
    if (word == "cylinder") {
        return ReliefShape::cylinder;
    }
    if (word == "sphere") {
        return ReliefShape::sphere;
    }
    return std::nullopt;
}

ReliefSize reliefSize(const ReliefSpec& spec, double ratio) {
    if (spec.shape == ReliefShape::cylinder) {
        const double round = 2.0 * pi * spec.radius;
        return {round, round * ratio + 2.0 * spec.frameWidth};
    }
    return {spec.width, (spec.width - 2.0 * spec.frameWidth) * ratio + 2.0 * spec.frameWidth};
}

ReliefBox reliefBox(const ReliefSpec& spec, double ratio) {
    const ReliefSize size = reliefSize(spec, ratio);
    const double inner = spec.radius;
    const double outer = spec.radius + spec.maxThickness;
    ReliefBox box;
    switch (spec.shape) {
    case ReliefShape::flat:
        return {size.width, size.height, spec.maxThickness, {}};
    case ReliefShape::cylinder:
        return {2.0 * outer, 2.0 * outer, size.height, {}};
    case ReliefShape::curved: {
        const double half = std::min(size.width / (2.0 * inner), pi);
        const double front = -outer;
        const double back = -(half <= pi / 2.0 ? inner : outer) * std::cos(half);
        box.sizeX = 2.0 * (half >= pi / 2.0 ? outer : outer * std::sin(half));
        box.sizeY = back - front;
        box.sizeZ = size.height;
        box.shift = {0.0, -(front + back) / 2.0, 0.0};
        return box;
    }
    case ReliefShape::sphere: {
        const auto across = [&](double half) {
            return 2.0 * outer * std::sin(std::min(half / inner, pi / 2.0));
        };
        const double corner =
            std::min(std::hypot(size.width, size.height) / (2.0 * inner), pi / 2.0);
        // Seen from above, an edge bends inwards towards its corners: its middle is widest.
        box.sizeX = across(size.width / 2.0);
        box.sizeY = across(size.height / 2.0);
        const double low = inner * std::cos(corner);
        box.sizeZ = outer - low;
        box.shift = {0.0, 0.0, -low};
        return box;
    }
    }
    return box;
}

ReliefPlan planRelief(const ReliefSpec& spec, double ratio, std::size_t maxTriangles) {
    const ReliefSize size = reliefSize(spec, ratio);
    const bool closed = spec.shape == ReliefShape::cylinder;
    // Never finer than what can be counted: a huge relief starts at a spacing near the limit.
    const double atLeast =
        std::sqrt(size.width * size.height * 4.0 / static_cast<double>(maxTriangles)) / 4.0;
    ReliefPlan plan;
    plan.spacing = std::max(spec.spacing, atLeast);
    plan.coarser = plan.spacing > spec.spacing;
    for (int attempt = 0; attempt < 200; ++attempt) {
        plan.columns = closed ? roundColumns(size.width, plan.spacing)
                              : sideOf(size.width, spec.frameWidth, plan.spacing).points();
        plan.rows = sideOf(size.height, spec.frameWidth, plan.spacing).points();
        const std::size_t across = closed ? plan.columns : plan.columns - 1;
        const std::size_t up = plan.rows - 1;
        plan.triangles = 4 * across * up + 4 * across + (closed ? 0 : 4 * up);
        if (plan.triangles <= maxTriangles) {
            break;
        }
        plan.coarser = true;
        plan.spacing *= std::max(1.002, std::sqrt(static_cast<double>(plan.triangles) /
                                                  static_cast<double>(maxTriangles)));
    }
    return plan;
}

ReliefGrid reliefGrid(const BrightPicture& picture, const ReliefSpec& spec, const ReliefPlan& plan,
                      const core::CancelToken& cancel) {
    const double ratio = static_cast<double>(picture.height) / picture.width;
    const ReliefSize size = reliefSize(spec, ratio);
    Places across;
    if (spec.shape == ReliefShape::cylinder) {
        for (std::size_t i = 0; i < plan.columns; ++i) {
            const double part = static_cast<double>(i) / static_cast<double>(plan.columns);
            across.at.push_back(size.width * part);
            across.inPicture.push_back(part);
        }
    } else {
        across = placesOf(size.width, spec.frameWidth,
                          sideOf(size.width, spec.frameWidth, plan.spacing));
    }
    Places up =
        placesOf(size.height, spec.frameWidth, sideOf(size.height, spec.frameWidth, plan.spacing));

    ReliefGrid grid;
    for (const double at : across.at) {
        grid.u.push_back(at - size.width / 2.0);
    }
    grid.v = up.at;
    for (double& place : up.inPicture) {
        place = place >= 0.0 ? 1.0 - place : place; // pixels count from the top
    }
    const double pictureWidth =
        size.width - (spec.shape == ReliefShape::cylinder ? 0.0 : 2.0 * spec.frameWidth);
    const double perPlace = picture.width / pictureWidth * plan.spacing;
    const std::vector<Mix> mixU = mixes(across.inPicture, picture.width, perPlace);
    const std::vector<Mix> mixV = mixes(up.inPicture, picture.height, perPlace);

    const std::size_t columns = grid.u.size();
    const auto pictureRows = static_cast<std::size_t>(picture.height);
    std::vector<float> narrow(columns * pictureRows, 0.0F);
    for (std::size_t y = 0; y < pictureRows; ++y) {
        if (cancel.stop_requested()) {
            return {};
        }
        const float* row = picture.light.data() + y * static_cast<std::size_t>(picture.width);
        for (std::size_t i = 0; i < columns; ++i) {
            float sum = 0.0F;
            for (std::size_t k = 0; k < mixU[i].weights.size(); ++k) {
                sum += mixU[i].weights[k] * row[static_cast<std::size_t>(mixU[i].first) + k];
            }
            narrow[y * columns + i] = sum;
        }
    }
    grid.thickness.assign(columns * grid.v.size(), spec.maxThickness);
    std::vector<float> line(columns);
    for (std::size_t j = 0; j < grid.v.size(); ++j) {
        if (cancel.stop_requested()) {
            return {};
        }
        if (mixV[j].weights.empty()) {
            continue; // the frame
        }
        std::fill(line.begin(), line.end(), 0.0F);
        for (std::size_t k = 0; k < mixV[j].weights.size(); ++k) {
            const float* row =
                narrow.data() + (static_cast<std::size_t>(mixV[j].first) + k) * columns;
            for (std::size_t i = 0; i < columns; ++i) {
                line[i] += mixV[j].weights[k] * row[i];
            }
        }
        for (std::size_t i = 0; i < columns; ++i) {
            if (mixU[i].weights.empty()) {
                continue;
            }
            const double plain = (static_cast<double>(line[i]) - 0.5) * spec.contrast + 0.5;
            double tone = std::pow(std::clamp(plain, 0.0, 1.0), 1.0 / spec.gamma);
            if (spec.darkIsThick) {
                tone = 1.0 - tone;
            }
            grid.thickness[j * columns + i] =
                spec.minThickness + (spec.maxThickness - spec.minThickness) * tone;
        }
    }
    return grid;
}

geo::TriangleSoup reliefTriangles(const ReliefGrid& grid, const ReliefSpec& spec, double ratio,
                                  const core::CancelToken& cancel) {
    const std::size_t columns = grid.u.size();
    const std::size_t rows = grid.v.size();
    if (columns < 2 || rows < 2 || grid.thickness.size() != columns * rows) {
        return {};
    }
    const bool closed = spec.shape == ReliefShape::cylinder;
    const geo::Point3d shift = reliefBox(spec, ratio).shift;
    const double middleV = grid.v.back() / 2.0;
    const auto place = [&](double u, double v, double t) -> geo::Point3d {
        geo::Point3d p;
        switch (spec.shape) {
        case ReliefShape::flat:
            p = {u, v - middleV, t};
            break;
        case ReliefShape::curved:
        case ReliefShape::cylinder: {
            const double angle = u / spec.radius;
            const double r = spec.radius + t;
            p = {r * std::sin(angle), -r * std::cos(angle), v};
            break;
        }
        case ReliefShape::sphere: {
            // Distances and directions from the top of the dome are those of the picture.
            const double y = v - middleV;
            const double far = std::hypot(u, y);
            const double angle = far / spec.radius;
            const double r = spec.radius + t;
            const double out = far > 0.0 ? r * std::sin(angle) / far : 0.0;
            p = {u * out, y * out, r * std::cos(angle)};
            break;
        }
        }
        return {p.x + shift.x, p.y + shift.y, p.z + shift.z};
    };

    geo::TriangleSoup soup;
    soup.positions.reserve(2 * columns * rows);
    soup.indices.reserve(12 * columns * rows);
    // Front and back of a point; without any thickness they are one point.
    std::vector<std::uint32_t> front(columns * rows);
    std::vector<std::uint32_t> back(columns * rows);
    for (std::size_t j = 0; j < rows; ++j) {
        if (cancel.stop_requested()) {
            return {};
        }
        for (std::size_t i = 0; i < columns; ++i) {
            const std::size_t at = j * columns + i;
            const double t = grid.thickness[at];
            back[at] = static_cast<std::uint32_t>(soup.positions.size());
            soup.positions.push_back(place(grid.u[i], grid.v[j], 0.0));
            front[at] = back[at];
            if (t > 1e-6) {
                front[at] = static_cast<std::uint32_t>(soup.positions.size());
                soup.positions.push_back(place(grid.u[i], grid.v[j], t));
            }
        }
    }
    const auto add = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        if (a != b && b != c && c != a) {
            soup.indices.insert(soup.indices.end(), {a, b, c});
        }
    };
    const auto leaf = [&](std::size_t a, std::size_t b, std::size_t c) {
        if (front[a] == back[a] && front[b] == back[b] && front[c] == back[c]) {
            return; // nothing here
        }
        add(front[a], front[b], front[c]);
        add(back[a], back[c], back[b]);
    };
    // The side wall under an outer edge that runs from a to b, seen from the front with the
    // relief on its left.
    const auto wall = [&](std::size_t a, std::size_t b) {
        add(back[a], back[b], front[b]);
        add(back[a], front[b], front[a]);
    };
    const std::size_t across = closed ? columns : columns - 1;
    for (std::size_t j = 0; j + 1 < rows; ++j) {
        if (cancel.stop_requested()) {
            return {};
        }
        for (std::size_t i = 0; i < across; ++i) {
            const std::size_t next = (i + 1) % columns;
            const std::size_t a = j * columns + i;
            const std::size_t b = j * columns + next;
            const std::size_t c = (j + 1) * columns + next;
            const std::size_t d = (j + 1) * columns + i;
            leaf(a, b, c);
            leaf(a, c, d);
        }
        if (!closed) {
            wall((j + 1) * columns, j * columns);
            wall(j * columns + columns - 1, (j + 1) * columns + columns - 1);
        }
    }
    for (std::size_t i = 0; i < across; ++i) {
        const std::size_t next = (i + 1) % columns;
        wall(i, next);
        wall((rows - 1) * columns + next, (rows - 1) * columns + i);
    }
    return soup;
}

geo::TriangleSoup reliefOnFace(ReliefGrid grid, const ReliefSpec& spec, double ratio, bool engraved,
                               const FacePlace& place, const core::CancelToken& cancel) {
    bool changes = false;
    for (double& t : grid.thickness) {
        const double step = engraved ? spec.maxThickness - t : t;
        changes = changes || step > 1e-6;
        // A place that changes nothing ends inside the overlap: never level with the face.
        t = step > 1e-6 ? step + kFaceOverlap : 0.5 * kFaceOverlap;
    }
    if (!changes) {
        return {};
    }
    ReliefSpec flat = spec;
    flat.shape = ReliefShape::flat;
    geo::TriangleSoup soup = reliefTriangles(grid, flat, ratio, cancel);
    for (geo::Point3d& p : soup.positions) {
        const double h = engraved ? kFaceOverlap - p.z : p.z - kFaceOverlap;
        p = {place.middle.x + p.x * place.right.x + p.y * place.top.x + h * place.out.x,
             place.middle.y + p.x * place.right.y + p.y * place.top.y + h * place.out.y,
             place.middle.z + p.x * place.right.z + p.y * place.top.z + h * place.out.z};
    }
    if (engraved) { // upside down is a mirror image: the triangles turn round
        for (std::size_t t = 0; t + 2 < soup.indices.size(); t += 3) {
            std::swap(soup.indices[t + 1], soup.indices[t + 2]);
        }
    }
    return soup;
}

geo::TriangleSoup columnOverFace(const geo::TriangleSoup& triangles, const geo::Point3d& out,
                                 double below, double above) {
    geo::TriangleSoup column;
    const auto count = static_cast<std::uint32_t>(triangles.positions.size());
    for (const double h : {-below, above}) {
        for (const geo::Point3d& p : triangles.positions) {
            column.positions.push_back({p.x + h * out.x, p.y + h * out.y, p.z + h * out.z});
        }
    }
    // An edge that only one triangle has belongs to the rim (of the face or of a hole in it).
    std::set<std::pair<std::uint32_t, std::uint32_t>> ways;
    for (std::size_t t = 0; t + 2 < triangles.indices.size(); t += 3) {
        const std::uint32_t corner[3] = {triangles.indices[t], triangles.indices[t + 1],
                                         triangles.indices[t + 2]};
        column.indices.insert(column.indices.end(),
                              {corner[0] + count, corner[1] + count, corner[2] + count});
        column.indices.insert(column.indices.end(), {corner[0], corner[2], corner[1]});
        for (int i = 0; i < 3; ++i) {
            ways.insert({corner[i], corner[(i + 1) % 3]});
        }
    }
    for (const auto& [a, b] : ways) {
        if (!ways.contains({b, a})) {
            column.indices.insert(column.indices.end(), {a, b, b + count});
            column.indices.insert(column.indices.end(), {a, b + count, a + count});
        }
    }
    return column;
}

} // namespace fission::features
