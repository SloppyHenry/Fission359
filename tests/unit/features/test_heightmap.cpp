// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Pictures as reliefs and lithophanes (AP-4.6 a, b): brightness becomes thickness, every shape is
// a closed mesh of the right size, the number of triangles is limited, and the step behaves like
// every other one (saved, opened, undone, a damaged picture is an understandable problem).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <unistd.h>
#include <vector>

#include "fission/core/body_looks.h"
#include "fission/core/commands.h"
#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/recompute.h"
#include "fission/core/resolve.h"
#include "fission/features/builtin.h"
#include "fission/features/picture_relief.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/fission_file.h"

using Catch::Approx;
using namespace fission::core;
using namespace fission::features;
namespace geo = fission::geo;
namespace fs = std::filesystem;
using std::numbers::pi;

namespace {

using Grey = std::function<int(int x, int y)>; // y from the top, 0..255

// A 24-bit BMP file, written by hand so that the tests need no picture library.
std::vector<std::uint8_t> bitmap(int width, int height, const Grey& grey) {
    const int stride = (width * 3 + 3) / 4 * 4;
    std::vector<std::uint8_t> file;
    const auto put = [&file](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) {
            file.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
        }
    };
    put(0x4D42, 2);
    put(static_cast<std::uint32_t>(54 + stride * height), 4);
    put(0, 4);
    put(54, 4);
    put(40, 4);
    put(static_cast<std::uint32_t>(width), 4);
    put(static_cast<std::uint32_t>(height), 4);
    put(1, 2);
    put(24, 2);
    put(0, 4);
    put(static_cast<std::uint32_t>(stride * height), 4);
    put(2835, 4);
    put(2835, 4);
    put(0, 4);
    put(0, 4);
    for (int y = height - 1; y >= 0; --y) { // from the bottom up
        for (int x = 0; x < width; ++x) {
            const auto value = static_cast<std::uint8_t>(grey(x, y));
            file.insert(file.end(), {value, value, value});
        }
        for (int pad = width * 3; pad < stride; ++pad) {
            file.push_back(0);
        }
    }
    return file;
}

std::vector<std::uint8_t> gradient() {
    return bitmap(256, 128, [](int x, int) { return x; });
}
std::vector<std::uint8_t> plain(int value, int width = 60, int height = 40) {
    return bitmap(width, height, [value](int, int) { return value; });
}

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshKernel = geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    History history{Document(11)};

    World() { registerBuiltinFeatures(registry); }

    bool add(std::vector<std::uint8_t> file, const std::map<std::string, std::string>& values,
             const std::map<std::string, std::string>& words) {
        FeatureDraft draft = defaultDraft(*registry.find("heightmap"));
        for (const auto& [name, value] : values) {
            draft.params.at(name).expression = value;
        }
        for (const auto& [name, word] : words) {
            draft.texts.at(name) = word;
        }
        return history.execute(
            makeImportFile("photo.bmp", std::move(file), {{std::move(draft), "", std::nullopt}}));
    }
    RecomputeResult calculate(const Document& document) {
        auto result = recompute(document, registry, *kernel, cache, {}, nullptr, meshKernel.get());
        REQUIRE(result.has_value());
        return std::move(*result);
    }
    RecomputeResult calculate() { return calculate(history.document()); }
    geo::MeshReport only(const RecomputeResult& result) const {
        REQUIRE(result.bodies.size() == 1);
        REQUIRE(result.bodies.begin()->second.isFree());
        return meshKernel->report(result.bodies.begin()->second.mesh);
    }
};

} // namespace

TEST_CASE("heightmap: a gradient gives thicknesses that grow evenly", "[features][heightmap]") {
    const auto picture = readPicture(gradient());
    REQUIRE(picture.has_value());
    ReliefSpec spec;
    spec.width = 51.2;
    spec.minThickness = 0.8;
    spec.maxThickness = 3.2;
    for (const double spacing :
         {0.1, 0.2, 0.8}) { // finer than, as fine as, coarser than the picture
        for (const bool dark : {false, true}) {
            INFO("spacing " << spacing << ", dark is thick: " << dark);
            spec.spacing = spacing;
            spec.darkIsThick = dark;
            const ReliefPlan plan = planRelief(spec, 0.5);
            CHECK_FALSE(plan.coarser);
            const ReliefGrid grid = reliefGrid(*picture, spec, plan);
            REQUIRE(grid.u.size() == plan.columns);
            REQUIRE(grid.v.size() == plan.rows);
            CHECK(grid.v.back() == Approx(25.6)); // the proportions of the picture
            double worst = 0.0;
            for (std::size_t j = 0; j < grid.v.size(); j += 7) {
                for (std::size_t i = 0; i < grid.u.size(); ++i) {
                    const double pixel = (grid.u[i] + 25.6) / 0.2 - 0.5;
                    if (pixel < 5.0 || pixel > 250.0) {
                        continue; // at the edge an average has pixels on one side only
                    }
                    const double light = pixel / 255.0;
                    const double wanted = 0.8 + 2.4 * (dark ? 1.0 - light : light);
                    worst =
                        std::max(worst, std::abs(grid.thickness[j * grid.u.size() + i] - wanted));
                }
            }
            CHECK(worst < 1e-3);
        }
    }
}

