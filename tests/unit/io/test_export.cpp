// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Export to STL and 3MF (AP-1.10e): what is written describes the body that was modelled.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <random>
#include <string>
#include <unistd.h>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/export.h"

#include <lib3mf_implicit.hpp>

using Catch::Approx;
using namespace fission::core;
using namespace fission::io;
namespace fs = std::filesystem;

namespace {

struct Folder {
    fs::path path;
    Folder() {
        static int counter = 0;
        // Under WebAssembly (Node) every test process has the same number: add a random part.
        static const unsigned salt = std::random_device{}();
        path =
            fs::temp_directory_path() / ("fission-export-test-" + std::to_string(::getpid()) + "-" +
                                         std::to_string(salt) + "-" + std::to_string(++counter));
        fs::create_directories(path);
    }
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
};

struct World {
    Document document{5};
    FeatureRegistry registry;
    std::unique_ptr<fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    RecomputeCache cache;

    World() { fission::features::registerBuiltinFeatures(registry); }

    FeatureId add(const char* type, std::map<std::string, std::string> values = {},
                  std::vector<BodyId> inputs = {}, std::map<std::string, std::string> words = {}) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        for (const auto& [name, expression] : values) {
            draft.params.at(name).expression = expression;
        }
        for (const auto& [name, text] : words) {
            draft.texts[name] = text;
        }
        draft.inputs = std::move(inputs);
        return *document.addFeature(std::move(draft));
    }
    BodyId bodyOf(const FeatureId& id) const { return document.findFeature(id)->outputs.at(0); }

    RecomputeResult run() {
        auto result = recompute(document, registry, *kernel, cache);
        REQUIRE(result.has_value());
        return std::move(*result);
    }

    MeshForExport meshOf(const RecomputeResult& result, const BodyId& id, const std::string& name,
                         Color color, ExportQuality quality = ExportQuality::normal) const {
        return {name, color,
                kernel->tessellate(result.bodies.at(id).solid, exportTessellation(quality))};
    }
};

/// Volume of a closed triangle mesh (divergence theorem), mm³.
struct Raw {
    std::vector<std::array<double, 3>> points;
    std::vector<std::array<std::uint32_t, 3>> triangles;

    double volume() const {
        double sum = 0.0;
        for (const auto& t : triangles) {
            const auto& a = points[t[0]];
            const auto& b = points[t[1]];
            const auto& c = points[t[2]];
            sum += a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) +
                   a[2] * (b[0] * c[1] - b[1] * c[0]);
        }
        return sum / 6.0;
    }
};

/// Reads our own binary STL: every triangle gets three corners of its own.
Raw readStl(const fs::path& path, std::size_t& declared) {
    std::ifstream stream(path, std::ios::binary);
    const std::string data((std::istreambuf_iterator<char>(stream)),
                           std::istreambuf_iterator<char>());
    REQUIRE(data.size() >= 84);
    std::uint32_t count = 0;
    std::memcpy(&count, data.data() + 80, 4);
    declared = count;
    REQUIRE(data.size() == 84 + static_cast<std::size_t>(count) * 50);
    Raw raw;
    for (std::uint32_t t = 0; t < count; ++t) {
        const char* at = data.data() + 84 + static_cast<std::size_t>(t) * 50 + 12; // skip normal
        std::array<std::uint32_t, 3> corners{};
        for (int k = 0; k < 3; ++k) {
            float xyz[3];
            std::memcpy(xyz, at + k * 12, 12);
            corners[static_cast<std::size_t>(k)] = static_cast<std::uint32_t>(raw.points.size());
            raw.points.push_back({xyz[0], xyz[1], xyz[2]});
        }
        raw.triangles.push_back(corners);
    }
    return raw;
}

} // namespace

TEST_CASE("the finer the quality, the more triangles", "[export]") {
    World world;
    const FeatureId pin = world.add("cylinder", {{"radius", "10"}, {"height", "20"}});
    const RecomputeResult result = world.run();
    const auto count = [&](ExportQuality quality) {
        return world.meshOf(result, world.bodyOf(pin), "x", {}, quality).mesh.triangleCount();
    };
    CHECK(count(ExportQuality::coarse) < count(ExportQuality::normal));
    CHECK(count(ExportQuality::normal) < count(ExportQuality::fine));
    CHECK(exportTessellation(ExportQuality::normal).chordTolerance == Approx(0.01));
}

