// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The motifs the program brings along (resources/motifs/, AP-5.9): each can be read, its layers lie
// on each other as the format wants it, it can be printed at its smallest width, and it stands on a
// plate as a valid body. How "can be printed" is measured, and why, is described in
// docs/arbeitspakete/anleitungen/AP-5.9.md.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/motif.h"

using Catch::Approx;
using fission::io::Motif;
using fission::io::MotifError;
namespace geo = fission::geo;

namespace {

constexpr double kBar = 0.8;    // mm: twice the nozzle, for bars and for gaps
constexpr double kShare = 0.05; // of the longer side: how far a point may run out thinner

std::vector<std::filesystem::path> files() {
    std::vector<std::filesystem::path> found;
    for (const auto& file : std::filesystem::recursive_directory_iterator(FISSION_MOTIFS_DIR)) {
        if (file.path().extension() == ".svg") {
            found.push_back(file.path());
        }
    }
    std::ranges::sort(found);
    return found;
}

Motif load(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    Motif motif;
    const fission::io::MotifProblem problem = readMotif(bytes, motif);
    INFO(path.string() << ": " << problem.detail);
    REQUIRE(problem.error == MotifError::none);
    return motif;
}

geo::Point2d at(const geo::LogoSegment& s, double t) {
    const auto& p = s.points;
    const double u = 1.0 - t;
    if (s.kind == geo::LogoSegment::Kind::line) {
        return {u * p[0].x + t * p[1].x, u * p[0].y + t * p[1].y};
    }
    if (s.kind == geo::LogoSegment::Kind::cubic) {
        const double a = u * u * u;
        const double b = 3 * u * u * t;
        const double c = 3 * u * t * t;
        const double d = t * t * t;
        return {a * p[0].x + b * p[1].x + c * p[2].x + d * p[3].x,
                a * p[0].y + b * p[1].y + c * p[2].y + d * p[3].y};
    }
    // The circle through three points.
    const double ax = p[1].x - p[0].x;
    const double ay = p[1].y - p[0].y;
    const double bx = p[2].x - p[0].x;
    const double by = p[2].y - p[0].y;
    const double cross = 2.0 * (ax * by - ay * bx);
    const geo::Point2d c{p[0].x + (by * (ax * ax + ay * ay) - ay * (bx * bx + by * by)) / cross,
                         p[0].y + (ax * (bx * bx + by * by) - bx * (ax * ax + ay * ay)) / cross};
    const double from = std::atan2(p[0].y - c.y, p[0].x - c.x);
    const double turn = 2.0 * std::numbers::pi;
    double sweep = std::fmod(std::atan2(p[2].y - c.y, p[2].x - c.x) - from + 2.0 * turn, turn);
    if (cross < 0.0) {
        sweep -= turn;
    }
    const double r = std::hypot(p[0].x - c.x, p[0].y - c.y);
    return {c.x + r * std::cos(from + t * sweep), c.y + r * std::sin(from + t * sweep)};
}

// A picture of the motif, with room round it.
struct Picture {
    int wide = 0;
    int high = 0;
    int margin = 0;
    double scale = 1.0; // pixels per mm of the file
    std::vector<std::vector<std::uint8_t>> layers;
    std::vector<std::uint8_t> top; // 0: nothing, otherwise the number of the topmost layer

