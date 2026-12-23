// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Lettering raised on a flat face or engraved into it (AP-4.4b). Where the letters stand and
// whether they fit is worked out in the plane, with their outlines as polygons; the body gets the
// true curves of the font.

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/fonts.h"
#include "fission/geo/occt/solids.h"

#include "lettering.h"
#include "occt_build.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax3.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

// The letters begin this much on the other side of the face: a clean cut without faces lying on
// each other.
constexpr double kOverlap = 0.05;
constexpr double kToEdge = 0.01;    // mm, the least room between a letter and the edge
constexpr double kFineness = 0.002; // of a letter's size: how true the polygons are
constexpr double kFaceDeflection = 0.005;
constexpr double kMostSize = 1000.0;
constexpr double kLeastFloor = 0.4; // mm, left behind an engraving when a depth is suggested

[[noreturn]] void refuse(const char* why, const char* subject = "") {
    throw GeometryError(GeometryErrorCode::invalidInput, std::string("emboss: ") + why, subject);
}

Point2d turned(Point2d p, double degrees) {
    const double angle = degrees * std::numbers::pi / 180.0;
    return {p.x * std::cos(angle) - p.y * std::sin(angle),
            p.x * std::sin(angle) + p.y * std::cos(angle)};
}

// One letter that can be seen, as the font draws it about its own origin.
struct Glyph {
    std::vector<TopoDS_Face> pieces;
    std::vector<AreaLoops> outlines; // of the pieces
};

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

