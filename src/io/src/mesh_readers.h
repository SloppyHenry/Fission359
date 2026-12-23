// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// What the readers of mesh files share: the parts they fill, and reading words and numbers from
// text without the language of the computer having a say (a German one would want "1,5").

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "fission/io/mesh_import.h"

namespace fission::io::detail {

/// Coordinates beyond this (mm) are no real part; calculating with them would lose all precision.
inline constexpr double kLargestCoordinate = 1e7;

MeshFile readStl(const std::vector<std::uint8_t>& bytes, const core::CancelToken& cancel);
MeshFile readObj(const std::vector<std::uint8_t>& bytes, const core::CancelToken& cancel);
MeshFile readThreeMf(const std::vector<std::uint8_t>& bytes, const core::CancelToken& cancel);

/// A decimal number as files write it ("-1.5e-3"); nothing for any other text, for "nan" and
/// "inf", and for numbers beyond the range of a double.
std::optional<double> parseNumber(std::string_view text) noexcept;

/// `parseNumber` for a coordinate: also nothing when it is beyond `kLargestCoordinate`.
std::optional<double> parseCoordinate(std::string_view text) noexcept;

/// Walks through the lines and words of a text; both "\n" and "\r\n" end a line.
class TextReader {
public:
    explicit TextReader(const std::vector<std::uint8_t>& bytes)
        : rest_(reinterpret_cast<const char*>(bytes.data()), bytes.size()) {}

    /// Goes to the next line; false at the end of the text.
    bool nextLine();
    /// The next word of the line; empty at its end.
    std::string_view nextWord();
    /// What is left of the line, without spaces round it.
    std::string_view restOfLine();

private:
    std::string_view rest_;
    std::string_view line_;
};

/// Stops reading (throws) now and then when the person cancelled, and when there are too many
/// triangles.
class Progress {
public:
    explicit Progress(const core::CancelToken& cancel) : cancel_(cancel) {}
    void count(std::size_t triangles);
    void look() const;

private:
    const core::CancelToken& cancel_;
    std::size_t triangles_ = 0;
    std::size_t next_ = 0;
};

/// Compares without regard to capitals (ASCII).
bool sameWord(std::string_view a, std::string_view b) noexcept;

} // namespace fission::io::detail
