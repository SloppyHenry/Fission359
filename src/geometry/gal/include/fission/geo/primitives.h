// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "fission/geo/outline.h"

namespace fission::geo {

// The basic shapes (AP-1.5). Every shape stands on the plane z = base.z and is centred on
// (base.x, base.y) in plan view. Lengths are mm. Which faces a shape has, and what they are
// called, is documented per shape: the roles are part of the naming contract (ADR-0003).

/// Sphere resting on the plane. Faces: surface.
struct SphereSpec {
    double radius = 10.0;
};

/// Half a sphere, the flat side down. Faces: bottom, surface.
struct HemisphereSpec {
    double radius = 10.0;
};

/// Cone or truncated cone: `radius` at the bottom, `topRadius` at the top (0 = a point).
/// Faces: bottom, side, and top when `topRadius` > 0.
struct ConeSpec {
    double radius = 10.0;
    double topRadius = 0.0;
    double height = 20.0;
};

/// Ring: `radius` is the distance from the axis to the middle of the tube, `tubeRadius` the
/// radius of the tube (must be smaller). Resting on the plane. Faces: surface.
struct TorusSpec {
    double radius = 15.0;
    double tubeRadius = 5.0;
};

/// Pipe with a round hole: outer `radius`, wall thickness `wall` (smaller than the radius).
/// Faces: bottom, top, outer, inner.
struct TubeSpec {
    double radius = 10.0;
    double wall = 2.0;
    double height = 20.0;
};

/// Regular polygon pulled up. `radius` is the distance to the corners; one flat side faces front
/// (−Y). Faces: bottom, top, side1 … sideN (side1 faces front, then counter-clockwise from above).
struct PrismSpec {
    int sides = 6;
    double radius = 10.0;
    double height = 20.0;
};

/// Four-sided pyramid, the tip above the middle. Faces: bottom, front, back, left, right.
struct PyramidSpec {
    double sizeX = 20.0;
    double sizeY = 20.0;
    double height = 20.0;
};

/// Ramp: height 0 at the front (−Y), `height` at the back. Faces: bottom, back, slope, left, right.
struct WedgeSpec {
    double sizeX = 20.0;
    double sizeY = 20.0;
    double height = 20.0;
};

/// Star pulled up, one tip points to the back (+Y). Faces: bottom, top, side1 … side2N (counter-
/// clockwise from above, side1 is the edge that follows the back tip).
struct StarSpec {
    int points = 5;
    double radius = 20.0;     ///< To the tips.
    double innerRadius = 8.0; ///< To the notches between the tips.
    double height = 5.0;
};

/// How heavy and how slanted the letters of a font are.
enum class FontStyle { regular, bold, italic, boldItalic };

/// The name of a style in documents and in the interface code: "regular", "bold", "italic",
/// "boldItalic". The words people read come from the interface.
inline const char* fontStyleName(FontStyle style) {
    switch (style) {
    case FontStyle::bold:
        return "bold";
    case FontStyle::italic:
        return "italic";
    case FontStyle::boldItalic:
        return "boldItalic";
    case FontStyle::regular:
        break;
    }
    return "regular";
}

/// The style a name stands for; nothing for a name nobody knows.
inline std::optional<FontStyle> parseFontStyle(const std::string& name) {
    for (const FontStyle style :
         {FontStyle::regular, FontStyle::bold, FontStyle::italic, FontStyle::boldItalic}) {
        if (name == fontStyleName(style)) {
            return style;
        }
    }
    return std::nullopt;
}

/// Text pulled up from the plane. `text` is UTF-8 (new lines allowed), `font` a family name,
/// `size` the height of a capital letter, `height` how far the letters stand up. The text is
/// centred on `base` (by its ink, not by the line box). Faces: for every separate piece of
/// lettering n (counted from 0) glyph<n>Top, glyph<n>Bottom and glyph<n>Side<k>.
/// Throws textEmpty, glyphsMissing (never a stand-in character), fontNotFound or
/// fontStyleMissing (never another style).
struct TextSpec {
    std::string text = "Text";
    std::string font = "IBM Plex Sans";
    double size = 10.0;
    double height = 2.0;
    FontStyle style = FontStyle::regular;
};

/// One piece of the outline of a profile body, with the name its side face gets.
struct ProfileEdge {
    enum class Kind {
        line, ///< from the first to the second point
        arc   ///< of a circle, through three points
    };
    std::string name;
    Kind kind = Kind::line;
    std::vector<Point2d> through; ///< mm, measured from the middle of the body
};

/// A closed outline pulled up from the plane (AP-4.8, for the generators). The edges run
/// counter-clockwise seen from above, each one starts where the one before ends.
/// With `rim` > 0 the sides only stand up `rim` high; from there a flat face over every straight
/// edge runs up to one point above the middle, at `height`, with sharp ridges between them (the
/// outline must then be seen whole from the middle). Other edges have no face of their own up
/// there: their side reaches up to the ridge.
/// `bore` > 0 leaves a round hole of that radius in the middle, `hubHeight` > 0 puts a round hub
/// of `hubRadius` on the top (inside the outline, wider than the bore); neither goes with a rim.
/// Faces: "bottom", "top" (not with a rim), the name of every edge; "<name>Roof" for every
/// straight edge with a rim; "bore"; "hub" and "hubTop".
struct ProfileSpec {
    std::vector<ProfileEdge> outline;
    double height = 5.0;
    double rim = 0.0;
    double bore = 0.0;
    double hubHeight = 0.0;
    double hubRadius = 0.0;
};

/// A vessel (AP-4.8, vase): one outline that changes its size and turns on its way up, whole or
/// hollow with an open top. The outline is a circle, or a polygon given by its corners.
/// Faces: "bottom", "top" (the rim of a hollow one), "side" (round) or "side1" … "sideN" (one for
/// each edge of the polygon, side1 starts at the first corner); hollow also "floor", and "inside"
/// or "inside1" … "insideN".
/// The outline may also change its shape from level to level (AP-5.11): with `weights`, every level
/// brings its own `corners` and `bends`, as many as the vessel has `corners`. The way from corner i
/// to the next one is then the arc of a conic: it leaves and arrives in the direction of bend i,
/// and weight i says how close it comes to it (a bend between its corners: a straight line; the
/// cosine of half the angle: an exact arc of a circle).
struct VesselSpec {
    /// The outline at one height; between the levels it changes smoothly.
    struct Level {
        double z = 0.0;                    ///< mm above the underside
        double radius = 1.0;               ///< mm for a length of 1 in `corners`
        double turn = 0.0;                 ///< radians, counter-clockwise seen from above
        std::vector<Point2d> corners = {}; ///< at radius 1; only with `weights`
        std::vector<Point2d> bends = {};   ///< the same
    };
    std::vector<Point2d> corners; ///< counter-clockwise round the middle; empty = round
    std::vector<double> weights;  ///< empty: every level has the outline `corners`
    std::vector<Level> outside;   ///< from z = 0 up, at least two
    std::vector<Level> inside;    ///< from the floor up to the top; empty = whole
};

/// An outline turned about the vertical axis (AP-4.8, bauble). In `outline` x is the distance from
/// the axis and y the height; it is closed, and pieces that lie on the axis make no face.
/// Faces: the name of every other piece.
struct TurnedSpec {
    std::vector<ProfileEdge> outline;
};

using PrimitiveSpec =
    std::variant<SphereSpec, HemisphereSpec, ConeSpec, TorusSpec, TubeSpec, PrismSpec, PyramidSpec,
                 WedgeSpec, StarSpec, TextSpec, ProfileSpec, VesselSpec, TurnedSpec>;

} // namespace fission::geo
