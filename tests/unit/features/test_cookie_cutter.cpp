// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The cookie cutter (AP-4.5d): known shapes against exact sizes, traced drawings against what they
// were traced from, and what happens when a drawing does not work.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "fission/analysis/printcheck.h"
#include "fission/core/commands.h"
#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/features/sketch_regions.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/export.h"
#include "fission/io/trace.h"

#include "../io/known_drawings.h"
#include "../time_budget.h"

using Catch::Approx;
using namespace fission::core;
namespace features = fission::features;
namespace geo = fission::geo;
namespace io = fission::io;
using fission::tests::Known;

namespace {

constexpr double kPi = std::numbers::pi;

using Values = std::map<std::string, std::string>;

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshKernel = geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    History history{Document(22)};
    FeatureId sketch;
    FeatureId cutter;

    World() { features::registerBuiltinFeatures(registry); }

    features::SketchRegionSet regions() const {
        return features::computeSketchRegions(*kernel,
                                              *history.document().findFeature(sketch)->sketch);
    }

    void draw(SketchData data) {
        FeatureDraft draft = defaultDraft(*registry.find("sketch"));
        draft.sketch = std::move(data);
        sketch = *history.addFeature(std::move(draft));
    }

    /// A cutter round the largest area.
    void addCutter(const Values& values = {}) {
        const auto all = regions().regions;
        REQUIRE_FALSE(all.empty());
        const auto largest = std::ranges::max_element(
            all, {}, [](const features::SketchRegionInfo& info) { return info.shape.area; });
        FeatureDraft draft = defaultDraft(*registry.find("cookieCutter"));
        draft.texts["sketch"] = sketch.value;
        draft.texts["region"] = largest->id;
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        cutter = *history.addFeature(std::move(draft));
    }

    void set(const std::string& name, const std::string& value) {
        REQUIRE(history.execute(makeSetFeatureValue(cutter, name, value)));
    }

    RecomputeResult calculate() {
        auto result =
            recompute(history.document(), registry, *kernel, cache, {}, nullptr, meshKernel.get());
        REQUIRE(result);
        return *std::move(result);
    }

    struct Made {
        FeatureState state;
        geo::Solid solid;
        std::vector<std::string> faces;
        geo::SolidReport report;
    };
    Made make() {
        const RecomputeResult result = calculate();
        Made made;
        made.state = *result.state(cutter);
        INFO("problem: " << (made.state.issue ? made.state.issue->detail : std::string("none")));
        REQUIRE_FALSE(made.state.issue);
        const BodyResult& body =
            result.bodies.at(history.document().findFeature(cutter)->outputs.front());
        made.solid = body.solid;
        for (const BodyFace& face : body.faces) {
            made.faces.push_back(face.name.substr(face.name.rfind('/') + 1));
        }
        made.report = kernel->measure(made.solid);
        CHECK(made.report.valid);
        return made;
    }

    /// How much material there is `z` mm above the bed.
    double areaAt(const geo::Solid& solid, double z) const {
        return kernel->sectionMesh(solid, {0, 0, z}, {0, 0, 1}, 0.005).area;
    }

    /// Closed as an export, one piece, and nothing red in the print check.
    void checkPrintable(const geo::Solid& solid) const {
        const auto fine = io::exportTessellation(io::ExportQuality::normal);
        const geo::MeshReport mesh =
            meshKernel->report(meshKernel->fromTriangles(kernel->triangles(solid, fine)));
        CHECK(mesh.manifold);
        const auto found = fission::analysis::checkPrintability(kernel->tessellate(solid, fine),
                                                                fission::analysis::PrintLimits{});
        REQUIRE(found);
        for (const fission::analysis::Finding& finding : found->findings) {
            INFO("finding " << static_cast<int>(finding.code) << ", measured " << finding.value
                            << ", at " << finding.where.x << ", " << finding.where.y << ", "
                            << finding.where.z);
            CHECK(finding.severity != fission::analysis::Severity::error);
        }
    }
};

