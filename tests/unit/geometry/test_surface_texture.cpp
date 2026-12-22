// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The height functions of the surface structures (AP-4.7d): their range, no jumps, the same
// numbers for the same seed, no seam round a cylinder.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include "fission/geo/refine.h"
#include "fission/geo/surface_texture.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

constexpr TextureStyle kAll[] = {TextureStyle::wood, TextureStyle::leather, TextureStyle::hammered,
                                 TextureStyle::waves};

std::vector<double> sampled(const TextureSpec& spec) {
    std::vector<double> depths;
    for (int i = -60; i < 60; ++i) {
        for (int j = -60; j < 60; ++j) {
            depths.push_back(textureAt(spec, {0.37 * i, 0.41 * j}));
        }
    }
    return depths;
}

} // namespace

TEST_CASE("texture: depths lie between 0 and 1 and use that range", "[geometry][texture]") {
    for (const TextureStyle style : kAll) {
        CAPTURE(static_cast<int>(style));
        TextureSpec spec;
        spec.style = style;
        const std::vector<double> depths = sampled(spec);
        const auto [low, high] = std::ranges::minmax_element(depths);
        CHECK(*low >= 0.0);
        CHECK(*high <= 1.0);
        CHECK(*low < 0.15);
        CHECK(*high > 0.8);
    }
}

TEST_CASE("texture: the seed decides, and only the seed", "[geometry][texture]") {
    for (const TextureStyle style : kAll) {
        CAPTURE(static_cast<int>(style));
        TextureSpec spec;
        spec.style = style;
        const std::vector<double> once = sampled(spec);
        CHECK(sampled(spec) == once);
        spec.seed = 2;
        CHECK((sampled(spec) != once) == textureIsRandom(style));
        spec.seed = 1;
        spec.degrees = 30.0;
        CHECK((sampled(spec) != once) == textureHasDirection(style));
    }
}

TEST_CASE("texture: golden depths, the same on every computer", "[geometry][texture]") {
    // Written down once; a change here changes files people have saved.
    const Point2d places[] = {{0.3, 0.7}, {12.5, -3.25}, {-41.0, 17.75}};
    const double golden[4][3] = {{0.096684, 0.342486, 0.085830},
                                 {0.212172, 0.042881, 0.392371},
                                 {0.581182, 0.832644, 0.700583},
                                 {0.281750, 0.316406, 0.957031}};
    for (int s = 0; s < 4; ++s) {
        for (int k = 0; k < 3; ++k) {
            TextureSpec spec;
            spec.style = kAll[s];
            CAPTURE(s, k);
            CHECK(textureAt(spec, places[k]) == Approx(golden[s][k]).margin(2e-6));
        }
    }
}

TEST_CASE("texture: there are no jumps", "[geometry][texture]") {
    for (const TextureStyle style : kAll) {
        for (const double around : {0.0, 47.0, 6.0}) {
            CAPTURE(static_cast<int>(style), around);
            TextureSpec spec;
            spec.style = style;
            spec.degrees = 20.0;
            spec.around = around;
            double steepest = 0.0;
            for (int i = 0; i < 40000; ++i) {
                const Point2d at{0.013 * i - 200.0, 0.0071 * i - 100.0};
                const Point2d next{at.x + 0.001, at.y + 0.0007};
                steepest =
                    std::max(steepest, std::abs(textureAt(spec, next) - textureAt(spec, at)));
            }
            CHECK(steepest < 0.004); // for a step of 0.0012 mm at 4 mm between the lines
        }
    }
}

TEST_CASE("texture: round a cylinder it closes without a seam", "[geometry][texture]") {
    for (const TextureStyle style : kAll) {
        for (const double degrees : {0.0, 30.0, 90.0}) {
            for (const double around : {62.83, 9.0, 1.0}) {
                CAPTURE(static_cast<int>(style), degrees, around);
                TextureSpec spec;
                spec.style = style;
                spec.degrees = degrees;
                spec.around = around;
                double off = 0.0;
                for (int i = 0; i < 200; ++i) {
                    const Point2d at{0.7 * i - 70.0, 0.31 * i - around};
                    off = std::max(off, std::abs(textureAt(spec, at) -
                                                 textureAt(spec, {at.x, at.y + around})));
                }
                CHECK(off < 1e-5);
            }
        }
    }
}

TEST_CASE("refine: only the wanted triangles, their neighbours along the shared edge",
          "[geometry][texture]") {
    // A tetrahedron; one side is refined.
    const TriangleSoup soup{{{0, 0, 0}, {10, 0, 0}, {0, 10, 0}, {0, 0, 10}},
                            {0, 2, 1, 0, 1, 3, 1, 2, 3, 2, 0, 3}};
    RefineSpec spec;
    spec.length = 1.0;
    spec.only = {1, 0, 0, 0};
    const RefinedMesh fine = refineMesh(soup, spec);
    REQUIRE(fine.only.size() == fine.soup.indices.size() / 3);
    std::size_t wanted = 0;
    for (std::size_t t = 0; t < fine.only.size(); ++t) {
        for (std::size_t k = 0; k < 3; ++k) {
            const Point3d& p = fine.soup.positions[fine.soup.indices[3 * t + k]];
            if (fine.only[t] != 0) {
                CHECK(p.z == 0.0);
            } else {
                CHECK((p.z == 0.0 || p.z == 10.0)); // no point inside another side
            }
        }
        wanted += fine.only[t];
    }
    CHECK(wanted > 100);
    CHECK(fine.only.size() - wanted < 60);
}

