// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The .fissionpart file (AP-5.3): the container of a project with `part.json`.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/features/builtin.h"
#include "fission/io/part_file.h"

#include <nlohmann/json.hpp>

using namespace fission::core;
using namespace fission::io;
namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {

struct TempFile {
    fs::path path = fs::temp_directory_path() /
                    ("part-" + std::to_string(std::random_device{}()) + ".fissionpart");
    ~TempFile() {
        std::error_code ignored;
        fs::remove(path, ignored);
    }
};

std::vector<std::uint8_t> bytesIn(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

Part samplePart() {
    FeatureRegistry registry;
    fission::features::registerBuiltinFeatures(registry);
    Part part;
    part.document = Document(5);
    part.document.addParameter({"Size", "10", QuantityKind::length, ""});
    FeatureDraft box = defaultDraft(*registry.find("box"));
    box.params.at("width").expression = "Size";
    part.document.addFeature(std::move(box));
    part.info = {"sample",
                 3,
                 {{"de", "Muster"}, {"en", "Sample"}},
                 {{"de", "Ein Muster."}, {"en", "A sample."}},
                 {{"de", "probe test"}, {"en", "test"}},
                 "Fission359",
                 "CC0-1.0",
                 PartUse::subtract,
                 {{"Size", {{"de", "Größe"}}, {{"de", "Kante"}}, {1, 40, 0.5}, "across", 2}},
                 {{{PartDock::On::face, PartDock::On::tip}, {{"away", "-Size / 2"}}, "start"},
                  {{PartDock::On::edge}, {}, "middle"}}};
    part.previewPng = {1, 2, 3};
    return part;
}

} // namespace

TEST_CASE("a part survives being written and read", "[part-file]") {
    const Part part = samplePart();
    CHECK(partFromJson(partToJson(part.info)) == part.info);
    const TempFile file;
    REQUIRE(savePart(part, file.path, "1.2.3").ok);
    for (const OpenPartResult& opened : {openPart(file.path), openPart(bytesIn(file.path))}) {
        REQUIRE(opened.part);
        CHECK_FALSE(opened.problem);
        CHECK(opened.part->info == part.info);
        CHECK(opened.part->document.sameContentAs(part.document));
        CHECK(opened.part->previewPng == part.previewPng);
    }
    // It is a project as well: a person can open it and look how it is made.
    CHECK(open(file.path).document.has_value());
}

TEST_CASE("broken and foreign files are no parts", "[part-file]") {
    const TempFile file;
    const auto problem = [&] {
        const OpenPartResult opened = openPart(file.path);
        CHECK_FALSE(opened.part);
        REQUIRE(opened.problem);
        return opened.problem->code;
    };
    CHECK(problem() == FileProblemCode::cannotRead);
    std::ofstream(file.path, std::ios::binary) << "no zip at all";
    CHECK(problem() == FileProblemCode::notAFissionFile);

    const Part part = samplePart();
    REQUIRE(save(part.document, file.path, {}).ok); // a project, but no part
    CHECK(problem() == FileProblemCode::notAPart);

    const auto withJson = [&](const Json& json) {
        SaveExtras extras;
        extras.partJson = json.dump();
        REQUIRE(save(part.document, file.path, extras).ok);
    };
    const Json good = Json::parse(partToJson(part.info));
    for (const auto& [name, value] : good.items()) { // every field is needed
        Json json = good;
        json.erase(name);
        withJson(json);
        CAPTURE(name);
        CHECK(problem() == FileProblemCode::notAPart);
    }
    Json json = good;
    json["measures"][0]["name"] = "nobody";
    withJson(json);
    CHECK(problem() == FileProblemCode::notAPart);
    json = good;
    json["measures"][0]["max"] = 0; // below the smallest
    withJson(json);
    CHECK(problem() == FileProblemCode::notAPart);
    json = good;
    json["partFormat"] = currentPartFormat + 1;
    withJson(json);
    CHECK(problem() == FileProblemCode::newerFormat);

    REQUIRE(savePart(part, file.path).ok);
    std::vector<std::uint8_t> bytes = bytesIn(file.path);
    bytes.resize(bytes.size() / 2);
    CHECK_FALSE(openPart(bytes).part);
}

TEST_CASE("a part that is too large is not opened", "[part-file]") {
    const TempFile file;
    const auto problem = [&] {
        const OpenPartResult opened = openPart(file.path);
        CHECK_FALSE(opened.part);
        REQUIRE(opened.problem);
        return opened.problem->code;
    };
    // A small file that unpacks to more than is allowed; it is not unpacked for that.
    Part part = samplePart();
    part.info.keywords["en"] = "test";
    SaveExtras extras;
    extras.partJson = partToJson(part.info);
    extras.previewPng.assign(static_cast<std::size_t>(kMaxPartContentBytes) + 1, 0);
    REQUIRE(save(part.document, file.path, extras).ok);
    CHECK(fs::file_size(file.path) < kMaxPartFileBytes);
    CHECK(problem() == FileProblemCode::tooLarge);
    CHECK(openPart(bytesIn(file.path)).problem->code == FileProblemCode::tooLarge);

    fs::resize_file(file.path, kMaxPartFileBytes + 1); // a large file is not even read
    CHECK(problem() == FileProblemCode::tooLarge);

    CHECK(partFits(samplePart()));
    part = samplePart();
    part.info.author.assign(kMaxPartText + 1, 'x');
    CHECK_FALSE(partFits(part));
    REQUIRE(savePart(part, file.path).ok);
    CHECK(problem() == FileProblemCode::tooLarge);
    part = samplePart();
    for (std::size_t i = 0; i < kMaxPartMeasures; ++i) {
        part.document.addParameter({"M" + std::to_string(i), "1", QuantityKind::length, ""});
    }
    REQUIRE(savePart(part, file.path).ok);
    CHECK(problem() == FileProblemCode::tooLarge);

    // A part a person made need not tell a licence or who made it.
    part = samplePart();
    part.info.license.clear();
    part.info.author.clear();
    REQUIRE(savePart(part, file.path).ok);
    CHECK(openPart(file.path).part);
}