SketchData polygonSketch(const std::vector<SketchPoint>& corners) {
    SketchData data;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        data.elements.push_back({"L" + std::to_string(i + 1),
                                 SketchElementKind::line,
                                 {corners[i], corners[(i + 1) % corners.size()]}});
    }
    data.lastNumber[static_cast<std::size_t>(SketchElementKind::line)] =
        static_cast<int>(corners.size());
    return data;
}

SketchData circles(const std::vector<std::pair<SketchPoint, double>>& all) {
    SketchData data;
    for (const auto& [centre, radius] : all) {
        data.elements.push_back({"C" + std::to_string(data.elements.size() + 1),
                                 SketchElementKind::circle,
                                 {centre, {centre.u + radius, centre.v}}});
    }
    data.lastNumber[static_cast<std::size_t>(SketchElementKind::circle)] =
        static_cast<int>(all.size());
    return data;
}

SketchData traced(const Known& shape, double width) {
    io::TraceResult out;
    REQUIRE(io::traceImage(fission::tests::draw(400, shape.ink), {}, width, out));
    return out.sketch;
}

bool inTriangles(const geo::SectionMesh& mesh, double x, double y) {
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const geo::Point3d& a = mesh.positions[mesh.indices[i]];
        const geo::Point3d& b = mesh.positions[mesh.indices[i + 1]];
        const geo::Point3d& c = mesh.positions[mesh.indices[i + 2]];
        const auto side = [&](const geo::Point3d& p, const geo::Point3d& q) {
            return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x);
        };
        const double s = side(a, b);
        const double t = side(b, c);
        const double u = side(c, a);
        // The middle of the wall lies just on the line two triangles share: rounded one way it
        // would be in neither of them. (Twice an area, so some 1e-9 mm beside the line.)
        constexpr double kOnLine = 1e-9;
        if ((s >= -kOnLine && t >= -kOnLine && u >= -kOnLine) ||
            (s <= kOnLine && t <= kOnLine && u <= kOnLine)) {
            return true;
        }
    }
    return false;
}

