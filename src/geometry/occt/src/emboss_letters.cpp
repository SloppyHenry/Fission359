// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "emboss_letters.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "fission/geo/error.h"

#include "lettering.h"
#include "logo_ink.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <NCollection_List.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

constexpr double kFineness = 0.002;      // of a letter's size: how true the polygons are
constexpr double kLogoFineness = 0.0002; // the same of a drawing's width
constexpr double kLeastFloor = 0.4;      // mm, left behind an engraving when a depth is suggested

struct Box {
    Point2d low;
    Point2d high;
};

Box boxOf(const AreaLoops& loops) {
    Box box{loops.front().front(), loops.front().front()};
    for (const Point2d& p : loops.front()) {
        box.low = {std::min(box.low.x, p.x), std::min(box.low.y, p.y)};
        box.high = {std::max(box.high.x, p.x), std::max(box.high.y, p.y)};
    }
    return box;
}

} // namespace

AreaLoops outlineOf(const TopoDS_Face& face, double deflection) {
    const TopoDS_Wire outer = BRepTools::OuterWire(face);
    AreaLoops loops(1);
    for (TopExp_Explorer it(face, TopAbs_WIRE); it.More(); it.Next()) {
        std::vector<Point2d> loop;
        for (BRepTools_WireExplorer edges(TopoDS::Wire(it.Current()), face); edges.More();
             edges.Next()) {
            const BRepAdaptor_Curve curve(edges.Current());
            const GCPnts_QuasiUniformDeflection sampler(curve, deflection);
            if (!sampler.IsDone() || sampler.NbPoints() < 2) {
                throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: a broken letter");
            }
            std::vector<Point2d> points;
            for (int i = 1; i <= sampler.NbPoints(); ++i) {
                points.push_back({sampler.Value(i).X(), sampler.Value(i).Y()});
            }
            if (edges.Orientation() == TopAbs_REVERSED) {
                std::ranges::reverse(points);
            }
            loop.insert(loop.end(), points.begin(), points.end() - 1);
        }
        if (it.Current().IsSame(outer)) {
            loops.front() = std::move(loop);
        } else {
            loops.push_back(std::move(loop));
        }
    }
    return loops;
}

void refuseEmboss(const char* why, const char* subject) {
    throw GeometryError(GeometryErrorCode::invalidInput, std::string("emboss: ") + why, subject);
}

void refuseDepth(double wall) {
    GeometryError error(GeometryErrorCode::invalidInput, "emboss: deeper than the wall is thick",
                        "height");
    if (wall > 0.02) {
        error.withNumber("maxValue", std::max(wall - kLeastFloor, wall / 2.0));
    }
    throw error;
}

void stopIfAsked(const std::function<bool()>& stop) {
    if (stop && stop()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: asked to stop");
    }
}

Point2d turned(Point2d p, double degrees) {
    const double angle = degrees * std::numbers::pi / 180.0;
    return {p.x * std::cos(angle) - p.y * std::sin(angle),
            p.x * std::sin(angle) + p.y * std::cos(angle)};
}

Ink::Ink(const LetteringSpec& spec, const FontBook& fonts, const std::function<bool()>& stop)
    : spec_(spec) {
    if (spec.logo) { // laid out like one letter
        spec_.align = TextAlign::centre;
        spec_.letterSpacing = 0.0;
        spec_.bend = 0.0;
        lineHeight_ = spec.size;
        advances_.push_back({spec.size});
        Glyph& glyph = glyphs_.emplace_back().emplace_back();
        glyph.pieces = logoInk(*spec.logo, spec.size, stop);
        for (const TopoDS_Face& piece : glyph.pieces) {
            glyph.outlines.push_back(outlineOf(piece, kLogoFineness * spec.size));
        }
        return;
    }
    const OpenedFont opened = openFont(spec.text, spec.font, spec.style, spec.size, fonts);
    StdPrs_BRepFont& font = *opened.font;
    lineHeight_ = font.LineSpacing();
    advances_.emplace_back();
    glyphs_.emplace_back();
    for (std::size_t i = 0; i < opened.letters.size(); ++i) {
        if (stop && stop()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: asked to stop");
        }
        const char32_t letter = opened.letters[i];
        if (letter == U'\r') {
            continue;
        }
        if (letter == U'\n') {
            advances_.emplace_back();
            glyphs_.emplace_back();
            continue;
        }
        if (letter == U'\t') {
            advances_.back().push_back(4.0 * font.AdvanceX(U' ', U' '));
            glyphs_.back().emplace_back();
            continue;
        }
        char32_t next = i + 1 < opened.letters.size() ? opened.letters[i + 1] : U' ';
        if (next == U'\n' || next == U'\r' || next == U'\t') {
            next = U' ';
        }
        advances_.back().push_back(font.AdvanceX(letter, next));
        Glyph& glyph = glyphs_.back().emplace_back();
        const TopoDS_Shape drawn = font.RenderGlyph(letter);
        if (drawn.IsNull()) {
            continue;
        }
        for (TopExp_Explorer it(drawn, TopAbs_FACE); it.More(); it.Next()) {
            glyph.pieces.push_back(TopoDS::Face(it.Current()));
            glyph.outlines.push_back(outlineOf(glyph.pieces.back(), kFineness * spec.size));
        }
    }
}

