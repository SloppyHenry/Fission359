// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/mesh/manifold_kernel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/field.h"

#include <manifold/cross_section.h>
#include <manifold/manifold.h>
#include <manifold/polygon.h>

namespace fission::geo::mesh {

namespace {

class Data final : public MeshBodyData {
public:
    explicit Data(manifold::Manifold body)
        : body_(std::move(body)), triangles_(static_cast<std::size_t>(body_.NumTri())) {}
    const manifold::Manifold& body() const { return body_; }
    std::size_t triangleCount() const noexcept override { return triangles_; }

private:
    manifold::Manifold body_;
    std::size_t triangles_;
};

const manifold::Manifold& manifoldOf(const MeshBody& body) {
    const auto* data = dynamic_cast<const Data*>(body.data());
    if (data == nullptr) {
        throw GeometryError(GeometryErrorCode::invalidInput, "not a mesh body of this kernel");
    }
    return data->body();
}

// Manifold works out transforms and booleans only when asked for a result. Asked for here, so that
// a finished body is only read afterwards (several threads may do that at once).
MeshBody wrap(manifold::Manifold body) {
    body.NumTri();
    return MeshBody(std::make_shared<const Data>(std::move(body)));
}

bool finite(const Point3d& p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

// Limits on what a body from a field may take: values of the grid (160 MB) and triangles.
constexpr std::uint64_t kMostPoints = 40'000'000;
constexpr std::size_t kMostTriangles = 3'000'000;

// The grid round the box of the field, with room for outside points on every side.
FieldGrid gridAround(const Bounds& box, double cell) {
    const auto count = [cell](double from, double to) {
        return static_cast<std::size_t>(std::ceil((to - from) / cell)) + 4;
    };
    return {{box.min.x - 1.5 * cell, box.min.y - 1.5 * cell, box.min.z - 1.5 * cell},
            {cell, cell, cell},
            count(box.min.x, box.max.x),
            count(box.min.y, box.max.y),
            count(box.min.z, box.max.z)};
}

class ManifoldKernel final : public MeshKernel {
public:
    MeshBody fromTriangles(const TriangleSoup& soup) const override {
        if (soup.indices.empty() || soup.indices.size() % 3 != 0 || soup.positions.empty()) {
            throw GeometryError(GeometryErrorCode::invalidInput, "no triangles");
        }
        manifold::MeshGL64 mesh;
        mesh.numProp = 3;
        mesh.vertProperties.reserve(soup.positions.size() * 3);
        for (const Point3d& p : soup.positions) {
            if (!finite(p)) {
                throw GeometryError(GeometryErrorCode::invalidInput, "coordinate is not a number");
            }
            mesh.vertProperties.insert(mesh.vertProperties.end(), {p.x, p.y, p.z});
        }
        for (const std::uint32_t index : soup.indices) {
            if (index >= soup.positions.size()) {
                throw GeometryError(GeometryErrorCode::invalidInput, "index out of range");
            }
            mesh.triVerts.push_back(index);
        }
        mesh.Merge(); // coinciding points become one
        manifold::Manifold body(mesh);
        if (body.Status() != manifold::Manifold::Error::NoError || body.IsEmpty()) {
            throw GeometryError(GeometryErrorCode::invalidInput,
                                "not a closed surface (Manifold status " +
                                    std::to_string(static_cast<int>(body.Status())) + ")",
                                "notManifold");
        }
        return wrap(std::move(body));
    }

    MeshBody transformed(const MeshBody& body, const Transform3& t) const override {
        const manifold::mat3x4 matrix({t.r[0][0], t.r[1][0], t.r[2][0]},
                                      {t.r[0][1], t.r[1][1], t.r[2][1]},
                                      {t.r[0][2], t.r[1][2], t.r[2][2]}, {t.t.x, t.t.y, t.t.z});
        return wrap(manifoldOf(body).Transform(matrix));
    }

    MeshBody boolean(BooleanOp op, const MeshBody& target, const MeshBody& tool) const override {
        manifold::OpType type = manifold::OpType::Add;
        if (op == BooleanOp::subtract) {
            type = manifold::OpType::Subtract;
        } else if (op == BooleanOp::intersect) {
            type = manifold::OpType::Intersect;
        }
        manifold::Manifold result = manifoldOf(target).Boolean(manifoldOf(tool), type);
        if (result.Status() != manifold::Manifold::Error::NoError) {
            throw GeometryError(GeometryErrorCode::kernelFailure,
                                "Manifold status " +
                                    std::to_string(static_cast<int>(result.Status())));
        }
        if (result.IsEmpty()) {
            throw GeometryError(GeometryErrorCode::emptyResult, "nothing left");
        }
        return wrap(std::move(result));
    }

    FieldBody fromField(const Field& field, double cell, const StopAsked& stop) const override {
        if (!std::isfinite(cell) || !(cell > 0.0)) {
            throw GeometryError(GeometryErrorCode::invalidInput, "field: no size of a cell");
        }
        const Bounds box = field.bounds();
        if (!finite(box.min) || !finite(box.max)) {
            throw GeometryError(GeometryErrorCode::invalidInput, "field: no box");
        }
        if (box.min.x >= box.max.x || box.min.y >= box.max.y || box.min.z >= box.max.z) {
            throw GeometryError(GeometryErrorCode::emptyResult, "nothing left");
        }
        FieldBody out;
        out.cell = cell;
        const double size =
            std::max({box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z});
        if (size / out.cell > 2000.0) { // so that the numbers below stay small
            out.cell = size / 2000.0;
        }
        FieldGrid grid = gridAround(box, out.cell);
        FieldSurface surface;
        while (true) {
            while (grid.points() > kMostPoints) {
                out.cell *= 1.02;
                grid = gridAround(box, out.cell);
            }
            const std::vector<float> values = sampleField(field, grid, 0, stop);
            if (values.empty()) {
                return out;
            }
            surface = fieldSurface(grid, values, kMostTriangles, 0, stop);
            if (surface.stopped) {
                return out;
            }
            if (surface.triangles <= kMostTriangles) {
                break;
            }
            // Their number goes with the square of the size of a cell.
            out.cell *= 1.05 * std::sqrt(static_cast<double>(surface.triangles) /
                                         static_cast<double>(kMostTriangles));
            grid = gridAround(box, out.cell);
        }
        out.coarser = out.cell > cell;
        if (surface.soup.indices.empty()) {
            throw GeometryError(GeometryErrorCode::emptyResult, "nothing left");
        }
        manifold::MeshGL64 mesh;
        mesh.numProp = 3;
        mesh.vertProperties.reserve(surface.soup.positions.size() * 3);
        for (const Point3d& p : surface.soup.positions) {
            mesh.vertProperties.insert(mesh.vertProperties.end(), {p.x, p.y, p.z});
        }
        mesh.triVerts.assign(surface.soup.indices.begin(), surface.soup.indices.end());
        manifold::Manifold body(mesh);
        if (body.Status() != manifold::Manifold::Error::NoError || body.IsEmpty()) {
            throw GeometryError(GeometryErrorCode::kernelFailure,
                                "field: no closed body (Manifold status " +
                                    std::to_string(static_cast<int>(body.Status())) + ")");
        }
        out.body = wrap(std::move(body));
        return out;
    }

    MeshBody extruded(const std::vector<AreaLoops>& areas, double height) const override {
        manifold::Polygons outlines;
        for (const AreaLoops& area : areas) {
            for (std::size_t i = 0; i < area.size(); ++i) {
                manifold::SimplePolygon loop;
                double twice = 0.0;
                for (std::size_t k = 0; k < area[i].size(); ++k) {
                    const Point2d& a = area[i][k];
                    const Point2d& b = area[i][(k + 1) % area[i].size()];
                    twice += a.x * b.y - b.x * a.y;
                    loop.push_back({a.x, a.y});
                }
                if ((twice > 0.0) != (i == 0)) { // holes run the other way round
                    std::reverse(loop.begin(), loop.end());
                }
                outlines.push_back(std::move(loop));
            }
        }
        manifold::Manifold body = manifold::Manifold::Extrude(outlines, height);
        if (body.Status() != manifold::Manifold::Error::NoError || body.IsEmpty()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "extruded: no closed body");
        }
        return wrap(std::move(body));
    }

    std::vector<std::vector<Point2d>> offsetLoops(const std::vector<std::vector<Point2d>>& loops,
                                                  double distance, double sag) const override {
        if (!std::isfinite(distance) || !(sag > 0.0)) {
            throw GeometryError(GeometryErrorCode::invalidInput, "offsetLoops: a bad distance");
        }
        manifold::Polygons outlines;
        for (const std::vector<Point2d>& loop : loops) {
            manifold::SimplePolygon& outline = outlines.emplace_back();
            for (const Point2d& p : loop) {
                outline.push_back({p.x, p.y});
            }
        }
        const double reach = std::max(std::abs(distance), 10.0 * sag);
        const int segments =
            4 * static_cast<int>(std::ceil(std::numbers::pi / 4.0 / std::acos(1.0 - sag / reach)));
        const manifold::CrossSection moved =
            manifold::CrossSection(outlines, manifold::CrossSection::FillRule::Positive)
                .Offset(distance, manifold::CrossSection::JoinType::Round, 2.0, segments);
        std::vector<std::vector<Point2d>> out;
        for (const manifold::SimplePolygon& loop : moved.ToPolygons()) {
            std::vector<Point2d>& points = out.emplace_back();
            for (const auto& p : loop) {
                points.push_back({p.x, p.y});
            }
        }
        return out;
    }

    MeshBody simplified(const MeshBody& body, double tolerance) const override {
        if (!std::isfinite(tolerance) || tolerance < 0.0) {
            throw GeometryError(GeometryErrorCode::invalidInput, "simplify: not a tolerance");
        }
        manifold::Manifold made = manifoldOf(body).Simplify(tolerance);
        if (made.Status() != manifold::Manifold::Error::NoError || made.IsEmpty()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "simplify: no body left");
        }
        return wrap(std::move(made));
    }

