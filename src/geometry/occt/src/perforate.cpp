// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Many openings cut into a flat face at once (AP-4.7b): the boundary of the face for the pattern,
// how thick the wall behind it is, and one prism for every opening.

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"

#include "occt_build.h"
#include "shell_edit.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <NCollection_List.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Torus.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

// The tools stick out this much where they leave the material: a clean cut without faces lying on
// each other.
constexpr double kStickOut = 0.05;

[[noreturn]] void refuse(const char* why) {
    throw GeometryError(GeometryErrorCode::invalidInput, std::string("perforate: ") + why);
}

const TopoDS_Shape& shapeOf(const Solid& solid) {
    const auto* data = dynamic_cast<const OcctSolidData*>(solid.data());
    if (data == nullptr) {
        refuse("a body is empty or was not created by this kernel");
    }
    return data->shape();
}

// The frame as the kernel's vectors.
struct Plane {
    explicit Plane(const SketchFrame& frame)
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
    Point2d flat(const gp_Pnt& p) const {
        const gp_Vec way(origin, p);
        return {way.Dot(u), way.Dot(v)};
    }

    gp_Pnt origin;
    gp_Vec u;
    gp_Vec v;
    gp_Vec normal;
};

std::vector<Point2d> loopOf(const TopoDS_Wire& wire, const TopoDS_Face& face, const Plane& plane,
                            double deflection) {
    std::vector<Point2d> loop;
    for (BRepTools_WireExplorer it(wire, face); it.More(); it.Next()) {
        const TopoDS_Edge& edge = it.Current();
        const BRepAdaptor_Curve curve(edge);
        const GCPnts_QuasiUniformDeflection sampler(curve, deflection);
        if (!sampler.IsDone() || sampler.NbPoints() < 2) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "faceLoops: an edge has no way");
        }
        std::vector<Point2d> points;
        for (int i = 1; i <= sampler.NbPoints(); ++i) {
            points.push_back(plane.flat(sampler.Value(i)));
        }
        if (it.Orientation() == TopAbs_REVERSED) {
            std::ranges::reverse(points);
        }
        loop.insert(loop.end(), points.begin(), points.end() - 1); // the end starts the next edge
    }
    return loop;
}

// The opening on the plane, as true lines and arcs.
TopoDS_Face flatTool(const PatternCell& cell, const Plane& plane) {
    const gp_Dir normal(plane.normal);
    std::vector<TopoDS_Edge> edges;
    BRepBuilderAPI_MakeWire wire;
    const std::size_t count = cell.core.size();
    if (count == 0 || !(cell.radius > 0.0)) {
        refuse("an opening without a size");
    }
    if (count == 1) {
        const gp_Circ circle(gp_Ax2(plane.at(cell.core.front()), normal, gp_Dir(plane.u)),
                             cell.radius);
        edges.push_back(BRepBuilderAPI_MakeEdge(circle).Edge());
    } else {
        // Side i runs from corner i to corner i + 1, moved out by the radius; the arc about a
        // corner joins the side that comes in with the one that goes out.
        struct Side {
            TopoDS_Vertex from;
            TopoDS_Vertex to;
        };
        std::vector<Side> sides;
        for (std::size_t i = 0; i < count; ++i) {
            const Point2d a = cell.core[i];
            const Point2d b = cell.core[(i + 1) % count];
            const double length = std::hypot(b.x - a.x, b.y - a.y);
            const Point2d out{(b.y - a.y) / length * cell.radius,
                              -(b.x - a.x) / length * cell.radius};
            sides.push_back(
                {BRepBuilderAPI_MakeVertex(plane.at({a.x + out.x, a.y + out.y})).Vertex(),
                 BRepBuilderAPI_MakeVertex(plane.at({b.x + out.x, b.y + out.y})).Vertex()});
        }
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t next = (i + 1) % count;
            const gp_Circ circle(gp_Ax2(plane.at(cell.core[next]), normal, gp_Dir(plane.u)),
                                 cell.radius);
            edges.push_back(BRepBuilderAPI_MakeEdge(sides[i].from, sides[i].to).Edge());
            edges.push_back(BRepBuilderAPI_MakeEdge(circle, sides[i].to, sides[next].from).Edge());
        }
    }
    for (const TopoDS_Edge& edge : edges) {
        wire.Add(edge);
    }
    if (!wire.IsDone()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "perforate: an outline is open");
    }
    return BRepBuilderAPI_MakeFace(gp_Pln(plane.origin, normal), wire.Wire(), true).Face();
}