// The text with its letters at one size. The same at another size is only multiplied.
class Text {
public:
    Text(const LetteringSpec& spec, const FontBook& fonts, const std::function<bool()>& stop)
        : spec_(spec) {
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

    // A letter on the face: where its origin is, how it is turned, and its outlines there.
    struct Placed {
        const Glyph* glyph = nullptr;
        Point2d at;
        double degrees = 0.0;
        std::vector<AreaLoops> outlines;
    };

    // The visible letters on the face at `size`, the middle of the ink at `at`.
    std::vector<Placed> placed(double size, Point2d at, double degrees) const {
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
            refuse("bent too tightly", "textBend");
        }
        std::vector<Placed> letters;
        constexpr double kFar = std::numeric_limits<double>::max();
        Point2d low{kFar, kFar};
        Point2d high{-kFar, -kFar};
        for (const GlyphPlace& place : *places) {
            const Glyph& glyph = glyphs_[place.line][place.column];
            if (glyph.pieces.empty()) {
                continue;
            }
            Placed& letter = letters.emplace_back(Placed{&glyph, place.at, place.degrees, {}});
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
        for (Placed& letter : letters) {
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

private:
    LetteringSpec spec_;
    std::vector<std::vector<double>> advances_;
    std::vector<std::vector<Glyph>> glyphs_;
    double lineHeight_ = 0.0;
};

using Letters = std::vector<Text::Placed>;

bool fits(const Letters& letters, const AreaLoops& area, double clearance) {
    return std::ranges::all_of(letters, [&](const Text::Placed& letter) {
        return std::ranges::all_of(letter.outlines, [&](const AreaLoops& outline) {
            return liesInArea(outline, area, clearance);
        });
    });
}

// The largest size that fits, found by halving; a little too small rather than too large.
double largestFitting(const Text& text, const AreaLoops& area, const EmbossSpec& spec,
                      double margin) {
    const auto works = [&](double size) {
        if (spec.stop && spec.stop()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: asked to stop");
        }
        try {
            return fits(text.placed(size, spec.at, spec.degrees), area, margin);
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
    while (high < kMostSize && works(high)) {
        low = high;
        high *= 2.0;
    }
    high = std::min(high, kMostSize);
    while (high - low > 0.002 * low) {
        const double middle = (low + high) / 2.0;
        (works(middle) ? low : high) = middle;
    }
    return low;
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

// Whether two letters may lie on each other (script, narrow spacing). Pieces of one letter do not.
bool mayOverlap(const Letters& letters) {
    std::vector<std::pair<std::size_t, Box>> boxes;
    for (std::size_t i = 0; i < letters.size(); ++i) {
        for (const AreaLoops& outline : letters[i].outlines) {
            boxes.emplace_back(i, boxOf(outline));
        }
    }
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        for (std::size_t k = i + 1; k < boxes.size(); ++k) {
            const Box& a = boxes[i].second;
            const Box& b = boxes[k].second;
            if (boxes[i].first != boxes[k].first && a.low.x < b.high.x + kToEdge &&
                b.low.x < a.high.x + kToEdge && a.low.y < b.high.y + kToEdge &&
                b.low.y < a.high.y + kToEdge) {
                return true;
            }
        }
    }
    return false;
}

struct Frame {
    gp_Pnt origin;
    gp_Vec u;
    gp_Vec v;
    gp_Vec normal;

    explicit Frame(const SketchFrame& frame)
        : origin(frame.origin.x, frame.origin.y, frame.origin.z),
          u(frame.u.x, frame.u.y, frame.u.z), v(frame.v.x, frame.v.y, frame.v.z),
          normal(u.Crossed(v)) {
        if (!isFinite(frame.origin) || !(std::abs(normal.Magnitude() - 1.0) < 1e-6)) {
            refuse("the plane needs two square unit vectors");
        }
    }
    gp_Pnt at(Point2d p, double height = 0.0) const {
        return origin.Translated(u * p.x + v * p.y + normal * height);
    }
};

// The least way from the face under the letters to where the material ends.
double wallBehind(const TopoDS_Shape& shape, const Letters& letters, const Frame& frame,
                  double step, const std::function<bool()>& stop) {
    IntCurvesFace_ShapeIntersector body;
    body.Load(shape, 1e-7);
    double wall = std::numeric_limits<double>::max();
    const gp_Dir inwards(frame.normal.Reversed());
    for (const Text::Placed& letter : letters) {
        if (stop && stop()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: asked to stop");
        }
        for (const AreaLoops& outline : letter.outlines) {
            for (const std::vector<Point2d>& loop : outline) {
                std::optional<Point2d> last;
                for (const Point2d& p : loop) {
                    if (last && std::hypot(p.x - last->x, p.y - last->y) < step) {
                        continue;
                    }
                    last = p;
                    body.Perform(gp_Lin(frame.at(p), inwards), 1e-6, wall);
                    for (int i = 1; body.IsDone() && i <= body.NbPnt(); ++i) {
                        wall = std::min(wall, body.WParameter(i));
                    }
                }
            }
        }
    }
    return wall;
}

// The piece of a letter as a body from `from` to `to` mm above the face.
NamedSolid pieceTool(const TopoDS_Face& piece, const Text::Placed& letter, const Frame& frame,
                     double from, double to, const std::string& name, bool raised) {
    const Point2d x = turned({1.0, 0.0}, letter.degrees);
    gp_Trsf place;
    place.SetDisplacement(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)),
                          gp_Ax3(frame.at(letter.at, from), gp_Dir(frame.normal),
                                 gp_Dir(frame.u * x.x + frame.v * x.y)));
    const TopoDS_Shape flat = BRepBuilderAPI_Transform(piece, place, /*copy=*/true).Shape();
    const TopoDS_Shape shape = BRepPrimAPI_MakePrism(flat, frame.normal * (to - from)).Shape();
    int wall = 0;
    const gp_Dir up(frame.normal);
    return nameFaces(shape, "emboss", [&](const TopoDS_Face& face) {
        if (isFlat(face)) {
            const double lean = outwardNormal(face).Dot(up);
            if (lean > 0.5) {
                return name + (raised ? "Top" : "Lid"); // the lid is gone after the cut
            }
            if (lean < -0.5) {
                return name + (raised ? "Bottom" : "Floor");
            }
        }
        return name + "Side" + std::to_string(++wall);
    });
}

void check(const EmbossSpec& spec) {
    const LetteringSpec& text = spec.lettering;
    if (!isPositiveFinite(text.size) || text.size > kMostSize) {
        refuse("the size must be positive", "size");
    }
    if (!isPositiveFinite(text.lineSpacing) || !std::isfinite(text.letterSpacing) ||
        !std::isfinite(text.bend) || !std::isfinite(spec.at.x) || !std::isfinite(spec.at.y) ||
        !std::isfinite(spec.degrees) || !std::isfinite(spec.height)) {
        refuse("not a number");
    }
}

} // namespace

double strokeWidthOf(const LetteringSpec& spec, const FontBook& fonts) {
    EmbossSpec flat;
    flat.lettering = spec;
    check(flat);
    try {
        double least = std::numeric_limits<double>::max();
        for (const Text::Placed& letter : Text(spec, fonts, {}).placed(spec.size, {}, 0.0)) {
            for (const AreaLoops& outline : letter.outlines) {
                double around = 0.0;
                for (const std::vector<Point2d>& loop : outline) {
                    for (std::size_t i = 0; i < loop.size(); ++i) {
                        const Point2d& b = loop[(i + 1) % loop.size()];
                        around += std::hypot(b.x - loop[i].x, b.y - loop[i].y);
                    }
                }
                if (around > 0.0) {
                    least = std::min(least, 2.0 * areaOf(outline) / around);
                }
            }
        }
        return least;
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: the kernel failed");
    }
}

double fittingTextSizeOn(const Solid& solid, std::uint32_t faceId, const EmbossSpec& spec,
                         double margin, const FontBook& fonts) {
    check(spec);
    const AreaLoops area = faceLoopsOf(solid, faceId, spec.frame, kFaceDeflection);
    try {
        return largestFitting(Text(spec.lettering, fonts, spec.stop), area, spec,
                              std::max(margin, kToEdge));
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: the kernel failed");
    }
}

NamedSolid embossNamed(const NamedSolid& solid, std::uint32_t faceId, const EmbossSpec& spec,
                       const FontBook& fonts) {
    check(spec);
    if (!(std::abs(spec.height) > 1e-6)) {
        refuse("neither raised nor engraved", "height");
    }
    const Frame frame(spec.frame);
    const AreaLoops area = faceLoopsOf(solid.solid, faceId, spec.frame, kFaceDeflection);
    try {
        const Text text(spec.lettering, fonts, spec.stop);
        const Letters letters = text.placed(spec.lettering.size, spec.at, spec.degrees);
        if (!fits(letters, area, kToEdge)) {
            const double size = largestFitting(text, area, spec, 2.0 * kToEdge);
            if (size < 1.0 || size >= spec.lettering.size) {
                refuse("no room for the text here", "outside");
            }
            GeometryError error(GeometryErrorCode::invalidInput, "emboss: larger than the face",
                                "size");
            error.withNumber("maxValue", size);
            throw error;
        }

        const bool raised = spec.height > 0.0;
        const TopoDS_Shape shape = dynamic_cast<const OcctSolidData&>(*solid.solid.data()).shape();
        const auto tooDeep = [&](double wall) {
            GeometryError error(GeometryErrorCode::invalidInput,
                                "emboss: deeper than the wall is thick", "height");
            if (wall > 0.02) {
                error.withNumber("maxValue", std::max(wall - kLeastFloor, wall / 2.0));
            }
            throw error;
        };
        if (!raised) {
            const double wall = wallBehind(shape, letters, frame,
                                           std::max(spec.lettering.size / 10.0, 0.2), spec.stop);
            if (-spec.height > wall - 1e-3) {
                tooDeep(wall);
            }
        }

        std::vector<NamedSolid> tools;
        double ink = 0.0;
        for (std::size_t i = 0; i < letters.size(); ++i) {
            const Text::Placed& letter = letters[i];
            for (std::size_t k = 0; k < letter.glyph->pieces.size(); ++k) {
                const std::string name = spec.prefix + "glyph" + std::to_string(i) +
                                         (k > 0 ? "p" + std::to_string(k + 1) : std::string());
                tools.push_back(pieceTool(letter.glyph->pieces[k], letter, frame,
                                          raised ? -kOverlap : spec.height,
                                          raised ? spec.height : kOverlap, name, raised));
                ink += areaOf(letter.outlines[k]);
            }
        }
        if (spec.stop && spec.stop()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: asked to stop");
        }
        if (raised) {
            return booleanNamed(BooleanOp::merge, solid, tools);
        }
        if (mayOverlap(letters)) {
            return booleanNamed(BooleanOp::subtract, solid, tools);
        }
        NamedSolid made = subtractMany(solid, tools, spec.stop);
        // The rays only looked along the outlines: a hollow inside a letter shows here.
        const double gone = measure(solid.solid).volume - measure(made.solid).volume;
        if (gone < 0.98 * ink * -spec.height) {
            tooDeep(0.0);
        }
        return made;
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: the kernel failed");
    }
}

} // namespace fission::geo::occt
