// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/cutter.h"
#include "fission/geo/emboss.h"
#include "fission/geo/error.h"
#include "fission/geo/exchange.h"
#include "fission/geo/extrude.h"
#include "fission/geo/measuring.h"
#include "fission/geo/mesh.h"
#include "fission/geo/named_solid.h"
#include "fission/geo/outline.h"
#include "fission/geo/pattern.h"
#include "fission/geo/pattern2d.h"
#include "fission/geo/primitives.h"
#include "fission/geo/relief.h"
#include "fission/geo/revolve.h"
#include "fission/geo/rotation.h"
#include "fission/geo/section.h"
#include "fission/geo/signature.h"
#include "fission/geo/sketch_curve.h"
#include "fission/geo/sketch_edge.h"
#include "fission/geo/sketch_intersections.h"
#include "fission/geo/sketch_regions.h"
#include "fission/geo/solid.h"
#include "fission/geo/types.h"

namespace fission::geo {

/// How bodies are combined (AP-1.7, ADR-0011).
enum class BooleanOp {
    merge,    ///< The target and the tools as one body.
    subtract, ///< The target without the places the tools take.
    intersect ///< Only what target and tools have in common.
};

/// An edge of a body to round or bevel: its number in the body (as in the tessellation) and the
/// name it is known by, which goes into the name of the face made there (may be empty).
struct BlendEdge {
    std::uint32_t id = 0;
    std::string name;
};

enum class BlendKind {
    round,  ///< A quarter-circle strip (Abrunden).
    chamfer ///< A flat cut (Abschrägen).
};

/// How big the rounding or bevel is (mm). A chamfer with `size2` > 0 is cut `size` into the one
/// face and `size2` into the other; 0 means the same on both. A chamfer with `angle` > 0 (degrees,
/// below 90) is cut `size` into the one face at that angle to it; not together with `size2`.
/// A rounding with `endSize` > 0 has a variable radius: `size` at the start of each edge, `endSize`
/// at its end, changing evenly between (the start of an edge is where the body's own order of
/// that edge begins). Only for roundings.
struct BlendSpec {
    BlendKind kind = BlendKind::round;
    double size = 1.0;
    double size2 = 0.0;
    double angle = 0.0;
    double endSize = 0.0;
};

/// A place on a face and the way the face looks out of the body there (unit vector): where the
/// grip for pushing the face stands (AP-2.4a).
struct FaceAnchor {
    Point3d point;
    Point3d way;
};

/// The facts about a flat face that a sketch needs to lie on it (AP-2.1b): where its middle is,
/// where it looks, and along which straight edge a sketch is to be turned.
struct FlatFace {
    Point3d centre; ///< The centre of mass of the face's surface (mm).
    Point3d normal; ///< The way the face looks out of the body (unit vector).
    /// Direction (unit vector, along the face) of the longest straight edge of the face's outer
    /// boundary, sensed so that the face lies to the left of it seen from outside the body. Nothing
    /// when the boundary has no straight edge. Of several equally long edges the first in the
    /// body's own order, so that the answer follows the body when it is moved or turned.
    std::optional<Point3d> longestEdge;
};

/// The kind of a drilled hole (AP-2.7b).
enum class HoleKind { plain, counterbore, countersink, nutTrap };

/// The tool of a hole: its top at z = 0 on the face, `above` mm higher so that it cuts cleanly.
/// The tool is built standing on the origin, axis along +Z, and is then placed by `at` and
/// `up`: the origin of the tool (z = 0, its top edge) sits at `at` on the face, and the tool's
/// Z axis runs along `up`, the face's outward normal, so the tool reaches from `above` the
/// face down into the material (the point (0, 0, -depth) lands at `at - up * depth`).
struct HoleToolSpec {
    HoleKind kind = HoleKind::plain;
    double diameter = 3.4;   // the hole, mm
    double depth = 10.0;     // below z = 0, mm
    double headDiameter = 0; // counterbore or countersink (90°) diameter at the face, mm
    double headDepth = 0;    // counterbore depth, mm
    double nutWidth = 0;     // nut trap: width across flats, mm
    double nutDepth = 0;     // nut trap depth, mm
    double above = 1.0;
    Point3d at{0, 0, 0}; ///< Place of the tool's origin (z = 0, its top edge on the face).
    Point3d up{0, 0, 1}; ///< Direction of the tool's Z axis: the face's outward normal.
};

/// The facts about a round face that a thread needs (AP-2.7e): its axis, its radius, how far it
/// reaches along the axis and whether it is the outside of a pin or the wall of a hole.
struct RoundFace {
    Point3d base;        ///< Point on the axis where the face starts (mm).
    Point3d axis;        ///< Unit vector along the axis, from `base` towards the other end.
    double radius = 0.0; ///< Radius of the face (mm).
    double length = 0.0; ///< Extent of the face along the axis (mm).
    bool outside = true; ///< true: the face looks away from the axis (a pin, a bolt).
    bool full = true;    ///< true: it goes all the way round (false: a rounded edge, a half pipe).
    /// Unit vector square to the axis that turns with the body: angles about `axis` count from it.
    Point3d reference{1.0, 0.0, 0.0};
    double middle = 0.0; ///< Angle of the middle of the face about `axis`, from `reference` (rad).
};

/// Many openings cut into a flat face at once (AP-4.7b). `cells` lie in the plane `frame`, whose
/// normal (u x v) looks out of the body.
struct PerforateSpec {
    SketchFrame frame;
    std::vector<PatternCell> cells;
    /// How deep (mm); 0: through the wall behind the face. The wall ends at the first flat
    /// back parallel to the face; without one each opening goes as deep as the body is there.
    double depth = 0.0;
    std::string prefix;         ///< Put before the names of the new faces.
    std::function<bool()> stop; ///< Asked now and then: true gives up (`kernelFailure`).
};

/// Grooves in the outside of a round face, for a better grip (AP-4.7c).
struct KnurlSpec {
    int count = 40;       ///< Grooves around (for diamonds: in each of the two directions).
    double depth = 0.6;   ///< How deep a groove is (mm); its sides meet at a right angle.
    bool diamond = false; ///< Two crossing sets, each about 30 degrees to the axis, instead of one.
    std::string prefix;   ///< As in `PerforateSpec`.
    std::function<bool()> stop; ///< As in `PerforateSpec`.
};

/// The cutting tool of a metric thread (AP-2.7e), ISO 68-1 profile (60 degrees). It is built in
/// world coordinates along the round face it is meant for: for `outside` a bolt thread whose
/// grooves are cut into a pin of `radius`, else a nut thread cut into the wall of a hole. The
/// `clearance` (mm, radial) is taken off the bolt or added to the nut so that printed parts fit:
/// the bolt shrinks by it all round (crests and flanks), the nut grows by it.
struct ThreadToolSpec {
    Point3d base{0, 0, 0};
    Point3d axis{0, 0, 1};
    double radius = 4.0;    ///< Radius of the round face (mm).
    double length = 10.0;   ///< Threaded length from `base` along `axis` (mm).
    double nominal = 8.0;   ///< Nominal diameter d of the thread (mm).
    double pitch = 1.25;    ///< Pitch P (mm).
    double clearance = 0.2; ///< Radial play for printing (mm), 0 for the exact profile.
    bool outside = true;
};

/// A point a dragged body can catch on (pflege P7), exact from the kernel.
enum class SnapPointKind { corner, circleCentre, edgeMiddle, faceMiddle };
struct SnapPointGal {
    Point3d position;
    SnapPointKind kind = SnapPointKind::corner;
    bool operator==(const SnapPointGal&) const = default;
};

/// One profile of a loft: the region of `curves` that contains `inside`, lying in the plane
/// `frame`.
struct LoftProfile {
    std::vector<SketchCurve> curves;
    Point2d inside;
    SketchFrame frame;
};

/// What features may ask of the geometry kernel (docs/03-architektur.md §4). The core and the
/// feature types only know this interface; the OpenCASCADE implementation is handed in by the
/// application, tests may hand in another one.
///
/// All functions are safe to call from several threads at once and throw `GeometryError` for
/// input the kernel cannot work with or results that fail validation.
class GeometryKernel {
public:
    GeometryKernel() = default;
    GeometryKernel(const GeometryKernel&) = delete;
    GeometryKernel& operator=(const GeometryKernel&) = delete;
    virtual ~GeometryKernel() = default;