// The wall, measured all along the drawing: it begins at the outline and is `blade` thick. Where
// the outline is bent inwards or narrow the wall may be thicker, so `open` counts the places where
// it ends exactly.
struct WallCheck {
    int places = 0;
    int open = 0;
    int narrow = 0;  ///< places in a cut narrower than the wall, not measured
    int blocked = 0; ///< places at the bottom of a cut that was rounded off
};
WallCheck measureWall(const World& world, const World::Made& made, double blade) {
    const geo::Solid& solid = made.solid;
    const bool leftOut = std::ranges::any_of(
        made.faces, [](const std::string& name) { return name.starts_with("in[narrow"); });
    const auto all = world.regions().regions;
    const auto& largest = *std::ranges::max_element(
        all, {}, [](const features::SketchRegionInfo& info) { return info.shape.area; });
    const std::vector<geo::Point2d>& outline = largest.shape.outer.polygon;
    const geo::SectionMesh cut = world.kernel->sectionMesh(solid, {0, 0, 7}, {0, 0, 1}, 0.002);
    WallCheck check;
    for (std::size_t i = 0; i + 1 < outline.size(); ++i) {
        const geo::Point2d& a = outline[i];
        const geo::Point2d& b = outline[i + 1];
        const double size = std::hypot(b.x - a.x, b.y - a.y);
        if (size < 1e-6) {
            continue;
        }
        const double nx = (b.y - a.y) / size;
        const double ny = -(b.x - a.x) / size;
        const double x = 0.5 * (a.x + b.x);
        const double y = 0.5 * (a.y + b.y);
        // How far it is to the other side of a cut: the wall reaches no further than that, and
        // where it would be thinner than a printed line it is left out.
        double gap = 1e9;
        for (std::size_t k = 0; k + 1 < outline.size(); ++k) {
            const double ex = outline[k + 1].x - outline[k].x;
            const double ey = outline[k + 1].y - outline[k].y;
            const double c = nx * ey - ny * ex;
            if (k == i || std::abs(c) < 1e-12) {
                continue;
            }
            const double t = ((outline[k].x - x) * ey - (outline[k].y - y) * ex) / c;
            const double s = ((outline[k].x - x) * ny - (outline[k].y - y) * nx) / c;
            if (t > 1e-3 && s >= 0.0 && s <= 1.0) {
                gap = std::min(gap, t);
            }
        }
        if (gap < blade + 0.05) {
            ++check.narrow;
            continue;
        }
        const auto solidAt = [&](double out) {
            return inTriangles(cut, x + out * nx, y + out * ny);
        };
        INFO("at " << x << ", " << y);
        ++check.places;
        CHECK_FALSE(solidAt(-0.02));
        // At the bottom of a cut that was rounded off (`leftOut`) the wall begins a little higher:
        // where a disc as wide as the thinnest wall, 0.48 mm, does not get down to the outline.
        bool blocked = false;
        for (std::size_t k = 0; leftOut && !blocked && k + 1 < outline.size(); ++k) {
            const double ex = outline[k + 1].x - outline[k].x;
            const double ey = outline[k + 1].y - outline[k].y;
            const double px = x + 0.24 * nx - outline[k].x;
            const double py = y + 0.24 * ny - outline[k].y;
            const double t =
                std::clamp((px * ex + py * ey) / std::max(ex * ex + ey * ey, 1e-18), 0.0, 1.0);
            blocked = std::hypot(px - t * ex, py - t * ey) < 0.235;
        }
        check.blocked += blocked ? 1 : 0;
        CHECK((blocked || solidAt(0.02)));
        CHECK(solidAt(0.5 * blade));
        CHECK(solidAt(blade - 0.02));
        check.open += solidAt(blade + 0.02) ? 0 : 1;
    }
    return check;
}

std::vector<SketchPoint> star(double outer, double inner, int points) {
    std::vector<SketchPoint> corners;
    for (int i = 0; i < 2 * points; ++i) {
        const double r = i % 2 == 0 ? outer : inner;
        const double a = kPi / 2 + i * kPi / points;
        corners.push_back({r * std::cos(a), r * std::sin(a)});
    }
    return corners;
}

Known snowflake() {
    return {"snowflake",
            [](double x, double y) {
                const auto near = [&](double ax, double ay, double bx, double by, double w) {
                    const double dx = bx - ax;
                    const double dy = by - ay;
                    const double t =
                        std::clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
                    return std::hypot(x - ax - t * dx, y - ay - t * dy) <= w;
                };
                for (int k = 0; k < 6; ++k) {
                    const double a = k * kPi / 3;
                    const double cx = std::cos(a);
                    const double cy = std::sin(a);
                    if (near(200, 200, 200 + 170 * cx, 200 + 170 * cy, 13)) {
                        return true;
                    }
                    for (const double side : {-1.0, 1.0}) {
                        const double b = a + side * kPi / 4;
                        const double fx = 200 + 100 * cx;
                        const double fy = 200 + 100 * cy;
                        if (near(fx, fy, fx + 55 * std::cos(b), fy + 55 * std::sin(b), 11)) {
                            return true;
                        }
                    }
                }
                return false;
            },
            0.0};
}

bool hasFace(const World::Made& made, const std::string& name) {
    return std::ranges::find(made.faces, name) != made.faces.end();
}

} // namespace

