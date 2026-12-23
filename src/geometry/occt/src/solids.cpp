// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/occt/solids.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "fission/geo/error.h"

#include "occt_build.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <ElSLib.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <NCollection_IndexedDataMap.hxx>
#include <NCollection_IndexedMap.hxx>
#include <NCollection_List.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>
#include <gp_XY.hxx>
#include <gp_XYZ.hxx>

namespace fission::geo::occt {

namespace {

using AncestorMap = NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>,
                                               TopTools_ShapeMapHasher>;

const TopoDS_Shape& shapeOf(const Solid& solid) {
    const auto* data = dynamic_cast<const OcctSolidData*>(solid.data());
    if (data == nullptr) {
        throw GeometryError(GeometryErrorCode::invalidInput,
                            "the body is empty or was not created by the OpenCASCADE kernel");
    }
    return data->shape();
}

Point3f toFloat(const gp_Pnt& point) {
    return {static_cast<float>(point.X()), static_cast<float>(point.Y()),
            static_cast<float>(point.Z())};
}

Point3f toFloat(const gp_Dir& direction) {
    return {static_cast<float>(direction.X()), static_cast<float>(direction.Y()),
            static_cast<float>(direction.Z())};
}

// Unit normal of a triangle (counter-clockwise corners), used where the surface has none.
Point3f triangleNormal(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c) {
    const gp_Vec ab(a, b);
    const gp_Vec ac(a, c);
    gp_Vec normal = ab.Crossed(ac);
    if (normal.Magnitude() <= 1e-300) {
        return {0.0F, 0.0F, 1.0F};
    }
    normal.Normalize();
    return {static_cast<float>(normal.X()), static_cast<float>(normal.Y()),
            static_cast<float>(normal.Z())};
}

void appendFace(const TopoDS_Face& face, std::uint32_t faceId, TriangleMesh& mesh) {
    TopLoc_Location location;
    const occ::handle<Poly_Triangulation>& triangulation = BRep_Tool::Triangulation(face, location);
    if (triangulation.IsNull() || triangulation->NbTriangles() == 0) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "a face could not be tessellated");
    }

    const bool reversed = face.Orientation() == TopAbs_REVERSED;
    const gp_Trsf transform = location.Transformation();
    const BRepAdaptor_Surface surface(face);
    const bool hasUv = triangulation->HasUVNodes();
    const auto base = static_cast<std::uint32_t>(mesh.positions.size());

    for (int i = 1; i <= triangulation->NbNodes(); ++i) {
        const gp_Pnt point = triangulation->Node(i).Transformed(transform);
        mesh.positions.push_back(toFloat(point));

        // Rounded surfaces: the true surface normal at the node, so the shading is smooth.
        // Flat or degenerate spots use the normal of the first triangle that touches the node
        // (filled in below).
        Point3f normal{0.0F, 0.0F, 0.0F};
        if (hasUv) {
            const gp_Pnt2d uv = triangulation->UVNode(i);
            BRepLProp_SLProps properties(surface, uv.X(), uv.Y(), 1, 1e-7);
            if (properties.IsNormalDefined()) {
                gp_Dir direction = properties.Normal();
                if (reversed) {
                    direction.Reverse();
                }
                normal = toFloat(direction);
            }
        }
        mesh.normals.push_back(normal);
    }

    for (int t = 1; t <= triangulation->NbTriangles(); ++t) {
        int n1 = 0;
        int n2 = 0;
        int n3 = 0;
        triangulation->Triangle(t).Get(n1, n2, n3);
        if (reversed) {
            std::swap(n2, n3); // keep counter-clockwise seen from outside
        }
        const auto a = static_cast<std::uint32_t>(n1 - 1);
        const auto b = static_cast<std::uint32_t>(n2 - 1);
        const auto c = static_cast<std::uint32_t>(n3 - 1);
        mesh.indices.insert(mesh.indices.end(), {base + a, base + b, base + c});
        mesh.faceIds.push_back(faceId);

        // Fill normals that the surface could not provide from the triangle.
        const Point3f flat = triangleNormal(triangulation->Node(n1).Transformed(transform),
                                            triangulation->Node(n2).Transformed(transform),
                                            triangulation->Node(n3).Transformed(transform));
        for (const std::uint32_t index : {base + a, base + b, base + c}) {
            Point3f& normal = mesh.normals[index];
            if (normal.x == 0.0F && normal.y == 0.0F && normal.z == 0.0F) {
                normal = flat;
            }
        }
    }
}

} // namespace