TEST_CASE("STL: binary, right size, and the mesh has the volume of the body", "[export]") {
    World world;
    Folder folder;
    const FeatureId pin = world.add("cylinder", {{"radius", "10"}, {"height", "20"}});
    const FeatureId box =
        world.add("box", {{"width", "30"}, {"depth", "20"}, {"height", "10"}, {"x", "50"}});
    const RecomputeResult result = world.run();
    const MeshForExport round = world.meshOf(result, world.bodyOf(pin), "Rund", {});
    const MeshForExport square = world.meshOf(result, world.bodyOf(box), "Eckig", {});

    const fs::path file = folder.path / "two.stl";
    REQUIRE(exportStl({round, square}, file));
    std::size_t declared = 0;
    const Raw raw = readStl(file, declared);
    CHECK(declared == round.mesh.triangleCount() + square.mesh.triangleCount());

    const double exact = world.kernel->measure(result.bodies.at(world.bodyOf(pin)).solid).volume +
                         world.kernel->measure(result.bodies.at(world.bodyOf(box)).solid).volume;
    CHECK(raw.volume() == Approx(exact).epsilon(1e-3));
    CHECK(std::count_if(fs::directory_iterator(folder.path), {}, [](auto&&) { return true; }) == 1);
}

TEST_CASE("3MF: one object per body with name and colour, and the same volume", "[export]") {
    World world;
    Folder folder;
    const FeatureId pin = world.add("cylinder", {{"radius", "10"}, {"height", "20"}});
    const FeatureId box =
        world.add("box", {{"width", "30"}, {"depth", "20"}, {"height", "10"}, {"x", "50"}});
    const RecomputeResult result = world.run();
    const MeshForExport round = world.meshOf(result, world.bodyOf(pin), "Rund", {200, 10, 30});
    const MeshForExport square = world.meshOf(result, world.bodyOf(box), "Eckig", {5, 120, 250});

    const fs::path file = folder.path / "two.3mf";
    REQUIRE(export3mf({round, square}, file));

    const auto wrapper = Lib3MF::CWrapper::loadLibrary();
    auto model = wrapper->CreateModel();
    model->QueryReader("3mf")->ReadFromFile(file.string());
    CHECK(model->GetBuildItems()->Count() == 2);
    auto objects = model->GetMeshObjects();
    REQUIRE(objects->Count() == 2);

    struct Found {
        std::string name;
        double volume = 0.0;
        Lib3MF::sColor color{};
    };
    std::vector<Found> found;
    while (objects->MoveNext()) {
        auto object = objects->GetCurrentMeshObject();
        std::vector<Lib3MF::sPosition> vertices;
        std::vector<Lib3MF::sTriangle> triangles;
        object->GetVertices(vertices);
        object->GetTriangleIndices(triangles);
        Raw raw;
        for (const auto& v : vertices) {
            raw.points.push_back({v.m_Coordinates[0], v.m_Coordinates[1], v.m_Coordinates[2]});
        }
        for (const auto& t : triangles) {
            raw.triangles.push_back({t.m_Indices[0], t.m_Indices[1], t.m_Indices[2]});
        }
        Found one;
        one.name = object->GetName();
        one.volume = raw.volume();
        Lib3MF_uint32 group = 0;
        Lib3MF_uint32 property = 0;
        object->GetObjectLevelProperty(group, property);
        one.color = model->GetBaseMaterialGroupByID(group)->GetDisplayColor(property);
        found.push_back(one);
        // Merged corners: far fewer points than three per triangle.
        CHECK(vertices.size() < triangles.size() * 3 / 2);
    }
    std::sort(found.begin(), found.end(),
              [](const Found& a, const Found& b) { return a.name < b.name; });
    REQUIRE(found.size() == 2);
    CHECK(found[0].name == "Eckig");
    CHECK(found[1].name == "Rund");
    CHECK(found[0].volume == Approx(30.0 * 20.0 * 10.0).epsilon(1e-3));
    CHECK(found[1].volume ==
          Approx(world.kernel->measure(result.bodies.at(world.bodyOf(pin)).solid).volume)
              .epsilon(1e-3));
    CHECK(found[1].color.m_Red == 200);
    CHECK(found[1].color.m_Green == 10);
    CHECK(found[1].color.m_Blue == 30);
    CHECK(found[0].color.m_Blue == 250);
}