TEST_CASE("heightmap: up in the picture is up in the relief", "[features][heightmap]") {
    const auto picture = readPicture(bitmap(40, 40, [](int, int y) { return y < 20 ? 255 : 0; }));
    REQUIRE(picture.has_value());
    ReliefSpec spec;
    spec.width = 20.0;
    const ReliefGrid grid = reliefGrid(*picture, spec, planRelief(spec, 1.0));
    CHECK(grid.thickness.front() == Approx(0.0).margin(1e-6));
    CHECK(grid.thickness.back() == Approx(2.0));
}

TEST_CASE("heightmap: contrast and gamma change the middle tones", "[features][heightmap]") {
    const auto picture = readPicture(plain(153)); // 0.6
    REQUIRE(picture.has_value());
    ReliefSpec spec;
    spec.maxThickness = 1.0;
    const auto thickness = [&] {
        return reliefGrid(*picture, spec, planRelief(spec, 40.0 / 60.0)).thickness.at(500);
    };
    CHECK(thickness() == Approx(0.6).epsilon(1e-4));
    spec.contrast = 2.0;
    CHECK(thickness() == Approx(0.7).epsilon(1e-4));
    spec.contrast = 1.0;
    spec.gamma = 2.0;
    CHECK(thickness() == Approx(std::sqrt(0.6)).epsilon(1e-4));
}

TEST_CASE("heightmap: every shape is closed and has the volume of its formula",
          "[features][heightmap]") {
    // All black and dark is thick: 3 mm everywhere, so there is a formula.
    const double t = 3.0;
    const double r = 40.0;
    const double w = 60.0;
    const double h = 40.0;
    const double ring = (r + t) * (r + t) - r * r;
    struct Case {
        const char* shape;
        double volume;
        geo::Point3d size;
    };
    // The dome: the picture keeps distances from its middle, so a strip at the distance d is
    // narrower by sin(d/r)/(d/r).
    double patch = 0.0;
    const int n = 600;
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            const double d = std::hypot((i + 0.5) / n * w - w / 2, (j + 0.5) / n * h - h / 2) / r;
            patch += std::sin(d) / d * w * h / n / n;
        }
    }
    const double half = w / 2 / r;
    const double corner = std::hypot(w, h) / 2 / r;
    const double aroundHeight = 2 * pi * r * h / w;
    const std::vector<Case> cases = {
        {"flat", w * h * t, {w, h, t}},
        {"curved",
         half * ring * h,
         {2 * (r + t) * std::sin(half), (r + t) - r * std::cos(half), h}},
        {"cylinder", pi * ring * aroundHeight, {2 * (r + t), 2 * (r + t), aroundHeight}},
        {"sphere",
         patch * (std::pow(r + t, 3) - std::pow(r, 3)) / (3 * r * r),
         {2 * (r + t) * std::sin(half), 2 * (r + t) * std::sin(h / 2 / r),
          (r + t) - r * std::cos(corner)}},
    };
    for (const Case& expected : cases) {
        INFO(expected.shape);
        World world;
        REQUIRE(world.add(plain(0),
                          {{"width", "60"},
                           {"maxThickness", "3"},
                           {"minThickness", "0,8"},
                           {"pointSpacing", "0.5"},
                           {"x", "5"},
                           {"y", "-7"},
                           {"z", "2"}},
                          {{"shape", expected.shape}, {"invert", "true"}}));
        const RecomputeResult result = world.calculate();
        CHECK(result.features.at(0).status == FeatureStatus::ok);
        const geo::MeshReport report = world.only(result);
        CHECK(report.manifold);
        CHECK(report.volume == Approx(expected.volume).epsilon(2e-3));
        CHECK(report.boxMax.x - report.boxMin.x == Approx(expected.size.x).epsilon(1e-3));
        CHECK(report.boxMax.y - report.boxMin.y == Approx(expected.size.y).epsilon(1e-3));
        CHECK(report.boxMax.z - report.boxMin.z == Approx(expected.size.z).epsilon(1e-3));
        // It stands on its foot, and the middle it turns about is the middle of its box.
        CHECK(report.boxMin.z == Approx(2.0).margin(1e-6));
        const geo::Point3d centre =
            world.registry.find("heightmap")->bodyCentre(result.features.at(0).params);
        CHECK((report.boxMin.x + report.boxMax.x) / 2 == Approx(centre.x).margin(0.02));
        CHECK((report.boxMin.y + report.boxMax.y) / 2 == Approx(centre.y).margin(0.02));
        CHECK((report.boxMin.z + report.boxMax.z) / 2 == Approx(centre.z).margin(0.02));
    }
}