struct Prism {
    TopoDS_Shape shape;
    TopoDS_Face lid;
    TopoDS_Face floor;
    std::vector<TopoDS_Face> sides;
};

// The prism of an opening from `above` over the plane to `below` under it.
Prism prismOf(const PatternCell& cell, const Plane& plane, double above, double below) {
    Plane lifted = plane;
    lifted.origin.Translate(plane.normal * above);
    const TopoDS_Face base = flatTool(cell, lifted);
    BRepPrimAPI_MakePrism sweep(base, plane.normal * -(above + below));
    Prism prism;
    prism.shape = sweep.Shape();
    // The faces as the prism holds them: they look out of it.
    ShapeMap sides;
    for (TopExp_Explorer it(base, TopAbs_EDGE); it.More(); it.Next()) {
        for (const TopoDS_Shape& side : sweep.Generated(it.Current())) {
            sides.Add(side);
        }
    }
    prism.sides.resize(static_cast<std::size_t>(sides.Extent()));
    for (TopExp_Explorer it(prism.shape, TopAbs_FACE); it.More(); it.Next()) {
        const TopoDS_Face face = TopoDS::Face(it.Current());
        if (const int side = sides.FindIndex(face); side > 0) {
            prism.sides[static_cast<std::size_t>(side - 1)] = face;
        } else if (face.IsSame(sweep.FirstShape())) {
            prism.lid = face;
        } else {
            prism.floor = face;
        }
    }
    return prism;
}

std::string sideName(const std::string& cell, std::size_t index) {
    return cell + "/side[" + std::to_string(index + 1) + "]";
}

NamedSolid namedTool(const Prism& prism, const std::string& cell) {
    std::vector<std::pair<std::string, TopoDS_Shape>> roles{{cell + "/lid", prism.lid},
                                                            {cell + "/floor", prism.floor}};
    for (std::size_t i = 0; i < prism.sides.size(); ++i) {
        roles.emplace_back(sideName(cell, i), prism.sides[i]);
    }
    return withRoles(prism.shape, "perforate", roles);
}

// Where a line from the plane into the body leaves the material, and where it enters it again.
struct Way {
    double out = 0.0;
    double again = std::numeric_limits<double>::max();
    bool flatBack = false; // it leaves through a flat face parallel to the plane
};

std::optional<Way> wayThrough(IntCurvesFace_ShapeIntersector& body, const Plane& plane,
                              Point2d at) {
    body.Perform(gp_Lin(plane.at(at), gp_Dir(plane.normal.Reversed())), 1e-6,
                 std::numeric_limits<double>::max());
    if (!body.IsDone() || body.NbPnt() == 0) {
        return std::nullopt;
    }
    std::vector<std::pair<double, int>> hits;
    for (int i = 1; i <= body.NbPnt(); ++i) {
        hits.emplace_back(body.WParameter(i), i);
    }
    std::ranges::sort(hits);
    Way way;
    way.out = hits.front().first;
    const TopoDS_Face& back = body.Face(hits.front().second);
    way.flatBack = isFlat(back) && outwardNormal(back).IsOpposite(gp_Dir(plane.normal), 1e-6);
    for (const auto& [distance, index] : hits) {
        if (distance > way.out + 1e-6) {
            way.again = distance;
            break;
        }
    }
    return way;
}

std::vector<Point2d> samplesOf(const PatternCell& cell) {
    Point2d middle;
    for (const Point2d& p : cell.core) {
        middle.x += p.x / static_cast<double>(cell.core.size());
        middle.y += p.y / static_cast<double>(cell.core.size());
    }
    std::vector<Point2d> samples{middle};
    for (const Point2d& p : cell.core) {
        const double way = std::hypot(p.x - middle.x, p.y - middle.y);
        const double more = way > 0.0 ? 1.0 + cell.radius / way : 1.0;
        samples.push_back({middle.x + (p.x - middle.x) * more, middle.y + (p.y - middle.y) * more});
    }
    if (cell.core.size() == 1) {
        for (const Point2d& way : {Point2d{1, 0}, Point2d{0, 1}, Point2d{-1, 0}, Point2d{0, -1}}) {
            samples.push_back({middle.x + way.x * cell.radius, middle.y + way.y * cell.radius});
        }
    }
    return samples;
}