namespace {

// A box whose four vertical edges are rounded: the outline (straight pieces and quarter circles,
// counter-clockwise) pulled up. The radius stays a true radius whatever the sides are (rule 11).
TopoDS_Shape roundedBoxShape(double sizeX, double sizeY, double sizeZ, const Point3d& corner,
                             double radius) {
    const double x0 = corner.x;
    const double y0 = corner.y;
    const double x1 = corner.x + sizeX;
    const double y1 = corner.y + sizeY;
    const double z = corner.z;
    constexpr double kHalfPi = 1.57079632679489661923;
    constexpr double kMinPiece = 1e-9;

    BRepBuilderAPI_MakeWire outline;
    const auto line = [&](double ax, double ay, double bx, double by) {
        if (std::hypot(bx - ax, by - ay) > kMinPiece) {
            outline.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(ax, ay, z), gp_Pnt(bx, by, z)).Edge());
        }
    };
    const auto arc = [&](double cx, double cy, double from) {
        const gp_Circ circle(gp_Ax2(gp_Pnt(cx, cy, z), gp_Dir(0.0, 0.0, 1.0)), radius);
        outline.Add(BRepBuilderAPI_MakeEdge(circle, from, from + kHalfPi).Edge());
    };
    line(x0 + radius, y0, x1 - radius, y0);
    arc(x1 - radius, y0 + radius, -kHalfPi);
    line(x1, y0 + radius, x1, y1 - radius);
    arc(x1 - radius, y1 - radius, 0.0);
    line(x1 - radius, y1, x0 + radius, y1);
    arc(x0 + radius, y1 - radius, kHalfPi);
    line(x0, y1 - radius, x0, y0 + radius);
    arc(x0 + radius, y0 + radius, 2.0 * kHalfPi);

    const TopoDS_Face base = BRepBuilderAPI_MakeFace(outline.Wire(), /*OnlyPlane=*/true).Face();
    return BRepPrimAPI_MakePrism(base, gp_Vec(0.0, 0.0, sizeZ)).Shape();
}

} // namespace

NamedSolid makeNamedBox(double sizeX, double sizeY, double sizeZ, Point3d corner,
                        double cornerRadius) {
    if (!isPositiveFinite(sizeX) || !isPositiveFinite(sizeY) || !isPositiveFinite(sizeZ) ||
        !isFinite(corner)) {
        throw GeometryError(GeometryErrorCode::invalidInput, "box: sizes must be positive numbers");
    }
    if (!std::isfinite(cornerRadius) || cornerRadius < 0.0 ||
        cornerRadius > std::min(sizeX, sizeY) / 2.0 * (1.0 + 1e-12)) {
        throw GeometryError(GeometryErrorCode::invalidInput,
                            "box: the corner radius must be between 0 and half the shorter side");
    }
    try {
        const bool rounded = cornerRadius > 0.0;
        const TopoDS_Shape shape =
            rounded ? roundedBoxShape(sizeX, sizeY, sizeZ, corner, cornerRadius)
                    : BRepPrimAPI_MakeBox(gp_Pnt(corner.x, corner.y, corner.z), sizeX, sizeY, sizeZ)
                          .Shape();

        // The kernel has its own idea of front and left. Ours: looking at the box from the front
        // we look along +Y, so front is -Y, left is -X (as in the view cube).
        const double midX = corner.x + sizeX / 2.0;
        const double midY = corner.y + sizeY / 2.0;
        return nameFaces(shape, "box", [&](const TopoDS_Face& face) -> std::string {
            if (!isFlat(face)) {
                // A rounded corner: named after the quarter of the plan it sits in.
                const gp_Pnt centre = faceCentre(face);
                return std::string("corner") + (centre.Y() < midY ? "Front" : "Back") +
                       (centre.X() < midX ? "Left" : "Right");
            }
            const gp_Dir normal = outwardNormal(face);
            if (normal.Z() > 0.5) {
                return "top";
            }
            if (normal.Z() < -0.5) {
                return "bottom";
            }
            if (normal.Y() > 0.5) {
                return "back";
            }
            if (normal.Y() < -0.5) {
                return "front";
            }
            return normal.X() > 0.5 ? "right" : "left";
        });
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "box: the kernel failed");
    }
}