    MeshTopology topology(const MeshBody& body) const override {
        MeshTopology out;
        for (const manifold::Manifold& part : manifoldOf(body).Decompose()) {
            ++out.parts;
            out.holes += part.Genus();
        }
        return out;
    }

    MeshReport report(const MeshBody& body) const override {
        const manifold::Manifold& m = manifoldOf(body);
        const auto box = m.BoundingBox();
        MeshReport out;
        out.volume = m.Volume();
        out.area = m.SurfaceArea();
        out.boxMin = {box.min.x, box.min.y, box.min.z};
        out.boxMax = {box.max.x, box.max.y, box.max.z};
        out.triangles = m.NumTri();
        out.vertices = m.NumVert();
        out.manifold = m.Status() == manifold::Manifold::Error::NoError;
        return out;
    }

    Bounds bounds(const MeshBody& body) const override {
        const auto box = manifoldOf(body).BoundingBox();
        return {{box.min.x, box.min.y, box.min.z}, {box.max.x, box.max.y, box.max.z}};
    }

    TriangleSoup triangles(const MeshBody& body) const override {
        const manifold::MeshGL64 mesh = manifoldOf(body).GetMeshGL64();
        const std::size_t stride = mesh.numProp;
        TriangleSoup soup;
        for (std::size_t i = 0; i + 2 < mesh.vertProperties.size(); i += stride) {
            soup.positions.push_back(
                {mesh.vertProperties[i], mesh.vertProperties[i + 1], mesh.vertProperties[i + 2]});
        }
        for (const std::uint64_t index : mesh.triVerts) {
            soup.indices.push_back(static_cast<std::uint32_t>(index));
        }
        return soup;
    }

