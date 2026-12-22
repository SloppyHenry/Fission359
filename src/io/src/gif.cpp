// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/gif.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>

#include "atomic_file.h"

namespace fission::io {

namespace {

using Colour = std::array<std::uint8_t, 3>;

// Colours are counted in boxes of 4 × 4 × 4 steps: finer than the eye, small enough for a table.
constexpr std::size_t kBoxes = std::size_t{1} << 18;

std::size_t boxOf(const std::uint8_t* pixel) {
    return (std::size_t{pixel[0]} >> 2) << 12 | (std::size_t{pixel[1]} >> 2) << 6 |
           (std::size_t{pixel[2]} >> 2);
}

struct Count {
    std::uint64_t pixels = 0;
    std::array<std::uint64_t, 3> sum{};
    std::size_t box = 0;
    double mean(std::size_t channel) const {
        return static_cast<double>(sum[channel]) / static_cast<double>(pixels);
    }
};

// A stretch of the list of counts that becomes one colour.
struct Group {
    std::size_t begin = 0;
    std::size_t end = 0;
    std::size_t channel = 0; // the one it spreads most in
    double weight = 0.0;     // how much is won by splitting it
};

Group groupOf(const std::vector<Count>& counts, std::size_t begin, std::size_t end) {
    Group group{begin, end, 0, 0.0};
    double pixels = 0.0;
    std::array<double, 3> sum{};
    std::array<double, 3> squares{};
    for (std::size_t i = begin; i < end; ++i) {
        const auto n = static_cast<double>(counts[i].pixels);
        pixels += n;
        for (std::size_t c = 0; c < 3; ++c) {
            const double mean = counts[i].mean(c);
            sum[c] += n * mean;
            squares[c] += n * mean * mean;
        }
    }
    for (std::size_t c = 0; c < 3; ++c) {
        const double spread = squares[c] - sum[c] * sum[c] / pixels;
        if (end - begin > 1 && spread > group.weight) {
            group.weight = spread;
            group.channel = c;
        }
    }
    return group;
}

struct Table {
    std::vector<Colour> colours;
    std::vector<std::uint8_t> ofBox; // box -> number of its colour
};

Table chooseColours(const std::vector<RgbPicture>& pictures) {
    std::vector<Count> all(kBoxes);
    for (const RgbPicture& picture : pictures) {
        for (std::size_t i = 0; i + 2 < picture.size(); i += 3) {
            Count& count = all[boxOf(&picture[i])];
            ++count.pixels;
            for (std::size_t c = 0; c < 3; ++c) {
                count.sum[c] += picture[i + c];
            }
        }
    }
    std::vector<Count> counts;
    for (std::size_t box = 0; box < kBoxes; ++box) {
        if (all[box].pixels > 0) {
            all[box].box = box;
            counts.push_back(all[box]);
        }
    }
    std::vector<Group> groups{groupOf(counts, 0, counts.size())};
    while (groups.size() < 256) {
        const auto widest =
            std::max_element(groups.begin(), groups.end(),
                             [](const Group& a, const Group& b) { return a.weight < b.weight; });
        if (widest->weight <= 0.0) {
            break; // every group is one colour already
        }
        const Group split = *widest;
        const auto first = counts.begin() + static_cast<std::ptrdiff_t>(split.begin);
        const auto last = counts.begin() + static_cast<std::ptrdiff_t>(split.end);
        std::sort(first, last, [&split](const Count& a, const Count& b) {
            const double left = a.mean(split.channel);
            const double right = b.mean(split.channel);
            return left != right ? left < right : a.box < b.box;
        });
        // Cut at the mean: keeps small bright spots apart from the large plain areas.
        double pixels = 0.0;
        double sum = 0.0;
        for (auto it = first; it != last; ++it) {
            pixels += static_cast<double>(it->pixels);
            sum += static_cast<double>(it->sum[split.channel]);
        }
        const double mean = sum / pixels;
        std::size_t middle = split.begin + 1;
        while (middle + 1 < split.end && counts[middle].mean(split.channel) <= mean) {
            ++middle;
        }
        *widest = groupOf(counts, split.begin, middle);
        groups.push_back(groupOf(counts, middle, split.end));
    }
    Table table;
    table.ofBox.assign(kBoxes, 0);
    for (const Group& group : groups) {
        std::uint64_t pixels = 0;
        std::array<std::uint64_t, 3> sum{};
        for (std::size_t i = group.begin; i < group.end; ++i) {
            pixels += counts[i].pixels;
            for (std::size_t c = 0; c < 3; ++c) {
                sum[c] += counts[i].sum[c];
            }
            table.ofBox[counts[i].box] = static_cast<std::uint8_t>(table.colours.size());
        }
        Colour colour{};
        for (std::size_t c = 0; c < 3; ++c) {
            colour[c] = static_cast<std::uint8_t>((sum[c] + pixels / 2) / pixels);
        }
        table.colours.push_back(colour);
    }
    return table;
}

void putShort(std::vector<std::uint8_t>& out, int value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
}

// Codes of growing length, lowest bit first, in blocks of at most 255 bytes.
class CodeWriter {
public:
    explicit CodeWriter(std::vector<std::uint8_t>& out) : m_out(out) {}

    void put(unsigned code, unsigned bits) {
        m_waiting |= code << m_filled;
        m_filled += bits;
        while (m_filled >= 8) {
            byte(static_cast<std::uint8_t>(m_waiting & 0xFFU));
            m_waiting >>= 8;
            m_filled -= 8;
        }
    }