    std::size_t size() const { return top.size(); }
    bool inside(std::size_t i) const { // on the motif itself, not on the margin
        const int x = static_cast<int>(i) % wide;
        const int y = static_cast<int>(i) / wide;
        return x >= margin && x < wide - margin && y >= margin && y < high - margin;
    }
};

Picture draw(const Motif& motif, double scale) {
    const bool tile = motif.category == "patterns";
    Picture made;
    made.scale = scale;
    const int w = static_cast<int>(std::lround(motif.width * scale));
    const int h = static_cast<int>(std::lround(motif.height * scale));
    made.margin = std::max(w, h) / (tile ? 4 : 8);
    made.wide = w + 2 * made.margin;
    made.high = h + 2 * made.margin;
    made.top.assign(static_cast<std::size_t>(made.wide) * static_cast<std::size_t>(made.high), 0);
    struct Cut {
        double x;
        int way;
    };
    for (std::size_t l = 0; l < motif.layers.size(); ++l) {
        std::vector<std::vector<Cut>> rows(static_cast<std::size_t>(made.high));
        for (const auto& loop : motif.layers[l].shape.loops) {
            geo::Point2d last = loop.front().start();
            for (const geo::LogoSegment& segment : loop) {
                const int parts = segment.kind == geo::LogoSegment::Kind::line ? 1 : 24;
                for (int i = 1; i <= parts; ++i) {
                    const geo::Point2d next =
                        i == parts ? segment.end() : at(segment, i / static_cast<double>(parts));
                    const auto pixel = [&](const geo::Point2d& p) {
                        return geo::Point2d{(p.x + motif.width / 2.0) * scale + made.margin - 0.5,
                                            (motif.height / 2.0 - p.y) * scale + made.margin - 0.5};
                    };
                    const geo::Point2d a = pixel(last);
                    const geo::Point2d b = pixel(next);
                    last = next;
                    const int from = std::max(static_cast<int>(std::ceil(std::min(a.y, b.y))), 0);
                    for (int y = from; y < made.high && y < std::max(a.y, b.y); ++y) {
                        rows[static_cast<std::size_t>(y)].push_back(
                            {a.x + (y - a.y) / (b.y - a.y) * (b.x - a.x), b.y > a.y ? 1 : -1});
                    }
                }
            }
        }
        std::vector<std::uint8_t> filled(made.size(), 0);
        for (int y = 0; y < made.high; ++y) {
            auto& cuts = rows[static_cast<std::size_t>(y)];
            std::ranges::sort(cuts, {}, &Cut::x);
            int winding = 0;
            for (std::size_t i = 0; i + 1 < cuts.size(); ++i) {
                winding += cuts[i].way;
                if (winding == 0) {
                    continue;
                }
                const int end = std::min(static_cast<int>(std::ceil(cuts[i + 1].x)), made.wide);
                for (int x = std::max(static_cast<int>(std::ceil(cuts[i].x)), 0); x < end; ++x) {
                    filled[static_cast<std::size_t>(y * made.wide + x)] = 1;
                }
            }
        }
        if (tile) { // it goes on on all sides
            const std::vector<std::uint8_t> one = filled;
            for (int y = 0; y < made.high; ++y) {
                for (int x = 0; x < made.wide; ++x) {
                    const int fromX = (x - made.margin + w) % w + made.margin;
                    const int fromY = (y - made.margin + h) % h + made.margin;
                    filled[static_cast<std::size_t>(y * made.wide + x)] =
                        one[static_cast<std::size_t>(fromY * made.wide + fromX)];
                }
            }
        }
        for (std::size_t i = 0; i < filled.size(); ++i) {
            if (filled[i] != 0) {
                made.top[i] = static_cast<std::uint8_t>(l + 1);
            }
        }
        made.layers.push_back(std::move(filled));
    }
    // Layers side by side share a line that is rounded for each: no gap one pixel wide counts.
    const std::vector<std::uint8_t> seen = made.top;
    const auto row = static_cast<std::size_t>(made.wide);
    for (std::size_t i = row; i + row < seen.size(); ++i) {
        if (seen[i] == 0) {
            made.top[i] = seen[i - 1] != 0 && seen[i + 1] != 0       ? seen[i - 1]
                          : seen[i - row] != 0 && seen[i + row] != 0 ? seen[i - row]
                                                                     : std::uint8_t{0};
        }
    }
    return made;
}

// The square of the distance (pixels) of each pixel to the nearest one of `from`: a parabola from
// each pixel, their lower hull along the rows and then along the columns.
std::vector<float> distances(const std::vector<std::uint8_t>& from, int wide, int high) {
    constexpr float kFar = 1e9F;
    std::vector<float> made(from.size());
    std::ranges::transform(from, made.begin(), [](std::uint8_t v) { return v != 0 ? 0.0F : kFar; });
    const auto length = static_cast<std::size_t>(std::max(wide, high));
    std::vector<float> f(length);
    std::vector<int> v(length);
    std::vector<float> z(length + 1);
    const auto pass = [&](int lines, int count, auto place) {
        for (int line = 0; line < lines; ++line) {
            int k = -1;
            for (int q = 0; q < count; ++q) {
                const float height = made[place(line, q)];
                f[static_cast<std::size_t>(q)] = height;
                if (height >= kFar) {
                    continue;
                }
                float s = -kFar;
                while (k >= 0) {
                    const int p = v[static_cast<std::size_t>(k)];
                    s = ((height + static_cast<float>(q * q)) -
                         (f[static_cast<std::size_t>(p)] + static_cast<float>(p * p))) /
                        static_cast<float>(2 * (q - p));
                    if (s > z[static_cast<std::size_t>(k)]) {
                        break;
                    }
                    --k;
                    s = -kFar;
                }
                ++k;
                v[static_cast<std::size_t>(k)] = q;
                z[static_cast<std::size_t>(k)] = s;
                z[static_cast<std::size_t>(k) + 1] = kFar;
            }
            if (k < 0) {
                continue;
            }
            int n = 0;
            for (int q = 0; q < count; ++q) {
                while (n < k && z[static_cast<std::size_t>(n) + 1] < static_cast<float>(q)) {
                    ++n;
                }
                const int p = v[static_cast<std::size_t>(n)];
                made[place(line, q)] =
                    static_cast<float>((q - p) * (q - p)) + f[static_cast<std::size_t>(p)];
            }
        }
    };
    pass(high, wide, [&](int y, int x) { return static_cast<std::size_t>(y * wide + x); });
    pass(wide, high, [&](int x, int y) { return static_cast<std::size_t>(y * wide + x); });
    return made;
}

// The connected pixels round `start` for which `take` holds; `take` has to forget each it is asked.
template <typename Take>
std::vector<std::size_t> connected(std::size_t start, int wide, int high, int reach, Take take) {
    std::vector<std::size_t> found{start};
    for (std::size_t n = 0; n < found.size(); ++n) {
        const int x = static_cast<int>(found[n]) % wide;
        const int y = static_cast<int>(found[n]) / wide;
        for (int ny = std::max(y - reach, 0); ny <= std::min(y + reach, high - 1); ++ny) {
            for (int nx = std::max(x - reach, 0); nx <= std::min(x + reach, wide - 1); ++nx) {
                const auto next = static_cast<std::size_t>(ny * wide + nx);
                if (take(next)) {
                    found.push_back(next);
                }
            }
        }
    }
    return found;
}

// Where the motif is too thin when it is `width` mm wide; empty: nowhere.
//
// For the gaps and for each layer as it is seen: what a disc of 0.8 mm can reach without leaving
// it is thick enough. The rest are corners and thin places. Good is a rest that hangs on the thick
// part at one side only and soon ends there (a corner, the point of a star). Not good is one that
// touches no thick part (a line or a dot that is too fine), one that joins two thick parts (a neck)
// and a point that runs out for longer than 5 % of the motif.
std::string thinPlace(const Motif& motif, double width) {
    const double finer =
        std::min(700.0 / std::max(width, width * motif.height / motif.width), 20.0);
    const Picture picture = draw(motif, finer * width / motif.width);
    const int wide = picture.wide;
    const int high = picture.high;
    const auto radius = static_cast<float>(kBar / 2.0 * finer - 0.5); // half a pixel of rounding
    const float grown = (radius + 1.0F) * (radius + 1.0F);
    const double longer = std::max(width, width * motif.height / motif.width);
    for (std::size_t l = 0; l <= motif.layers.size(); ++l) {
        std::vector<std::uint8_t> not_(picture.size());
        std::ranges::transform(picture.top, not_.begin(),
                               [&](std::uint8_t top) { return top == l ? 0 : 1; });
        std::vector<std::uint8_t> state(picture.size(),
                                        0); // 1: thin, 2: thick, seen from a thin one
        {
            const std::vector<float> depth = distances(not_, wide, high);
            std::vector<std::uint8_t> core(picture.size());
            std::ranges::transform(depth, core.begin(),
                                   [&](float d) { return d >= radius * radius ? 1 : 0; });
            const std::vector<float> away = distances(core, wide, high);
            for (std::size_t i = 0; i < state.size(); ++i) {
                state[i] = not_[i] != 0 ? 0 : away[i] > grown ? 1 : 2;
            }
            for (std::size_t i = 0; i < state.size(); ++i) {
                if (state[i] != 1) {
                    continue;
                }
                std::vector<std::size_t> edge;
                state[i] = 0;
                const std::vector<std::size_t> part =
                    connected(i, wide, high, 1, [&](std::size_t k) {
                        if (state[k] == 2) {
                            edge.push_back(k);
                            state[k] = 3;
                        }
                        const bool take = state[k] == 1;
                        state[k] = take ? 0 : state[k];
                        return take;
                    });
                int sides = 0;
                for (const std::size_t start : edge) {
                    if (state[start] == 3) {
                        ++sides;
                        state[start] = 2;
                        connected(start, wide, high, 2, [&](std::size_t k) {
                            const bool take = state[k] == 3;
                            state[k] = take ? 2 : state[k];
                            return take;
                        });
                    }
                }
                const bool ours =
                    std::ranges::any_of(part, [&](std::size_t k) { return picture.inside(k); });
                if (!ours || part.size() < 6) {
                    continue;
                }
                double reach = 0.0;
                for (const std::size_t k : part) {
                    reach = std::max(reach, std::sqrt(static_cast<double>(away[k])) - radius);
                }
                const char* const what = sides == 0                        ? "too fine"
                                         : sides > 1 && reach > 2.0        ? "a neck"
                                         : reach / finer > kShare * longer ? "a long point"
                                                                           : nullptr;
                if (what != nullptr) {
                    const auto percent = [&](std::size_t pixel, int across) {
                        return std::to_string((static_cast<int>(pixel) - picture.margin) * 100 /
                                              (across - 2 * picture.margin));
                    };
                    return std::string(what) + " in " +
                           (l == 0 ? "the gaps" : motif.layers[l - 1].id) + ", at " +
                           percent(i % static_cast<std::size_t>(wide), wide) +
                           " % from the left, " +
                           percent(i / static_cast<std::size_t>(wide), high) + " % from the top";
                }
            }
        }
    }
    return {};
}

std::unique_ptr<geo::GeometryKernel> kernel() {
    return geo::occt::makeKernel();
}

// The motif raised by 0.8 mm on a plate, at its smallest width: valid, one body, and as much more
// as the drawing covers.
void checkRaised(const Motif& motif, const geo::GeometryKernel& kernel) {
    const double width = motif.minWidth;
    const double height = width * motif.height / motif.width;
    const double plateWide = width + 4.0;
    const double plateHigh = height + 4.0;
    const geo::NamedSolid plate = kernel.makeBox(plateWide, plateHigh, 2.0, {}, 0.0);
    const auto top = std::ranges::find(plate.faces, "top", &geo::NamedFace::role);
    REQUIRE(top != plate.faces.end());
    auto drawing = std::make_shared<geo::LogoDrawing>();
    for (const auto& layer : motif.layers) {
        drawing->shapes.push_back(layer.shape);
    }
    geo::EmbossSpec spec;
    spec.lettering.logo = drawing;
    spec.lettering.size = width;
    spec.frame.origin = {plateWide / 2.0, plateHigh / 2.0, 2.0};
    spec.height = 0.8;
    geo::SolidReport made;
    try {
        made = kernel.measure(kernel.emboss(plate, top->faceId, spec).solid);
    } catch (const geo::GeometryError& error) {
        FAIL_CHECK(motif.id << ": " << error.what());
        return;
    }
    const double scale = std::min(1000.0 / std::max(motif.width, motif.height), 20.0);
    Motif single = motif;
    single.category.clear(); // one tile only
    const Picture picture = draw(single, scale);
    const double covered =
        static_cast<double>(std::ranges::count_if(picture.top, [](auto l) { return l != 0; })) /
        (scale * scale) * (width / motif.width) * (width / motif.width);
    INFO(motif.id);
    CHECK(made.valid);
    CHECK(made.solids == 1);
    CHECK(made.volume - plateWide * plateHigh * 2.0 == Approx(covered * 0.8).epsilon(0.02));
}

} // namespace

