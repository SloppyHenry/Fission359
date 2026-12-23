// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Lettering raised on a face or engraved into it (AP-4.4), here on a flat one; emboss_round.cpp has
// the outside of a cylinder and the wall of a hole. Where the letters stand and
// whether they fit is worked out in the plane, with their outlines as polygons; the body gets the
// true curves of the font.

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/fonts.h"
#include "fission/geo/occt/solids.h"

#include "emboss_letters.h"
#include "occt_build.h"
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GProp_GProps.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <gp_Ax3.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

constexpr double kFaceDeflection = 0.005;

bool fitsIn(const Letters& letters, const AreaLoops& area, double clearance) {
    return std::ranges::all_of(letters, [&](const PlacedLetter& letter) {
        return std::ranges::all_of(letter.outlines, [&](const AreaLoops& outline) {
            return liesInArea(outline, area, clearance);
        });
    });
}

// How much of the tools lies in the body already (mm³).
double sharedVolume(const std::vector<NamedSolid>& tools, const TopoDS_Shape& body) {
    double shared = 0.0;
    for (const NamedSolid& tool : tools) {
        BRepAlgoAPI_Common common(dynamic_cast<const OcctSolidData&>(*tool.solid.data()).shape(),
                                  body);
        if (!common.IsDone()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: the kernel failed");
        }
        GProp_GProps properties;
        BRepGProp::VolumeProperties(common.Shape(), properties);
        shared += std::abs(properties.Mass());
    }
    return shared;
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
            refuseEmboss("the plane needs two square unit vectors");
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
    for (const PlacedLetter& letter : letters) {
        stopIfAsked(stop);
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
NamedSolid pieceTool(const TopoDS_Face& piece, const PlacedLetter& letter, const Frame& frame,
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
    if (!isPositiveFinite(text.size) || text.size > kEmbossMostSize) {
        refuseEmboss("the size must be positive", "size");
    }
    if (!isPositiveFinite(text.lineSpacing) || !std::isfinite(text.letterSpacing) ||
        !std::isfinite(text.bend) || !std::isfinite(spec.at.x) || !std::isfinite(spec.at.y) ||
        !std::isfinite(spec.degrees) || !std::isfinite(spec.round) || !std::isfinite(spec.height)) {
        refuseEmboss("not a number");
    }
}

TextRoom roomFor(const Room& room, const EmbossSpec& spec, double margin, bool anywhere,
                 const FontBook& fonts) {
    try {
        const Ink ink(spec.lettering, fonts, spec.stop);
        margin = std::max(margin, kEmbossToEdge);
        TextRoom best{spec.at, largestFitting(ink, room.fits, spec, spec.at, margin)};
        if (!anywhere) {
            return best;
        }
        constexpr int kPlaces = 12; // along each side of the face
        for (int i = 1; i < kPlaces; ++i) {
            for (int k = 1; k < kPlaces; ++k) {
                stopIfAsked(spec.stop);
                const Point2d at{room.low.x + (room.high.x - room.low.x) * i / kPlaces,
                                 room.low.y + (room.high.y - room.low.y) * k / kPlaces};
                // Only where clearly larger letters fit than at the best place so far.
                if (room.fits(ink.placed(std::max(1.1 * best.size, 0.5), at, spec.degrees),
                              margin)) {
                    best = {at, largestFitting(ink, room.fits, spec, at, margin)};
                }
            }
        }
        return best;
    } catch (const Standard_Failure& failure) {
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            std::string("emboss: the kernel failed: ") + failure.what());
    }
}

} // namespace

double strokeWidthOf(const LetteringSpec& spec, const FontBook& fonts) {
    EmbossSpec flat;
    flat.lettering = spec;
    check(flat);
    try {
        double least = std::numeric_limits<double>::max();
        for (const PlacedLetter& letter : Ink(spec, fonts, {}).placed(spec.size, {}, 0.0)) {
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
    } catch (const Standard_Failure& failure) {
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            std::string("emboss: the kernel failed: ") + failure.what());
    }
}

TextRoom textRoomOn(const Solid& solid, std::uint32_t faceId, const EmbossSpec& spec, double margin,
                    bool anywhere, const FontBook& fonts) {
    check(spec);
    return spec.round != 0.0
               ? roomFor(roomOnRound(solid, faceId, spec), spec, margin, anywhere, fonts)
               : textRoomInArea(faceLoopsOf(solid, faceId, spec.frame, kFaceDeflection), spec,
                                margin, anywhere, fonts);
}

TextRoom textRoomInArea(const AreaLoops& area, const EmbossSpec& spec, double margin, bool anywhere,
                        const FontBook& fonts) {
    check(spec);
    if (area.empty() || area.front().empty()) {
        return {};
    }
    Room room;
    room.low = room.high = area.front().front();
    for (const Point2d& p : area.front()) {
        room.low = {std::min(room.low.x, p.x), std::min(room.low.y, p.y)};
        room.high = {std::max(room.high.x, p.x), std::max(room.high.y, p.y)};
    }
    room.fits = [&area](const Letters& letters, double clearance) {
        return fitsIn(letters, area, clearance);
    };
    return roomFor(room, spec, margin, anywhere, fonts);
}