TEST_CASE("heightmap: a real picture with a frame is watertight in every shape",
          "[features][heightmap]") {
    const auto file = bitmap(97, 61, [](int x, int y) { return (x * 37 + y * 91 + x * y) % 256; });
    for (const char* shape : {"flat", "curved", "cylinder", "sphere"}) {
        for (const char* least : {"0", "0.8"}) {
            INFO(shape << ", thinnest " << least);
            World world;
            REQUIRE(world.add(file,
                              {{"width", "50"},
                               {"radius", "30"},
                               {"minThickness", least},
                               {"maxThickness", "3.2"},
                               {"frameWidth", "3"},
                               {"rotX", "30"},
                               {"pointSpacing", "0.4"}},
                              {{"shape", shape}, {"invert", "true"}}));
            const geo::MeshReport report = world.only(world.calculate());
            CHECK(report.manifold);
            CHECK(report.volume > 0.0);
            const ReliefSpec full{*parseReliefShape(shape), 50, 0, 3.2, 3, 1, 1, 30, 0.4, true};
            const ReliefSize size = reliefSize(full, 61.0 / 97.0);
            // Less than full thickness everywhere (the outside of a bend is a little longer).
            CHECK(report.volume < size.width * size.height * 3.2 * 1.12);
            CHECK(report.volume > size.width * size.height * 3.2 * 0.3);
        }
    }
}

TEST_CASE("heightmap: places without thickness are left out", "[features][heightmap]") {
    // Two white squares that touch at a corner only, on black.
    const auto file = bitmap(80, 80, [](int x, int y) {
        return (x >= 20 && x < 40 && y >= 20 && y < 40) || (x >= 40 && x < 60 && y >= 40 && y < 60)
                   ? 255
                   : 0;
    });
    World world;
    REQUIRE(
        world.add(file, {{"width", "40"}, {"maxThickness", "2"}, {"pointSpacing", "0.25"}}, {}));
    const geo::MeshReport report = world.only(world.calculate());
    CHECK(report.manifold);
    CHECK(report.volume == Approx(2 * 10.0 * 10.0 * 2.0).epsilon(0.05));
    CHECK(report.boxMax.x - report.boxMin.x < 21.5);
}

TEST_CASE("heightmap: the frame has the full thickness", "[features][heightmap]") {
    World world;
    REQUIRE(world.add(
        plain(255), // white and dark is thick: the thinnest inside
        {{"width", "60"}, {"minThickness", "1"}, {"maxThickness", "3"}, {"frameWidth", "5"}},
        {{"invert", "true"}}));
    const geo::MeshReport report = world.only(world.calculate());
    const double inside = 50.0 * (50.0 * 40.0 / 60.0);
    const double all = 60.0 * (50.0 * 40.0 / 60.0 + 10.0);
    CHECK(report.volume == Approx(all * 3.0 - inside * 2.0).epsilon(1e-3));
}