TEST_CASE("library motifs: every file can be read and is what its place says", "[io][motif]") {
    const auto all = files();
    CHECK(all.size() >= 150);
    for (const auto& path : all) {
        const Motif motif = load(path);
        CHECK(motif.id == path.stem().string());
        CHECK(motif.category == path.parent_path().filename().string());
    }
}

// A person gives each layer a height of its own: then a piece may not hang half over an edge.
TEST_CASE("library motifs: every piece lies wholly on a lower layer or beside it", "[motifs]") {
    for (const auto& path : files()) {
        const Motif motif = load(path);
        const Picture picture = draw(motif, 500.0 / std::max(motif.width, motif.height));
        for (std::size_t upper = 1; upper < picture.layers.size(); ++upper) {
            std::vector<std::uint8_t> left = picture.layers[upper];
            for (std::size_t i = 0; i < left.size(); ++i) {
                if (left[i] == 0) {
                    continue;
                }
                left[i] = 0;
                const std::vector<std::size_t> piece =
                    connected(i, picture.wide, picture.high, 1, [&](std::size_t k) {
                        const bool take = left[k] != 0;
                        left[k] = 0;
                        return take;
                    });
                for (std::size_t lower = 0; lower < upper; ++lower) {
                    // Edges that run along each other differ by a pixel: only what is five pixels
                    // thick counts.
                    bool on = false;
                    bool beside = false;
                    for (const std::size_t k : piece) {
                        int inUpper = 0;
                        int inLower = 0;
                        for (int dy = -2; dy <= 2; ++dy) {
                            for (int dx = -2; dx <= 2; ++dx) {
                                const auto n = static_cast<std::size_t>(static_cast<int>(k) +
                                                                        dy * picture.wide + dx);
                                if (n < picture.size()) {
                                    inUpper += picture.layers[upper][n];
                                    inLower += picture.layers[lower][n];
                                }
                            }
                        }
                        on = on || (inUpper == 25 && inLower == 25);
                        beside = beside || (inUpper == 25 && inLower == 0);
                    }
                    INFO(motif.id << ": " << motif.layers[upper].id << " crosses the edge of "
                                  << motif.layers[lower].id);
                    CHECK_FALSE((on && beside));
                }
            }
        }
    }
}