// How deep an opening goes: to the back of the wall, and how far the tool may stick out there.
struct Depth {
    double wall = 0.0;
    double room = 0.0;
};

std::vector<Depth> wallDepths(const TopoDS_Shape& shape, const Plane& plane,
                              const PerforateSpec& spec) {
    IntCurvesFace_ShapeIntersector body;
    body.Load(shape, 1e-7);
    std::vector<std::vector<Way>> ways;
    double wall = std::numeric_limits<double>::max();
    for (const PatternCell& cell : spec.cells) {
        if (spec.stop && spec.stop()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "perforate: asked to stop");
        }
        std::vector<Way>& here = ways.emplace_back();
        for (const Point2d& at : samplesOf(cell)) {
            if (const auto way = wayThrough(body, plane, at)) {
                here.push_back(*way);
                if (way->flatBack) {
                    wall = std::min(wall, way->out);
                }
            }
        }
    }
    const bool even = wall < std::numeric_limits<double>::max();
    std::vector<Depth> depths;
    for (const std::vector<Way>& here : ways) {
        if (here.empty()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "perforate: no wall behind");
        }
        double depth = even ? wall : 0.0;
        for (const Way& way : here) {
            depth = even ? depth : std::max(depth, way.out);
        }
        double room = kStickOut;
        for (const Way& way : here) {
            for (const double next : {way.out, way.again}) {
                if (next > depth + 1e-6) {
                    room = std::min(room, 0.5 * (next - depth));
                }
            }
        }
        depths.push_back({depth, room});
    }
    return depths;
}

constexpr double kClear = 0.02; // mm: nearer than this to something else is left to the kernel

// Tells where an opening touches nothing but the front face and, going through, one flat face at
// the back. Such an opening needs no boolean operation: its outline is a hole in both faces.
class Surroundings {
public:
    Surroundings(const TopoDS_Shape& shape, const Plane& plane) : plane_(plane) {
        TopExp::MapShapes(shape, TopAbs_FACE, faces_);
        gp_Trsf flat; // into the coordinates of the plane
        flat.SetTransformation(gp_Ax3(plane.origin, gp_Dir(plane.normal), gp_Dir(plane.u)));
        for (int i = 1; i <= faces_.Extent(); ++i) {
            const TopoDS_Face face = TopoDS::Face(faces_(i));
            Thing thing;
            thing.number = i;
            BRepBndLib::Add(face.Moved(TopLoc_Location(flat)), thing.box, false);
            describe(face, thing);
            things_.push_back(std::move(thing));
        }
    }

    TopoDS_Face face(int number) const { return TopoDS::Face(faces_(number)); }

    /// The front face the opening lies in, and the face it comes out of (0 without `through`).
    std::optional<std::pair<int, int>> placeOf(const PatternCell& cell, double depth,
                                               bool through) const {
        const int front = holding(cell, 0.0, true);
        const int back = through ? holding(cell, -depth, false) : 0;
        if (front == 0 || (through && back == 0)) {
            return std::nullopt;
        }
        for (const Thing& thing : things_) {
            if (thing.number != front && thing.number != back && inTheWay(thing, cell, depth)) {
                return std::nullopt;
            }
        }
        return std::pair{front, back};
    }

private:
    struct Thing {
        int number = 0;
        Bnd_Box box;           // in the coordinates of the plane
        bool parallel = false; // a flat face parallel to the plane, at `height`
        bool up = false;       // ... that looks the way the plane does
        double height = 0.0;
        AreaLoops
            loops; // its boundary (parallel), or what is seen of it along the normal (upright)
        bool upright = false; // straight along the normal: seen from there it is only its edges
        bool round = false;   // turned about an axis along the normal, between two radii
        Point2d axis;
        double least = 0.0;
        double most = 0.0;
    };