NamedSolid makeNamedCylinder(double radius, double height, Point3d base) {
    if (!isPositiveFinite(radius) || !isPositiveFinite(height) || !isFinite(base)) {
        throw GeometryError(GeometryErrorCode::invalidInput,
                            "cylinder: radius and height must be positive numbers");
    }
    try {
        const gp_Ax2 axis(gp_Pnt(base.x, base.y, base.z), gp_Dir(0.0, 0.0, 1.0));
        BRepPrimAPI_MakeCylinder maker(axis, radius, height);
        const TopoDS_Shape shape = maker.Shape();

        // The maker does not hand out its faces: tell them apart by what they are. The side is
        // the cylindrical face; of the two flat ones the lower is the bottom.
        return nameFaces(shape, "cylinder", [&](const TopoDS_Face& face) -> std::string {
            if (!isFlat(face)) {
                return "side";
            }
            return faceCentre(face).Z() < base.z + height / 2.0 ? "bottom" : "top";
        });
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "cylinder: the kernel failed");
    }
}

NamedSolid rotateNamed(const NamedSolid& solid, Point3d centre, const Angles& angles) {
    if (!isFinite(centre) || !std::isfinite(angles.x) || !std::isfinite(angles.y) ||
        !std::isfinite(angles.z)) {
        throw GeometryError(GeometryErrorCode::invalidInput, "rotate: not a number");
    }
    if (angles.isZero()) {
        return solid;
    }
    try {
        // About the three axes of the bed through the centre, X first. The copy carries the
        // turned geometry itself (no hidden location), and the faces keep their order.
        const gp_Pnt middle(centre.x, centre.y, centre.z);
        const auto about = [&](const gp_Dir& axis, double degrees) {
            gp_Trsf turn;
            turn.SetRotation(gp_Ax1(middle, axis), degrees / kDegrees);
            return turn;
        };
        gp_Trsf all = about(gp_Dir(0, 0, 1), angles.z);
        all.Multiply(about(gp_Dir(0, 1, 0), angles.y));
        all.Multiply(about(gp_Dir(1, 0, 0), angles.x));
        const TopoDS_Shape turned =
            BRepBuilderAPI_Transform(shapeOf(solid.solid), all, /*Copy=*/true).Shape();
        NamedSolid result;
        result.solid = validated(turned, "rotate");
        result.faces = solid.faces;
        return result;
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "rotate: the kernel failed");
    }
}

NamedSolid translateNamed(const NamedSolid& solid, Point3d delta) {
    if (!isFinite(delta)) {
        throw GeometryError(GeometryErrorCode::invalidInput, "translate: not a number");
    }
    if (delta.x == 0.0 && delta.y == 0.0 && delta.z == 0.0) {
        return solid;
    }
    try {
        gp_Trsf move;
        move.SetTranslation(gp_Vec(delta.x, delta.y, delta.z));
        const TopoDS_Shape moved =
            BRepBuilderAPI_Transform(shapeOf(solid.solid), move, /*Copy=*/true).Shape();
        NamedSolid result;
        result.solid = validated(moved, "translate");
        result.faces = solid.faces;
        return result;
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "translate: the kernel failed");
    }
}

NamedSolid transformNamed(const NamedSolid& solid, const Transform3& transform) {
    // Check for non-finite values in rotation matrix and translation
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (!std::isfinite(transform.r[i][j])) {
                throw GeometryError(GeometryErrorCode::invalidInput, "transform: not a number");
            }
        }
    }
    if (!std::isfinite(transform.t.x) || !std::isfinite(transform.t.y) ||
        !std::isfinite(transform.t.z)) {
        throw GeometryError(GeometryErrorCode::invalidInput, "transform: not a number");
    }
    try {
        // gp_Trsf supports matrices with determinant -1 (reflections), and BRepBuilderAPI_Transform
        // will reverse the orientation accordingly.
        gp_Trsf trsf;
        trsf.SetValues(transform.r[0][0], transform.r[0][1], transform.r[0][2], transform.t.x,
                       transform.r[1][0], transform.r[1][1], transform.r[1][2], transform.t.y,
                       transform.r[2][0], transform.r[2][1], transform.r[2][2], transform.t.z);
        const TopoDS_Shape transformed =
            BRepBuilderAPI_Transform(shapeOf(solid.solid), trsf, /*Copy=*/true).Shape();
        NamedSolid result;
        result.solid = validated(transformed, "transform");
        result.faces = solid.faces;
        return result;
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "transform: the kernel failed");
    }
}

Solid makeBox(double sizeX, double sizeY, double sizeZ, Point3d corner, double cornerRadius) {
    return makeNamedBox(sizeX, sizeY, sizeZ, corner, cornerRadius).solid;
}

Solid makeCylinder(double radius, double height, Point3d base) {
    return makeNamedCylinder(radius, height, base).solid;
}

