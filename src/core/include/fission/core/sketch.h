// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// What a sketch is made of (AP-2.1a, ADR-0013): a plane and a list of elements (points, lines,
// circles, arcs, splines) with stable ids, in plane coordinates (u, v) in millimetres. Plain data
// and plain maths: no Qt, no kernel. The step type `sketch` carries a `SketchData`.

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "fission/geo/rotation.h"
#include "fission/geo/sketch_solver.h"
#include "fission/geo/types.h"

namespace fission::core {

/// A position on the sketch plane: u along the plane's first axis, v along its second (mm).
struct SketchPoint {
    double u = 0.0;
    double v = 0.0;

    bool operator==(const SketchPoint&) const = default;
};

/// A plane in space with its own coordinates: a point (the origin) and two perpendicular unit
/// vectors, `uAxis` and `vAxis`. The normal is `uAxis × vAxis`. Plane coordinates (u, v) and world
/// coordinates are never mixed: every crossing goes through `toWorld` and `toPlane`.
class SketchPlane {
public:
    /// The ground plane (u = X, v = Y, normal = Z) through the world origin.
    SketchPlane() = default;
    /// `uAxis` is normalised; `vAxis` is made perpendicular to it and normalised. Two axes that
    /// are zero or parallel give the ground plane's axes (there is no plane to build).
    SketchPlane(const geo::Point3d& origin, const geo::Point3d& uAxis, const geo::Point3d& vAxis);

    const geo::Point3d& origin() const noexcept { return origin_; }
    const geo::Point3d& uAxis() const noexcept { return u_; }
    const geo::Point3d& vAxis() const noexcept { return v_; }
    const geo::Point3d& normal() const noexcept { return n_; }

    /// The place in space of a point of the plane.
    geo::Point3d toWorld(const SketchPoint& point) const noexcept;
    /// The same for a direction (no origin).
    geo::Point3d directionToWorld(const SketchPoint& direction) const noexcept;
    /// The point of the plane nearest to a place in space (it is projected along the normal).
    SketchPoint toPlane(const geo::Point3d& world) const noexcept;
    /// How far a place in space is in front of the plane (along the normal), negative behind.
    double heightOf(const geo::Point3d& world) const noexcept;

    bool operator==(const SketchPlane&) const = default;

private:
    geo::Point3d origin_{0.0, 0.0, 0.0};
    geo::Point3d u_{1.0, 0.0, 0.0};
    geo::Point3d v_{0.0, 1.0, 0.0};
    geo::Point3d n_{0.0, 0.0, 1.0};
};

/// The three planes through the origin of the bed.
enum class BasePlane {
    xy, ///< Seen from above: u = X (right), v = Y (back), normal up.
    xz, ///< Seen from the front: u = X (right), v = Z (up), normal towards the viewer.
    yz  ///< Seen from the right: u = Y, v = Z (up), normal to the right.
};

/// The word of a base plane as stored in the step ("xy", "xz", "yz"), and back.
std::string_view basePlaneWord(BasePlane plane);
std::optional<BasePlane> basePlaneFromWord(std::string_view word);

/// A base plane moved to `origin` and turned by `turn` (degrees about the X, Y, Z axis of the bed,
/// as for bodies, ADR-0010) about that origin.
SketchPlane placedBasePlane(BasePlane plane, const geo::Point3d& origin, const geo::Angles& turn);

/// The plane of a sketch that lies on a flat face (ADR-0013 / AP-2.1 decision 8): the origin is
/// the face's centre; u runs along `longestEdge` (the longest straight edge of the face, if it has
/// one), otherwise along the bed's X axis, or Y when the face looks along X; both are made
/// perpendicular to the normal. v = normal × u, so the normal stays the face's own.
SketchPlane planeOnFace(const geo::Point3d& centre, const geo::Point3d& normal,
                        const std::optional<geo::Point3d>& longestEdge);

enum class SketchElementKind { point, line, circle, arc, spline };

inline constexpr std::size_t sketchElementKindCount = 5;

/// Where a taken-over element comes from (AP-2.1f, ADR-0013 addendum): an edge of a body that the
/// sketch step points to. `input` is the position of the body in the step's inputs, `ref` the
/// position of the reference in the step's slot `edges` (`kSketchEdgeSlot`). Both positions only
/// ever grow: a reference that nobody uses any more stays in its place and is not looked up.
struct SketchLink {
    std::size_t input = 0;
    std::size_t ref = 0;

    bool operator==(const SketchLink&) const = default;
};

/// The slot of the step's references that holds the edges taken over (AP-2.1f).
inline constexpr std::string_view kSketchEdgeSlot = "edges";

/// One thing in a sketch. All geometry is points, so that moving a point is the only way to
/// change an element and one command covers all of them:
///  - point:  `points` = {the point}
///  - line:   {start, end}
///  - circle: {middle, a point on the circle}; the radius is the distance between the two
///  - arc:    {middle, start, end}: from start to end counter-clockwise about the middle; the
///            radius is the distance middle-start, `end` only gives the direction
///  - spline: {the points it goes through, in order} (two or more)
/// An element taken over from a body (a line, circle or arc) has a `link`: its points are worked
/// out from the edge every time the step is calculated, and the person cannot move them.
/// A line, circle or arc with `construction` set is an aid ("Hilfslinie"): drawn dashed, never
/// forms an area.
struct SketchElement {
    std::string id; ///< "P1", "L3", "C2", "A1", "S1": letter of the kind + number (never reused).
    SketchElementKind kind = SketchElementKind::line;
    std::vector<SketchPoint> points;
    bool construction = false;
    std::optional<SketchLink> link; ///< Set for an element that follows an edge of a body.