std::vector<AreaLoops> inkOutlinesIn(const AreaLoops& area, const EmbossSpec& spec,
                                     const FontBook& fonts) {
    check(spec);
    if (!(std::abs(spec.height) > 1e-6)) {
        refuseEmboss("neither raised nor engraved", "height");
    }
    if (area.empty()) {
        refuseEmboss("no room here", "outside");
    }
    try {
        const Ink ink(spec.lettering, fonts, spec.stop);
        const Letters letters = ink.placed(spec.lettering.size, spec.at, spec.degrees);
        const Fits fits = [&area](const Letters& placed, double clearance) {
            return fitsIn(placed, area, clearance);
        };
        if (!fits(letters, kEmbossToEdge)) {
            refuseRoom(ink, fits, spec);
        }
        std::vector<AreaLoops> outlines;
        for (InkPiece& piece : inkPieces(letters, spec)) {
            outlines.push_back(std::move(piece.outline));
        }
        return outlines;
    } catch (const Standard_Failure& failure) {
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            std::string("emboss: the kernel failed: ") + failure.what());
    }
}

NamedSolid embossNamed(const NamedSolid& solid, std::uint32_t faceId, const EmbossSpec& spec,
                       const FontBook& fonts) {
    check(spec);
    if (!(std::abs(spec.height) > 1e-6)) {
        refuseEmboss("neither raised nor engraved", "height");
    }
    try {
        const Ink ink(spec.lettering, fonts, spec.stop);
        if (spec.round != 0.0) {
            return embossRound(solid, faceId, spec, ink);
        }
        const Frame frame(spec.frame);
        const AreaLoops area = faceLoopsOf(solid.solid, faceId, spec.frame, kFaceDeflection);
        const Letters letters = ink.placed(spec.lettering.size, spec.at, spec.degrees);
        const Fits fits = [&area](const Letters& placed, double clearance) {
            return fitsIn(placed, area, clearance);
        };
        if (!fits(letters, kEmbossToEdge)) {
            refuseRoom(ink, fits, spec);
        }

        const bool raised = spec.height > 0.0;
        const TopoDS_Shape shape = dynamic_cast<const OcctSolidData&>(*solid.solid.data()).shape();
        if (!raised) {
            const double wall = wallBehind(shape, letters, frame,
                                           std::max(spec.lettering.size / 10.0, 0.2), spec.stop);
            if (-spec.height > wall - 1e-3) {
                refuseDepth(wall);
            }
        }

        std::vector<NamedSolid> tools;
        double covered = 0.0;
        for (std::size_t i = 0; i < letters.size(); ++i) {
            const PlacedLetter& letter = letters[i];
            for (std::size_t k = 0; k < letter.glyph->pieces.size(); ++k) {
                tools.push_back(pieceTool(
                    letter.glyph->pieces[k], letter, frame, raised ? -kEmbossOverlap : spec.height,
                    raised ? spec.height : kEmbossOverlap, pieceName(spec, i, k), raised));
                covered += areaOf(letter.outlines[k]);
            }
        }
        stopIfAsked(spec.stop);
        if (raised) {
            NamedSolid made = booleanNamed(BooleanOp::merge, solid, tools);
            // The kernel is not trusted blindly: what has to come out is known. Letters that lie
            // on each other add less.
            const double expected = covered * spec.height;
            const double least = (lettersOverlap(letters) ? 0.02 : 0.98) * expected;
            const auto plausible = [&](double volume) {
                return volume >= least && volume <= 1.02 * expected;
            };
            double added = measure(made.solid).volume - measure(solid.solid).volume;
            if (!plausible(added)) {
                // The letters may run into the body again, under an overhang or in a groove.
                added += sharedVolume(tools, shape) - covered * kEmbossOverlap;
            }
            if (!plausible(added)) {
                throw GeometryError(GeometryErrorCode::invalidResult,
                                    "emboss: a letter got lost, " + std::to_string(added) +
                                        " mm3 instead of " + std::to_string(expected));
            }
            return made;
        }
        if (lettersOverlap(letters)) {
            return booleanNamed(BooleanOp::subtract, solid, tools);
        }
        NamedSolid made = subtractMany(solid, tools, spec.stop);
        // The rays only looked along the outlines: a hollow inside a letter shows here.
        const double gone = measure(solid.solid).volume - measure(made.solid).volume;
        if (gone < 0.98 * covered * -spec.height) {
            refuseDepth(0.0);
        }
        return made;
    } catch (const Standard_Failure& failure) {
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            std::string("emboss: the kernel failed: ") + failure.what());
    }
}

} // namespace fission::geo::occt