    TriangleMesh tessellate(const MeshBody& body) const override {
        const TriangleSoup soup = triangles(body);
        TriangleMesh out;
        for (std::size_t i = 0; i + 2 < soup.indices.size(); i += 3) {
            const Point3d& a = soup.positions[soup.indices[i]];
            const Point3d& b = soup.positions[soup.indices[i + 1]];
            const Point3d& c = soup.positions[soup.indices[i + 2]];
            const Point3d u{b.x - a.x, b.y - a.y, b.z - a.z};
            const Point3d v{c.x - a.x, c.y - a.y, c.z - a.z};
            Point3d n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
            const double length = std::hypot(n.x, n.y, n.z);
            if (length > 0.0) {
                n = {n.x / length, n.y / length, n.z / length};
            }
            const auto base = static_cast<std::uint32_t>(out.positions.size());
            for (const Point3d* p : {&a, &b, &c}) {
                out.positions.push_back(
                    {static_cast<float>(p->x), static_cast<float>(p->y), static_cast<float>(p->z)});
                out.normals.push_back(
                    {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)});
            }
            out.indices.insert(out.indices.end(), {base, base + 1, base + 2});
            out.faceIds.push_back(1);
        }
        return out;
    }

    SectionMesh section(const MeshBody& body, const Point3d& planePoint,
                        const Point3d& planeNormal) const override {
        const double length = std::hypot(planeNormal.x, planeNormal.y, planeNormal.z);
        if (!finite(planePoint) || !finite(planeNormal) || length < 1e-12) {
            throw GeometryError(GeometryErrorCode::invalidInput, "no plane");
        }
        // Axes u and v in the plane, n on it; the body is turned so that the plane lies flat.
        const Point3d n{planeNormal.x / length, planeNormal.y / length, planeNormal.z / length};
        const Point3d far = std::abs(n.x) < 0.9 ? Point3d{1.0, 0.0, 0.0} : Point3d{0.0, 1.0, 0.0};
        Point3d u{far.y * n.z - far.z * n.y, far.z * n.x - far.x * n.z, far.x * n.y - far.y * n.x};
        const double across = std::hypot(u.x, u.y, u.z);
        u = {u.x / across, u.y / across, u.z / across};
        const Point3d v{n.y * u.z - n.z * u.y, n.z * u.x - n.x * u.z, n.x * u.y - n.y * u.x};
        const manifold::mat3x4 flat({u.x, v.x, n.x}, {u.y, v.y, n.y}, {u.z, v.z, n.z},
                                    {0.0, 0.0, 0.0});
        const double height = planePoint.x * n.x + planePoint.y * n.y + planePoint.z * n.z;
        const manifold::Manifold turned = manifoldOf(body).Transform(flat);
        const auto box = turned.BoundingBox();
        SectionMesh out;
        constexpr double touching = 1e-7; // mm: the plane lies on an outer face
        if (height <= box.min.z + touching || height >= box.max.z - touching) {
            return out;
        }
        const manifold::Polygons outlines = turned.Slice(height);
        for (const manifold::SimplePolygon& outline : outlines) {
            for (std::size_t i = 0; i < outline.size(); ++i) {
                const auto& p = outline[i];
                const auto& q = outline[(i + 1) % outline.size()];
                out.area += 0.5 * (p.x * q.y - q.x * p.y); // holes run the other way round
                out.positions.push_back({p.x * u.x + p.y * v.x + height * n.x,
                                         p.x * u.y + p.y * v.y + height * n.y,
                                         p.x * u.z + p.y * v.z + height * n.z});
            }
        }
        for (const auto& triangle : manifold::Triangulate(outlines)) {
            for (const int corner : {triangle.x, triangle.y, triangle.z}) {
                out.indices.push_back(static_cast<std::uint32_t>(corner));
            }
        }
        return out;
    }
};

} // namespace

std::shared_ptr<const MeshKernel> makeMeshKernel() {
    return std::make_shared<const ManifoldKernel>();
}

} // namespace fission::geo::mesh