TEST_CASE("round stays round: the edge of a hole is within 0.01 mm of the circle", "[export]") {
    // Flow D, step 6: a pin cut out of a plate. Every corner of the mesh on the edge lies on the
    // circle, and between two corners the chord is no further than 0.01 mm from it.
    World world;
    Folder folder;
    const FeatureId plate =
        world.add("box", {{"width", "40"}, {"depth", "40"}, {"height", "10"}, {"x", "0"}});
    const FeatureId pin = world.add("cylinder", {{"radius", "3"}, {"height", "30"}, {"z", "-10"}});
    const FeatureId cut =
        world.add("combine", {}, {world.bodyOf(plate), world.bodyOf(pin)}, {{"mode", "subtract"}});
    const RecomputeResult result = world.run();
    const MeshForExport body = world.meshOf(result, world.bodyOf(cut), "Platte", {});

    const fs::path file = folder.path / "plate.stl";
    REQUIRE(exportStl({body}, file));
    std::size_t declared = 0;
    const Raw raw = readStl(file, declared);

    std::vector<double> angles;
    for (const auto& p : raw.points) {
        const double radius = std::hypot(p[0], p[1]);
        if (std::abs(radius - 3.0) < 1e-3 && std::abs(p[2] - 10.0) < 1e-3) { // the top edge
            angles.push_back(std::atan2(p[1], p[0]));
        }
    }
    std::sort(angles.begin(), angles.end());
    angles.erase(std::unique(angles.begin(), angles.end(),
                             [](double a, double b) { return std::abs(a - b) < 1e-6; }),
                 angles.end());
    REQUIRE(angles.size() >= 8);
    double widest = 2.0 * std::numbers::pi - (angles.back() - angles.front());
    for (std::size_t i = 1; i < angles.size(); ++i) {
        widest = std::max(widest, angles[i] - angles[i - 1]);
    }
    const double deviation = 3.0 * (1.0 - std::cos(widest / 2.0));
    CHECK(deviation <= 0.01);
}

TEST_CASE("a file that cannot be written leaves nothing behind", "[export]") {
    World world;
    Folder folder;
    const FeatureId box = world.add("box");
    const RecomputeResult result = world.run();
    const MeshForExport body = world.meshOf(result, world.bodyOf(box), "Box", {});

    CHECK_FALSE(exportStl({body}, folder.path / "missing" / "a.stl"));
    CHECK_FALSE(export3mf({body}, folder.path / "missing" / "a.3mf"));
    CHECK(std::distance(fs::directory_iterator(folder.path), {}) == 0);

    // Writing over an existing file replaces it completely.
    REQUIRE(exportStl({body}, folder.path / "a.stl"));
    REQUIRE(exportStl({body}, folder.path / "a.stl"));
    CHECK(std::distance(fs::directory_iterator(folder.path), {}) == 1);
}

TEST_CASE("custom quality is kept inside the range the kernel can mesh", "[export]") {
    const auto normal = customTessellation(0.01, 5.0);
    CHECK(normal.chordTolerance ==
          Approx(exportTessellation(ExportQuality::normal).chordTolerance));
    CHECK(normal.angleTolerance ==
          Approx(exportTessellation(ExportQuality::normal).angleTolerance));
    CHECK(customTessellation(0.0, 0.0).chordTolerance == Approx(0.001));
    CHECK(customTessellation(50.0, 90.0).chordTolerance == Approx(1.0));
    CHECK(customTessellation(0.01, 90.0).angleTolerance == Approx(30.0 * std::numbers::pi / 180.0));
    CHECK(customTessellation(std::nan(""), std::nan("")).chordTolerance == Approx(0.01));
}

TEST_CASE("STL size follows 84 + 50 per triangle exactly, 3MF is an estimate", "[export]") {
    World world;
    Folder folder;
    const FeatureId pin = world.add("cylinder", {{"radius", "2.5"}, {"height", "10"}});
    const RecomputeResult result = world.run();
    for (const ExportQuality quality :
         {ExportQuality::coarse, ExportQuality::normal, ExportQuality::fine}) {
        const MeshForExport body = world.meshOf(result, world.bodyOf(pin), "Stift", {}, quality);
        const fs::path file = folder.path / "size.stl";
        REQUIRE(exportStl({body}, file));
        CHECK(fs::file_size(file) == stlFileSize(body.mesh.triangleCount()));
    }
    CHECK(stlFileSize(0) == 84);

    const MeshForExport body = world.meshOf(result, world.bodyOf(pin), "Stift", {});
    const fs::path threemf = folder.path / "size.3mf";
    REQUIRE(export3mf({body}, threemf));
    const double real = static_cast<double>(fs::file_size(threemf));
    const double guess = static_cast<double>(estimate3mfSize(body.mesh.triangleCount()));
    CHECK(guess > real / 4.0);
    CHECK(guess < real * 4.0);
}