TEST_CASE("cutter: a square has exactly the material it should have", "[cutter][golden]") {
    World world;
    world.draw(polygonSketch({{0, 0}, {40, 0}, {40, 40}, {0, 40}}));
    world.addCutter();
    const World::Made made = world.make();
    // A wall of 1 mm and a rim of 6 mm round a square, with round corners.
    const double wall = 4 * 40 * 1.0 + kPi;
    const double rim = 4 * 40 * 6.0 + kPi * 36;
    CHECK(made.report.volume == Approx(rim * 2 + wall * 10).epsilon(1e-6));
    CHECK(world.areaAt(made.solid, 1) == Approx(rim).epsilon(1e-6));
    CHECK(world.areaAt(made.solid, 7) == Approx(wall).epsilon(1e-6));
    CHECK(made.report.boxMin.x == Approx(-6).margin(1e-4));
    CHECK(made.report.boxMax.y == Approx(46).margin(1e-4));
    CHECK(made.report.boxMin.z == Approx(0).margin(1e-6));
    CHECK(made.report.boxMax.z == Approx(12).margin(1e-4));
    // 4 inside, 8 of the wall, 8 of the rim, bottom, shelf and top.
    CHECK(made.faces.size() == 23);
    for (const char* name : {"in[L1]", "blade[L2]", "rim[L3]", "bottom", "shelf", "top"}) {
        CHECK(hasFace(made, name));
    }
    CHECK_FALSE(made.state.hint);
    world.checkPrintable(made.solid);
}

TEST_CASE("cutter: round stays round", "[cutter][golden]") {
    World world;
    world.draw(circles({{{10, 5}, 30}}));
    world.addCutter({{"blade", "1.2"}, {"height", "15"}, {"rim", "8"}, {"rimHeight", "3"}});
    const World::Made made = world.make();
    const auto ring = [](double wide) { return kPi * ((30 + wide) * (30 + wide) - 900); };
    CHECK(made.report.volume == Approx(ring(8) * 3 + ring(1.2) * 12).epsilon(1e-6));
    CHECK(made.report.boxMax.x == Approx(48).margin(1e-3));
    world.checkPrintable(made.solid);
}

TEST_CASE("cutter: a star keeps its sharp inner corners", "[cutter][golden]") {
    World world;
    const auto corners = star(30, 13, 5);
    world.draw(polygonSketch(corners));
    world.addCutter();
    const World::Made made = world.make();
    // Outer corners add a piece of a circle, inner ones lose two triangles.
    const auto grown = [&](double d) {
        double area = 0.0;
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const auto& a = corners[(i + corners.size() - 1) % corners.size()];
            const auto& b = corners[i];
            const auto& c = corners[(i + 1) % corners.size()];
            area += d * std::hypot(c.u - b.u, c.v - b.v);
            const double turn = std::atan2((b.u - a.u) * (c.v - b.v) - (b.v - a.v) * (c.u - b.u),
                                           (b.u - a.u) * (c.u - b.u) + (b.v - a.v) * (c.v - b.v));
            area += turn > 0 ? 0.5 * d * d * turn : d * d * std::tan(turn / 2);
        }
        return area;
    };
    CHECK(world.areaAt(made.solid, 7) == Approx(grown(1)).epsilon(1e-6));
    CHECK(world.areaAt(made.solid, 1) == Approx(grown(6)).epsilon(1e-6));
    CHECK(measureWall(world, made, 1).open > 0);
    world.checkPrintable(made.solid);
}

TEST_CASE("cutter: a sharpened wall ends in one line", "[cutter][golden]") {
    for (const bool pointed : {false, true}) {
        INFO("star: " << pointed);
        World world;
        const auto corners = pointed ? star(30, 13, 5)
                                     : std::vector<SketchPoint>{{0, 0}, {40, 0}, {40, 40}, {0, 40}};
        world.draw(polygonSketch(corners));
        world.addCutter({{"sharpen", "1"}});
        const World::Made made = world.make();
        CHECK_FALSE(made.state.hint);
        if (!pointed) {
            CHECK(world.areaAt(made.solid, 9.9) == Approx(160 + kPi).epsilon(1e-6));
            CHECK(world.areaAt(made.solid, 11) == Approx(160 * 0.7 + kPi * 0.49).epsilon(1e-4));
            CHECK(world.areaAt(made.solid, 11.9999) ==
                  Approx(160 * 0.4 + kPi * 0.16).epsilon(1e-3));
        }
        CHECK(world.areaAt(made.solid, 11.9) < 0.5 * world.areaAt(made.solid, 9.9));
        CHECK(std::ranges::any_of(made.faces,
                                  [](const std::string& n) { return n.starts_with("tip["); }));
        world.checkPrintable(made.solid);
    }
}

