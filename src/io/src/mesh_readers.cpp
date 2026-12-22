// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mesh_readers.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace fission::io::detail {

namespace {

bool isSpace(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f';
}

char lower(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool isDigit(char c) noexcept {
    return c >= '0' && c <= '9';
}

} // namespace

std::optional<double> parseNumber(std::string_view text) noexcept {
    std::size_t i = 0;
    const bool negative = !text.empty() && text[0] == '-';
    if (!text.empty() && (text[0] == '-' || text[0] == '+')) {
        ++i;
    }
    std::uint64_t digits = 0;
    int exponent = 0;
    bool any = false;
    bool point = false;
    for (; i < text.size(); ++i) {
        if (text[i] == '.' && !point) {
            point = true;
            continue;
        }
        if (!isDigit(text[i])) {
            break;
        }
        any = true;
        // 18 digits are more than a double can hold; the rest only counts for the size.
        if (digits < 100'000'000'000'000'000ULL) {
            digits = digits * 10 + static_cast<std::uint64_t>(text[i] - '0');
            exponent -= point ? 1 : 0;
        } else {
            exponent += point ? 0 : 1;
        }
    }
    if (!any) {
        return std::nullopt;
    }
    if (i < text.size()) {
        if (lower(text[i]) != 'e') {
            return std::nullopt;
        }
        ++i;
        const bool down = i < text.size() && text[i] == '-';
        if (i < text.size() && (text[i] == '-' || text[i] == '+')) {
            ++i;
        }
        if (i >= text.size()) {
            return std::nullopt;
        }
        int written = 0;
        for (; i < text.size(); ++i) {
            if (!isDigit(text[i])) {
                return std::nullopt;
            }
            written = std::min(written * 10 + (text[i] - '0'), 100'000);
        }
        exponent = std::clamp(exponent, -100'000, 100'000) + (down ? -written : written);
    }
    double value = static_cast<double>(digits);
    if (digits != 0) {
        // Powers up to 10^22 are exact, so usual numbers come out as the nearest double.
        while (exponent < 0 && value != 0.0) {
            const int step = std::min(-exponent, 22);
            value /= std::pow(10.0, step);
            exponent += step;
        }
        while (exponent > 0 && std::isfinite(value)) {
            const int step = std::min(exponent, 22);
            value *= std::pow(10.0, step);
            exponent -= step;
        }
    }
    if (!std::isfinite(value)) {
        return std::nullopt;
    }
    return negative ? -value : value;
}

std::optional<double> parseCoordinate(std::string_view text) noexcept {
    const std::optional<double> value = parseNumber(text);
    return value && std::abs(*value) <= kLargestCoordinate ? value : std::nullopt;
}

bool TextReader::nextLine() {
    if (rest_.empty()) {
        line_ = {};
        return false;
    }
    const std::size_t end = rest_.find('\n');
    line_ = rest_.substr(0, end);
    rest_ = end == std::string_view::npos ? std::string_view() : rest_.substr(end + 1);
    return true;
}

std::string_view TextReader::nextWord() {
    std::size_t start = 0;
    while (start < line_.size() && isSpace(line_[start])) {
        ++start;
    }
    std::size_t end = start;
    while (end < line_.size() && !isSpace(line_[end])) {
        ++end;
    }
    const std::string_view word = line_.substr(start, end - start);
    line_ = line_.substr(end);
    return word;
}

std::string_view TextReader::restOfLine() {
    while (!line_.empty() && isSpace(line_.front())) {
        line_.remove_prefix(1);
    }
    while (!line_.empty() && isSpace(line_.back())) {
        line_.remove_suffix(1);
    }
    return std::exchange(line_, {});
}

void Progress::count(std::size_t triangles) {
    triangles_ += triangles;
    if (triangles_ > kMaxMeshTriangles) {
        throw MeshImportError(MeshImportError::Code::tooLarge);
    }
    if (triangles_ >= next_) {
        next_ = triangles_ + 10'000;
        look();
    }
}

void Progress::look() const {
    if (cancel_.stop_requested()) {
        throw MeshImportError(MeshImportError::Code::cancelled);
    }
}

bool sameWord(std::string_view a, std::string_view b) noexcept {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y) { return lower(x) == lower(y); });
}

} // namespace fission::io::detail
