// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/motif.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "fission/io/svg_logo.h"

#include "mesh_readers.h"
#include "svg_curves.h"

namespace fission::io {

namespace {

constexpr std::string_view kNamespace = "urn:fission359:motif:1";
constexpr std::string_view kSpace = " \t\r\n";
constexpr double kSlack = 0.02; // mm: how far the drawing may stand over its frame

struct Problem : std::runtime_error {
    Problem(MotifError kind, const std::string& what) : std::runtime_error(what), error(kind) {}
    MotifError error;
};

[[noreturn]] void broken(const std::string& what) {
    throw Problem(MotifError::unreadable, what);
}
[[noreturn]] void missing(const std::string& what) {
    throw Problem(MotifError::notComplete, what);
}
[[noreturn]] void wrong(const std::string& what) {
    throw Problem(MotifError::badDrawing, what);
}

std::string_view trimmed(std::string_view text) {
    const std::size_t from = text.find_first_not_of(kSpace);
    return from == std::string_view::npos
               ? std::string_view{}
               : text.substr(from, text.find_last_not_of(kSpace) - from + 1);
}

std::string plain(std::string_view text) {
    static constexpr std::pair<std::string_view, char> kEntities[] = {
        {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
    std::string made;
    while (!text.empty()) {
        if (text.front() != '&') {
            made += text.front();
            text.remove_prefix(1);
            continue;
        }
        const auto* const found = std::ranges::find_if(
            kEntities, [&](const auto& entity) { return text.starts_with(entity.first); });
        if (found == std::end(kEntities)) {
            broken("unknown entity");
        }
        made += found->second;
        text.remove_prefix(found->first.size());
    }
    return made;
}

struct Tag {
    std::string name;
    std::map<std::string, std::string> values;
    int depth = 0;      // 0: the root
    std::string within; // the name of the element it stands in
};

// The elements of the file in their order. Enough XML for the files of the library; anything it
// does not know (DTDs, CDATA) makes the file unreadable.
std::vector<Tag> tagsOf(std::string_view text) {
    std::vector<Tag> tags;
    std::vector<std::string> open;
    while (true) {
        const std::size_t start = text.find('<');
        if (start == std::string_view::npos) {
            break;
        }
        text.remove_prefix(start + 1);
        if (text.starts_with("!--") || text.starts_with('?')) {
            const std::string_view mark = text.starts_with('?') ? "?>" : "-->";
            const std::size_t end = text.find(mark);
            if (end == std::string_view::npos) {
                broken("a comment has no end");
            }
            text.remove_prefix(end + mark.size());
            continue;
        }
        if (text.starts_with('/')) {
            const std::size_t end = text.find('>');
            if (end == std::string_view::npos || open.empty() ||
                trimmed(text.substr(1, end - 1)) != open.back()) {
                broken("an element is not closed");
            }
            open.pop_back();
            text.remove_prefix(end + 1);
            continue;
        }
        Tag tag;
        const std::size_t nameEnd = text.find_first_of(" \t\r\n/>");
        if (nameEnd == 0 || nameEnd == std::string_view::npos || text.front() == '!' ||
            (open.empty() && !tags.empty())) {
            broken("not an SVG file");
        }
        tag.name = text.substr(0, nameEnd);
        tag.depth = static_cast<int>(open.size());
        tag.within = open.empty() ? std::string{} : open.back();
        text.remove_prefix(nameEnd);
        while (true) {
            text.remove_prefix(std::min(text.find_first_not_of(kSpace), text.size()));
            if (text.starts_with("/>")) {
                text.remove_prefix(2);
                break;
            }
            if (text.starts_with('>')) {
                text.remove_prefix(1);
                open.push_back(tag.name);
                break;
            }
            const std::size_t equals = text.find('=');
            if (equals == std::string_view::npos || equals + 1 >= text.size() ||
                (text[equals + 1] != '"' && text[equals + 1] != '\'')) {
                broken("an attribute has no value");
            }
            const std::size_t end = text.find(text[equals + 1], equals + 2);
            if (end == std::string_view::npos) {
                broken("an attribute has no end");
            }
            if (!tag.values
                     .emplace(trimmed(text.substr(0, equals)),
                              plain(text.substr(equals + 2, end - equals - 2)))
                     .second) {
                broken("an attribute is there twice");
            }
            text.remove_prefix(end + 1);
        }
        tags.push_back(std::move(tag));
    }
    if (tags.empty() || tags.front().name != "svg" || !open.empty()) {
        broken("not an SVG file");
    }
    return tags;
}

std::string needed(const Tag& tag, const char* name) {
    const auto found = tag.values.find(name);
    std::string value{found == tag.values.end() ? std::string_view{} : trimmed(found->second)};
    if (value.empty()) {
        missing(tag.name + " has no " + name);
    }
    return value;
}

double length(std::string_view text, const char* what) {
    const std::optional<double> value = detail::parseNumber(trimmed(text));
    if (!value || !(*value > 0.0) || *value > 10'000.0) {
        wrong(std::string(what) + " is not a length");
    }
    return *value;
}

// The width or the height of the picture: in mm, and the same as in the viewBox.
double sizeOf(const Tag& svg, const char* name, std::string_view inBox) {
    const auto found = svg.values.find(name);
    if (found == svg.values.end() || !found->second.ends_with("mm")) {
        wrong(std::string(name) + " must be in mm");
    }
    const double size =
        length(std::string_view(found->second).substr(0, found->second.size() - 2), name);
    if (std::abs(length(inBox, "viewBox") - size) > 1e-6) {
        wrong("viewBox must be in mm: 0 0 width height");
    }
    return size;
}

std::vector<std::string> listOf(const std::string& text) {
    std::vector<std::string> words;
    for (std::size_t from = 0; from <= text.size();) {
        const std::size_t to = std::min(text.find(',', from), text.size());
        if (const std::string_view word = trimmed(std::string_view(text).substr(from, to - from));
            !word.empty()) {
            words.emplace_back(word);
        }
        from = to + 1;
    }
    return words;
}

core::Color colorOf(const std::string& text) {
    const auto digit = [&](std::size_t i) {
        constexpr std::string_view kDigits = "0123456789abcdef";
        const char c = text[i];
        const std::size_t value =
            kDigits.find(c >= 'A' && c <= 'F' ? static_cast<char>(c + 32) : c);
        if (value == std::string_view::npos) {
            wrong("a colour must be #rrggbb: " + text);
        }
        return static_cast<unsigned>(value);
    };
    if (text.size() != 7 || text[0] != '#') {
        wrong("a colour must be #rrggbb: " + text);
    }
    const auto part = [&](std::size_t i) {
        return static_cast<std::uint8_t>(digit(i) * 16U + digit(i + 1));
    };
    return {part(1), part(3), part(5)};
}

bool hasOnly(const Tag& tag, std::initializer_list<std::string_view> names) {
    return std::ranges::all_of(tag.values, [&](const auto& value) {
        return std::ranges::find(names, value.first) != names.end();
    });
}

void readMetadata(const std::vector<Tag>& tags, Motif& motif) {
    const auto own = std::ranges::find_if(tags, [](const Tag& tag) {
        return tag.within == "metadata" && tag.name.ends_with(":motif");
    });
    if (own == tags.end()) {
        missing("there are no metadata of a motif");
    }
    const std::string prefix = own->name.substr(0, own->name.size() - 5); // with the colon
    if (needed(*own, ("xmlns:" + prefix.substr(0, prefix.size() - 1)).c_str()) != kNamespace) {
        missing("the metadata are of another version");
    }
    motif.id = needed(*own, "id");
    motif.category = needed(*own, "category");
    motif.author = needed(*own, "author");
    motif.source = needed(*own, "source");
    motif.license = needed(*own, "license");
    motif.minWidth = length(needed(*own, "min-width"), "min-width");
    for (const Tag& tag : tags) {
        if (tag.within != own->name) {
            continue;
        }
        MotifText text{needed(tag, "de"), needed(tag, "en")};
        if (tag.name == prefix + "name") {
            motif.name = std::move(text);
        } else if (tag.name == prefix + "keywords") {
            motif.keywordsDe = listOf(text.de);
            motif.keywordsEn = listOf(text.en);
        } else if (tag.name == prefix + "layer") {
            motif.layers.push_back({needed(tag, "id"), std::move(text), {}, {}});
        }
    }
    if (motif.name.de.empty() || motif.keywordsDe.empty() || motif.keywordsEn.empty() ||
        motif.layers.empty()) {
        missing("the name, the keywords or the layers are missing");
    }
}

// Besides the title and the metadata there are only layers: a group with an id and a colour, and
// one path in it. So nothing can be drawn that the program would show otherwise.
void readLayers(const std::vector<Tag>& tags, Motif& motif) {
    std::size_t layer = 0;
    std::size_t paths = 0;
    for (std::size_t i = 1; i < tags.size(); ++i) {
        const Tag& tag = tags[i];
        if (tag.depth == 1 && tag.name == "metadata") {
            while (i + 1 < tags.size() && tags[i + 1].depth > 1) {
                ++i;
            }
        } else if (tag.depth == 1 && tag.name == "g" && hasOnly(tag, {"id", "fill"})) {
            if (layer != paths || layer >= motif.layers.size() ||
                motif.layers[layer].id != needed(tag, "id")) {
                wrong("the layers are not those of the metadata");
            }
            motif.layers[layer++].color = colorOf(needed(tag, "fill"));
        } else if (tag.depth == 2 && tag.name == "path" && hasOnly(tag, {"d"}) &&
                   paths + 1 == layer) {
            ++paths;
        } else if (tag.depth != 1 || tag.name != "title") {
            wrong("there may only be layers with one path each, not: " + tag.name);
        }
    }
    if (layer != motif.layers.size() || paths != layer) {
        wrong("the layers are not those of the metadata");
    }
}

void readShapes(const std::vector<std::uint8_t>& bytes, Motif& motif) {
    SvgLogo logo;
    switch (readSvgLogo(bytes, logo)) {
    case SvgLogoError::none:
        break;
    case SvgLogoError::unreadable:
        broken("not an SVG file");
    case SvgLogoError::nothingFilled:
        wrong("nothing is filled");
    case SvgLogoError::tooDetailed:
        wrong("it has too many curves");
    }
    if (logo.closed + logo.lines + logo.leftOut > 0 ||
        logo.drawing.shapes.size() != motif.layers.size()) {
        wrong("every outline must be closed and have an area");
    }
    const double scale = svg::kPxToMm / logo.perPixel;
    const geo::Point2d middle{logo.middle.x * svg::kPxToMm - motif.width / 2.0,
                              logo.middle.y * svg::kPxToMm + motif.height / 2.0};
    for (std::size_t i = 0; i < motif.layers.size(); ++i) {
        geo::LogoShape& shape = motif.layers[i].shape;
        shape = std::move(logo.drawing.shapes[i]);
        shape.ink = true; // white is a colour here, not the paper
        for (geo::LogoSegment& segment : std::views::join(shape.loops)) {
            for (geo::Point2d& p : segment.points) {
                p = {p.x * scale + middle.x, p.y * scale + middle.y};
            }
            if (std::abs(segment.start().x) > motif.width / 2.0 + kSlack ||
                std::abs(segment.start().y) > motif.height / 2.0 + kSlack) {
                wrong("the drawing stands over its frame");
            }
        }
    }
}

} // namespace

MotifProblem readMotif(const std::vector<std::uint8_t>& bytes, Motif& out) {
    out = {};
    try {
        Motif motif;
        const std::vector<Tag> tags =
            tagsOf({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
        readMetadata(tags, motif);
        const Tag& svg = tags.front();
        const auto box = svg.values.find("viewBox");
        if (box == svg.values.end() || !box->second.starts_with("0 0 ")) {
            wrong("viewBox must be: 0 0 width height");
        }
        const std::string_view sizes = std::string_view(box->second).substr(4);
        const std::size_t gap = std::min(sizes.find(' '), sizes.size());
        motif.width = sizeOf(svg, "width", sizes.substr(0, gap));
        motif.height = sizeOf(svg, "height", sizes.substr(gap));
        if (motif.minWidth > motif.width) {
            missing("min-width is more than the width");
        }
        readLayers(tags, motif);
        readShapes(bytes, motif);
        out = std::move(motif);
        return {};
    } catch (const Problem& problem) {
        return {problem.error, problem.what()};
    }
}

} // namespace fission::io