TEST_CASE("cutter: holes become walls held by bars", "[cutter][golden]") {
    World world;
    world.draw(circles({{{0, 0}, 30}, {{-10, 8}, 5}, {{10, 8}, 5}}));
    world.addCutter();
    // As it starts: the outside only.
    const World::Made plain = world.make();
    const double outside = kPi * (31.0 * 31 - 900);
    CHECK(world.areaAt(plain.solid, 7) == Approx(outside).epsilon(1e-6));
    world.set("holes", "1");
    const World::Made made = world.make();
    CHECK(world.areaAt(made.solid, 7) == Approx(outside + 2 * kPi * (25.0 - 16)).epsilon(1e-6));
    CHECK(world.areaAt(made.solid, 2.5) == Approx(world.areaAt(made.solid, 7)).epsilon(1e-6));
    CHECK(world.areaAt(made.solid, 1) > world.areaAt(plain.solid, 1) + 2 * kPi * 25);
    CHECK(made.report.solids == 1);
    world.checkPrintable(made.solid);
}

TEST_CASE("cutter: every traced drawing becomes a printable cutter", "[cutter][golden][quality]") {
    std::vector<Known> shapes = fission::tests::knownDrawings();
    shapes.push_back(snowflake());
    for (const Known& shape : shapes) {
        INFO(shape.name);
        World world;
        world.draw(traced(shape, 80));
        world.addCutter();
        world.calculate(); // the sketch and what is only made once
        world.cache.clear();
        const auto start = std::chrono::steady_clock::now();
        const std::clock_t work = std::clock();
        world.calculate();
        // The work of the processor counts, not the wait for it on a busy machine; where several
        // threads work at once the clock on the wall is the smaller one.
        const double took = std::min(
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(),
            static_cast<double>(std::clock() - work) / CLOCKS_PER_SEC);
        const World::Made made = world.make();
        INFO(took << " s, " << made.faces.size() << " faces");
        // The snowflake has some 300 curves and takes about 3 s, in the background like every step.
        if (!fission::test::kMemoryChecked) {
            CHECK(took < (std::string(shape.name) == "snowflake" ? 7.0 : 1.0) *
                             fission::test::kTimeFactor);
        }
        CHECK(made.report.solids == 1);
        CHECK(made.report.boxMin.z == Approx(0).margin(1e-6));
        CHECK(made.report.boxMax.z == Approx(12).margin(1e-3));
        if (std::string(shape.name) == "heart") {
            CHECK_FALSE(made.state.hint);
        }
        const WallCheck wall = measureWall(world, made, 1);
        CHECK(wall.open > wall.places / 2);
        CHECK(wall.narrow <= wall.places / 10);
        CHECK(wall.blocked <=
              std::max(6, wall.places /
                              25)); // the notch of the heart; the tips between the snowflake's arms
        world.checkPrintable(made.solid);

        world.set("sharpen", "1");
        const World::Made sharp = world.make();
        CHECK((!sharp.state.hint || sharp.state.hint->code != FeatureIssueCode::cutterBlunt));
        CHECK(sharp.report.volume < made.report.volume);
        world.checkPrintable(sharp.solid);
    }
}