    /// Box with the given edge lengths (mm); `corner` has the smallest coordinates.
    /// `cornerRadius` rounds the four vertical edges (0 = sharp, at most half the shorter side).
    /// Faces: bottom, top, front (−Y), back (+Y), left (−X), right (+X), and with rounded
    /// corners cornerFrontLeft, cornerFrontRight, cornerBackLeft, cornerBackRight.
    virtual NamedSolid makeBox(double sizeX, double sizeY, double sizeZ, Point3d corner,
                               double cornerRadius) const = 0;

    /// Cylinder standing on `base` (centre of its bottom), axis +Z.
    /// Faces: bottom, top, side.
    virtual NamedSolid makeCylinder(double radius, double height, Point3d base) const = 0;

    /// One of the other basic shapes (see primitives.h); `base` is the middle of its underside.
    virtual NamedSolid makePrimitive(const PrimitiveSpec& spec, Point3d base) const = 0;

    /// The same body turned by `angles` (degrees, see rotation.h) around `centre`. A pure move:
    /// the faces stay the faces they were and keep their roles (a "top" stays the top, whichever
    /// way it faces now), in the same order. Throws `GeometryError` for angles or a centre that
    /// are not numbers. The default refuses: a kernel that builds bodies must also turn them.
    virtual NamedSolid rotate(const NamedSolid& solid, Point3d centre, const Angles& angles) const {
        (void)solid;
        (void)centre;
        (void)angles;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot turn bodies");
    }

    /// The same body moved by `delta` (mm). A pure move, like `rotate`: the faces stay the faces
    /// they were, with their roles, in the same order. The default refuses.
    virtual NamedSolid translate(const NamedSolid& solid, Point3d delta) const {
        (void)solid;
        (void)delta;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot move bodies");
    }

    /// The same body transformed by `transform` (rotation and translation). A pure move: the faces
    /// stay the faces they were, with their roles, in the same order. Throws GeometryError for
    /// a transform that is not finite. The default refuses.
    virtual NamedSolid transformed(const NamedSolid& solid, const Transform3& transform) const {
        (void)solid;
        (void)transform;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot transform");
    }