    SketchElement() = default;
    SketchElement(std::string elementId, SketchElementKind elementKind,
                  std::vector<SketchPoint> elementPoints, bool isConstruction = false,
                  std::optional<SketchLink> elementLink = std::nullopt)
        : id(std::move(elementId)), kind(elementKind), points(std::move(elementPoints)),
          construction(isConstruction), link(elementLink) {}

    bool operator==(const SketchElement&) const = default;
};

/// The letter an id of this kind starts with.
char sketchIdLetter(SketchElementKind kind) noexcept;
/// How many points a kind takes at least, and whether it takes more (only the spline does).
std::size_t sketchMinPoints(SketchElementKind kind) noexcept;
bool sketchTakesMorePoints(SketchElementKind kind) noexcept;
/// The right number of points for the kind, and every coordinate a finite number.
bool sketchPointsUsable(SketchElementKind kind, const std::vector<SketchPoint>& points) noexcept;

/// A rule or measure of the sketch (AP-2.2). Not used yet: the list is empty. The shape is fixed
/// so that files and ids already have their place; a measure's value (a formula) joins as an
/// optional field with AP-2.2.
struct SketchRule {
    std::string id; ///< "R1", ... counted up per sketch, never reused.
    std::string kind;
    std::vector<std::string> elements; ///< Ids of the elements it concerns.

    bool operator==(const SketchRule&) const = default;
};

/// The value of a measure as typed by the person: an expression ("12", "2 * width"). The real
/// `Value` lives in document.h, which includes this file, so this stand-in with the same shape
/// is used here instead.
struct SketchMeasureValue {
    std::string expression;

    bool operator==(const SketchMeasureValue&) const = default;
};

/// A measure of the sketch (Maß): a length, distance, radius, diameter or angle that the solver
/// keeps. Rules and measures share one id counter (`SketchData::lastRuleNumber`, ids "R1", ...).
struct SketchMeasure {
    std::string id;
    std::string kind;                  ///< word of geo::SketchMeasureKind ("length", ...)
    std::vector<std::string> elements; ///< element ids ("L1") or point references ("L1.0")
    SketchMeasureValue value;          ///< as typed (expression), see document.h
    double lastValue = 0.0;            ///< last evaluated value (mm or degrees), start for solving

    bool operator==(const SketchMeasure&) const = default;
};

/// The word of a rule kind as stored in `SketchRule::kind` ("horizontal", ...), and back.
std::string_view sketchRuleKindWord(geo::SketchRuleKind kind);
std::optional<geo::SketchRuleKind> sketchRuleKindFromWord(std::string_view word);

/// The word of a measure kind as stored in `SketchMeasure::kind` ("length", ...), and back.
std::string_view sketchMeasureKindWord(geo::SketchMeasureKind kind);
std::optional<geo::SketchMeasureKind> sketchMeasureKindFromWord(std::string_view word);

/// The content of a `sketch` step beyond its plane (the plane is in the step's values, words and
/// references, see ADR-0013).
/// Radial symmetry of a sketch (AP-4.9, "Kaleidoskop"): what is drawn in the first segment is
/// copied round `centre` into the others. The copies are derived (`kaleidoscopeCopies`), never
/// stored. `n` segments (2 to 32); `mirror` doubles them: every segment is also mirrored at the
/// line through `centre` along the u axis of the sketch (and, turned, at the others).
struct SketchKaleidoscope {
    int n = 6;
    bool mirror = false;
    SketchPoint centre; ///< In plane coordinates; default the origin of the sketch.

    bool operator==(const SketchKaleidoscope&) const = default;
};
inline constexpr int kaleidoscopeMinN = 2;
inline constexpr int kaleidoscopeMaxN = 32;
/// n a whole number from 2 to 32 and a finite centre.
bool kaleidoscopeUsable(const SketchKaleidoscope& value) noexcept;

struct SketchData {
    std::vector<SketchElement> elements;
    /// Set while the kaleidoscope mode is on; absent otherwise (older files have none).
    std::optional<SketchKaleidoscope> kaleidoscope;
    /// The number each kind of id got last, indexed by `SketchElementKind`. Removing an element
    /// never frees its number.
    std::array<int, sketchElementKindCount> lastNumber{};
    std::vector<SketchRule> rules;
    std::vector<SketchMeasure> measures;
    int lastRuleNumber = 0;

    /// The next free id of a kind, counted up ("L1", "L2", ...).
    std::string allocateId(SketchElementKind kind);
    /// The next free id of a rule or measure, counted up ("R1", "R2", ...).
    std::string allocateRuleId();
    const SketchElement* find(std::string_view id) const noexcept;
    SketchElement* find(std::string_view id) noexcept;
    std::optional<std::size_t> indexOf(std::string_view id) const noexcept;

    /// True when ids are letter + number of their kind, none repeats, every number is within the
    /// counter of its kind (so a new id can never repeat one), every element is usable, and the
    /// rules and measures have unique "R" ids within `lastRuleNumber`, references that exist and
    /// (measures only) a known kind word.
    bool consistent() const;

    /// Everything that matters for a calculation, as text: equal text, equal sketch.
    std::string fingerprint() const;

    bool operator==(const SketchData&) const = default;
};

/// True when `ref` names something of the sketch: an element id ("L1"), or one of its points
/// ("L1.0", the point with that index – the solver forms its point ids that way).
bool sketchReferenceExists(const SketchData& data, std::string_view ref) noexcept;

/// The id's number ("L12" -> 12) and kind; nullopt when it is not of that form.
struct ParsedSketchId {
    SketchElementKind kind = SketchElementKind::point;
    int number = 0;
};
std::optional<ParsedSketchId> parseSketchId(std::string_view id) noexcept;

} // namespace fission::core