    void describe(const TopoDS_Face& face, Thing& thing) const {
        const BRepAdaptor_Surface surface(face);
        const gp_Dir normal(plane_.normal);
        constexpr double kSame = 1e-9;
        const auto about = [&](const gp_Ax1& axis) {
            thing.axis = plane_.flat(axis.Location());
            return axis.Direction().IsParallel(normal, kSame);
        };
        switch (surface.GetType()) {
        case GeomAbs_Plane: {
            const gp_Pln flat = surface.Plane();
            if (flat.Axis().Direction().IsParallel(normal, kSame)) {
                thing.parallel = true;
                thing.up = !outwardNormal(face).IsOpposite(normal, kSame);
                thing.height = gp_Vec(plane_.origin, flat.Location()).Dot(plane_.normal);
            } else {
                thing.upright = flat.Axis().Direction().IsNormal(normal, kSame);
            }
            break;
        }
        case GeomAbs_Cylinder:
            thing.upright = about(surface.Cylinder().Axis());
            break;
        case GeomAbs_Cone:
            thing.round = about(surface.Cone().Axis());
            break;
        case GeomAbs_Torus:
            thing.round = about(surface.Torus().Axis());
            break;
        default:
            break;
        }
        if (thing.parallel || thing.upright || thing.round) {
            for (TopExp_Explorer it(face, TopAbs_WIRE); it.More(); it.Next()) {
                thing.loops.push_back(loopOf(TopoDS::Wire(it.Current()), face, plane_, 0.005));
            }
        }
        if (thing.round) {
            thing.least = std::numeric_limits<double>::max();
            for (const std::vector<Point2d>& loop : thing.loops) {
                for (const Point2d& p : loop) {
                    const double r = std::hypot(p.x - thing.axis.x, p.y - thing.axis.y);
                    thing.least = std::min(thing.least, r);
                    thing.most = std::max(thing.most, r);
                }
            }
            if (surface.GetType() == GeomAbs_Torus) { // it may bulge beyond its edges
                const gp_Torus ring = surface.Torus();
                thing.least = std::min(thing.least, ring.MajorRadius() - ring.MinorRadius());
                thing.most = std::max(thing.most, ring.MajorRadius() + ring.MinorRadius());
            }
        }
    }

    int holding(const PatternCell& cell, double height, bool up) const {
        for (const Thing& thing : things_) {
            if (thing.parallel && thing.up == up && std::abs(thing.height - height) < 1e-7 &&
                insideArea(thing.loops, cell.core.front()) &&
                webToEdge(cell, thing.loops) > kClear) {
                return thing.number;
            }
        }
        return 0;
    }

    static bool inTheWay(const Thing& thing, const PatternCell& cell, double depth) {
        if (thing.box.IsVoid()) {
            return false;
        }
        Bnd_Box space;
        for (const Point2d& p : cell.core) {
            space.Add(gp_Pnt(p.x - cell.radius, p.y - cell.radius, -depth));
            space.Add(gp_Pnt(p.x + cell.radius, p.y + cell.radius, 0.0));
        }
        space.Enlarge(kClear);
        if (thing.box.IsOut(space)) {
            return false;
        }
        if (thing.parallel) {
            return thing.height > -depth - kClear && thing.height < kClear &&
                   (webToEdge(cell, thing.loops) < kClear ||
                    insideArea(thing.loops, cell.core.front()));
        }
        if (thing.upright) {
            return webToEdge(cell, thing.loops) < kClear;
        }
        if (thing.round) {
            const PatternCell axis{"", {thing.axis}, 0.0};
            double far = 0.0;
            for (const Point2d& p : cell.core) {
                far = std::max(far, std::hypot(p.x - thing.axis.x, p.y - thing.axis.y));
            }
            return far + cell.radius > thing.least - kClear &&
                   webBetween(axis, cell) < thing.most + kClear;
        }
        return true;
    }

    Plane plane_;
    ShapeMap faces_;
    std::vector<Thing> things_;
};

// `face` with the outline of `opening` as one more hole. `opening` looks the same way as `face`.
void addHole(TopoDS_Face& face, const TopoDS_Face& opening) {
    BRep_Builder builder;
    for (TopExp_Explorer it(opening, TopAbs_WIRE); it.More(); it.Next()) {
        builder.Add(face, it.Current().Reversed());
    }
}