    /// Combines `target` with `tools` exactly (no tolerance), then joins faces that lie in one
    /// surface. Faces keep the roles they had in their input; where one input face is cut into
    /// several pieces, the pieces get the role with `#1`, `#2` ... appended (never one name twice).
    /// A face that comes from a tool and now bounds the cut keeps the tool's role. Equal roles
    /// from different inputs that are joined into one face leave the role of the earlier input
    /// (target first). The result is always **one** body (a compound if it falls apart).
    /// `subtract` with tools that miss the target gives the target back unchanged. Throws
    /// `GeometryError` with `emptyResult` if nothing is left. The default refuses.
    /// `fuzzy` (mm, 0 = exact) lets faces that lie closer than that count as one: the way out
    /// for bodies whose faces lie almost on each other, offered to the person, never used unasked.
    virtual NamedSolid boolean(BooleanOp op, const NamedSolid& target,
                               const std::vector<NamedSolid>& tools, double fuzzy) const {
        (void)op;
        (void)target;
        (void)tools;
        (void)fuzzy;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot combine bodies");
    }
    NamedSolid boolean(BooleanOp op, const NamedSolid& target,
                       const std::vector<NamedSolid>& tools) const {
        return boolean(op, target, tools, 0.0);
    }

    /// Rounds or bevels `edges` of `solid`. Edges that run on tangentially are taken along. Faces
    /// keep their roles; each face made along an edge is named `rolePrefix` + "[" + the edge's
    /// name + "]" ("e" + number for an edge without a name), faces at corners get "#corner" and
    /// a number. Throws `GeometryError` with `blendTooLarge` (and the failed result as a preview,
    /// if there is one) when it does not work with that size, `invalidInput` for a size that is
    /// not a positive number or an edge that is not there. The default refuses.
    virtual NamedSolid blendEdges(const NamedSolid& solid, const std::vector<BlendEdge>& edges,
                                  const BlendSpec& spec, const std::string& rolePrefix) const {
        (void)solid;
        (void)edges;
        (void)spec;
        (void)rolePrefix;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot round edges");
    }

    /// The numbers of the edges that are rounded together with `edge`: the ones that run on from
    /// it without a corner (always includes `edge`). The default refuses.
    virtual std::vector<std::uint32_t> tangentChain(const Solid& solid, std::uint32_t edge) const {
        (void)solid;
        (void)edge;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot follow edges");
    }

    /// Moves one face by `distance` (mm) along the way it looks out of the body: positive makes
    /// the body larger there, negative smaller. A flat face moves flat (its neighbours must stand
    /// square on it), the wall of a round hole or pin gets a new radius (a hole's wall looks into
    /// the hole, so positive makes the hole narrower). The face keeps its role; faces that
    /// have to be made are named after it (`role` + "[push]"). Throws `GeometryError`:
    /// `invalidInput` for a distance that is zero or not a number or a radius that would drop to
    /// zero, `kernelFailure` for a face that cannot be moved. The default refuses.
    virtual NamedSolid offsetFace(const NamedSolid& solid, std::uint32_t faceId,
                                  double distance) const {
        (void)solid;
        (void)faceId;
        (void)distance;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot move faces");
    }

    /// Where to put the grip for `offsetFace`: a point on the face (its middle for a flat one, a
    /// point of the wall for a round one) and the way it looks out of the body. Throws
    /// `GeometryError` for a face that `offsetFace` cannot move. The default refuses.
    virtual FaceAnchor faceAnchor(const Solid& solid, std::uint32_t faceId) const {
        (void)solid;
        (void)faceId;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot move faces");
    }

    /// The facts of a flat face (see `FlatFace`). Throws `GeometryError` with `invalidInput` for a
    /// number that is not a face of the body or a face that is not flat. The default refuses.
    virtual FlatFace flatFace(const Solid& solid, std::uint32_t faceId) const {
        (void)solid;
        (void)faceId;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot describe faces");
    }

    /// Removes faces and lets the body heal: the neighbours grow until they meet (a hole closes,
    /// a rounding becomes a sharp edge again). Faces keep their roles; the removed ones are listed
    /// as deleted in the history. Throws `GeometryError`: `invalidInput` for a face that is not
    /// there or a list without faces, `kernelFailure` when the body cannot heal (the kernel's
    /// answer is not used then). The default refuses.
    virtual NamedSolid removeFaces(const NamedSolid& solid,
                                   const std::vector<std::uint32_t>& faceIds) const {
        (void)solid;
        (void)faceIds;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot remove faces");
    }

    /// Moves all of the given faces by `distance`, each as `offsetFace` does (outward: the body
    /// gets larger). Faces keep their roles. Throws what `offsetFace` throws. The default refuses.
    virtual NamedSolid offsetFaces(const NamedSolid& solid,
                                   const std::vector<std::uint32_t>& faceIds,
                                   double distance) const {
        (void)solid;
        (void)faceIds;
        (void)distance;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot move faces");
    }

    /// The tool of a hole (see `HoleToolSpec`), to be subtracted: built standing on the origin,
    /// axis along +Z, going down into the material (z from `above` to `-depth`), then placed by
    /// `at` and `up` on the face. Face roles: `top`,
    /// `bottom`, `wall`, `headWall`, `headFloor` (counterbore), `countersink`, `nutWall[1]` ...
    /// `nutWall[6]`, `nutFloor`. Throws `GeometryError` with `invalidInput` for sizes that do not
    /// fit and for an `up` without a length. The default refuses.
    virtual NamedSolid makeHoleTool(const HoleToolSpec& spec) const {
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot make holes");
    }

    /// The facts of a cylindrical face (see `RoundFace`). Throws `GeometryError` with
    /// `invalidInput` (subject "round") when the face is not there or not a cylinder. The default
    /// refuses.
    virtual RoundFace roundFace(const Solid& solid, std::uint32_t faceId) const {
        (void)solid;
        (void)faceId;
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            "this kernel cannot read round faces");
    }