TEST_CASE("texture: it can be stopped at any moment", "[geometry][texture]") {
    // A block of 20 x 20 x 5 mm; its top gets the structure.
    TextureInput input;
    input.soup = {{{0, 0, 0},
                   {20, 0, 0},
                   {20, 20, 0},
                   {0, 20, 0},
                   {0, 0, 5},
                   {20, 0, 5},
                   {20, 20, 5},
                   {0, 20, 5}},
                  {4, 5, 6, 4, 6, 7, 0, 2, 1, 0, 3, 2, 0, 1, 5, 0, 5, 4,
                   1, 2, 6, 1, 6, 5, 2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7}};
    input.onFace = {1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    input.ground.origin = {10, 10, 5};
    int asked = 0;
    const TextureResult whole = texturedMesh(input, [&asked] {
        ++asked;
        return false;
    });
    REQUIRE_FALSE(whole.soup.indices.empty());
    REQUIRE(asked > 5);
    for (int moment = 1; moment <= asked; ++moment) {
        int left = moment;
        const TextureResult made = texturedMesh(input, [&left] { return --left <= 0; });
        CHECK(made.soup.indices.empty());
        CHECK_FALSE(made.largestDepth);
        CHECK_FALSE(made.smallestSpacing);
    }
}

TEST_CASE("refine: a shorter side is not halved for ever beside a longer one",
          "[geometry][texture]") {
    // The map has a kink that the long side misses and the one beside it does not. The triangles
    // used to get flatter and flatter without an end.
    for (int turn = 0; turn < 40; ++turn) {
        CAPTURE(turn);
        const TriangleSoup soup{{{0, 0, 0}, {10, 0, 0}, {3.0 + 0.1 * turn, 8, 0}, {5, 4, 6}},
                                {0, 2, 1, 0, 1, 3, 1, 2, 3, 2, 0, 3}};
        TextureSpec look;
        look.style = TextureStyle::wood;
        look.seed = static_cast<std::uint32_t>(turn);
        RefineSpec spec;
        spec.map = [&look](const Point3d& p) {
            return Point3d{p.x, p.y, p.z + 0.6 * textureAt(look, {p.x, p.y})};
        };
        spec.coarsest = 1.0;
        int rounds = 0;
        const RefinedMesh fine = refineMesh(soup, spec, [&rounds] { return ++rounds > 200; });
        REQUIRE_FALSE(fine.soup.indices.empty());
        double flattest = 1.0;
        for (std::size_t t = 0; t < fine.soup.indices.size(); t += 3) {
            const Point3d& a = fine.soup.positions[fine.soup.indices[t]];
            const Point3d& b = fine.soup.positions[fine.soup.indices[t + 1]];
            const Point3d& c = fine.soup.positions[fine.soup.indices[t + 2]];
            const double ab = std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
            const double bc = std::hypot(c.x - b.x, c.y - b.y, c.z - b.z);
            const double ca = std::hypot(a.x - c.x, a.y - c.y, a.z - c.z);
            const double half = 0.5 * (ab + bc + ca);
            const double area =
                std::sqrt(std::max(0.0, half * (half - ab) * (half - bc) * (half - ca)));
            const double longest = std::max({ab, bc, ca});
            flattest = std::min(flattest, 2.0 * area / (longest * longest));
        }
        CHECK(flattest > 0.1);
    }
}

TEST_CASE("refine: narrow strips do not stay narrow", "[geometry][texture]") {
    // Two sides of a strip as on the wall of a cylinder: 30 mm long, 0.4 mm wide.
    TriangleSoup soup;
    constexpr std::uint32_t kStrips = 10;
    for (std::uint32_t i = 0; i <= kStrips; ++i) {
        const double angle = 0.04 * i;
        soup.positions.push_back({10.0 * std::cos(angle), 10.0 * std::sin(angle), 0.0});
        soup.positions.push_back({10.0 * std::cos(angle), 10.0 * std::sin(angle), 30.0});
    }
    for (std::uint32_t i = 0; i < 2 * kStrips; i += 2) {
        soup.indices.insert(soup.indices.end(), {i, i + 2, i + 3, i, i + 3, i + 1});
    }
    const auto areaOf = [](const TriangleSoup& mesh, std::size_t t) {
        const Point3d& a = mesh.positions[mesh.indices[t]];
        const Point3d& b = mesh.positions[mesh.indices[t + 1]];
        const Point3d& c = mesh.positions[mesh.indices[t + 2]];
        const Point3d u{b.x - a.x, b.y - a.y, b.z - a.z};
        const Point3d v{c.x - a.x, c.y - a.y, c.z - a.z};
        return 0.5 *
               std::hypot(u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x);
    };
    double before = 0.0;
    for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
        before += areaOf(soup, t);
    }
    RefineSpec spec;
    spec.length = 0.2;
    spec.squareFirst = true;
    const RefinedMesh fine = refineMesh(soup, spec, {});
    double after = 0.0;
    for (std::size_t t = 0; t < fine.soup.indices.size(); t += 3) {
        after += areaOf(fine.soup, t);
    }
    CHECK(after == Approx(before).epsilon(1e-9));    // the same surface
    const double least = before / (0.5 * 0.2 * 0.2); // right triangles with sides of 0.2 mm
    CHECK(static_cast<double>(fine.soup.indices.size() / 3) < 4.0 * least);
}