TEST_CASE("a pin of 5 mm diameter stays within 0.01 mm in Normal, more in Fine", "[export]") {
    // Golden check for AP-3.8: the widest step between two corners on the circle of the top edge
    // gives the chord error, and it must not exceed the value of the quality.
    World world;
    const FeatureId pin = world.add("cylinder", {{"radius", "2.5"}, {"height", "10"}});
    const RecomputeResult result = world.run();
    const auto deviation = [&](ExportQuality quality) {
        const MeshForExport body = world.meshOf(result, world.bodyOf(pin), "x", {}, quality);
        std::vector<double> angles;
        for (const auto& p : body.mesh.positions) {
            if (std::abs(std::hypot(p.x, p.y) - 2.5) < 1e-4 && std::abs(p.z - 10.0) < 1e-4) {
                angles.push_back(std::atan2(p.y, p.x));
            }
        }
        std::sort(angles.begin(), angles.end());
        angles.erase(std::unique(angles.begin(), angles.end(),
                                 [](double a, double b) { return std::abs(a - b) < 1e-4; }),
                     angles.end());
        REQUIRE(angles.size() >= 8);
        double widest = 2.0 * std::numbers::pi - (angles.back() - angles.front());
        for (std::size_t i = 1; i < angles.size(); ++i) {
            widest = std::max(widest, angles[i] - angles[i - 1]);
        }
        return 2.5 * (1.0 - std::cos(widest / 2.0));
    };
    CHECK(deviation(ExportQuality::normal) <= 0.01);
    CHECK(deviation(ExportQuality::fine) <= 0.005);
}

TEST_CASE("arrange on plates: rows, new plates, lying on the bed", "[export][arrange]") {
    const auto box = [](float w, float d, float z0) {
        fission::io::MeshForExport body;
        body.name = "b";
        body.mesh.positions = {{100, 100, z0}, {100 + w, 100 + d, z0 + 5}};
        return body;
    };
    // Bed 100 x 100: two 60 x 60 parts need two rows -> second one does not fit -> second plate.
    std::vector<fission::io::MeshForExport> parts = {box(60, 60, 7), box(60, 60, -3),
                                                     box(60, 60, 0), box(150, 10, 0)};
    const std::vector<int> plates = fission::io::arrangeOnPlates(parts, 100.0, 100.0, 5.0);
    REQUIRE(plates == std::vector<int>{0, 1, 2, 3});
    for (const auto& part : parts) {
        CHECK(part.mesh.positions[0].z == 0.0F);
    }
    CHECK(parts[0].mesh.positions[0].x == 0.0F);
    CHECK(parts[1].mesh.positions[0].x == 105.0F); // plate 1 starts one bed + gap to the right
    // Two small parts share a plate, side by side.
    std::vector<fission::io::MeshForExport> small = {box(40, 40, 0), box(40, 40, 0)};
    CHECK(fission::io::arrangeOnPlates(small, 100.0, 100.0, 5.0) == std::vector<int>{0, 0});
    CHECK(small[1].mesh.positions[0].x == 45.0F);
    CHECK(fission::io::arrangeOnPlates(small, 100.0, 100.0).size() == 2);
}

namespace {

std::string readPart(const Lib3MF::PModel& model, const std::string& part) {
    const auto attachment = model->FindAttachment(part);
    REQUIRE(attachment);
    std::vector<Lib3MF_uint8> bytes;
    attachment->WriteToBuffer(bytes);
    return {bytes.begin(), bytes.end()};
}

} // namespace