    /// The boundary of a flat face in the coordinates of `frame`: the outside first, then the
    /// holes, as closed polygons (the last point joins the first) within `deflection` mm. Throws
    /// `GeometryError` with `invalidInput` for a face that is not there or not flat. The default
    /// refuses.
    virtual AreaLoops faceLoops(const Solid& solid, std::uint32_t faceId, const SketchFrame& frame,
                                double deflection) const {
        (void)solid;
        (void)faceId;
        (void)frame;
        (void)deflection;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot read faces");
    }

    /// Raises lettering on a flat or round face or engraves it (see `EmbossSpec`). Faces of the
    /// body keep their roles; letter i (counted without spaces) gets "glyph<i>Top" or, engraved,
    /// "glyph<i>Floor", and "glyph<i>Side<k>"; further pieces of a letter (the dot of an i) are
    /// "glyph<i>p<n>...", n from 2. Throws the errors of `TextSpec`, and `invalidInput` with the
    /// subject "size" (the text sticks out of the face; "maxValue": the largest size that fits),
    /// "outside" (no size fits at this place), "height" (engraved deeper than the wall is thick;
    /// "maxValue": a depth that works; raised in a hole: higher than the hole has room for) or
    /// "textBend" (too tight). The result is always exact. The default refuses.
    virtual NamedSolid emboss(const NamedSolid& solid, std::uint32_t faceId,
                              const EmbossSpec& spec) const {
        (void)solid;
        (void)faceId;
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot emboss");
    }

    /// The largest letter size (mm, at most 1000) with which the text of `spec` fits on the face
    /// at its place, `margin` mm away from the edges; 0 when none does. `anywhere`: at the place
    /// of the face that has the most room. Throws like `emboss`.
    virtual TextRoom textRoom(const Solid& solid, std::uint32_t faceId, const EmbossSpec& spec,
                              double margin, bool anywhere) const {
        (void)solid;
        (void)faceId;
        (void)spec;
        (void)margin;
        (void)anywhere;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot emboss");
    }

    /// The outlines of the lettering of `spec` in the plane of its frame, each piece with its
    /// outside first, letters that lie on each other as one; for a surface that is worked on as a
    /// mesh (AP-4.4d). `area`: the part of the plane it has to stay in. Throws like `emboss`.
    virtual std::vector<AreaLoops> inkOutlines(const AreaLoops& area,
                                               const EmbossSpec& spec) const {
        (void)area;
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot emboss");
    }
    /// `textRoom` for such an area.
    virtual TextRoom textRoomIn(const AreaLoops& area, const EmbossSpec& spec, double margin,
                                bool anywhere) const {
        (void)area;
        (void)spec;
        (void)margin;
        (void)anywhere;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot emboss");
    }

    /// Raises a drawing with a height for each layer on a flat or round face, or cuts it in
    /// (AP-5.9b). Faces of the body keep their roles; those of layer k (from 1) are
    /// "layer<k>/top<n>" or "layer<k>/floor<n>" and "layer<k>/side<n>", the walls round an
    /// engraving "wall<n>". The names depend on neither size nor heights, as long as no two
    /// layers that meet become equally high. Throws `invalidInput` with the subject "size" or
    /// "outside" like `emboss`, and "layer<k>" for a layer that is too deep, or too high in a
    /// hole ("maxValue": what works). The default refuses.
    virtual NamedSolid relief(const NamedSolid& solid, std::uint32_t faceId,
                              const ReliefSpec& spec) const {
        (void)solid;
        (void)faceId;
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel makes no reliefs");
    }
    /// The same as a body of its own that stands on the plane of the frame; its lower side is
    /// "bottom<n>". Parts that do not touch are one body all the same.
    virtual NamedSolid reliefBody(const ReliefSpec& spec) const {
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel makes no reliefs");
    }
    /// Cuts all layers together straight through the wall behind a flat or round face; the heights
    /// are not used. The new faces are "cut<n>/side<k>". The body may fall apart: then it is one
    /// body of several parts. Throws like `relief`.
    virtual NamedSolid cutThrough(const NamedSolid& solid, std::uint32_t faceId,
                                  const ReliefSpec& spec) const {
        (void)solid;
        (void)faceId;
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel makes no reliefs");
    }
    /// The areas of a relief from the lowest height (or least depth) to the farthest, for a surface
    /// that is worked on as a mesh. `area` as in `inkOutlines`.
    virtual std::vector<ReliefStep> reliefSteps(const AreaLoops& area,
                                                const ReliefSpec& spec) const {
        (void)area;
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel makes no reliefs");
    }

    /// How wide the thinnest letter of a text is drawn (mm): twice its area by its outline, so a
    /// good measure for letters made of even strokes. Throws like `emboss`.
    virtual double strokeWidth(const LetteringSpec& spec) const {
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot emboss");
    }

    /// Cuts openings into a body (see `PerforateSpec`). Faces of the body keep their roles; the
    /// new ones are "cell[<name>]/side[<k>]" and, in a blind opening, "cell[<name>]/floor".
    /// An opening may be cut a little (0.05 mm) into what holds the wall from behind.
    /// Throws `GeometryError`: `invalidInput` without cells or for a depth that is not a number
    /// or negative, `kernelFailure` / `invalidResult`. The default refuses.
    virtual NamedSolid perforate(const NamedSolid& solid, const PerforateSpec& spec) const {
        (void)solid;
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot perforate");
    }

