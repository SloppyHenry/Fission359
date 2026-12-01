// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/loft_sections.h"

#include <cmath>
#include <limits>
#include <locale>
#include <sstream>

namespace fission::core {

namespace {

std::string numberText(double value) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(std::numeric_limits<double>::max_digits10);
    out << value;
    return out.str();
}

std::optional<double> numberOf(std::string_view text) {
    std::istringstream in{std::string(text)};
    in.imbue(std::locale::classic());
    double value = 0.0;
    if (!(in >> value) || in.peek() != std::istringstream::traits_type::eof() ||
        !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

std::vector<std::string_view> split(std::string_view text, char at) {
    std::vector<std::string_view> parts;
    for (std::size_t from = 0;;) {
        const std::size_t next = text.find(at, from);
        parts.push_back(text.substr(from, next - from));
        if (next == std::string_view::npos) {
            return parts;
        }
        from = next + 1;
    }
}

} // namespace

std::string encodeLoftSections(const std::vector<LoftSection>& sections) {
    std::string out;
    for (const LoftSection& section : sections) {
        out += (out.empty() ? "" : ";") + section.sketch.value + ":" + section.region + ":" +
               numberText(section.inside.u) + ":" + numberText(section.inside.v);
    }
    return out;
}

std::optional<std::vector<LoftSection>> decodeLoftSections(std::string_view text) {
    std::vector<LoftSection> sections;
    if (text.empty()) {
        return sections;
    }
    for (const std::string_view entry : split(text, ';')) {
        const std::vector<std::string_view> fields = split(entry, ':');
        if (fields.size() != 4 || fields[0].empty() || fields[1].empty()) {
            return std::nullopt;
        }
        const std::optional<double> u = numberOf(fields[2]);
        const std::optional<double> v = numberOf(fields[3]);
        if (!u || !v) {
            return std::nullopt;
        }
        sections.push_back(
            {FeatureId{std::string(fields[0])}, std::string(fields[1]), SketchPoint{*u, *v}});
    }
    return sections;
}

} // namespace fission::core