// In parts, so that each stays short and they run side by side.
TEMPLATE_TEST_CASE_SIG("library motifs: every motif can be printed at its smallest width",
                       "[motifs]", ((int Part), Part), 0, 1, 2, 3, 4, 5, 6, 7) {
    const auto all = files();
    for (std::size_t n = Part; n < all.size(); n += 8) {
        const Motif motif = load(all[n]);
        const std::string thin = thinPlace(motif, motif.minWidth);
        if (!thin.empty()) {
            double fits = std::ceil(motif.minWidth) + 1.0;
            while (fits < 150.0 && !thinPlace(motif, fits).empty()) {
                fits += 1.0;
            }
            FAIL_CHECK(motif.id << " at " << motif.minWidth << " mm: " << thin << ". It fits at "
                                << fits << " mm (scripts/tools/motifs/sizes.py).");
        }
    }
}

TEST_CASE("library motifs: the measurement finds what is too thin", "[motifs]") {
    // 40 x 20 mm at full size: bars and gaps of 2 mm, so 16 mm wide is the least.
    const auto motif = [](const std::vector<std::vector<geo::Point2d>>& loops) {
        Motif made;
        made.width = 40.0;
        made.height = 20.0;
        made.layers.resize(1);
        made.layers[0].id = "bars";
        for (const auto& points : loops) {
            auto& loop = made.layers[0].shape.loops.emplace_back();
            for (std::size_t i = 0; i < points.size(); ++i) {
                loop.push_back(
                    {geo::LogoSegment::Kind::line, {points[i], points[(i + 1) % points.size()]}});
            }
        }
        return made;
    };
    const Motif bar = motif({{{-20, -1}, {20, -1}, {20, 1}, {-20, 1}}});
    CHECK(thinPlace(bar, 17.0).empty());
    CHECK(thinPlace(bar, 14.0).starts_with("too fine in bars"));
    const Motif gap = motif(
        {{{-20, -10}, {-1, -10}, {-1, 10}, {-20, 10}}, {{1, -10}, {20, -10}, {20, 10}, {1, 10}}});
    CHECK(thinPlace(gap, 17.0).empty());
    CHECK(thinPlace(gap, 14.0).find("in the gaps") != std::string::npos);
    const Motif neck = motif({{{-20, -10},
                               {-5, -10},
                               {-5, -1},
                               {5, -1},
                               {5, -10},
                               {20, -10},
                               {20, 10},
                               {5, 10},
                               {5, 1},
                               {-5, 1},
                               {-5, 10},
                               {-20, 10}}});
    CHECK(thinPlace(neck, 17.0).empty());
    CHECK(thinPlace(neck, 14.0).starts_with("a neck in bars"));
    // A point is no bar as long as it soon ends: a needle is one.
    CHECK(thinPlace(motif({{{-20, -10}, {20, 0}, {-20, 10}}}), 40.0).empty());
    CHECK(thinPlace(motif({{{-20, -2}, {20, 0}, {-20, 2}}}), 40.0).starts_with("a long point"));
}

TEST_CASE("library motifs: a selection stands on a plate as a valid body", "[io][motif][emboss]") {
    const auto kernel = ::kernel();
    for (const char* name : {"christmas/fir-tree", "winter/snowflake-classic", "ornaments/mandala",
                             "love/bouquet", "patterns/pattern-scales", "symbols/bicycle"}) {
        checkRaised(load(std::filesystem::path(FISSION_MOTIFS_DIR) / (std::string(name) + ".svg")),
                    *kernel);
    }
}

TEMPLATE_TEST_CASE_SIG("library motifs: every motif stands on a plate as a valid body",
                       "[motifs][emboss]", ((int Part), Part), 0, 1, 2, 3, 4, 5, 6, 7) {
    const auto kernel = ::kernel();
    const auto all = files();
    for (std::size_t i = Part; i < all.size(); i += 8) {
        checkRaised(load(all[i]), *kernel);
    }
}
