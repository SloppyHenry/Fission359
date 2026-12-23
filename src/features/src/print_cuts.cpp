// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/features/print_cuts.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "fission/features/split_connectors.h"

namespace fission::features {

namespace {

using Vec = std::array<double, 3>;
constexpr double kTiny = 1e-6;
constexpr double kWallBetween = 2.0;  ///< between the holes of two pegs (mm)
constexpr double kThinnestPair = 3.0; ///< thinner pegs break: then one thicker one (mm)

struct Span {
    double at = 0.0;   ///< the middle of a peg on an axis
    double keep = 0.0; ///< how far a cut has to stay away from it
};

struct Part {
    Vec low{};
    Vec high{};
    Vec from{}; ///< the part of the body this is, without pegs
    Vec to{};
    std::array<std::vector<Span>, 3> pegs;
};

// The box of what the mesh has between `from` and `to`: every triangle is clipped.
bool clippedBox(const geo::TriangleMesh& mesh, const Vec& from, const Vec& to, Vec& low,
                Vec& high) {
    constexpr double kFar = std::numeric_limits<double>::infinity();
    low = {kFar, kFar, kFar};
    high = {-kFar, -kFar, -kFar};
    std::vector<Vec> shape;
    std::vector<Vec> next;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        shape.clear();
        for (std::size_t k = 0; k < 3; ++k) {
            const geo::Point3f& p = mesh.positions[mesh.indices[t + k]];
            shape.push_back({p.x, p.y, p.z});
        }
        for (std::size_t side = 0; side < 6 && !shape.empty(); ++side) {
            const std::size_t axis = side / 2;
            const double sign = side % 2 == 0 ? 1.0 : -1.0;
            const double edge = side % 2 == 0 ? from[axis] : to[axis];
            next.clear();
            for (std::size_t i = 0; i < shape.size(); ++i) {
                const Vec& a = shape[i];
                const Vec& b = shape[(i + 1) % shape.size()];
                const double da = sign * (a[axis] - edge);
                const double db = sign * (b[axis] - edge);
                if (da >= 0.0) {
                    next.push_back(a);
                }
                if ((da < 0.0) != (db < 0.0)) {
                    const double share = da / (da - db);
                    Vec cut{};
                    for (std::size_t k = 0; k < 3; ++k) {
                        cut[k] = a[k] + share * (b[k] - a[k]);
                    }
                    cut[axis] = edge;
                    next.push_back(cut);
                }
            }
            shape.swap(next);
        }
        for (const Vec& p : shape) {
            for (std::size_t k = 0; k < 3; ++k) {
                low[k] = std::min(low[k], p[k]);
                high[k] = std::max(high[k], p[k]);
            }
        }
    }
    return low[0] <= high[0];
}

// The box of a part: from the mesh, but where that ends (nearly) at the side of `whole`, there. A
// mesh lies a little inside a round body.
bool measure(const geo::TriangleMesh& mesh, const Vec& wholeLow, const Vec& wholeHigh, Part& part) {
    if (!clippedBox(mesh, part.from, part.to, part.low, part.high)) {
        return false;
    }
    constexpr double kNear = 0.3;
    for (std::size_t k = 0; k < 3; ++k) {
        const double low = std::max(part.from[k], wholeLow[k]);
        const double high = std::min(part.to[k], wholeHigh[k]);
        part.low[k] = part.low[k] - low < kNear ? low : part.low[k];
        part.high[k] = high - part.high[k] < kNear ? high : part.high[k];
    }
    return true;
}

// Where the first of `parts - 1` cuts goes on a length from `low` to `high`; every part but the
// last carries pegs. Nothing when that many parts do not do.
std::optional<double> firstCut(double low, double high, double bed, double peg, int parts,
                               const std::vector<Span>& pegs) {
    const double length = high - low;
    const auto fits = [&](double cut) {
        const double rest = high - cut;
        const double restNeeds = parts == 2 ? rest : (rest - peg) / (parts - 1) + peg;
        return cut > low + kTiny && rest > kTiny && cut - low + peg <= bed + kTiny &&
               restNeeds <= bed + kTiny;
    };
    const auto isClear = [&](double cut) {
        return std::all_of(pegs.begin(), pegs.end(),
                           [&](const Span& span) { return std::abs(cut - span.at) >= span.keep; });
    };
    const double even = low + length / parts;
    const double tight = low + (length - peg) / parts; // as long as the others, pegs included
    const auto tenths = [](double value) { return std::round(value * 10.0) / 10.0; };
    for (const double start : {parts == 2 ? even : tenths(even), tenths(tight), tight}) {
        if (!fits(start)) {
            continue;
        }
        for (int step = 0; step <= 120; ++step) { // to both sides, half a millimetre each time
            const double cut = start + (step % 2 == 0 ? 0.25 * step : -0.25 * (step + 1));
            if (fits(cut) && isClear(cut)) {
                return cut;
            }
        }
    }
    return std::nullopt;
}

// Two pegs; another number when a later cut of the same length would meet one of them.
int pegCount(double length, double bed, double pegLength, double keep) {
    if (length <= bed + kTiny) {
        return 2;
    }
    const int parts =
        std::max(2, static_cast<int>(std::ceil((length - pegLength) / (bed - pegLength) - kTiny)));
    int best = 2;
    double most = -1.0;
    for (const int count : {2, 3, 4, 1}) {
        double nearest = length;
        for (int peg = 1; peg <= count; ++peg) {
            for (int cut = 1; cut < parts; ++cut) {
                nearest =
                    std::min(nearest, std::abs(length * peg / (count + 1) - length * cut / parts));
            }
        }
        if (nearest >= keep) {
            return count;
        }
        if (nearest > most) {
            most = nearest;
            best = count;
        }
    }
    return best;
}

} // namespace