Bounds bounds(const Solid& solid) {
    Bounds result;
    Bnd_Box box;
    BRepBndLib::Add(shapeOf(solid), box, /*useTriangulation=*/false);
    if (!box.IsVoid()) {
        box.Get(result.min.x, result.min.y, result.min.z, result.max.x, result.max.y, result.max.z);
    }
    return result;
}

Bounds exactBounds(const Solid& solid) {
    Bounds result;
    try {
        Bnd_Box box;
        BRepBndLib::AddOptimal(shapeOf(solid), box, /*useTriangulation=*/false,
                               /*useShapeTolerance=*/false);
        if (!box.IsVoid()) {
            box.Get(result.min.x, result.min.y, result.min.z, result.max.x, result.max.y,
                    result.max.z);
        }
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "exactBounds: the kernel failed");
    }
    return result;
}

std::vector<SnapPointGal> snapPoints(const Solid& solid) {
    std::vector<SnapPointGal> points;
    try {
        const TopoDS_Shape& shape = shapeOf(solid);

        ShapeMap vertices;
        TopExp::MapShapes(shape, TopAbs_VERTEX, vertices);
        for (int i = 1; i <= vertices.Extent(); ++i) {
            const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(vertices(i)));
            points.push_back({{p.X(), p.Y(), p.Z()}, SnapPointKind::corner});
        }

        // The seam of a round face (where a cylinder's side meets itself) is no edge a person
        // sees: its middle would be a point in the middle of nowhere.
        ShapeMap seams;
        for (TopExp_Explorer face(shape, TopAbs_FACE); face.More(); face.Next()) {
            for (TopExp_Explorer edge(face.Current(), TopAbs_EDGE); edge.More(); edge.Next()) {
                if (BRep_Tool::IsClosed(TopoDS::Edge(edge.Current()),
                                        TopoDS::Face(face.Current()))) {
                    seams.Add(edge.Current());
                }
            }
        }
        ShapeMap edges;
        TopExp::MapShapes(shape, TopAbs_EDGE, edges);
        for (int i = 1; i <= edges.Extent(); ++i) {
            const TopoDS_Edge edge = TopoDS::Edge(edges(i));
            if (BRep_Tool::Degenerated(edge) || seams.Contains(edge)) {
                continue;
            }
            const BRepAdaptor_Curve curve(edge);
            // The middle of the edge: the point at half its length, also of a bent one.
            const double length = GCPnts_AbscissaPoint::Length(curve);
            const double u =
                GCPnts_AbscissaPoint(curve, length / 2.0, curve.FirstParameter()).Parameter();
            const gp_Pnt middle = curve.Value(u);
            points.push_back({{middle.X(), middle.Y(), middle.Z()}, SnapPointKind::edgeMiddle});
            if (curve.GetType() == GeomAbs_Circle) {
                const gp_Pnt centre = curve.Circle().Location();
                points.push_back(
                    {{centre.X(), centre.Y(), centre.Z()}, SnapPointKind::circleCentre});
            }
        }

        ShapeMap faces;
        TopExp::MapShapes(shape, TopAbs_FACE, faces);
        for (int i = 1; i <= faces.Extent(); ++i) {
            const TopoDS_Face face = TopoDS::Face(faces(i));
            const BRepAdaptor_Surface surface(face);
            if (surface.GetType() == GeomAbs_Plane) {
                GProp_GProps properties;
                BRepGProp::SurfaceProperties(face, properties);
                const gp_Pnt centre = properties.CentreOfMass();
                points.push_back({{centre.X(), centre.Y(), centre.Z()}, SnapPointKind::faceMiddle});
            }
        }
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "snapPoints: the kernel failed");
    }

    // Duplicates (same kind, closer than 1e-9 mm) appear once.
    std::vector<SnapPointGal> unique;
    for (const SnapPointGal& point : points) {
        const auto duplicate = [&point](const SnapPointGal& other) {
            if (other.kind != point.kind) {
                return false;
            }
            const double dx = other.position.x - point.position.x;
            const double dy = other.position.y - point.position.y;
            const double dz = other.position.z - point.position.z;
            return dx * dx + dy * dy + dz * dz < 1e-18;
        };
        if (std::find_if(unique.begin(), unique.end(), duplicate) == unique.end()) {
            unique.push_back(point);
        }
    }
    return unique;
}

