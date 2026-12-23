// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "fission/geo/kernel.h"
#include "fission/geo/mesh.h"
#include "fission/geo/occt/fonts.h"
#include "fission/geo/pattern.h"
#include "fission/geo/primitives.h"
#include "fission/geo/rotation.h"
#include "fission/geo/solid.h"
#include "fission/geo/types.h"

namespace fission::geo::occt {

/// Box with the given edge lengths (mm); `corner` is the corner with the smallest coordinates.
/// Throws GeometryError for sizes that are not positive finite numbers or an invalid result.
/// `cornerRadius` rounds the four vertical edges (0 = sharp).
Solid makeBox(double sizeX, double sizeY, double sizeZ, Point3d corner = {},
              double cornerRadius = 0.0);

/// Cylinder standing on the plane z = base.z, axis along +Z, `base` is the centre of its bottom.
Solid makeCylinder(double radius, double height, Point3d base = {});

/// Like `makeBox`, with the role of every face (see `GeometryKernel::makeBox`).
NamedSolid makeNamedBox(double sizeX, double sizeY, double sizeZ, Point3d corner = {},
                        double cornerRadius = 0.0);

/// The basic shapes of `fission/geo/primitives.h`, with the role of every face.
/// Throws GeometryError for sizes that are not usable or an invalid result.
NamedSolid makeNamedPrimitive(const PrimitiveSpec& spec, Point3d base = {},
                              const FontBook& fonts = {});

/// Lettering with the fonts of `fonts` (see `TextSpec`).
NamedSolid makeNamedText(const TextSpec& spec, Point3d base, const FontBook& fonts);

/// Like `makeCylinder`, with the role of every face (bottom, top, side).
NamedSolid makeNamedCylinder(double radius, double height, Point3d base = {});

/// The body turned by `angles` around `centre` (see `GeometryKernel::rotate`): same faces in the
/// same order with the same roles. Throws GeometryError for values that are not numbers.
NamedSolid rotateNamed(const NamedSolid& solid, Point3d centre, const Angles& angles);

/// The body moved by `delta` (see `GeometryKernel::translate`).
NamedSolid translateNamed(const NamedSolid& solid, Point3d delta);

/// The body transformed by `transform` (see `GeometryKernel::transformed`). Throws GeometryError.
NamedSolid transformNamed(const NamedSolid& solid, const Transform3& transform);

/// Combines bodies (see `GeometryKernel::boolean`). Throws GeometryError.
NamedSolid booleanNamed(BooleanOp op, const NamedSolid& target,
                        const std::vector<NamedSolid>& tools, double fuzzy = 0.0);

/// `booleanNamed` with `subtract` for many tools that do not touch each other: faces are not
/// joined afterwards (nothing could be), and `stop` is asked now and then (true: gives up).
NamedSolid subtractMany(const NamedSolid& target, const std::vector<NamedSolid>& tools,
                        const std::function<bool()>& stop);

/// See `GeometryKernel::faceLoops`, `perforate` and `knurl`. Throw GeometryError.
AreaLoops faceLoopsOf(const Solid& solid, std::uint32_t faceId, const SketchFrame& frame,
                      double deflection);
NamedSolid embossNamed(const NamedSolid& solid, std::uint32_t faceId, const EmbossSpec& spec,
                       const FontBook& fonts);
double strokeWidthOf(const LetteringSpec& spec, const FontBook& fonts);
std::vector<AreaLoops> inkOutlinesIn(const AreaLoops& area, const EmbossSpec& spec,
                                     const FontBook& fonts);
TextRoom textRoomInArea(const AreaLoops& area, const EmbossSpec& spec, double margin, bool anywhere,
                        const FontBook& fonts);
TextRoom textRoomOn(const Solid& solid, std::uint32_t faceId, const EmbossSpec& spec, double margin,
                    bool anywhere, const FontBook& fonts);
/// See `GeometryKernel::relief`, `reliefBody`, `cutThrough` and `reliefSteps`.
NamedSolid reliefNamed(const NamedSolid& solid, std::uint32_t faceId, const ReliefSpec& spec);
NamedSolid reliefBodyNamed(const ReliefSpec& spec);
NamedSolid cutThroughNamed(const NamedSolid& solid, std::uint32_t faceId, const ReliefSpec& spec);
std::vector<ReliefStep> reliefStepsIn(const AreaLoops& area, const ReliefSpec& spec);
NamedSolid perforateNamed(const NamedSolid& solid, const PerforateSpec& spec);
NamedSolid knurlNamed(const NamedSolid& solid, std::uint32_t faceId, const KnurlSpec& spec);

/// Rounds or bevels edges (see `GeometryKernel::blendEdges`). Throws GeometryError.
NamedSolid blendEdgesNamed(const NamedSolid& solid, const std::vector<BlendEdge>& edges,
                           const BlendSpec& spec, const std::string& rolePrefix);

/// Moves a face along its normal (see `GeometryKernel::offsetFace`). Throws GeometryError.
NamedSolid offsetFaceNamed(const NamedSolid& solid, std::uint32_t faceId, double distance);

/// Where the grip of a face stands (see `GeometryKernel::faceAnchor`). Throws GeometryError.
FaceAnchor faceAnchorOf(const Solid& solid, std::uint32_t faceId);

/// The facts of a flat face (see `GeometryKernel::flatFace`). Throws GeometryError.
FlatFace flatFaceOf(const Solid& solid, std::uint32_t faceId);

/// Removes faces and heals the body (see `GeometryKernel::removeFaces`). Throws GeometryError.
NamedSolid removeFacesNamed(const NamedSolid& solid, const std::vector<std::uint32_t>& faceIds);

/// Moves several faces (see `GeometryKernel::offsetFaces`). Throws GeometryError.
NamedSolid offsetFacesNamed(const NamedSolid& solid, const std::vector<std::uint32_t>& faceIds,
                            double distance);

/// The cutting tool of a hole (see `GeometryKernel::makeHoleTool`). Throws GeometryError.
NamedSolid makeHoleToolNamed(const HoleToolSpec& spec);

/// The facts of a round face (see `GeometryKernel::roundFace`). Throws GeometryError.
RoundFace roundFaceOf(const Solid& solid, std::uint32_t faceId);

/// The cutting tool of a thread (see `GeometryKernel::makeThreadTool`). Throws GeometryError.
NamedSolid makeThreadToolNamed(const ThreadToolSpec& spec);

/// Turns a flat face about a hinge line (see `GeometryKernel::tiltFace`). Throws GeometryError.
NamedSolid tiltFaceNamed(const NamedSolid& solid, std::uint32_t faceId, Point3d pivot, Point3d axis,
                         double degrees);

/// Hollows a body (see `GeometryKernel::hollow`). Throws GeometryError.
NamedSolid hollowNamed(const NamedSolid& solid, const std::vector<std::uint32_t>& openFaces,
                       double wall, bool outside, const std::string& rolePrefix);

/// Drafts faces (see `GeometryKernel::draftFaces`). Throws GeometryError.
NamedSolid draftFacesNamed(const NamedSolid& solid, const std::vector<std::uint32_t>& faceIds,
                           Point3d neutralPoint, Point3d pull, double degrees);

/// A place to cut for stretching (see `GeometryKernel::plainCut`).
std::optional<double> plainCutOf(const Solid& solid, Point3d way, double near);

/// Stretches a body (see `GeometryKernel::stretch`). Throws GeometryError.
NamedSolid stretchNamed(const NamedSolid& solid, Point3d way, double position, double distance);

/// The edges rounded together with `edge` (see `GeometryKernel::tangentChain`).
std::vector<std::uint32_t> tangentChainOf(const Solid& solid, std::uint32_t edge);

/// Volume, area, bounding box, topology counts and validity of a body.
SolidReport measure(const Solid& solid);
/// The volume as exact as the kernel can: for telling what a small change to a large body did.
double exactVolume(const Solid& solid);
/// The counts and the validity alone.
SolidReport inspect(const Solid& solid);

/// The box round a body, from its geometry (no mesh needed).
Bounds bounds(const Solid& solid);
/// The box that touches the body (see `GeometryKernel::exactBounds`).
Bounds exactBounds(const Solid& solid);

/// See GeometryKernel::snapPoints.
std::vector<SnapPointGal> snapPoints(const Solid& solid);

/// What every face and edge of the body looks like (see `GeometryKernel::signatures`).
BodySignatures signatures(const Solid& solid);

/// Tessellation for display. Throws GeometryError if the kernel cannot mesh the body.
TriangleMesh tessellate(const Solid& solid, const TessellationParams& params = {});

/// The triangles alone, in full precision (see `GeometryKernel::triangles`).
/// `faceIds`, when asked for, gets the 1-based face number of every triangle.
TriangleSoup triangles(const Solid& solid, const TessellationParams& params = {},
                       std::vector<std::uint32_t>* faceIds = nullptr);

} // namespace fission::geo::occt
