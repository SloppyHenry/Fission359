// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>

#include "fission/features/picture_relief.h"

// Only this file sees stb_image; everything of it stays inside (static), and it never opens files.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace fission::features {

namespace {
constexpr double kMostPixels = 1e8;

// The file as a stream that remembers when more was wanted than there is: stb_image fills the rest
// of a cut-off photo with black and calls that a success.
struct Stream {
    const std::vector<std::uint8_t>* file = nullptr;
    std::size_t at = 0;
    bool cutOff = false;
};

int readStream(void* user, char* data, int size) {
    auto& stream = *static_cast<Stream*>(user);
    const std::size_t count =
        std::min(static_cast<std::size_t>(std::max(size, 0)), stream.file->size() - stream.at);
    if (count == 0) {
        stream.cutOff = stream.cutOff || size > 0;
        return 0;
    }
    std::memcpy(data, stream.file->data() + stream.at, count);
    stream.at += count;
    return static_cast<int>(count);
}

void skipStream(void* user, int count) {
    auto& stream = *static_cast<Stream*>(user);
    if (count < 0) { // never further back than the start
        stream.at -= std::min(stream.at, static_cast<std::size_t>(-static_cast<long long>(count)));
        return;
    }
    const std::size_t left = stream.file->size() - stream.at;
    stream.cutOff = stream.cutOff || static_cast<std::size_t>(count) > left;
    stream.at += std::min(static_cast<std::size_t>(count), left);
}

int streamEnded(void* user) {
    const auto& stream = *static_cast<const Stream*>(user);
    return stream.at >= stream.file->size() ? 1 : 0;
}
} // namespace

std::optional<PictureSize> pictureSize(const std::vector<std::uint8_t>& file) {
    if (file.empty() || file.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return std::nullopt;
    }
    PictureSize size;
    int channels = 0;
    if (stbi_info_from_memory(file.data(), static_cast<int>(file.size()), &size.width, &size.height,
                              &channels) == 0 ||
        size.width < 2 || size.height < 2 ||
        static_cast<double>(size.width) * size.height > kMostPixels) {
        return std::nullopt;
    }
    return size;
}

std::optional<BrightPicture> readPicture(const std::vector<std::uint8_t>& file) {
    if (!pictureSize(file)) {
        return std::nullopt;
    }
    BrightPicture picture;
    int channels = 0;
    Stream stream{&file};
    const stbi_io_callbacks callbacks{readStream, skipStream, streamEnded};
    const std::unique_ptr<stbi_uc, void (*)(void*)> pixels(
        stbi_load_from_callbacks(&callbacks, &stream, &picture.width, &picture.height, &channels,
                                 4),
        stbi_image_free);
    if (!pixels || stream.cutOff) {
        return std::nullopt;
    }
    const std::size_t count =
        static_cast<std::size_t>(picture.width) * static_cast<std::size_t>(picture.height);
    picture.light.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        const stbi_uc* p = pixels.get() + i * 4;
        const float light =
            (0.2126F * static_cast<float>(p[0]) + 0.7152F * static_cast<float>(p[1]) +
             0.0722F * static_cast<float>(p[2])) /
            255.0F;
        const float cover = static_cast<float>(p[3]) / 255.0F;
        picture.light[i] = light * cover + (1.0F - cover);
    }
    return picture;
}

} // namespace fission::features