TEST_CASE("3MF with several colours names the filament of every object", "[export][colour]") {
    World world;
    Folder folder;
    const FeatureId plate = world.add("box", {{"width", "30"}, {"depth", "20"}, {"height", "3"}});
    const FeatureId pin = world.add("cylinder", {{"radius", "2"}, {"height", "5"}, {"x", "50"}});
    const FeatureId pin2 = world.add("cylinder", {{"radius", "2"}, {"height", "5"}, {"x", "70"}});
    const RecomputeResult result = world.run();
    const MeshForExport base = world.meshOf(result, world.bodyOf(plate), "Platte", {200, 200, 200});
    const MeshForExport red = world.meshOf(result, world.bodyOf(pin), "Text", {255, 0, 0});
    const MeshForExport red2 = world.meshOf(result, world.bodyOf(pin2), "Punkt", {255, 0, 0});

    CHECK(filamentPalette({base, red, red2}).size() == 2);
    CHECK(hexColor({255, 0, 10}) == "#FF000A");

    const fs::path file = folder.path / "multi.3mf";
    REQUIRE(export3mf({base, red, red2}, file, {{2.4, {255, 0, 0}}}));
    const auto wrapper = Lib3MF::CWrapper::loadLibrary();
    auto model = wrapper->CreateModel();
    auto reader = model->QueryReader("3mf");
    reader->AddRelationToRead("http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel");
    reader->ReadFromFile(file.string());
    CHECK(model->GetBuildItems()->Count() == 3);

    const std::string settings = readPart(model, "/Metadata/model_settings.config");
    // Grey is filament 1, red filament 2 (also for the second red body).
    CHECK(settings.find("value=\"Text\"/>\n    <metadata key=\"extruder\" value=\"2\"") !=
          std::string::npos);
    CHECK(settings.find("value=\"Punkt\"/>\n    <metadata key=\"extruder\" value=\"2\"") !=
          std::string::npos);
    CHECK(settings.find("value=\"Platte\"/>\n    <metadata key=\"extruder\" value=\"1\"") !=
          std::string::npos);
    CHECK(readPart(model, "/Metadata/project_settings.config").find("\"#C8C8C8\", \"#FF0000\"") !=
          std::string::npos);
    const std::string changes =
        readPart(model, "/Metadata/Prusa_Slicer_custom_gcode_per_print_z.xml");
    CHECK(changes.find("print_z=\"2.4\"") != std::string::npos);
    CHECK(changes.find("color=\"#FF0000\"") != std::string::npos);
}

TEST_CASE("3MF with one colour carries no slicer extras", "[export][colour]") {
    World world;
    Folder folder;
    const FeatureId box = world.add("box", {{"width", "30"}, {"depth", "20"}, {"height", "3"}});
    const RecomputeResult result = world.run();
    const fs::path file = folder.path / "one.3mf";
    REQUIRE(export3mf({world.meshOf(result, world.bodyOf(box), "A", {9, 9, 9})}, file));
    const auto wrapper = Lib3MF::CWrapper::loadLibrary();
    auto model = wrapper->CreateModel();
    auto reader = model->QueryReader("3mf");
    reader->AddRelationToRead("http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel");
    reader->ReadFromFile(file.string());
    CHECK_THROWS(model->FindAttachment("/Metadata/model_settings.config"));
}

TEST_CASE("3MF paints the triangles of a face with a colour of its own", "[export][facecolor]") {
    World world;
    Folder folder;
    const FeatureId box = world.add("box", {{"width", "30"}, {"depth", "20"}, {"height", "10"}});
    const RecomputeResult result = world.run();
    MeshForExport body = world.meshOf(result, world.bodyOf(box), "Kasten", {200, 200, 200});
    // The box has six faces; take the face of the first triangle and paint it red.
    REQUIRE_FALSE(body.mesh.faceIds.empty());
    const std::uint32_t painted = body.mesh.faceIds.front();
    body.faceColors[painted] = {255, 0, 0};

    const fs::path file = folder.path / "painted.3mf";
    REQUIRE(export3mf({body}, file));
    const auto wrapper = Lib3MF::CWrapper::loadLibrary();
    auto model = wrapper->CreateModel();
    auto reader = model->QueryReader("3mf");
    reader->AddRelationToRead("http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel");
    reader->ReadFromFile(file.string());
    auto objects = model->GetMeshObjects();
    REQUIRE(objects->Count() == 1);
    REQUIRE(objects->MoveNext());
    auto object = objects->GetCurrentMeshObject();
    Lib3MF_uint32 objectGroup = 0;
    Lib3MF_uint32 objectProperty = 0;
    REQUIRE(object->GetObjectLevelProperty(objectGroup, objectProperty));
    CHECK(model->GetBaseMaterialGroupByID(objectGroup)->GetDisplayColor(objectProperty).m_Red ==
          200);

    std::size_t red = 0;
    std::size_t grey = 0;
    const Lib3MF_uint32 triangles = object->GetTriangleCount();
    for (Lib3MF_uint32 i = 0; i < triangles; ++i) {
        Lib3MF::sTriangleProperties properties{};
        object->GetTriangleProperties(i, properties);
        const auto color = model->GetBaseMaterialGroupByID(properties.m_ResourceID)
                               ->GetDisplayColor(properties.m_PropertyIDs[0]);
        (color.m_Red == 255 && color.m_Green == 0 ? red : grey) += 1;
    }
    CHECK(red == 2);   // a box face is two triangles
    CHECK(grey == 10); // the other five faces keep the colour of the body
}