    /// Cuts grooves into a round face (see `KnurlSpec`), from one end of it to the other and never
    /// past them. New faces: "groove[<k>]/side[<i>]", and "groove[<k>]/end[<i>]" where a groove
    /// stops at the end of the face. The crests are pieces of the round face.
    /// Throws `GeometryError`: `invalidInput` with subject "round" for a face that is not the full
    /// outside of a cylinder, "depth" for a depth that does not fit (number "maxValue"), "count";
    /// `kernelFailure` / `invalidResult`. The default refuses.
    virtual NamedSolid knurl(const NamedSolid& solid, std::uint32_t faceId,
                             const KnurlSpec& spec) const {
        (void)solid;
        (void)faceId;
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot knurl");
    }

    /// The cutting tool of a thread (see `ThreadToolSpec`), to be subtracted from the body that
    /// carries the round face. It never reaches past the two ends of the threaded length. Face
    /// roles: `flank`, `crest` (the cylinder that takes the clearance), `end`. Throws
    /// `GeometryError` with `invalidInput` for sizes that do not fit. The default refuses.
    virtual NamedSolid makeThreadTool(const ThreadToolSpec& spec) const {
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot make threads");
    }

    /// Turns a flat face by `degrees` around the line through `pivot` along `axis` (both in the
    /// face's plane; a hinge, like an edge of the face). Material is cut where the face dips into
    /// the body and added where it swings out; the walls beside the face stand square on it and
    /// are extended or shortened. The face keeps its role. Positive angles turn right-handed
    /// around `axis`. Throws `GeometryError`: `invalidInput` (subject "pivot") when the line is not
    /// in the face's plane, "distance" for an angle that is zero or not a number, `kernelFailure`
    /// for a face that is not flat or has slanted neighbours. The default refuses.
    virtual NamedSolid tiltFace(const NamedSolid& solid, std::uint32_t faceId, Point3d pivot,
                                Point3d axis, double degrees) const {
        (void)solid;
        (void)faceId;
        (void)pivot;
        (void)axis;
        (void)degrees;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot turn faces");
    }

    /// Makes the body hollow with walls `wall` thick, inside the body or (`outside`) around it. The
    /// faces in `openFaces` are left open (a lid taken off); none gives a closed hollow body with
    /// two shells. Faces of the body keep their roles; the faces of the cavity are named
    /// `rolePrefix` + "[" + the place + "]". A box (with round vertical corners) and a cylinder are
    /// built anew from the formula (a rounding r becomes r - wall); every other body goes through
    /// the kernel's own offset, and its result is believed only when a plausibility check passes
    /// (the kernel can return valid but wrong bodies for this). Throws `GeometryError`:
    /// `invalidInput` with subject "thickness" when the wall is too thick (numbers: "thinnest",
    /// and "maxValue" for the largest that works), "unsure" when the result could not be made sure
    /// of (nothing is returned then), "face" for an open face that cannot be left open. The
    /// default refuses.
    virtual NamedSolid hollow(const NamedSolid& solid, const std::vector<std::uint32_t>& openFaces,
                              double wall, bool outside, const std::string& rolePrefix) const {
        (void)solid;
        (void)openFaces;
        (void)wall;
        (void)outside;
        (void)rolePrefix;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot hollow bodies");
    }

    /// Tilts faces by `degrees` about the neutral plane through `neutralPoint` that stands square
    /// to `pull` (a draft: a mould lets go of the body when pulled along `pull`). Positive angles
    /// make the body narrower along `pull`, away from the neutral plane. Faces keep their roles.
    /// Throws `GeometryError`: `invalidInput` for an angle that is zero or not below 45 degrees
    /// (subject "angle") and a face that cannot be tilted (subject "face"; one that stands square
    /// to the pull cannot), `kernelFailure` / `invalidResult` when the kernel cannot do it. The
    /// default refuses.
    virtual NamedSolid draftFaces(const NamedSolid& solid,
                                  const std::vector<std::uint32_t>& faceIds, Point3d neutralPoint,
                                  Point3d pull, double degrees) const {
        (void)solid;
        (void)faceIds;
        (void)neutralPoint;
        (void)pull;
        (void)degrees;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot draft faces");
    }

    /// A place to cut `solid` for `stretch`: a coordinate along `way` (an axis direction, as for
    /// `stretch`) where the cut crosses nothing but flat faces along the way and round walls around
    /// it (no rounding, no hole across, no step). Of the free stretches the one closest to `near`
    /// wins, the place is its middle. None when `way` is no axis direction or there is no place.
    virtual std::optional<double> plainCut(const Solid& solid, Point3d way, double near) const {
        (void)solid;
        (void)way;
        (void)near;
        return std::nullopt;
    }

    /// Stretches the body: cut at `position` (a coordinate along `way`, a unit vector along x, y
    /// or z), the part beyond it moved by `distance` along `way` (negative: the stretch between
    /// the planes is taken out), the gap filled with the cross-section. Everything else stays
    /// exactly as it is. Faces keep their roles. Throws `GeometryError`: `invalidInput` with
    /// subject "position" when the cut would cross a rounding, a hole or a step (the person
    /// chooses the place), "distance" for zero or a body that would vanish, "face" for a way that
    /// is not an axis. The default refuses.
    virtual NamedSolid stretch(const NamedSolid& solid, Point3d way, double position,
                               double distance) const {
        (void)solid;
        (void)way;
        (void)position;
        (void)distance;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot stretch bodies");
    }

    /// The names of the fonts lettering can use (bundled and installed), sorted. Takes a moment
    /// the first time (the computer's fonts are read): ask from a background thread.
    virtual std::vector<std::string> fontFamilies() const { return {}; }