Letters Ink::placed(double size, Point2d at, double degrees) const {
    const double grow = size / spec_.size;
    std::vector<std::vector<double>> advances = advances_;
    for (std::vector<double>& line : advances) {
        for (double& way : line) {
            way *= grow;
        }
    }
    TextLayoutSpec layout;
    layout.align = spec_.align;
    layout.letterSpacing = spec_.letterSpacing;
    layout.lineHeight = lineHeight_ * grow * spec_.lineSpacing;
    layout.bend = spec_.bend;
    const auto places = layOutText(advances, layout);
    if (!places) {
        refuseEmboss("bent too tightly", "textBend");
    }
    Letters letters;
    constexpr double kFar = std::numeric_limits<double>::max();
    Point2d low{kFar, kFar};
    Point2d high{-kFar, -kFar};
    for (const GlyphPlace& place : *places) {
        const Glyph& glyph = glyphs_[place.line][place.column];
        if (glyph.pieces.empty()) {
            continue;
        }
        PlacedLetter& letter =
            letters.emplace_back(PlacedLetter{&glyph, place.at, place.degrees, {}});
        for (const AreaLoops& outline : glyph.outlines) {
            AreaLoops& loops = letter.outlines.emplace_back(outline);
            for (std::vector<Point2d>& loop : loops) {
                for (Point2d& p : loop) {
                    p = turned({p.x * grow, p.y * grow}, place.degrees);
                    p = {p.x + place.at.x, p.y + place.at.y};
                    low = {std::min(low.x, p.x), std::min(low.y, p.y)};
                    high = {std::max(high.x, p.x), std::max(high.y, p.y)};
                }
            }
        }
    }
    if (letters.empty()) {
        throw GeometryError(GeometryErrorCode::textEmpty, "emboss: no visible outline");
    }
    const Point2d middle{(low.x + high.x) / 2.0, (low.y + high.y) / 2.0};
    const auto toFace = [&](Point2d p) {
        p = turned({p.x - middle.x, p.y - middle.y}, degrees);
        return Point2d{p.x + at.x, p.y + at.y};
    };
    for (PlacedLetter& letter : letters) {
        letter.at = toFace(letter.at);
        letter.degrees += degrees;
        for (AreaLoops& loops : letter.outlines) {
            for (std::vector<Point2d>& loop : loops) {
                std::ranges::transform(loop, loop.begin(), toFace);
            }
        }
    }
    return letters;
}

double largestFitting(const Ink& ink, const Fits& fits, const EmbossSpec& spec, Point2d at,
                      double margin) {
    const auto works = [&](double size) {
        stopIfAsked(spec.stop);
        try {
            return fits(ink.placed(size, at, spec.degrees), margin);
        } catch (const GeometryError& error) {
            if (error.subject() == "textBend") { // the lines have no room yet
                return false;
            }
            throw;
        }
    };
    double low = 0.1;
    if (!works(low)) {
        return 0.0;
    }
    double high = 2.0 * low;
    while (high < kEmbossMostSize && works(high)) {
        low = high;
        high *= 2.0;
    }
    high = std::min(high, kEmbossMostSize);
    while (high - low > 0.002 * low) {
        const double middle = (low + high) / 2.0;
        (works(middle) ? low : high) = middle;
    }
    return low;
}