TEST_CASE("heightmap: never more triangles than allowed", "[features][heightmap]") {
    for (const char* word : {"flat", "curved", "cylinder", "sphere"}) {
        ReliefSpec spec;
        spec.shape = *parseReliefShape(word);
        spec.radius = 400.0;
        for (const double width : {1.0, 100.0, 333.0, 1000.0}) {
            for (const double frame : {0.0, 0.3}) {
                spec.width = width;
                spec.frameWidth = frame;
                INFO(word << " " << width << " frame " << frame);
                const ReliefPlan plan = planRelief(spec, 1.0);
                CHECK(plan.triangles <= kMaxReliefTriangles);
                CHECK(plan.coarser == (plan.spacing > spec.spacing));
                if (plan.coarser) { // and not much fewer either
                    CHECK(plan.triangles > kMaxReliefTriangles * 9 / 10);
                }
            }
        }
    }
    // The mesh has as many triangles as planned.
    const auto picture = readPicture(plain(100));
    ReliefSpec spec;
    spec.shape = ReliefShape::cylinder;
    spec.radius = 10.0;
    const ReliefPlan plan = planRelief(spec, 40.0 / 60.0, 20'000);
    CHECK(plan.coarser);
    const auto soup = reliefTriangles(reliefGrid(*picture, spec, plan), spec, 40.0 / 60.0);
    CHECK(soup.indices.size() / 3 == plan.triangles);

    // The step says so, as a hint and not as a problem.
    World world;
    REQUIRE(world.add(plain(0), {{"width", "500"}, {"minThickness", "1"}}, {}));
    const RecomputeResult result = world.calculate();
    CHECK(result.features.at(0).status == FeatureStatus::ok);
    CHECK_FALSE(result.features.at(0).issue.has_value());
    REQUIRE(result.features.at(0).hint.has_value());
    CHECK(result.features.at(0).hint->code == FeatureIssueCode::detailReduced);
    CHECK(result.features.at(0).hint->numbers.at("spacing") > 0.2);
}

TEST_CASE("heightmap: values that cannot work are named", "[features][heightmap]") {
    const auto problem = [](const std::map<std::string, std::string>& values, const char* shape) {
        World world;
        REQUIRE(world.add(plain(0), values, {{"shape", shape}, {"invert", "true"}}));
        const RecomputeResult result = world.calculate();
        REQUIRE(result.features.at(0).issue.has_value());
        CHECK(result.features.at(0).issue->code == FeatureIssueCode::parameterOutOfRange);
        return *result.features.at(0).issue;
    };
    CHECK(problem({{"width", "0"}}, "flat").subject == "width");
    CHECK(problem({{"minThickness", "-1"}}, "flat").subject == "minThickness");
    CHECK(problem({{"minThickness", "3"}}, "flat").subject == "maxThickness");
    CHECK(problem({{"frameWidth", "50"}}, "flat").subject == "frameWidth");
    CHECK(problem({{"gamma", "0"}}, "flat").subject == "gamma");
    const FeatureIssue bend = problem({{"width", "100"}, {"radius", "10"}}, "curved");
    CHECK(bend.subject == "radius");
    CHECK(bend.numbers.at("minRadius") == Approx(100.0 / (2 * pi * 0.95)));
    CHECK(problem({{"width", "100"}, {"radius", "20"}}, "sphere").subject == "radius");
}

TEST_CASE("heightmap: a damaged, missing or empty picture is a problem people understand",
          "[features][heightmap]") {
    const auto codeOf = [](std::vector<std::uint8_t> file) {
        World world;
        REQUIRE(world.add(std::move(file), {}, {}));
        const RecomputeResult result = world.calculate();
        CHECK(result.bodies.empty());
        REQUIRE(result.features.at(0).issue.has_value());
        return result.features.at(0).issue->code;
    };
    CHECK(codeOf({'n', 'o', 'p', 'e'}) == FeatureIssueCode::importFileUnreadable);
    CHECK(codeOf({}) == FeatureIssueCode::importFileUnreadable);
    auto cut = gradient();
    cut.resize(30);
    CHECK(codeOf(cut) == FeatureIssueCode::importFileUnreadable);
    cut = gradient();
    cut.resize(cut.size() / 2); // the size is readable, half of the picture is not
    CHECK(codeOf(cut) == FeatureIssueCode::importFileUnreadable);
    // Black, bright is thick, thinnest 0: nothing is left.
    CHECK(codeOf(plain(0)) == FeatureIssueCode::pictureEmpty);
}

TEST_CASE("heightmap: a coarse grid while dragging, the full one afterwards",
          "[features][heightmap]") {
    World world;
    REQUIRE(world.add(gradient(), {{"width", "100"}, {"minThickness", "0.8"}}, {}));
    const auto run = [&world](bool draft) {
        auto result = recompute(world.history.document(), world.registry, *world.kernel,
                                world.cache, {}, nullptr, world.meshKernel.get(), nullptr, draft);
        REQUIRE(result.has_value());
        CHECK(result->draft == draft);
        return world.only(*result);
    };
    const geo::MeshReport rough = run(true);
    const geo::MeshReport full = run(false);
    CHECK(rough.triangles <= kMaxDraftTriangles);
    CHECK(full.triangles > 5 * rough.triangles); // not the remembered rough one
    CHECK(rough.volume == Approx(full.volume).epsilon(0.02));
    CHECK(rough.boxMax.x == Approx(full.boxMax.x));
}

TEST_CASE("heightmap: saved, opened, undone and remembered", "[features][heightmap]") {
    World world;
    REQUIRE(world.add(gradient(), {{"width", "40"}, {"minThickness", "0.8"}, {"radius", "25"}},
                      {{"shape", "curved"}, {"invert", "true"}, {"use", "lithophane"}}));
    const geo::MeshReport before = world.only(world.calculate());

    const fs::path folder =
        fs::temp_directory_path() / ("fission-heightmap-test-" + std::to_string(::getpid()));
    fs::create_directories(folder);
    const fs::path file = folder / "photo.fission";
    REQUIRE(fission::io::save(world.history.document(), file, {{}, "test", ""}).ok);
    const fission::io::OpenResult opened = fission::io::open(file);
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    REQUIRE(opened.document.has_value());
    CHECK(opened.info.formatVersion == currentFormatVersion);
    CHECK(opened.document->sameContentAs(world.history.document()));
    World other;
    CHECK(other.only(other.calculate(*opened.document)).volume == Approx(before.volume));

    CHECK(world.calculate().executed == 0); // remembered
    const FeatureId step = world.history.document().features().at(0).id;
    REQUIRE(world.history.execute(makeSetFeatureText(step, "shape", "flat")));
    CHECK(world.only(world.calculate()).boxMax.z == Approx(3.2).margin(1.3));
    REQUIRE(world.history.undo());
    CHECK(world.only(world.calculate()).volume == Approx(before.volume));

    REQUIRE(world.history.undo());
    CHECK(world.calculate().bodies.empty());
    CHECK(world.history.document().assets().empty());

    // Another picture under the same name is not mistaken for the first one.
    REQUIRE(world.add(plain(0), {{"width", "40"}, {"minThickness", "0.8"}, {"radius", "25"}},
                      {{"shape", "curved"}, {"invert", "true"}, {"use", "lithophane"}}));
    CHECK(world.only(world.calculate()).volume > before.volume * 1.1);
}

TEST_CASE("heightmap: stops when asked to", "[features][heightmap]") {
    CancelSource stop;
    stop.request_stop();
    const auto picture = readPicture(gradient());
    ReliefSpec spec;
    const ReliefPlan plan = planRelief(spec, 0.5);
    CHECK(reliefGrid(*picture, spec, plan, stop.token()).thickness.empty());
    const ReliefGrid grid = reliefGrid(*picture, spec, plan);
    CHECK(reliefTriangles(grid, spec, 0.5, stop.token()).indices.empty());
}

TEST_CASE("heightmap: the width handle follows the edge", "[features][heightmap]") {
    World world;
    const FeatureType& type = *world.registry.find("heightmap");
    for (const char* shape : {"flat", "curved", "cylinder", "sphere"}) {
        INFO(shape);
        World each;
        REQUIRE(each.add(plain(0), {{"width", "60"}, {"minThickness", "2"}}, {{"shape", shape}}));
        ResolvedParams params = each.calculate().features.at(0).params;
        const std::string name = std::string(shape) == "cylinder" ? "radius" : "width";
        const HandleSpec first = type.handles(params).front();
        CHECK(first.parameter == name);
        params.at(name).value += 0.01;
        const HandleSpec moved = type.handles(params).front();
        const double way = (moved.origin.x - first.origin.x) * first.direction.x +
                           (moved.origin.y - first.origin.y) * first.direction.y;
        CHECK(first.direction.x > 0.0);
        CHECK(way > 0.0);
        if (std::string(shape) == "flat" || std::string(shape) == "cylinder") {
            CHECK(way == Approx(0.01 * first.travel).epsilon(1e-3));
        }
    }
}

// --- a relief on a flat face of a body (AP-4.6d) -------------------------------------------------

namespace {

// The middle and the way out of a flat face, nothing for a round one.
std::optional<geo::FlatFace> flat(const geo::GeometryKernel& kernel, const geo::Solid& solid,
                                  std::uint32_t face) {
    const geo::BodySignatures looks = kernel.signatures(solid);
    if (looks.faces.at(face - 1).shape != geo::SignatureShape::plane) {
        return std::nullopt;
    }
    return kernel.flatFace(solid, face);
}

// A box of 40 x 30 x 10 mm with a picture on one of its faces.
struct FaceWorld : World {
    FeatureId base;
    FeatureId relief;

    explicit FaceWorld(const std::map<std::string, std::string>& box = {}) {
        base = step("box", {{"width", "40"}, {"depth", "30"}, {"height", "10"}}, box, {});
    }
    FeatureId step(const char* type, std::map<std::string, std::string> values,
                   const std::map<std::string, std::string>& more, const std::vector<BodyId>& on) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        for (const auto& [name, value] : more) {
            values[name] = value;
        }
        for (const auto& [name, value] : values) {
            draft.params.at(name).expression = value;
        }
        draft.inputs = on;
        return *history.addFeature(std::move(draft));
    }
    const Feature& find(const FeatureId& id) const { return *history.document().findFeature(id); }

    // The flat face of the step's body that looks most this way.
    PersistentRef faceTowards(const FeatureId& of, const geo::Point3d& way) {
        const RecomputeResult now = calculate();
        const BodyResult& body = now.bodies.at(find(of).outputs.at(0));
        const BodyLooks looks = describeBody(body.faces, kernel->signatures(body.solid));
        const NamedLook* best = nullptr;
        double most = -2.0;
        for (const NamedLook& face : looks.faces) {
            const auto seen = flat(*kernel, body.solid, face.id);
            if (!seen) {
                continue;
            }
            const geo::Point3d n = seen->normal;
            const double fits = n.x * way.x + n.y * way.y + n.z * way.z;
            if (fits > most) {
                most = fits;
                best = &face;
            }
        }
        REQUIRE(best != nullptr);
        auto ref = makeRef(looks, ElementKind::face, best->id,
                           placementOf(history.document(), registry, now.features, best->name));
        REQUIRE(ref.has_value());
        return *ref;
    }
    void put(std::vector<std::uint8_t> file, const std::map<std::string, std::string>& values,
             const char* side, const geo::Point3d& way = {0, 0, 1}) {
        put(std::move(file), values, side, base, faceTowards(base, way));
    }
    void put(std::vector<std::uint8_t> file, const std::map<std::string, std::string>& values,
             const char* side, const FeatureId& on, const PersistentRef& face) {
        FeatureDraft draft = defaultDraft(*registry.find("heightmap"));
        for (const char* name : {"x", "y", "z", "rotX", "rotY", "rotZ"}) {
            draft.params.erase(name);
        }
        draft.params.at("width").expression = "20";
        draft.params.at("maxThickness").expression = "1";
        for (const auto& [name, value] : values) {
            draft.params.at(name).expression = value;
        }
        draft.texts.at("side") = side;
        draft.inputs = {find(on).outputs.at(0)};
        draft.refs["face"] = {face};
        draft.newBodies = 1;
        REQUIRE(history.execute(
            makeImportFile("photo.bmp", std::move(file), {{std::move(draft), "", std::nullopt}})));
        relief = history.document().features().back().id;
    }
    const FeatureState& state(const RecomputeResult& result) const { return *result.state(relief); }
    geo::MeshReport made() {
        const RecomputeResult result = calculate();
        INFO("issue: " << (state(result).issue ? state(result).issue->subject : "none"));
        REQUIRE(state(result).status == FeatureStatus::ok);
        const BodyResult& body = result.bodies.at(find(relief).outputs.at(0));
        REQUIRE(body.isFree());
        const geo::MeshReport report = meshKernel->report(body.mesh);
        CHECK(report.manifold);
        return report;
    }
};

constexpr double kBox = 40.0 * 30.0 * 10.0;

} // namespace