    /// The styles a font has (always in the order regular, bold, italic, boldItalic); empty if the
    /// font does not exist.
    virtual std::vector<FontStyle> fontStyles(const std::string& family) const {
        (void)family;
        return {};
    }

    /// Reads the bodies of a STEP or IGES file held in memory (AP-2.13). Every solid becomes a
    /// body, an assembly is read flat (`ImportResult::assembly`). Faces are named `face<i>` in
    /// the order of the body's faces. Bodies that fail the validity check are repaired, and
    /// say so (`ImportedBody::repaired`); those that cannot be repaired, and loose faces or
    /// curves, are counted in `skipped`. Loose surfaces that close up into a watertight shell are
    /// sewn into a body (`ImportedBody::joined`). Throws `GeometryError`: `importUnreadable` for
    /// bytes that are not such a file, `importEmpty` when no body is left. The default refuses.
    virtual ImportResult importFile(ImportFormat format, const std::vector<std::uint8_t>& bytes,
                                    const ImportOptions& options) const {
        (void)format;
        (void)bytes;
        (void)options;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot read files");
    }

    /// The bodies as a STEP file (AP214) with names and colours. The default refuses.
    virtual std::string exportStep(const std::vector<ExportBody>& bodies) const {
        (void)bodies;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot write STEP");
    }

    /// The edges of one flat face as a drawing (AP-2.13): seen from outside the body, with the
    /// origin at a corner point of the face's plane and x along the plane's first axis. Lines,
    /// circles and arcs stay exact, other curves become short lines. `faceId` counts like
    /// `NamedFace::faceId`. Throws `GeometryError` with `invalidInput` for a number that is not a
    /// face of the body or a face that is not flat. The default refuses.
    virtual Outline faceOutline(const Solid& solid, std::uint32_t faceId) const {
        (void)solid;
        (void)faceId;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot draw outlines");
    }

    /// The smooth curve through the points of a sketch spline (AP-2.1d): cubic, through every
    /// point exactly. If the last point equals the first the curve is closed and periodic (no
    /// corner at the join). Following points nearer than `kSketchSplineMergeDistance` count as
    /// one. `tolerance` (mm, > 0) is how far the returned chain of lines may stray from the curve.
    /// Two points give a straight curve. Throws `GeometryError`: `invalidInput` for a number that
    /// is not finite, a tolerance that is not positive, fewer than two different points (a closed
    /// curve needs three), `kernelFailure` when the kernel cannot interpolate. The default
    /// refuses.
    virtual SketchSplineCurve sketchSpline(const std::vector<Point2d>& through,
                                           double tolerance) const {
        (void)through;
        (void)tolerance;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot draw splines");
    }