TopoDS_Face copyWithEdges(const TopoDS_Face& face) {
    BRep_Builder builder;
    TopoDS_Face copy = TopoDS::Face(face.EmptyCopied());
    for (TopExp_Explorer it(face, TopAbs_WIRE); it.More(); it.Next()) {
        builder.Add(copy, it.Current());
    }
    return copy;
}

} // namespace

AreaLoops faceLoopsOf(const Solid& solid, std::uint32_t faceId, const SketchFrame& frame,
                      double deflection) {
    ShapeMap faces;
    TopExp::MapShapes(shapeOf(solid), TopAbs_FACE, faces);
    if (faceId < 1 || static_cast<int>(faceId) > faces.Extent() || !(deflection > 0.0)) {
        refuse("the face is not there");
    }
    const TopoDS_Face face = TopoDS::Face(faces(static_cast<int>(faceId)));
    const Plane plane(frame);
    try {
        if (!isFlat(face)) {
            throw GeometryError(GeometryErrorCode::invalidInput, "faceLoops: not a flat face",
                                "flat");
        }
        const TopoDS_Wire outer = BRepTools::OuterWire(face);
        AreaLoops loops{loopOf(outer, face, plane, deflection)};
        for (TopExp_Explorer it(face, TopAbs_WIRE); it.More(); it.Next()) {
            if (!it.Current().IsSame(outer)) {
                loops.push_back(loopOf(TopoDS::Wire(it.Current()), face, plane, deflection));
            }
        }
        return loops;
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "faceLoops: the kernel failed");
    }
}

NamedSolid perforateNamed(const NamedSolid& solid, const PerforateSpec& spec) {
    if (spec.cells.empty() || !std::isfinite(spec.depth) || spec.depth < 0.0) {
        refuse("no openings or no depth");
    }
    const Plane plane(spec.frame);
    try {
        const TopoDS_Shape& shape = shapeOf(solid.solid);
        const bool through = spec.depth <= 0.0;
        const std::vector<Depth> depths =
            through ? wallDepths(shape, plane, spec)
                    : std::vector<Depth>(spec.cells.size(), Depth{spec.depth, 0.0});
        const Surroundings around(shape, plane);
        SkinEdit edit;
        std::vector<NamedSolid> tools; // for the openings that touch something else
        for (std::size_t i = 0; i < spec.cells.size(); ++i) {
            if (spec.stop && spec.stop()) {
                throw GeometryError(GeometryErrorCode::kernelFailure, "perforate: asked to stop");
            }
            const PatternCell& cell = spec.cells[i];
            const std::string name = spec.prefix + "cell[" + cell.name + "]";
            const auto place = around.placeOf(cell, depths[i].wall, through);
            if (!place) {
                tools.push_back(namedTool(
                    prismOf(cell, plane, kStickOut, depths[i].wall + depths[i].room), name));
                continue;
            }
            const Prism prism = prismOf(cell, plane, 0.0, depths[i].wall);
            const auto open = [&](int number, const TopoDS_Face& outline) {
                auto found = edit.replaced.find(number);
                if (found == edit.replaced.end()) {
                    found = edit.replaced.emplace(number, copyWithEdges(around.face(number))).first;
                }
                addHole(found->second, outline);
            };
            open(place->first, prism.lid);
            if (through) {
                open(place->second, prism.floor);
            } else {
                edit.added.emplace_back(name + "/floor", TopoDS::Face(prism.floor.Reversed()));
            }
            for (std::size_t k = 0; k < prism.sides.size(); ++k) {
                edit.added.emplace_back(sideName(name, k), TopoDS::Face(prism.sides[k].Reversed()));
            }
        }
        NamedSolid made = solid;
        if (!edit.replaced.empty()) {
            if (auto edited = withSkinEdit(solid, edit, "perforate")) {
                made = std::move(*edited);
            } else { // openings from one body of a compound into another
                tools.clear();
                for (std::size_t i = 0; i < spec.cells.size(); ++i) {
                    tools.push_back(namedTool(
                        prismOf(spec.cells[i], plane, kStickOut, depths[i].wall + depths[i].room),
                        spec.prefix + "cell[" + spec.cells[i].name + "]"));
                }
            }
        }
        return tools.empty() ? made : subtractMany(made, tools, spec.stop);
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "perforate: the kernel failed");
    }
}

} // namespace fission::geo::occt
