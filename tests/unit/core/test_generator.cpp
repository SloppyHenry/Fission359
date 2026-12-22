// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The frame of the generators (AP-4.8a), with a small type that only exists here.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <random>

#include "fission/core/generator.h"

using namespace fission::core;

namespace {

// `inner` has to stay below `outer`; `extra` only matters with the switch on.
class TestType final : public GeneratorType {
public:
    std::string_view id() const override { return "test"; }
    int version() const override { return 1; }
    std::vector<ParamSpec> parameters() const override {
        return {{"outer", QuantityKind::length, "20"}, {"inner", QuantityKind::length, "5"},
                {"count", QuantityKind::plain, "4"},   {"kind", QuantityKind::plain, "1"},
                {"on", QuantityKind::plain, "0"},      {"extra", QuantityKind::length, "999"},
                {"play", QuantityKind::length, "8"},   {"x", QuantityKind::length, "0"}};
    }
    std::vector<ValueLimits> limits(const ResolvedParams& p) const override {
        const double outer = p.at("outer").value;
        ValueLimits a{.name = "outer", .min = 10, .max = 50, .niceMin = 20, .niceMax = 30};
        ValueLimits b{.name = "inner", .min = 1, .max = outer - 5, .step = 0.5};
        ValueLimits c{.name = "count", .min = 2, .max = 9, .whole = true};
        ValueLimits d{.name = "kind", .min = 1, .max = 4, .choices = {1, 2.5, 4}};
        ValueLimits e{.name = "on", .min = 0, .max = 1, .toggle = true};
        ValueLimits f{.name = "extra", .min = 1, .max = 2, .active = p.at("on").value > 0.5};
        ValueLimits g{.name = "play", .min = 0, .max = outer / 2, .rolls = false};
        return {a, b, c, d, e, f, g};
    }
    std::vector<GeneratorValues> galleryVariants() const override { return {}; }
    FeatureResult execute(const ExecuteInput&, const ExecuteContext&) const override { return {}; }
    Description describe(const ResolvedParams&) const override { return {}; }
    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }
};

std::optional<FeatureIssue> with(const TestType& type, const std::string& name, double value) {
    ResolvedParams params = type.defaults();
    params.at(name).value = value;
    return type.validate(params);
}

} // namespace

TEST_CASE("generator: values outside their limits are refused with the limits") {
    const TestType type;
    CHECK_FALSE(type.validate(type.defaults())); // `extra` is off, whatever it says
    const auto tooLarge = with(type, "inner", 16.0);
    REQUIRE(tooLarge);
    CHECK(tooLarge->subject == "inner");
    CHECK(tooLarge->code == FeatureIssueCode::parameterOutOfRange);
    CHECK(tooLarge->numbers.at("maxValue") == 15.0); // follows from `outer`
    const auto tooSmall = with(type, "inner", 0.5);
    REQUIRE(tooSmall);
    CHECK(tooSmall->numbers.at("lowest") == 1.0);
    CHECK_FALSE(tooSmall->numbers.contains("maxValue"));
    CHECK(with(type, "count", 3.5));
    CHECK(with(type, "kind", 2.0));
    CHECK_FALSE(with(type, "kind", 2.5));
    CHECK(with(type, "on", 1.0)); // now `extra` matters
    CHECK(with(type, "x", std::numeric_limits<double>::quiet_NaN()));
}

TEST_CASE("generator: the dice stay inside the limits and repeat themselves") {
    const TestType type;
    using Range = GeneratorType::RandomRange;
    bool different = false;
    for (std::uint64_t seed = 1; seed <= 200; ++seed) {
        CAPTURE(seed);
        for (const Range range : {Range::nice, Range::full}) {
            ResolvedParams params = type.defaults();
            const GeneratorValues thrown = type.randomize(seed, range, params);
            CHECK(thrown == type.randomize(seed, range, params));
            different = different || thrown != type.randomize(seed + 1, range, params);
            for (const auto& [name, value] : thrown) {
                params.at(name).value = value;
            }
            CHECK_FALSE(type.validate(params));
            CHECK(thrown.contains("play") == (range == Range::full));
            CHECK_FALSE(thrown.contains("x")); // the place is not theirs
            if (range == Range::nice) {
                CHECK(thrown.at("outer") >= 20.0);
                CHECK(thrown.at("outer") <= 30.0);
                CHECK(thrown.at("inner") * 2.0 == std::round(thrown.at("inner") * 2.0));
            }
        }
    }
    CHECK(different);
    // A value the dice leave alone is only touched when it no longer fits.
    ResolvedParams params = type.defaults();
    params.at("play").value = 40.0;
    const GeneratorValues thrown = type.randomize(7, Range::nice, params);
    CHECK(thrown.at("play") == thrown.at("outer") / 2.0);
}

TEST_CASE("generator: the same seed gives the same numbers on every computer") {
    const TestType type;
    const GeneratorValues thrown =
        type.randomize(20261222, GeneratorType::RandomRange::full, type.defaults());
    // The first number of mt19937_64 with this seed is fixed by the standard.
    std::mt19937_64 engine(20261222);
    const double first = static_cast<double>(engine() >> 11U) * 0x1.0p-53;
    CHECK(thrown.at("outer") == Catch::Approx(10.0 + 40.0 * first));
}