    /// The edge `edgeId` of the body projected perpendicularly onto the plane `frame` (AP-2.1f), to
    /// be taken over into a sketch. Exact: a straight edge gives a line, a circle or arc whose axis
    /// is perpendicular to the plane gives a circle or arc (counter-clockwise as seen on the
    /// plane). An edge that would be a point, or whose projection is no line, circle or arc, is
    /// reported in the status, never approximated. Throws `GeometryError`: `invalidInput` for an
    /// edge the body does not have or a frame that is not usable, `kernelFailure` when the kernel
    /// fails. The default refuses.
    virtual SketchEdgeShape projectEdgeToSketch(const Solid& solid, std::uint32_t edgeId,
                                                const SketchFrame& frame) const {
        (void)solid;
        (void)edgeId;
        (void)frame;
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            "this kernel cannot project edges onto a sketch");
    }

    /// Where the curves of a sketch cross one another (AP-2.1e1), touches included (a line that
    /// only touches a circle, curves that meet at their ends). Entry i of the result belongs to
    /// `curves[i]`: every crossing of it with another curve, sorted by parameter, parameters as
    /// in `SketchCrossing` (all inside the curves as they are drawn: the ends of a line or an arc
    /// are its limits). Crossings nearer than `kSketchCrossingTolerance` are one (the first
    /// counts). Curves on top of each other (parallel lines on one line, equal circles) have no
    /// crossings; a curve does not cross itself. Throws `GeometryError`: `invalidInput` for a
    /// curve that does not have the right points, a number that is not finite, a radius or a
    /// length of zero, `kernelFailure` when the kernel cannot calculate. The default refuses.
    virtual std::vector<std::vector<SketchCrossing>>
    sketchIntersections(const std::vector<SketchCurve>& curves) const {
        (void)curves;
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            "this kernel cannot cross sketch curves");
    }

    /// Where the line or the circle that carries `carrier` (a line goes on without end both ways;
    /// an arc goes on to the whole circle) meets `others`, which count as they are drawn. The
    /// parameters are those of the carrier without limits: a line's distance from its start
    /// (negative behind it), the angle of an arc or circle in [0, 2π) from its start. Used to
    /// extend a line or an arc up to the next curve. Throws like `sketchIntersections`, and
    /// `invalidInput` when `carrier` is a spline. The default refuses.
    virtual std::vector<SketchCrossing>
    sketchCarrierCrossings(const SketchCurve& carrier,
                           const std::vector<SketchCurve>& others) const {
        (void)carrier;
        (void)others;
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            "this kernel cannot cross sketch curves");
    }

    /// All closed areas of a sketch (AP-2.1g): the curves cut each other and a flat area, and every
    /// piece that a closed boundary encloses is a region, overlaps included (two crossing circles
    /// give three). Curves are as in `sketchIntersections`; the caller leaves out helper lines and
    /// points. Open chains enclose nothing. Pieces smaller than `kSketchRegionMinArea` are dropped,
    /// pieces that fail the validity check are counted in `rejected` and left out. Regions come
    /// in a fixed order (by area, then position). Throws `GeometryError`: `invalidInput` for
    /// curves without the right points or a number that is not finite, `kernelFailure` when the
    /// kernel cannot calculate. The default refuses.
    virtual SketchRegionResult sketchRegions(const std::vector<SketchCurve>& curves) const {
        (void)curves;
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            "this kernel cannot find sketch regions");
    }

    /// Pulls the region of the sketch that contains `inside` (a point of the sketch plane, in
    /// sketch coordinates) straight out of the plane `frame` (AP-2.3a). The curves are as in
    /// `sketchRegions`, in sketch coordinates. Faces are named: the start cap "capStart" (in the
    /// sketch plane, or the lower one for symmetric), the end cap "capEnd", and each side
    /// "side[c<i>]" after the index i of the curve it comes from; when one curve gives several
    /// sides (it was cut by other curves) the second and later get ":<k>" (k = 2, 3, ...):
    /// "side[c3]", "side[c3:2]". `taperDegrees` != 0 leans the sides (positive inwards, so the far
    /// cap is smaller) and needs a pull to one side; `throughAll` pulls far enough to pass
    /// completely through the body `spec.through`, `distance` only giving the side. Throws
    /// `GeometryError`: `invalidInput` when no region contains `inside`, the distance is zero or
    /// not finite (with `throughAll` only that it is a number), the taper is not a number or 89
    /// degrees or more, a taper is asked together with `symmetric`, `throughAll` has no body, or
    /// the frame is not two perpendicular unit vectors; `kernelFailure` when the kernel cannot
    /// calculate or the result is not valid. The default refuses.
    virtual NamedSolid extrudeRegion(const std::vector<SketchCurve>& curves, Point2d inside,
                                     const SketchFrame& frame, const ExtrudeSpec& spec) const {
        (void)curves;
        (void)inside;
        (void)frame;
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot extrude");
    }

    /// A cookie cutter (AP-4.5d) that stands on the plane `frame`. Throws `GeometryError`:
    /// `invalidInput` when the sizes do not go together, `kernelFailure` or `invalidResult` when
    /// no sound body comes out. The default refuses.
    virtual NamedSolid cutter(const CutterSpec& spec, const SketchFrame& frame) const {
        (void)spec;
        (void)frame;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel makes no cutters");
    }

    /// Turns the region of the sketch that contains `inside` (a point of the sketch plane, in
    /// sketch coordinates) about an axis that lies in the plane `frame` (AP-2.3c,
    /// "Drehkörper"). The curves are as in `sketchRegions`, in sketch coordinates; the axis is
    /// `spec.axisPoint` and `spec.axisDirection` in sketch coordinates, and the region must lie
    /// entirely on one side of it (touching the axis is allowed). A positive angle turns
    /// right-handed about the axis direction, as `RevolveSpec` documents. Faces are named: each
    /// side "side[c<i>]" after the index i of the curve it comes from (when one curve gives
    /// several sides, the second and later get ":<k>", k = 2, 3, ..., as in `extrudeRegion`); a
    /// turn of less than 360 degrees also gets the caps "capStart" (at angle 0, in the sketch
    /// plane) and "capEnd" (at the full angle). A full turn of 360 degrees has no caps. Throws
    /// `GeometryError`: `invalidInput` when no region contains `inside`, the axis point or
    /// direction is not a number or the direction is zero, the angle is not a number, not
    /// positive or more than 360 degrees, the area crosses the axis, or the frame is not two
    /// perpendicular unit vectors; `kernelFailure` when the kernel cannot calculate or the
    /// result is not valid. The default refuses.
    virtual NamedSolid revolveRegion(const std::vector<SketchCurve>& curves, Point2d inside,
                                     const SketchFrame& frame, const RevolveSpec& spec) const {
        (void)curves;
        (void)inside;
        (void)frame;
        (void)spec;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot revolve");
    }

    /// Sweeps the region of `curves` that contains `inside` (a profile, lying in the plane
    /// `frame`) along `path` (curves of a second sketch on the plane `pathFrame`, a connected
    /// open or closed chain in any order) into a body (AP-2.3, "Entlang Pfad"). Nothing is moved:
    /// the path has to start in the plane of the profile, and not run parallel to it there (for
    /// a closed path, the point of it that lies in the plane of the profile). Corners of the path
    /// are mitred. Faces are named: each side "side[c<i>]" after the curve i of the profile it
    /// comes from (the second and later faces of one curve get ":<k>", k = 2, 3, ...), and
    /// "capStart" and "capEnd" for an open path (a closed path has no caps). Throws
    /// `GeometryError`: `invalidInput` with the subject "region" (no region there), "regionHole"
    /// (one with holes), "pathBroken" (the curves are not one chain), "pathStart" (the path does
    /// not start in the plane of the profile), "pathParallel" (it runs along that plane there),
    /// "pathSelfCross" (the body would cut itself); `kernelFailure` / `invalidResult` when the
    /// kernel cannot calculate or the result is not valid. The default refuses.
    virtual NamedSolid sweepRegion(const std::vector<SketchCurve>& curves, Point2d inside,
                                   const SketchFrame& frame, const std::vector<SketchCurve>& path,
                                   const SketchFrame& pathFrame) const {
        (void)curves;
        (void)inside;
        (void)frame;
        (void)path;
        (void)pathFrame;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot sweep");
    }

    /// Blends between the profiles in the order given into one body (AP-2.3, "Übergang"): the
    /// region of each profile that contains its point `inside`, placed on its frame, joined by
    /// `BRepOffsetAPI_ThruSections`, smoothly or, with `ruled`, by straight faces from profile to
    /// profile. The profiles may have different numbers of edges. Faces are named: each side
    /// "side[c<i>]" after the curve i of the first profile it starts from (the second and later
    /// faces of one curve get ":<k>", k = 2, 3, ...), and "capStart" (first profile) and "capEnd"
    /// (last one). Throws `GeometryError`: `invalidInput` with the subject "loftTooFew" (fewer
    /// than two profiles), "loftSamePlane" (two neighbouring ones in one plane), "region" (no
    /// region there), "regionHole" (one with holes), "loftFailed" (the profiles cannot be joined
    /// into a valid body that does not cut itself); `kernelFailure` / `invalidResult` when the
    /// kernel cannot calculate or name the result. The default refuses.
    virtual NamedSolid loftRegions(const std::vector<LoftProfile>& profiles, bool ruled) const {
        (void)profiles;
        (void)ruled;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot loft");
    }

    /// Measures one element (corner: position; edge: length, radius of a circle or arc; face:
    /// area, radius of a cylinder or sphere) or the shortest distance and the angle between two
    /// (AP-2.11, see `Measurement`). The two may lie on different bodies. Throws `GeometryError`
    /// with `invalidInput` for another count, a number that is not an element of its body or a
    /// body of another kernel. The default refuses.
    virtual Measurement measureElements(const std::vector<ElementRef>& elements) const {
        (void)elements;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot measure");
    }

    /// The cut face of a body along a plane through `planePoint` with the normal `planeNormal`
    /// (AP-2.11a): the exact section, triangulated within `deflection` mm, holes stay holes. The
    /// triangles face the way the normal points. Empty where the plane misses the body or only
    /// touches an outer face. Throws `kernelFailure` when the cut itself fails (empty never means
    /// failure). Throws `GeometryError` with `invalidInput` for a zero or not finite
    /// normal or point, or a tolerance that is not positive. The body is never changed. The
    /// default refuses.
    virtual SectionMesh sectionMesh(const Solid& solid, Point3d planePoint, Point3d planeNormal,
                                    double deflection) const {
        (void)solid;
        (void)planePoint;
        (void)planeNormal;
        (void)deflection;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot cut sections");
    }

    virtual SolidReport measure(const Solid& solid) const = 0;

    /// Only the counts and whether the body is valid; volume, area and box stay 0. What every step
    /// of the recipe is checked with: on free-form faces the numbers take far longer than making
    /// the body. The default asks `measure`.
    virtual SolidReport inspect(const Solid& solid) const { return measure(solid); }

    /// The box round a body (mm), quickly: no volume, no validity check. For deciding how finely
    /// a big body is drawn. The default asks `measure`.
    virtual Bounds bounds(const Solid& solid) const {
        const SolidReport report = measure(solid);
        return {report.boxMin, report.boxMax};
    }

    /// The box round a body (mm), exactly: it touches the body (a turned cylinder, a sphere).
    /// What a body is made larger or smaller about (AP-1.6b2). Slower than `bounds`, faster than
    /// `measure`. The default asks `measure`.
    virtual Bounds exactBounds(const Solid& solid) const {
        const SolidReport report = measure(solid);
        return {report.boxMin, report.boxMax};
    }

    /// The exact points to catch on: every corner, the middle of every edge (also of a bent one:
    /// the point at half its length), the centre of every circle or arc, and the middle of every
    /// flat face (the centre of its area). Duplicates (closer than 1e-9 mm, same kind) appear once.
    /// Empty where a kernel cannot tell.
    virtual std::vector<SnapPointGal> snapPoints(const Solid& /*solid*/) const { return {}; }

    virtual TriangleMesh tessellate(const Solid& solid, const TessellationParams& params) const = 0;

    /// The triangles of a body in full precision, to calculate with (`tessellate` rounds to float
    /// for the screen: faces that lie on each other would come apart). Points on shared edges
    /// are listed once per face and coincide.
    virtual TriangleSoup triangles(const Solid& solid, const TessellationParams& params) const {
        std::vector<std::uint32_t> faces;
        return faceTriangles(solid, params, faces);
    }

    /// Like `triangles`, and tells the 1-based face number of every triangle in `faces`; both come
    /// from one pass, so they always fit together. Not the triangles of `tessellate`: a kernel may
    /// divide more finely here. The default takes them from there.
    virtual TriangleSoup faceTriangles(const Solid& solid, const TessellationParams& params,
                                       std::vector<std::uint32_t>& faces) const {
        TriangleMesh mesh = tessellate(solid, params);
        TriangleSoup soup;
        soup.positions.reserve(mesh.positions.size());
        for (const Point3f& p : mesh.positions) {
            soup.positions.push_back({p.x, p.y, p.z});
        }
        soup.indices = std::move(mesh.indices);
        faces = std::move(mesh.faceIds);
        return soup;
    }

    /// What every face and edge of a body looks like (ADR-0003, the base of persistent
    /// references). Costs about as much as a tessellation of the body's topology: ask only for
    /// bodies a reference points to. The default refuses.
    virtual BodySignatures signatures(const Solid& solid) const {
        (void)solid;
        throw GeometryError(GeometryErrorCode::kernelFailure, "this kernel cannot describe bodies");
    }
};

} // namespace fission::geo
