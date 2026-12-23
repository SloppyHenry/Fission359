// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "generator_checks.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <sstream>

#include "fission/analysis/printcheck.h"
#include "fission/core/document.h"
#include "fission/core/generator.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/mesh_body.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/export.h"

namespace fission::tests {

namespace {

std::string wordsOf(const core::GeneratorValues& values) {
    std::ostringstream text;
    text.precision(17);
    for (const auto& [name, value] : values) {
        text << name << " = " << value << "; ";
    }
    return text.str();
}

class Bench {
public:
    explicit Bench(const std::string& type) {
        features::registerBuiltinFeatures(registry_);
        generator_ = dynamic_cast<const core::GeneratorType*>(registry_.find(type));
        REQUIRE(generator_ != nullptr);
    }

    const core::GeneratorType& generator() const { return *generator_; }

    void check(const core::GeneratorValues& values, const std::string& what) {
        INFO(what << ": " << wordsOf(values));
        core::ResolvedParams params = generator_->defaults();
        for (const auto& [name, value] : values) {
            REQUIRE(params.contains(name));
            params[name].value = value;
        }
        const auto refused = generator_->validate(params);
        INFO("refused value: " << (refused ? refused->subject : "none"));
        REQUIRE_FALSE(refused);

        core::Document document;
        core::FeatureDraft draft = core::defaultDraft(*generator_);
        for (const auto& [name, value] : values) {
            std::ostringstream text;
            text.precision(17);
            text << value;
            draft.params[name].expression = text.str();
        }
        document.addFeature(std::move(draft));
        core::RecomputeCache cache;
        const auto result = core::recompute(document, registry_, *kernel_, cache);
        REQUIRE(result);
        const auto& state = result->features.front();
        INFO("problem: " << (state.issue ? state.issue->subject + " " + state.issue->detail : ""));
        REQUIRE_FALSE(state.issue);
        const auto& outputs = document.features().front().outputs;
        REQUIRE(result->bodies.size() == outputs.size());
        for (std::size_t i = 0; i < outputs.size(); ++i) {
            INFO("body " << i);
            checkBody(result->bodies.at(outputs[i]).solid);
        }
    }

private:
    void checkBody(const geo::Solid& solid) const {
        const geo::SolidReport report = kernel_->measure(solid);
        CHECK(report.valid);
        CHECK(report.volume > 0.0);

        const geo::TessellationParams fine = io::exportTessellation(io::ExportQuality::normal);
        const geo::MeshReport mesh =
            meshKernel_->report(meshKernel_->fromTriangles(kernel_->triangles(solid, fine)));
        CHECK(mesh.manifold);
        CHECK(std::abs(mesh.volume - report.volume) < 0.01 * report.volume);

        const auto found =
            analysis::checkPrintability(kernel_->tessellate(solid, fine), analysis::PrintLimits{});
        REQUIRE(found);
        for (const analysis::Finding& finding : found->findings) {
            INFO("finding " << static_cast<int>(finding.code) << ", measured " << finding.value
                            << ", at " << finding.where.x << ", " << finding.where.y << ", "
                            << finding.where.z);
            CHECK(finding.severity != analysis::Severity::error);
        }
    }

    core::FeatureRegistry registry_;
    const core::GeneratorType* generator_ = nullptr;
    std::shared_ptr<const geo::GeometryKernel> kernel_ = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshKernel_ = geo::mesh::makeMeshKernel();
};

} // namespace

Generated generate(const std::string& type, const core::GeneratorValues& values) {
    core::FeatureRegistry registry;
    features::registerBuiltinFeatures(registry);
    core::Document document;
    core::FeatureDraft draft = core::defaultDraft(*registry.find(type));
    for (const auto& [name, value] : values) {
        std::ostringstream text;
        text.precision(17);
        text << value;
        REQUIRE(draft.params.contains(name));
        draft.params[name].expression = text.str();
    }
    document.addFeature(std::move(draft));
    Generated made;
    made.kernel = geo::occt::makeKernel();
    core::RecomputeCache cache;
    const auto result = core::recompute(document, registry, *made.kernel, cache);
    REQUIRE(result);
    const auto& issue = result->features.front().issue;
    INFO("problem: " << (issue ? issue->subject + " " + issue->detail : ""));
    REQUIRE_FALSE(issue);
    for (const core::BodyId& id : document.features().front().outputs) {
        geo::NamedSolid body;
        body.solid = result->bodies.at(id).solid;
        for (const core::BodyFace& face : result->bodies.at(id).faces) {
            body.faces.push_back({face.faceId, face.name});
        }
        made.bodies.push_back(std::move(body));
    }
    return made;
}

core::GeneratorValues randomValues(const std::string& type, std::uint64_t seed) {
    core::FeatureRegistry registry;
    features::registerBuiltinFeatures(registry);
    const auto* generator = dynamic_cast<const core::GeneratorType*>(registry.find(type));
    REQUIRE(generator != nullptr);
    return generator->randomize(seed, core::GeneratorType::RandomRange::full,
                                generator->defaults());
}

void checkGenerator(const std::string& type, int part, int parts) {
    Bench bench(type);
    const core::GeneratorType& generator = bench.generator();
    REQUIRE_FALSE(generator.validate(generator.defaults()));

    const auto variants = generator.galleryVariants();
    CHECK(variants.size() == 6);
    for (std::size_t i = 0; part == 0 && i < variants.size(); ++i) {
        bench.check(variants[i], "variant " + std::to_string(i));
    }
    using Range = core::GeneratorType::RandomRange;
    for (int i = part; i < kGeneratorThrows; i += parts) {
        const std::uint64_t seed = kGeneratorSeed + static_cast<std::uint64_t>(i);
        bench.check(generator.randomize(seed, Range::full, generator.defaults()),
                    "seed " + std::to_string(seed));
    }
    // The dice, thrown again and again: every throw starts from the one before.
    core::ResolvedParams now = generator.defaults();
    for (int i = 0; i < kGeneratorThrows; ++i) {
        const std::uint64_t seed = kGeneratorSeed + static_cast<std::uint64_t>(i);
        const core::GeneratorValues thrown = generator.randomize(seed, Range::nice, now);
        INFO("dice, seed " << seed << ": " << wordsOf(thrown));
        for (const auto& [name, value] : thrown) {
            now[name].value = value;
        }
        REQUIRE_FALSE(generator.validate(now));
    }
}

} // namespace fission::tests
