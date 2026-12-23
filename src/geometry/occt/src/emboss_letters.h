// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/geometry/occt: what is put on a face (letters, AP-4.4), laid out in the plane, and
// what raising it on a flat (emboss.cpp) and on a round face (emboss_round.cpp) share.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "fission/geo/emboss.h"
#include "fission/geo/occt/fonts.h"
#include "fission/geo/occt/solids.h"
#include "fission/geo/pattern2d.h"

#include <TopoDS_Face.hxx>

namespace fission::geo::occt {

// The letters begin this much on the other side of the face when the kernel joins them: a clean
// cut without faces lying on each other.
inline constexpr double kEmbossOverlap = 0.05;
inline constexpr double kEmbossToEdge = 0.01; // mm, the least room between a letter and the edge
inline constexpr double kEmbossMostSize = 1000.0;

[[noreturn]] void refuseEmboss(const char* why, const char* subject = "");
/// Deeper than the `wall` behind the face (mm): names a depth that works, if there is one.
[[noreturn]] void refuseDepth(double wall);
void stopIfAsked(const std::function<bool()>& stop);

/// The point turned about the origin, anticlockwise.
Point2d turned(Point2d p, double degrees);

/// The boundaries of a flat face in the XY plane, the outer one first.
AreaLoops outlineOf(const TopoDS_Face& face, double deflection);

/// One letter that can be seen, as the font draws it about its own origin.
struct Glyph {
    std::vector<TopoDS_Face> pieces;
    std::vector<AreaLoops> outlines; // of the pieces
};

/// A letter on the face: where its origin is, how it is turned, and its outlines there.
struct PlacedLetter {
    const Glyph* glyph = nullptr;
    Point2d at;
    double degrees = 0.0;
    std::vector<AreaLoops> outlines;
};
using Letters = std::vector<PlacedLetter>;

/// The text with its letters at one size. The same at another size is only multiplied.
class Ink {
public:
    Ink(const LetteringSpec& spec, const FontBook& fonts, const std::function<bool()>& stop);

    /// Pieces about the origin that are laid out like one letter, `size` mm wide.
    Ink(std::vector<TopoDS_Face> pieces, double size);

    /// The visible letters on the face at `size`, the middle of the ink at `at`.
    Letters placed(double size, Point2d at, double degrees) const;

private:
    LetteringSpec spec_;
    std::vector<std::vector<double>> advances_;
    std::vector<std::vector<Glyph>> glyphs_;
    double lineHeight_ = 0.0;
};

/// Whether letters have room on a face, `clearance` mm away from its edges.
using Fits = std::function<bool(const Letters&, double clearance)>;

/// The largest size that fits, found by halving; a little too small rather than too large. 0 when
/// none does.
double largestFitting(const Ink& ink, const Fits& fits, const EmbossSpec& spec, Point2d at,
                      double margin);

/// The error for letters that do not fit: with a size that does, or without.
[[noreturn]] void refuseRoom(const Ink& ink, const Fits& fits, const EmbossSpec& spec);

double areaOf(const AreaLoops& loops);

/// Whether two letters lie on each other (script, narrow spacing). Pieces of one letter do not.
bool lettersOverlap(const Letters& letters);

/// "glyph<i>" or "glyph<i>p<n>" with the prefix of the step.
std::string pieceName(const EmbossSpec& spec, std::size_t letter, std::size_t piece);

/// A connected piece of ink in the plane of the face, with its name.
struct InkPiece {
    std::string name;
    TopoDS_Face face;
    AreaLoops outline;
};
/// The pieces of all letters. Letters that lie on each other become one, named after the first.
std::vector<InkPiece> inkPieces(const Letters& letters, const EmbossSpec& spec);

// --- on a round face (emboss_round.cpp)

NamedSolid embossRound(const NamedSolid& solid, std::uint32_t faceId, const EmbossSpec& spec,
                       const Ink& ink);

/// How letters fit on a round face, and the part of its unrolled plane where they may be.
struct Room {
    Fits fits;
    Point2d low;
    Point2d high;
};
Room roomOnRound(const Solid& solid, std::uint32_t faceId, const EmbossSpec& spec);

} // namespace fission::geo::occt