void refuseRoom(const Ink& ink, const Fits& fits, const EmbossSpec& spec) {
    const double size = largestFitting(ink, fits, spec, spec.at, 2.0 * kEmbossToEdge);
    if (size < 1.0 || size >= spec.lettering.size) {
        refuseEmboss("no room for the text here", "outside");
    }
    GeometryError error(GeometryErrorCode::invalidInput, "emboss: larger than the face", "size");
    error.withNumber("maxValue", size);
    throw error;
}

double areaOf(const AreaLoops& loops) {
    double area = 0.0;
    for (std::size_t k = 0; k < loops.size(); ++k) {
        double twice = 0.0;
        const std::vector<Point2d>& loop = loops[k];
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const Point2d& a = loop[i];
            const Point2d& b = loop[(i + 1) % loop.size()];
            twice += a.x * b.y - a.y * b.x;
        }
        area += (k == 0 ? 0.5 : -0.5) * std::abs(twice);
    }
    return area;
}

bool lettersOverlap(const Letters& letters) {
    struct Piece {
        std::size_t letter;
        const AreaLoops* outline;
        Box box;
    };
    std::vector<Piece> pieces;
    for (std::size_t i = 0; i < letters.size(); ++i) {
        for (const AreaLoops& outline : letters[i].outlines) {
            pieces.push_back({i, &outline, boxOf(outline)});
        }
    }
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        for (std::size_t k = i + 1; k < pieces.size(); ++k) {
            const Box& a = pieces[i].box;
            const Box& b = pieces[k].box;
            if (pieces[i].letter != pieces[k].letter && a.low.x < b.high.x + kEmbossToEdge &&
                b.low.x < a.high.x + kEmbossToEdge && a.low.y < b.high.y + kEmbossToEdge &&
                b.low.y < a.high.y + kEmbossToEdge &&
                areasTouch(*pieces[i].outline, *pieces[k].outline, kEmbossToEdge)) {
                return true;
            }
        }
    }
    return false;
}

std::string pieceName(const EmbossSpec& spec, std::size_t letter, std::size_t piece) {
    return spec.prefix + "glyph" + std::to_string(letter) +
           (piece > 0 ? "p" + std::to_string(piece + 1) : std::string());
}

std::vector<InkPiece> inkPieces(const Letters& letters, const EmbossSpec& spec) {
    std::vector<InkPiece> pieces;
    for (std::size_t i = 0; i < letters.size(); ++i) {
        const PlacedLetter& letter = letters[i];
        gp_Trsf turn;
        turn.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)),
                         letter.degrees * std::numbers::pi / 180.0);
        gp_Trsf place;
        place.SetTranslation(gp_Vec(letter.at.x, letter.at.y, 0.0));
        place.Multiply(turn);
        for (std::size_t k = 0; k < letter.glyph->pieces.size(); ++k) {
            const TopoDS_Shape put =
                BRepBuilderAPI_Transform(letter.glyph->pieces[k], place, /*copy=*/true).Shape();
            pieces.push_back({pieceName(spec, i, k), TopoDS::Face(put), letter.outlines[k]});
        }
    }
    if (!lettersOverlap(letters)) {
        return pieces;
    }
    stopIfAsked(spec.stop);
    NCollection_List<TopoDS_Shape> first;
    NCollection_List<TopoDS_Shape> others;
    for (const InkPiece& piece : pieces) {
        (first.IsEmpty() ? first : others).Append(piece.face);
    }
    BRepAlgoAPI_Fuse fuse;
    fuse.SetArguments(first);
    fuse.SetTools(others);
    fuse.Build();
    if (!fuse.IsDone() || fuse.HasErrors()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: the letters did not join");
    }
    ShapeUpgrade_UnifySameDomain unify(fuse.Shape(), /*UnifyEdges=*/true, /*UnifyFaces=*/true,
                                       /*ConcatBSplines=*/false);
    unify.Build();
    std::vector<InkPiece> joined;
    for (TopExp_Explorer it(unify.Shape(), TopAbs_FACE); it.More(); it.Next()) {
        InkPiece& made = joined.emplace_back();
        made.face = TopoDS::Face(it.Current());
        made.outline = outlineOf(made.face, kFineness * spec.lettering.size);
        const auto from = std::ranges::find_if(pieces, [&](const InkPiece& piece) {
            return !piece.name.empty() && areasTouch(piece.outline, made.outline, 1e-3);
        });
        if (from == pieces.end()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: a letter without name");
        }
        made.name = std::exchange(from->name, std::string());
    }
    return joined;
}

} // namespace fission::geo::occt