double exactVolume(const Solid& solid) {
    // Unasked, the kernel takes few points on each line: a small circle on a round face then
    // counts a percent wrong, much for what an embossing adds to a large body.
    constexpr double kShare = 1e-7;
    GProp_GProps volume;
    BRepGProp::VolumeProperties(shapeOf(solid), volume, kShare);
    return volume.Mass();
}

SolidReport inspect(const Solid& solid) {
    const TopoDS_Shape& shape = shapeOf(solid);
    SolidReport report;
    try {
        const auto count = [&shape](TopAbs_ShapeEnum type) {
            ShapeMap map;
            TopExp::MapShapes(shape, type, map);
            return map.Extent();
        };
        report.solids = count(TopAbs_SOLID);
        report.shells = count(TopAbs_SHELL);
        report.faces = count(TopAbs_FACE);
        report.edges = count(TopAbs_EDGE);
        report.vertices = count(TopAbs_VERTEX);
        // Several faces at once where there are many: faces with hundreds of edges take long.
        report.valid = BRepCheck_Analyzer(shape, /*GeomControls=*/true,
                                          /*theIsParallel=*/report.faces > 100)
                           .IsValid();
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "inspect: the kernel failed");
    }
    return report;
}

SolidReport measure(const Solid& solid) {
    const TopoDS_Shape& shape = shapeOf(solid);
    SolidReport report = inspect(solid);
    try {
        GProp_GProps volume;
        BRepGProp::VolumeProperties(shape, volume);
        report.volume = volume.Mass();
        GProp_GProps surface;
        BRepGProp::SurfaceProperties(shape, surface);
        report.area = surface.Mass();

        Bnd_Box box;
        BRepBndLib::AddOptimal(shape, box, /*useTriangulation=*/false,
                               /*useShapeTolerance=*/false);
        if (!box.IsVoid()) {
            box.Get(report.boxMin.x, report.boxMin.y, report.boxMin.z, report.boxMax.x,
                    report.boxMax.y, report.boxMax.z);
        }
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "measure: the kernel failed");
    }
    return report;
}

namespace {

// A copy of the body with its triangles. The kernel stores them inside the shape, so the body
// other threads may be reading stays untouched.
TopoDS_Shape meshedCopy(const Solid& solid, const TessellationParams& params) {
    if (!isPositiveFinite(params.chordTolerance) || !isPositiveFinite(params.angleTolerance)) {
        throw GeometryError(GeometryErrorCode::invalidInput,
                            "tessellation: tolerances must be positive numbers");
    }
    TopoDS_Shape shape = BRepBuilderAPI_Copy(shapeOf(solid), /*copyGeom=*/false).Shape();
    BRepMesh_IncrementalMesh mesher(shape, params.chordTolerance, /*isRelative=*/false,
                                    params.angleTolerance, /*isInParallel=*/true);
    if (!mesher.IsDone()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "tessellation failed");
    }
    return shape;
}

// A place near a surface and the place on it right below.
struct Foot {
    gp_Pnt point;
    gp_XY uv;
    double away = 0.0;
};

// The point of the surface under p, which lies close to it near the parameters `uv`.
Foot footOn(const BRepAdaptor_Surface& surface, const gp_XYZ& at, gp_XY uv) {
    const gp_Pnt p(at);
    double u = uv.X();
    double v = uv.Y();
    const auto done = [&](const gp_Pnt& foot) { return Foot{foot, {u, v}, foot.Distance(p)}; };
    // For the plain round shapes there are formulas.
    switch (surface.GetType()) {
    case GeomAbs_Cylinder:
        ElSLib::Parameters(surface.Cylinder(), p, u, v);
        return done(ElSLib::Value(u, v, surface.Cylinder()));
    case GeomAbs_Cone:
        ElSLib::Parameters(surface.Cone(), p, u, v);
        return done(ElSLib::Value(u, v, surface.Cone()));
    case GeomAbs_Sphere:
        ElSLib::Parameters(surface.Sphere(), p, u, v);
        return done(ElSLib::Value(u, v, surface.Sphere()));
    case GeomAbs_Torus:
        ElSLib::Parameters(surface.Torus(), p, u, v);
        return done(ElSLib::Value(u, v, surface.Torus()));
    default:
        break;
    }
    Foot best = done(surface.Value(u, v));
    for (int step = 0; step < 4; ++step) {
        gp_Pnt here;
        gp_Vec alongU;
        gp_Vec alongV;
        surface.D1(u, v, here, alongU, alongV);
        const gp_Vec way(here, p);
        const double uu = alongU.Dot(alongU);
        const double uv2 = alongU.Dot(alongV);
        const double vv = alongV.Dot(alongV);
        const double det = uu * vv - uv2 * uv2;
        if (!(det > 1e-12 * uu * vv)) {
            break; // a pole: there is no way to go along the surface
        }
        const double a = way.Dot(alongU);
        const double b = way.Dot(alongV);
        u = std::clamp(u + (a * vv - b * uv2) / det, surface.FirstUParameter(),
                       surface.LastUParameter());
        v = std::clamp(v + (b * uu - a * uv2) / det, surface.FirstVParameter(),
                       surface.LastVParameter());
        const Foot next = done(surface.Value(u, v));
        if (next.away >= best.away) {
            break;
        }
        best = next;
    }
    return best;
}