std::optional<std::vector<PrintCut>> planPrintCuts(const geo::TriangleMesh& mesh,
                                                   const geo::Bounds& box,
                                                   const std::array<double, 3>& bed,
                                                   double pegLength, double clearance) {
    const Vec wholeLow{box.min.x, box.min.y, box.min.z};
    const Vec wholeHigh{box.max.x, box.max.y, box.max.z};
    if (!(std::min({bed[0], bed[1], bed[2]}) > 2.0 * pegLength)) {
        return std::nullopt;
    }
    std::vector<Part> parts(1);
    parts[0].low = parts[0].from = wholeLow;
    parts[0].high = parts[0].to = wholeHigh;
    std::vector<PrintCut> cuts;
    std::size_t at = 0;
    while (at < parts.size()) {
        const Part part = parts[at];
        Vec size{};
        for (std::size_t k = 0; k < 3; ++k) {
            size[k] = part.high[k] - part.low[k];
        }
        // The side that is over by the largest share; a body that fits: its longest one.
        std::size_t axis = 0;
        for (std::size_t k = 1; k < 3; ++k) {
            axis = size[k] / bed[k] > size[axis] / bed[axis] + 1e-9 ? k : axis;
        }
        const bool tooLarge = size[axis] > bed[axis] + kTiny;
        if (!tooLarge && !cuts.empty()) {
            ++at;
            continue;
        }
        if (!tooLarge) {
            axis = 0;
            for (std::size_t k = 1; k < 3; ++k) {
                axis = size[k] > size[axis] + 1e-9 ? k : axis;
            }
        }
        if (cuts.size() >= kMostPrintCuts) {
            return std::nullopt;
        }
        std::optional<double> position;
        if (!tooLarge) {
            position = part.low[axis] + size[axis] / 2.0;
        }
        const int fewest =
            std::max(2, static_cast<int>(
                            std::ceil((size[axis] - pegLength) / (bed[axis] - pegLength) - kTiny)));
        for (int count = fewest; !position && count <= fewest + 3; ++count) {
            position = firstCut(part.low[axis], part.high[axis], bed[axis], pegLength, count,
                                part.pegs[axis]);
        }
        // Where the body ends before the pegs of an earlier cut do, a cut could miss it.
        if (!position || !(*position > part.from[axis]) || !(*position < part.to[axis])) {
            return std::nullopt;
        }

        const std::size_t u = axis == 0 ? 1 : 0;
        const std::size_t v = axis == 2 ? 1 : 2;
        PrintCut cut;
        cut.part = at;
        cut.axis = static_cast<int>(axis);
        cut.position = *position;
        cut.anchor = {part.low[u] + size[u] / 2.0, part.low[v] + size[v] / 2.0};
        // A third of the thinner side of the cut, at most 6 mm. Two holes need a wall between them
        // that prints: thinner pegs on a small cut, and a single one when they would get too thin.
        const auto halves = [](double value) { return std::floor(value * 2.0) / 2.0; };
        const std::size_t along = size[u] >= size[v] ? u : v;
        const double single =
            std::max(2.0, std::min(6.0, halves(std::min(size[u], size[v]) / 3.0)));
        const double pair =
            std::min(single, halves(size[along] / 3.0 - 2.0 * clearance - kWallBetween));
        cut.diameter = pair >= kThinnestPair ? pair : single;
        const double keep = cut.diameter / 2.0 + clearance + 3.0;
        cut.pegs = pair >= kThinnestPair ? pegCount(size[along], bed[along], pegLength, keep) : 1;
        cuts.push_back(cut);

        Part lower = part;
        Part upper = part;
        lower.to[axis] = *position;
        upper.from[axis] = *position;
        if (!measure(mesh, wholeLow, wholeHigh, lower) ||
            !measure(mesh, wholeLow, wholeHigh, upper)) {
            return std::nullopt;
        }
        lower.high[axis] = std::max(lower.high[axis], *position + pegLength);
        // Pegs of earlier cuts still stand out of the parts on their side.
        for (std::size_t k = 0; k < 3; ++k) {
            if (k != axis && part.high[k] > part.to[k] + kTiny) {
                lower.high[k] = std::max(lower.high[k], part.high[k]);
                upper.high[k] = std::max(upper.high[k], part.high[k]);
            }
        }
        if (part.high[axis] > part.to[axis] + kTiny) {
            upper.high[axis] = std::max(upper.high[axis], part.high[axis]);
        }
        geo::Bounds section;
        section.min = {part.low[0], part.low[1], part.low[2]};
        section.max = {part.high[0], part.high[1], part.high[2]};
        for (const ConnectorSpot& spot : connectorSpots(section, cut.axis, cut.pegs)) {
            for (Part* half : {&lower, &upper}) {
                half->pegs[u].push_back({spot.c1, keep});
                half->pegs[v].push_back({spot.c2, keep});
            }
        }
        parts[at] = std::move(lower);
        parts.insert(parts.begin() + static_cast<std::ptrdiff_t>(at) + 1, std::move(upper));
    }
    return cuts;
}

} // namespace fission::features