TEST_CASE("the filaments follow the colours of bodies and faces, up to the printer's limit",
          "[export][facecolor][palette]") {
    MeshForExport a;
    a.color = {10, 10, 10};
    a.faceColors[3] = {250, 0, 0};
    MeshForExport b;
    b.color = {10, 10, 10}; // the same as a
    b.faceColors[1] = {0, 250, 0};
    b.faceColors[2] = {250, 0, 0}; // already there
    const auto all = filamentPalette({a, b});
    REQUIRE(all.size() == 3); // body colour, red, green: in this order
    CHECK(all[0].color == fission::core::Color{10, 10, 10});
    CHECK(all[1].color == fission::core::Color{250, 0, 0});
    CHECK(all[2].color == fission::core::Color{0, 250, 0});
    CHECK(all[2].name == "Filament 3");

    // A printer with two filaments: the green goes with the nearest, which is the dark one.
    const auto two = filamentPalette({a, b}, 2);
    REQUIRE(two.size() == 2);
    CHECK(slotOf(two, {0, 250, 0}) == slotOf(two, {10, 10, 10}));
    CHECK(slotOf(two, {250, 0, 0}) == 2);
    CHECK(slotOf({}, {1, 2, 3}) == 1);

    // The Bambu/Orca settings name the filament of each object, never beyond the limit.
    const std::string settings = slicerObjectSettings({a, b}, {1, 2}, 2);
    CHECK(settings.find("value=\"3\"") == std::string::npos);
    CHECK(slicerProjectSettings(two).find("#0A0A0A") != std::string::npos);
}

TEST_CASE("3MF carries the names and the plastic of the filaments", "[export][filament]") {
    World world;
    Folder folder;
    const FeatureId box = world.add("box", {{"width", "30"}, {"depth", "20"}, {"height", "10"}});
    const FeatureId pin = world.add("cylinder", {{"radius", "2"}, {"height", "5"}, {"x", "50"}});
    const RecomputeResult result = world.run();
    MeshForExport body = world.meshOf(result, world.bodyOf(box), "Kasten", {217, 63, 54});
    body.faceColors[body.mesh.faceIds.front()] = {1, 2, 3};
    const MeshForExport other = world.meshOf(result, world.bodyOf(pin), "Stift", {9, 9, 9});
    const std::vector<FilamentSlot> known = {{"Rot PLA", {217, 63, 54}, "PLA"},
                                             {"Nacht \"PETG\"", {1, 2, 3}, "PETG"},
                                             {"nie benutzt", {5, 5, 5}, "PLA"}};

    const auto slots = filamentPalette({body, other}, 0, known);
    REQUIRE(slots.size() == 3);
    CHECK(slots[0].name == "Rot PLA");
    CHECK(slots[1].type == "PETG");
    CHECK(slots[2].name == "Filament 3"); // not one of the project's filaments
    // One plastic is not known: none is told, a shorter list would name the wrong filament.
    CHECK(slicerProjectSettings(slots).find("filament_type") == std::string::npos);
    CHECK(slicerProjectSettings({slots[0], slots[1]})
              .find("\"filament_type\": [\"PLA\", \"PETG\"]") != std::string::npos);
    CHECK(std::string(plasticOf(FilamentMaterial::silk)) == "PLA");
    CHECK(std::string(plasticOf(FilamentMaterial::petg)) == "PETG");

    const fs::path file = folder.path / "named.3mf";
    REQUIRE(export3mf({body, other}, file, {}, 0, known));
    const auto wrapper = Lib3MF::CWrapper::loadLibrary();
    auto model = wrapper->CreateModel();
    auto reader = model->QueryReader("3mf");
    reader->AddRelationToRead("http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel");
    reader->ReadFromFile(file.string());
    auto groups = model->GetBaseMaterialGroups();
    REQUIRE(groups->MoveNext());
    auto group = groups->GetCurrentBaseMaterialGroup();
    std::vector<Lib3MF_uint32> ids;
    group->GetAllPropertyIDs(ids);
    std::vector<std::string> names;
    for (const Lib3MF_uint32 id : ids) {
        names.push_back(group->GetName(id));
    }
    CHECK(names == std::vector<std::string>{"Rot PLA", "Nacht \"PETG\"", "Stift"});
}