// The triangles of one face.
struct FaceMesh {
    std::vector<gp_XYZ> points;
    std::vector<gp_XY> uvs; // places on the surface; empty when the kernel gave none
    std::vector<std::array<int, 3>> triangles;
};

// Divides triangles until none of them is further than `tolerance` from the surface, also in its
// middle. The kernel looks at the sides along the lines of the surface only: on a ball the slanting
// sides lie twice as deep. Sides at the border of the face stay as they are, because the next face
// has the same ones; the kernel made them from the curve of the edge with the same tolerance.
void keepClose(const TopoDS_Face& face, double tolerance, FaceMesh& mesh) {
    const BRepAdaptor_Surface surface(face, /*Restriction=*/false);
    if (surface.GetType() == GeomAbs_Plane || mesh.uvs.empty()) {
        return;
    }
    struct Side {
        int users = 0;
        int middle = -1; // the point it is divided at
    };
    const auto key = [](int a, int b) {
        return static_cast<std::uint64_t>(std::min(a, b)) << 32U |
               static_cast<std::uint64_t>(std::max(a, b));
    };
    const auto foot = [&](std::initializer_list<int> corners) {
        gp_XYZ p(0.0, 0.0, 0.0);
        gp_XY uv(0.0, 0.0);
        for (const int n : corners) {
            p += mesh.points[static_cast<std::size_t>(n)];
            uv += mesh.uvs[static_cast<std::size_t>(n)];
        }
        const auto count = static_cast<double>(corners.size());
        return footOn(surface, p / count, uv / count);
    };
    for (int round = 0; round < 10; ++round) {
        std::unordered_map<std::uint64_t, Side> sides;
        sides.reserve(mesh.triangles.size() * 2);
        for (const std::array<int, 3>& t : mesh.triangles) {
            for (std::size_t k = 0; k < 3; ++k) {
                ++sides[key(t[k], t[(k + 1) % 3])].users;
            }
        }
        bool any = false;
        const auto divide = [&](Side& side, const Foot& at) {
            side.middle = static_cast<int>(mesh.points.size());
            mesh.points.push_back(at.point.XYZ());
            mesh.uvs.push_back(at.uv);
            any = true;
        };
        for (const std::array<int, 3>& t : mesh.triangles) {
            for (std::size_t k = 0; k < 3; ++k) {
                const int a = t[k];
                const int b = t[(k + 1) % 3];
                Side& side = sides[key(a, b)];
                if (side.users == 2 && side.middle < 0 && a < b) {
                    if (const Foot at = foot({a, b}); at.away > tolerance) {
                        divide(side, at);
                    }
                }
            }
        }
        for (const std::array<int, 3>& t : mesh.triangles) {
            Side* longest = nullptr;
            std::array<int, 2> ends{};
            double length = 0.0;
            bool divided = false;
            for (std::size_t k = 0; k < 3; ++k) {
                const int a = t[k];
                const int b = t[(k + 1) % 3];
                Side& side = sides[key(a, b)];
                divided = divided || side.middle >= 0;
                const double far = (mesh.points[static_cast<std::size_t>(a)] -
                                    mesh.points[static_cast<std::size_t>(b)])
                                       .SquareModulus();
                if (side.users == 2 && far > length) {
                    longest = &side;
                    ends = {a, b};
                    length = far;
                }
            }
            // The deepest place is not always the middle: also look half way to each corner.
            if (!divided && longest != nullptr &&
                (foot({t[0], t[1], t[2]}).away > tolerance ||
                 foot({t[0], t[0], t[1], t[2]}).away > tolerance ||
                 foot({t[0], t[1], t[1], t[2]}).away > tolerance ||
                 foot({t[0], t[1], t[2], t[2]}).away > tolerance)) {
                divide(*longest, foot({ends[0], ends[1]}));
            }
        }
        if (!any) {
            return;
        }
        std::vector<std::array<int, 3>> next;
        next.reserve(mesh.triangles.size() * 2);
        for (const std::array<int, 3>& t : mesh.triangles) {
            std::array<int, 3> m{};
            int count = 0;
            for (std::size_t k = 0; k < 3; ++k) {
                m[k] = sides[key(t[k], t[(k + 1) % 3])].middle;
                count += m[k] >= 0 ? 1 : 0;
            }
            if (count == 0) {
                next.push_back(t);
                continue;
            }
            if (count == 3) {
                next.insert(next.end(), {{t[0], m[0], m[2]},
                                         {m[0], t[1], m[1]},
                                         {m[2], m[1], t[2]},
                                         {m[0], m[1], m[2]}});
                continue;
            }
            // Turned so that side 0 is divided and side 2 is not.
            std::size_t first = 0;
            while (m[first] < 0 || m[(first + 2) % 3] >= 0) {
                ++first;
            }
            const int a = t[first];
            const int b = t[(first + 1) % 3];
            const int c = t[(first + 2) % 3];
            const int ab = m[first];
            const int bc = m[(first + 1) % 3];
            if (bc < 0) {
                next.insert(next.end(), {{a, ab, c}, {ab, b, c}});
                continue;
            }
            next.push_back({ab, b, bc});
            const auto far = [&](int p, int q) {
                return (mesh.points[static_cast<std::size_t>(p)] -
                        mesh.points[static_cast<std::size_t>(q)])
                    .SquareModulus();
            };
            if (far(a, bc) <= far(ab, c)) {
                next.insert(next.end(), {{a, ab, bc}, {a, bc, c}});
            } else {
                next.insert(next.end(), {{a, ab, c}, {ab, bc, c}});
            }
        }
        mesh.triangles = std::move(next);
    }
}

} // namespace