TEST_CASE("face relief: raised adds, sunk in takes away, exactly", "[features][heightmap]") {
    const auto white = [] { return plain(255, 40, 20); }; // 20 x 10 mm
    const auto black = [] { return plain(0, 40, 20); };
    for (const geo::Point3d& way : {geo::Point3d{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {0, -1, 0}}) {
        for (const bool tilted : {false, true}) {
            INFO("towards " << way.x << ", " << way.y << ", " << way.z << ", tilted " << tilted);
            const std::map<std::string, std::string> turned =
                tilted ? std::map<std::string, std::string>{{"rotX", "31"}, {"rotZ", "17"}}
                       : std::map<std::string, std::string>{};
            FaceWorld raised(turned);
            raised.put(white(), {{"width", "12"}}, "raised", way);
            CHECK(raised.made().volume == Approx(kBox + 12.0 * 6.0).epsilon(1e-6));
            FaceWorld sunk(turned);
            sunk.put(black(), {{"width", "12"}}, "engraved", way);
            CHECK(sunk.made().volume == Approx(kBox - 12.0 * 6.0).epsilon(1e-6));
        }
    }
}

TEST_CASE("face relief: half raised, half level: only the bright half stands out",
          "[features][heightmap]") {
    // Bright on the right. Without a turn, right is the way of `u`.
    const auto halves = [] { return bitmap(40, 20, [](int x, int) { return x < 20 ? 0 : 255; }); };
    FaceWorld raised;
    raised.put(halves(), {}, "raised");
    CHECK(raised.made().volume == Approx(kBox + 100.0).epsilon(2e-3));
    // Sunk in, the bright half stays level with the face: the same picture, lying deeper.
    FaceWorld sunk;
    sunk.put(halves(), {}, "engraved");
    const geo::MeshReport report = sunk.made();
    CHECK(report.volume == Approx(kBox - 100.0).epsilon(2e-3));
    CHECK(report.boxMax.z - report.boxMin.z == Approx(10.0).margin(1e-6));
}

TEST_CASE("face relief: what sticks out past the rim or over a hole is cut off",
          "[features][heightmap]") {
    FaceWorld edge;
    edge.put(plain(255, 40, 20), {{"u", "20"}}, "raised"); // its middle is on the rim
    const geo::MeshReport half = edge.made();
    CHECK(half.volume == Approx(kBox + 100.0).epsilon(1e-6));
    CHECK(half.boxMax.x - half.boxMin.x == Approx(40.0).margin(1e-6));
    CHECK(half.boxMax.z - half.boxMin.z == Approx(11.0).margin(1e-6));

    FaceWorld big;
    big.put(plain(0, 40, 20), {{"width", "200"}}, "engraved");
    CHECK(big.made().volume == Approx(40.0 * 30.0 * 9.0).epsilon(1e-6));

    // Over a hole nothing hangs in the air.
    FaceWorld drilled;
    FeatureDraft hole = defaultDraft(*drilled.registry.find("hole"));
    hole.params.at("diameter").expression = "6";
    hole.params.at("depth").expression = "5";
    hole.inputs = {drilled.find(drilled.base).outputs.at(0)};
    hole.refs["face"] = {drilled.faceTowards(drilled.base, {0, 0, 1})};
    const FeatureId pocket = *drilled.history.addFeature(std::move(hole));
    drilled.put(plain(255, 40, 20), {}, "raised", pocket, drilled.faceTowards(pocket, {0, 0, 1}));
    CHECK(drilled.made().volume == Approx(kBox - 9.0 * pi * 5.0 + 200.0 - 9.0 * pi).epsilon(1e-3));

    FaceWorld beside;
    beside.put(plain(255, 40, 20), {{"u", "90"}}, "raised");
    const RecomputeResult result = beside.calculate();
    REQUIRE(beside.state(result).issue.has_value());
    CHECK(beside.state(result).issue->code == FeatureIssueCode::kernelRejected);
    CHECK(beside.state(result).issue->subject == "reliefOffFace");
}

TEST_CASE("face relief: on the top of a body with rounded edges", "[features][heightmap]") {
    // The rounded rim of a cylinder gets more triangles than the display has.
    for (const char* type : {"box", "cylinder"}) {
        CAPTURE(type);
        const bool box = std::string(type) == "box";
        FaceWorld world({{"width", "60"}, {"depth", "60"}, {"height", "50"}});
        const FeatureId base =
            box ? world.base : world.step(type, {{"radius", "30"}, {"height", "50"}}, {}, {});
        const RecomputeResult now = world.calculate();
        const BodyResult& body = now.bodies.at(world.find(base).outputs.at(0));
        const BodyLooks looks = describeBody(body.faces, world.kernel->signatures(body.solid));
        FeatureDraft draft = defaultDraft(*world.registry.find("fillet"));
        draft.inputs = {world.find(base).outputs.at(0)};
        draft.params.at("radius").expression = "2";
        for (const NamedLook& edge : looks.edges) {
            draft.refs["edges"].push_back(*makeRef(
                looks, ElementKind::edge, edge.id,
                placementOf(world.history.document(), world.registry, now.features, edge.name)));
        }
        REQUIRE_FALSE(draft.refs["edges"].empty());
        const FeatureId round = *world.history.addFeature(std::move(draft));
        const RecomputeResult rounded = world.calculate();
        REQUIRE(rounded.state(round)->status == FeatureStatus::ok);
        const double before =
            world.kernel->measure(rounded.bodies.at(world.find(round).outputs.at(0)).solid).volume;

        world.put(plain(255, 40, 20), {}, "raised", round, world.faceTowards(round, {0, 0, 1}));
        CHECK(world.made().volume == Approx(before + 200.0).epsilon(5e-4));
    }
}

TEST_CASE("face relief: it follows the face, and a face that is gone needs help",
          "[features][heightmap]") {
    FaceWorld world;
    world.put(plain(255, 40, 20), {}, "raised");
    const geo::MeshReport before = world.made();
    REQUIRE(world.history.execute(makeSetFeatureValue(world.base, "height", "25")));
    REQUIRE(world.history.execute(makeSetFeatureValue(world.base, "width", "60")));
    const geo::MeshReport after = world.made();
    CHECK(after.boxMax.z == Approx(before.boxMax.z + 15.0).margin(1e-6));
    CHECK(after.volume == Approx(60.0 * 30.0 * 25.0 + 200.0).epsilon(1e-6));

    // On the bottom of a pocket, which then goes right through: there is no such face any more.
    FaceWorld gone;
    FeatureDraft hole = defaultDraft(*gone.registry.find("hole"));
    hole.params.at("diameter").expression = "20";
    hole.params.at("depth").expression = "5";
    hole.inputs = {gone.find(gone.base).outputs.at(0)};
    hole.refs["face"] = {gone.faceTowards(gone.base, {0, 0, 1})};
    const FeatureId pocket = *gone.history.addFeature(std::move(hole));
    const RecomputeResult now = gone.calculate();
    const BodyResult& body = now.bodies.at(gone.find(pocket).outputs.at(0));
    const BodyLooks looks = describeBody(body.faces, gone.kernel->signatures(body.solid));
    const double top = gone.kernel->bounds(body.solid).max.z;
    std::optional<PersistentRef> bottom;
    for (const NamedLook& face : looks.faces) {
        const auto seen = flat(*gone.kernel, body.solid, face.id);
        if (seen && std::abs(seen->centre.z - (top - 5.0)) < 1e-6 && seen->normal.z > 0.9) {
            bottom = makeRef(
                looks, ElementKind::face, face.id,
                placementOf(gone.history.document(), gone.registry, now.features, face.name));
        }
    }
    REQUIRE(bottom.has_value());
    gone.put(plain(255, 40, 40), {{"width", "8"}}, "raised", pocket, *bottom);
    CHECK(gone.made().volume == Approx(kBox - 100.0 * pi * 5.0 + 64.0).epsilon(1e-3));
    REQUIRE(gone.history.execute(makeSetFeatureValue(pocket, "depth", "30")));
    const RecomputeResult lost = gone.calculate();
    REQUIRE(gone.state(lost).issue.has_value());
    CHECK(gone.state(lost).issue->code == FeatureIssueCode::referenceNeedsHelp);
}

TEST_CASE("face relief: a picture that changes nothing says so", "[features][heightmap]") {
    for (const bool engraved : {false, true}) {
        FaceWorld world;
        world.put(plain(engraved ? 255 : 0, 40, 20), {}, engraved ? "engraved" : "raised");
        const RecomputeResult result = world.calculate();
        REQUIRE(world.state(result).issue.has_value());
        CHECK(world.state(result).issue->code == FeatureIssueCode::pictureEmpty);
    }
}

// The first file with a relief on a face (format 11, AP-4.6d). Written once, never changed.
namespace {
fs::path faceReliefFixture() {
    return fs::path(FISSION_TEST_FIXTURES_DIR) / "files" / "v11" / "face-relief.fission";
}
} // namespace

TEST_CASE("write the version 11 fixture file with a relief on a face", "[.generate-fixtures]") {
    if (fs::exists(faceReliefFixture())) {
        return;
    }
    FaceWorld world;
    world.put(gradient(), {{"u", "3"}, {"v", "-2"}, {"turn", "90"}}, "engraved");
    REQUIRE(fission::io::save(world.history.document(), faceReliefFixture(),
                              {{}, "0.1.0", "2026-12-22T12:00:00Z"})
                .ok);
}

TEST_CASE("the version 11 fixture file with a relief on a face still opens",
          "[fission-file][heightmap]") {
    const fission::io::OpenResult opened = fission::io::open(faceReliefFixture());
    REQUIRE(opened.document.has_value());
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 11);
    REQUIRE(opened.document->features().size() == 2);
    const Feature& step = opened.document->features().back();
    CHECK(step.texts.at("side") == "engraved");
    CHECK(step.params.at("turn").expression == "90");
    World world;
    const RecomputeResult result = world.calculate(*opened.document);
    REQUIRE(result.state(step.id)->status == FeatureStatus::ok);
    const geo::MeshReport report =
        world.meshKernel->report(result.bodies.at(step.outputs.at(0)).mesh);
    CHECK(report.volume == Approx(kBox - 100.0).epsilon(2e-3)); // half of 20 x 10 x 1
}

TEST_CASE("heightmap: a step from before there were faces looks the same",
          "[features][heightmap]") {
    World now;
    REQUIRE(now.add(gradient(), {{"width", "40"}, {"x", "5"}, {"rotZ", "30"}}, {}));
    const geo::MeshReport with = now.only(now.calculate());
    World before;
    FeatureDraft draft = defaultDraft(*before.registry.find("heightmap"));
    draft.params.at("width").expression = "40";
    draft.params.at("x").expression = "5";
    draft.params.at("rotZ").expression = "30";
    for (const char* name : {"u", "v", "turn"}) {
        draft.params.erase(name);
    }
    draft.texts.erase("side");
    REQUIRE(before.history.execute(
        makeImportFile("photo.bmp", gradient(), {{std::move(draft), "", std::nullopt}})));
    const geo::MeshReport without = before.only(before.calculate());
    CHECK(without.volume == with.volume);
    CHECK(without.boxMin.x == with.boxMin.x);
    CHECK(without.triangles == with.triangles);
}