TEST_CASE("cutter: a cut that is too narrow is named, with what helps", "[cutter]") {
    // A square with a slot of 1.5 mm in its upper side.
    World world;
    world.draw(polygonSketch(
        {{0, 0}, {40, 0}, {40, 40}, {20.75, 40}, {20.75, 25}, {19.25, 25}, {19.25, 40}, {0, 40}}));
    world.addCutter();
    const World::Made made = world.make();
    REQUIRE(made.state.hint);
    CHECK(made.state.hint->code == FeatureIssueCode::cutterNarrow);
    CHECK(made.state.hint->numbers.at("gap") == Approx(1.5));
    const double thinner = made.state.hint->numbers.at("blade");
    CHECK(thinner == Approx(0.73));
    CHECK(made.state.hint->numbers.at("factor") > 2.0 / 1.5);
    REQUIRE(made.state.hint->where);
    CHECK(made.state.hint->where->x == Approx(20).margin(0.01));
    CHECK(made.state.hint->where->y > 24.9);
    // The slot is one wall now: material all the way across.
    CHECK(world.areaAt(made.solid, 7) ==
          Approx(158.5 + kPi + 15 * 1.5 + 0.75 * std::sqrt(1 - 0.75 * 0.75) + std::asin(0.75))
              .margin(0.01));
    world.set("blade", std::to_string(thinner));
    CHECK_FALSE(world.make().state.hint);
}

TEST_CASE("cutter: a pointed cut is no reason for a hint, even when it ends blunt", "[cutter]") {
    // As in a traced heart: the notch ends some tenths of a millimetre wide. A cut with a wide end
    // is narrow, not pointed.
    for (const double end : {0.0, 0.1, 0.27, 0.5, 1.5}) {
        INFO(end);
        World world;
        std::vector<SketchPoint> corners = {
            {0, 0}, {40, 0}, {40, 40}, {22, 40}, {20 + end / 2, 34}};
        if (end > 0) {
            corners.push_back({20 - end / 2, 34});
        }
        corners.insert(corners.end(), {{18, 40}, {0, 40}});
        world.draw(polygonSketch(corners));
        world.addCutter();
        const World::Made made = world.make();
        CHECK(made.state.hint.has_value() == (end > 1.0));
        world.checkPrintable(made.solid);
    }
}

TEST_CASE("cutter: the cutter follows the sketch, and never takes another area", "[cutter]") {
    World world;
    world.draw(polygonSketch({{0, 0}, {40, 0}, {40, 40}, {0, 40}}));
    world.addCutter();
    const World::Made before = world.make();
    REQUIRE(before.state.handles.size() == 8);
    CHECK(before.state.handles.front().parameter == "height");
    REQUIRE(world.history.execute(makeMoveSketchPoints(
        world.sketch,
        {{"L1", {{0, 0}, {60, 0}}}, {"L2", {{60, 0}, {60, 40}}}, {"L3", {{60, 40}, {0, 40}}}})));
    const World::Made after = world.make();
    CHECK(after.report.boxMax.x == Approx(66).margin(1e-3));
    CHECK(after.state.handles.back().parameter == "rim");
    CHECK(std::ranges::any_of(after.state.handles, [](const HandleSpec& handle) {
        return handle.parameter == "rim" && std::abs(handle.origin.x - 66) < 1e-6;
    }));
    REQUIRE(world.history.execute(makeRemoveSketchElement(world.sketch, "L2")));
    const RecomputeResult open = world.calculate();
    REQUIRE(open.state(world.cutter)->issue);
    CHECK(open.state(world.cutter)->issue->code == FeatureIssueCode::kernelRejected);
    CHECK(open.state(world.cutter)->issue->subject == "region");
}

TEST_CASE("cutter: sizes that do not go together are refused by name", "[cutter]") {
    World world;
    world.draw(circles({{{0, 0}, 20}}));
    world.addCutter({{"rim", "1"}});
    const RecomputeResult narrow = world.calculate();
    REQUIRE(narrow.state(world.cutter)->issue);
    CHECK(narrow.state(world.cutter)->issue->subject == "rim");
    world.set("rim", "6");
    world.set("height", "2");
    const RecomputeResult low = world.calculate();
    REQUIRE(low.state(world.cutter)->issue);
    CHECK(low.state(world.cutter)->issue->subject == "height");
}