TriangleSoup triangles(const Solid& solid, const TessellationParams& params,
                       std::vector<std::uint32_t>* faceIds) {
    TriangleSoup soup;
    if (faceIds != nullptr) {
        faceIds->clear();
    }
    try {
        const TopoDS_Shape shape = meshedCopy(solid, params);
        ShapeMap faces;
        TopExp::MapShapes(shape, TopAbs_FACE, faces);
        for (int i = 1; i <= faces.Extent(); ++i) {
            const TopoDS_Face face = TopoDS::Face(faces(i));
            TopLoc_Location location;
            const occ::handle<Poly_Triangulation>& mesh = BRep_Tool::Triangulation(face, location);
            if (mesh.IsNull() || mesh->NbTriangles() == 0) {
                throw GeometryError(GeometryErrorCode::kernelFailure,
                                    "a face could not be tessellated");
            }
            const gp_Trsf transform = location.Transformation();
            FaceMesh made;
            for (int n = 1; n <= mesh->NbNodes(); ++n) {
                made.points.push_back(mesh->Node(n).Transformed(transform).XYZ());
                if (mesh->HasUVNodes()) {
                    made.uvs.push_back(mesh->UVNode(n).XY());
                }
            }
            for (int t = 1; t <= mesh->NbTriangles(); ++t) {
                std::array<int, 3> n{};
                mesh->Triangle(t).Get(n[0], n[1], n[2]);
                if (face.Orientation() == TopAbs_REVERSED) {
                    std::swap(n[1], n[2]); // keep counter-clockwise seen from outside
                }
                made.triangles.push_back({n[0] - 1, n[1] - 1, n[2] - 1});
            }
            keepClose(face, params.chordTolerance, made);
            const auto base = static_cast<std::uint32_t>(soup.positions.size());
            for (const gp_XYZ& p : made.points) {
                soup.positions.push_back({p.X(), p.Y(), p.Z()});
            }
            for (const std::array<int, 3>& t : made.triangles) {
                for (const int n : t) {
                    soup.indices.push_back(base + static_cast<std::uint32_t>(n));
                }
            }
            if (faceIds != nullptr) {
                faceIds->resize(soup.indices.size() / 3, static_cast<std::uint32_t>(i));
            }
        }
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "tessellation: the kernel failed");
    }
    return soup;
}

