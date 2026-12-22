// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The animated GIF of the turntable (AP-5.5), read back by a small reader of its own.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <set>
#include <vector>

#include "fission/io/gif.h"

using namespace fission::io;

namespace {

struct Animation {
    int width = 0;
    int height = 0;
    bool forEver = false;
    std::vector<int> delays;
    std::vector<RgbPicture> pictures;
};

std::vector<unsigned> unpack(const std::vector<std::uint8_t>& data, unsigned colourBits) {
    const unsigned clear = 1U << colourBits;
    std::vector<std::vector<unsigned>> words;
    std::vector<unsigned> out;
    unsigned bits = colourBits + 1;
    std::optional<unsigned> last;
    const auto reset = [&] {
        words.assign(clear + 2, {});
        for (unsigned i = 0; i < clear; ++i) {
            words[i] = {i};
        }
        bits = colourBits + 1;
        last.reset();
    };
    reset();
    std::size_t at = 0;
    for (;;) {
        unsigned code = 0;
        REQUIRE(at + bits <= data.size() * 8);
        for (unsigned b = 0; b < bits; ++b, ++at) {
            code |= ((data[at / 8] >> (at % 8)) & 1U) << b;
        }
        if (code == clear) {
            reset();
            continue;
        }
        if (code == clear + 1) {
            return out;
        }
        std::vector<unsigned> word;
        if (code < words.size()) {
            word = words[code];
        } else {
            REQUIRE(last);
            REQUIRE(code == words.size());
            word = words[*last];
            word.push_back(words[*last].front());
        }
        out.insert(out.end(), word.begin(), word.end());
        if (last && words.size() < 4096) {
            std::vector<unsigned> longer = words[*last];
            longer.push_back(word.front());
            words.push_back(longer);
            if (words.size() == (1U << bits) && bits < 12) {
                ++bits;
            }
        }
        last = code;
    }
}

Animation read(const std::vector<std::uint8_t>& file) {
    Animation found;
    std::size_t at = 0;
    const auto byte = [&]() -> unsigned {
        REQUIRE(at < file.size());
        return file[at++];
    };
    const auto number = [&] {
        const unsigned low = byte();
        return static_cast<int>(low | byte() << 8);
    };
    const auto blocks = [&] {
        std::vector<std::uint8_t> data;
        for (unsigned length = byte(); length != 0; length = byte()) {
            for (unsigned i = 0; i < length; ++i) {
                data.push_back(static_cast<std::uint8_t>(byte()));
            }
        }
        return data;
    };
    std::string magic;
    for (int i = 0; i < 6; ++i) {
        magic += static_cast<char>(byte());
    }
    REQUIRE(magic == "GIF89a");
    found.width = number();
    found.height = number();
    REQUIRE(byte() == 0xF7);
    at += 2;
    std::vector<std::uint8_t> table;
    for (int i = 0; i < 768; ++i) {
        table.push_back(static_cast<std::uint8_t>(byte()));
    }
    for (;;) {
        const unsigned kind = byte();
        if (kind == 0x3B) {
            CHECK(at == file.size());
            return found;
        }
        if (kind == 0x21) {
            const unsigned label = byte();
            const std::vector<std::uint8_t> data = blocks();
            if (label == 0xF9) {
                REQUIRE(data.size() == 4);
                found.delays.push_back(data[1] | data[2] << 8);
            } else if (label == 0xFF) {
                found.forEver = data.size() == 14 && data[12] == 0 && data[13] == 0;
            }
            continue;
        }
        REQUIRE(kind == 0x2C);
        at += 4;
        CHECK(number() == found.width);
        CHECK(number() == found.height);
        CHECK(byte() == 0);
        const unsigned colourBits = byte();
        RgbPicture picture;
        for (const unsigned colour : unpack(blocks(), colourBits)) {
            for (std::size_t c = 0; c < 3; ++c) {
                picture.push_back(table[3 * colour + c]);
            }
        }
        found.pictures.push_back(picture);
    }
}

} // namespace

TEST_CASE("gif: few colours come back exactly, the pictures run for ever", "[gif]") {
    // 40 colours in a pattern that repeats and one that does not.
    constexpr int kWidth = 37;
    constexpr int kHeight = 23;
    std::vector<RgbPicture> pictures(3);
    unsigned random = 1;
    for (std::size_t p = 0; p < pictures.size(); ++p) {
        for (int i = 0; i < kWidth * kHeight; ++i) {
            random = random * 1103515245U + 12345U;
            const unsigned colour = p == 0 ? static_cast<unsigned>(i / 50) : (random >> 16) % 40;
            for (const unsigned value : {colour * 6, 255 - colour * 5, (colour % 7) * 30}) {
                pictures[p].push_back(static_cast<std::uint8_t>(value));
            }
        }
    }
    const auto file = encodeGif(pictures, kWidth, kHeight, 10);
    REQUIRE(file);
    const Animation back = read(*file);
    CHECK(back.width == kWidth);
    CHECK(back.height == kHeight);
    CHECK(back.forEver);
    CHECK(back.delays == std::vector<int>{10, 10, 10});
    REQUIRE(back.pictures.size() == 3);
    CHECK(back.pictures == pictures);
}

TEST_CASE("gif: many colours are close, also when the code table runs over", "[gif]") {
    // Noise fills the 4096 codes many times; every channel has its own values.
    constexpr int kWidth = 200;
    constexpr int kHeight = 150;
    RgbPicture picture;
    unsigned random = 7;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            random = random * 1103515245U + 12345U;
            const unsigned noise = (random >> 16) % 8;
            const int shade = x + static_cast<int>(noise);
            picture.push_back(static_cast<std::uint8_t>(shade));
            picture.push_back(static_cast<std::uint8_t>(shade / 2 + 40));
            picture.push_back(static_cast<std::uint8_t>(y));
        }
    }
    const auto file = encodeGif({picture}, kWidth, kHeight, 4);
    REQUIRE(file);
    const Animation back = read(*file);
    REQUIRE(back.pictures.size() == 1);
    REQUIRE(back.pictures[0].size() == picture.size());
    int worst = 0;
    std::set<std::uint8_t> shades;
    for (std::size_t i = 0; i < picture.size(); ++i) {
        worst = std::max(worst, std::abs(int{picture[i]} - int{back.pictures[0][i]}));
        shades.insert(back.pictures[0][i]);
    }
    CHECK(worst <= 16);
    CHECK(shades.size() > 30);
}

TEST_CASE("gif: one colour, one pixel, cancelling and wrong sizes", "[gif]") {
    const auto dot = encodeGif({{1, 2, 3}}, 1, 1, 10);
    REQUIRE(dot);
    CHECK(read(*dot).pictures == std::vector<RgbPicture>{{1, 2, 3}});
    const RgbPicture plain(3 * 300 * 300, 200);
    const auto file = encodeGif({plain}, 300, 300, 10);
    REQUIRE(file);
    CHECK(file->size() < 3000);
    CHECK(read(*file).pictures[0] == plain);

    int calls = 0;
    CHECK_FALSE(
        encodeGif({plain, plain, plain}, 300, 300, 10, [&](double) { return ++calls < 3; }));
    CHECK(calls == 3);
    CHECK_FALSE(encodeGif({}, 1, 1, 10));
    CHECK_FALSE(encodeGif({{1, 2}}, 1, 1, 10));
    CHECK_FALSE(encodeGif({plain}, 0, 300, 10));

    CHECK_FALSE(writeBytes("/no/such/folder/a.gif", {1, 2, 3}));
}