    void finish() {
        if (m_filled > 0) {
            byte(static_cast<std::uint8_t>(m_waiting & 0xFFU));
        }
        flush();
        m_out.push_back(0); // no more blocks
    }

private:
    void byte(std::uint8_t value) {
        m_block.push_back(value);
        if (m_block.size() == 255) {
            flush();
        }
    }
    void flush() {
        if (!m_block.empty()) {
            m_out.push_back(static_cast<std::uint8_t>(m_block.size()));
            m_out.insert(m_out.end(), m_block.begin(), m_block.end());
            m_block.clear();
        }
    }

    std::vector<std::uint8_t>& m_out;
    std::vector<std::uint8_t> m_block;
    unsigned m_waiting = 0;
    unsigned m_filled = 0;
};

constexpr unsigned kColourBits = 8;
constexpr unsigned kClearCode = 1U << kColourBits;
constexpr unsigned kEndCode = kClearCode + 1;
constexpr unsigned kMaxCodes = 4096;

// The compression of GIF (LZW). `next` holds, for every code and colour, the code of both
// together; 0 means there is none yet.
void writeCompressed(std::vector<std::uint8_t>& out, const std::vector<std::uint8_t>& numbers,
                     std::vector<std::uint16_t>& next) {
    out.push_back(static_cast<std::uint8_t>(kColourBits));
    CodeWriter writer(out);
    unsigned bits = kColourBits + 1;
    unsigned free = kEndCode + 1;
    std::fill(next.begin(), next.end(), std::uint16_t{0});
    writer.put(kClearCode, bits);
    unsigned current = numbers.front();
    for (std::size_t i = 1; i < numbers.size(); ++i) {
        const unsigned colour = numbers[i];
        std::uint16_t& longer = next[(std::size_t{current} << kColourBits) | colour];
        if (longer != 0) {
            current = longer;
            continue;
        }
        writer.put(current, bits);
        if (free < kMaxCodes) {
            longer = static_cast<std::uint16_t>(free);
            if (free == (1U << bits)) {
                ++bits; // the reader is one code behind and switches with this one
            }
            ++free;
        } else {
            writer.put(kClearCode, bits);
            std::fill(next.begin(), next.end(), std::uint16_t{0});
            bits = kColourBits + 1;
            free = kEndCode + 1;
        }
        current = colour;
    }
    writer.put(current, bits);
    // The reader adds one more code after this one; it may need a longer word for the end.
    if (free == (1U << bits) && bits < 12) {
        ++bits;
    }
    writer.put(kEndCode, bits);
    writer.finish();
}

} // namespace

std::optional<std::vector<std::uint8_t>> encodeGif(const std::vector<RgbPicture>& pictures,
                                                   int width, int height, int delayHundredths,
                                                   const std::function<bool(double)>& progress) {
    constexpr int kLongest = std::numeric_limits<std::uint16_t>::max();
    if (pictures.empty() || width < 1 || height < 1 || width > kLongest || height > kLongest) {
        return std::nullopt;
    }
    const std::size_t pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    for (const RgbPicture& picture : pictures) {
        if (picture.size() != 3 * pixels) {
            return std::nullopt;
        }
    }
    if (progress && !progress(0.0)) {
        return std::nullopt;
    }
    const Table table = chooseColours(pictures);

    std::vector<std::uint8_t> out;
    for (const char c : {'G', 'I', 'F', '8', '9', 'a'}) {
        out.push_back(static_cast<std::uint8_t>(c));
    }
    putShort(out, width);
    putShort(out, height);
    out.insert(out.end(), {0xF7, 0, 0}); // a table of 256 colours for all pictures
    for (std::size_t i = 0; i < 256; ++i) {
        const Colour colour = i < table.colours.size() ? table.colours[i] : Colour{};
        out.insert(out.end(), colour.begin(), colour.end());
    }
    // Run for ever.
    out.insert(out.end(), {0x21, 0xFF, 11});
    for (const char c : {'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0'}) {
        out.push_back(static_cast<std::uint8_t>(c));
    }
    out.insert(out.end(), {3, 1, 0, 0, 0});

    std::vector<std::uint8_t> numbers(pixels);
    std::vector<std::uint16_t> next(std::size_t{kMaxCodes} << kColourBits);
    for (std::size_t p = 0; p < pictures.size(); ++p) {
        for (std::size_t i = 0; i < pixels; ++i) {
            numbers[i] = table.ofBox[boxOf(&pictures[p][3 * i])];
        }
        out.insert(out.end(), {0x21, 0xF9, 4, 0x04}); // the picture stays until the next one
        putShort(out, std::clamp(delayHundredths, 1, kLongest));
        out.insert(out.end(), {0, 0});
        out.push_back(0x2C);
        putShort(out, 0);
        putShort(out, 0);
        putShort(out, width);
        putShort(out, height);
        out.push_back(0);
        writeCompressed(out, numbers, next);
        if (progress &&
            !progress(static_cast<double>(p + 1) / static_cast<double>(pictures.size()))) {
            return std::nullopt;
        }
    }
    out.push_back(0x3B);
    return out;
}

bool writeBytes(const std::filesystem::path& target, const std::vector<std::uint8_t>& bytes) {
    return writeFileAtomically(target, bytes);
}

} // namespace fission::io