namespace {

bool isFreeForm(const TopoDS_Face& face) {
    switch (BRepAdaptor_Surface(face).GetType()) {
    case GeomAbs_Plane:
    case GeomAbs_Cylinder:
    case GeomAbs_Cone:
    case GeomAbs_Sphere:
    case GeomAbs_Torus:
        return false;
    default:
        return true;
    }
}

// Whether free-form faces on both sides of the edge look the same way all along it. `second` is the
// same face as `first` at a seam.
bool isSmooth(const TopoDS_Edge& edge, const TopoDS_Face& first, const TopoDS_Face& second) {
    constexpr int kLooks = 6;
    constexpr double kSameWay = 0.999; // 2.5 degrees
    if (!isFreeForm(first) || !isFreeForm(second)) {
        return false;
    }
    const bool seam = first.IsSame(second);
    const auto normalsOf = [&](const TopoDS_Edge& side, const TopoDS_Face& face) {
        std::vector<gp_Dir> normals;
        double from = 0.0;
        double to = 0.0;
        const auto line = BRep_Tool::CurveOnSurface(side, face, from, to);
        if (line.IsNull()) {
            return normals;
        }
        const BRepAdaptor_Surface surface(face);
        for (int i = 0; i < kLooks; ++i) {
            const gp_Pnt2d at = line->Value(from + (to - from) * (i + 0.5) / kLooks);
            BRepLProp_SLProps look(surface, at.X(), at.Y(), 1, 1e-7);
            if (!look.IsNormalDefined()) {
                return std::vector<gp_Dir>{};
            }
            normals.push_back(face.Orientation() == TopAbs_REVERSED ? look.Normal().Reversed()
                                                                    : look.Normal());
        }
        return normals;
    };
    const auto here = normalsOf(edge, first);
    const auto there = normalsOf(seam ? TopoDS::Edge(edge.Reversed()) : edge, second);
    if (here.size() != kLooks || there.size() != kLooks) {
        return false;
    }
    for (std::size_t i = 0; i < here.size(); ++i) {
        if (here[i].Dot(there[i]) < kSameWay) {
            return false;
        }
    }
    return true;
}

} // namespace

TriangleMesh tessellate(const Solid& solid, const TessellationParams& params) {
    TriangleMesh mesh;
    try {
        const TopoDS_Shape shape = meshedCopy(solid, params);

        ShapeMap faces;
        TopExp::MapShapes(shape, TopAbs_FACE, faces);
        for (int i = 1; i <= faces.Extent(); ++i) {
            appendFace(TopoDS::Face(faces(i)), static_cast<std::uint32_t>(i), mesh);
        }

        ShapeMap corners;
        TopExp::MapShapes(shape, TopAbs_VERTEX, corners);
        for (int i = 1; i <= corners.Extent(); ++i) {
            mesh.corners.push_back({static_cast<std::uint32_t>(i),
                                    toFloat(BRep_Tool::Pnt(TopoDS::Vertex(corners(i))))});
        }

        ShapeMap edges;
        TopExp::MapShapes(shape, TopAbs_EDGE, edges);
        AncestorMap facesOfEdge;
        TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, facesOfEdge);
        for (int i = 1; i <= edges.Extent(); ++i) {
            const TopoDS_Edge edge = TopoDS::Edge(edges(i));
            if (BRep_Tool::Degenerated(edge)) {
                continue;
            }
            const BRepAdaptor_Curve curve(edge);
            const GCPnts_TangentialDeflection points(curve, params.angleTolerance,
                                                     params.chordTolerance);
            EdgePolyline line;
            line.edgeId = static_cast<std::uint32_t>(i);
            // The faces beside the edge. A seam is listed with its one face only: it has it twice.
            int slot = 0;
            for (const TopoDS_Shape& face : facesOfEdge.FindFromKey(edge)) {
                if (slot < 2) {
                    line.faces[static_cast<std::size_t>(slot++)] =
                        static_cast<std::uint32_t>(faces.FindIndex(face));
                }
            }
            if (slot == 1) {
                line.faces[1] = line.faces[0];
            }
            line.smooth =
                slot > 0 && isSmooth(edge, TopoDS::Face(faces(static_cast<int>(line.faces[0]))),
                                     TopoDS::Face(faces(static_cast<int>(line.faces[1]))));
            TopoDS_Vertex first;
            TopoDS_Vertex last;
            TopExp::Vertices(edge, first, last);
            if (!first.IsNull()) {
                line.corners[0] = static_cast<std::uint32_t>(corners.FindIndex(first));
            }
            if (!last.IsNull()) {
                line.corners[1] = static_cast<std::uint32_t>(corners.FindIndex(last));
            }
            for (int p = 1; p <= points.NbPoints(); ++p) {
                line.points.push_back(toFloat(points.Value(p)));
            }
            mesh.edges.push_back(std::move(line));
        }
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "tessellation: the kernel failed");
    }
    return mesh;
}

} // namespace fission::geo::occt
