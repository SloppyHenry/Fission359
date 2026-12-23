// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Melting bodies together (AP-4.2): only the blend comes from the distance fields, so edges outside
// it stay sharp and thin parts whole.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/melt.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

const GeometryKernel& exact() {
    static const auto kernel = occt::makeKernel();
    return *kernel;
}
const MeshKernel& meshes() {
    static const auto kernel = mesh::makeMeshKernel();
    return *kernel;
}

MeltPart part(const PrimitiveSpec& spec, const Point3d& base) {
    return {meshOfSolid(exact(), meshes(), exact().makePrimitive(spec, base).solid),
            primitiveField(spec, base)};
}
const StarSpec kStar{8, 35.0, 17.5, 6.0};
std::vector<MeltPart> ballAndStar() {
    return {part(kStar, {}), part(SphereSpec{10}, {0, 0, -4})};
}

FieldPtr softField(BooleanOp op, const std::vector<MeltPart>& parts, double softness) {
    std::vector<FieldPtr> fields;
    for (const MeltPart& p : parts) {
        fields.push_back(p.field);
    }
    return op == BooleanOp::merge      ? smoothUnion(fields, softness)
           : op == BooleanOp::subtract ? smoothSubtract(fields, softness)
                                       : smoothIntersect(fields, softness);
}

// How far the surface lies from the true soft one at most, in the corners and middles.
double offBy(const MeshBody& body, const FieldPtr& truth, const FieldPtr& only = nullptr) {
    const TriangleSoup soup = meshes().triangles(body);
    const auto probe = truth->probe();
    const auto where = only != nullptr ? only->probe() : nullptr;
    double most = 0.0;
    for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
        const Point3d& a = soup.positions[soup.indices[t]];
        const Point3d& b = soup.positions[soup.indices[t + 1]];
        const Point3d& c = soup.positions[soup.indices[t + 2]];
        for (const Point3d& p :
             {a, Point3d{(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2},
              Point3d{(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3}}) {
            if (where == nullptr || where->at(p) < 0.0) {
                most = std::max(most, std::abs(probe->at(p)));
            }
        }
    }
    return most;
}

// Below 0 near the rim of the blend, where it runs out into the bodies as they were.
class RimField final : public Field {
public:
    RimField(BooleanOp op, const std::vector<MeltPart>& parts, double softness)
        : op_(op), a_(parts[0].field), b_(parts[1].field), softness_(softness) {}
    std::unique_ptr<FieldProbe> probe() const override { return std::make_unique<Probe>(*this); }
    Bounds bounds() const override { return a_->bounds(); }

private:
    class Probe final : public FieldProbe {
    public:
        explicit Probe(const RimField& f) : f_(f), a_(f.a_->probe()), b_(f.b_->probe()) {}
        double at(const Point3d& p) override {
            const double x = f_.op_ == BooleanOp::merge ? a_->at(p) : -a_->at(p);
            const double y = f_.op_ == BooleanOp::intersect ? -b_->at(p) : b_->at(p);
            return std::abs(std::abs(x - y) - f_.softness_) - 0.1 * f_.softness_;
        }

    private:
        const RimField& f_;
        std::unique_ptr<FieldProbe> a_;
        std::unique_ptr<FieldProbe> b_;
    };
    BooleanOp op_;
    FieldPtr a_;
    FieldPtr b_;
    double softness_;
};
double rimStep(const MeshBody& body, BooleanOp op, const std::vector<MeltPart>& parts,
               double softness) {
    return offBy(body, softField(op, parts, softness),
                 std::make_shared<const RimField>(op, parts, softness));
}

} // namespace

// The numbers of docs/spikes/weich-verschmelzen.md.
TEST_CASE("melt: table", "[.melttable]") {
    for (const BooleanOp op : {BooleanOp::merge, BooleanOp::subtract, BooleanOp::intersect}) {
        for (const double cell : {0.24, 0.25, 0.26, 0.27, 0.2734375, 0.28, 0.29, 0.30, 0.31, 0.32,
                                  0.33, 0.35, 0.4, 0.6, 0.9}) {
            const std::vector<MeltPart> parts = ballAndStar();
            const auto start = std::chrono::steady_clock::now();
            const MeltedBody made = meltTogether(meshes(), parts, {op, {4.0}, cell});
            const std::chrono::duration<double, std::milli> took =
                std::chrono::steady_clock::now() - start;
            const MeshTopology shape = meshes().topology(made.body);
            const MeshReport report = meshes().report(made.body);
            std::printf("op %d cell %.3f: %d parts, %d holes, off by %.4f mm, at the rim %.4f mm, "
                        "%6zu triangles, "
                        "volume %.2f, box %.4f..%.4f, %5.0f ms\n",
                        static_cast<int>(op), cell, shape.parts, shape.holes,
                        offBy(made.body, softField(op, parts, 4.0)),
                        rimStep(made.body, op, parts, 4.0), report.triangles, report.volume,
                        report.boxMin.x, report.boxMax.x, took.count());
        }
    }
}

TEST_CASE("melt: ball and star keep their edges and get no holes", "[geometry][melt][golden]") {
    for (const BooleanOp op : {BooleanOp::merge, BooleanOp::subtract, BooleanOp::intersect}) {
        // The size of a cell for the usual nozzle, and one where the field alone left holes.
        for (const double cell : {0.0, 0.31}) {
            CAPTURE(static_cast<int>(op), cell);
            const std::vector<MeltPart> parts = ballAndStar();
            const MeltedBody made = meltTogether(meshes(), parts, {op, {4.0}, cell});
            const MeshTopology shape = meshes().topology(made.body);
            CHECK(meshes().report(made.body).manifold);
            CHECK(shape.parts == 1);
            CHECK(shape.holes == (op == BooleanOp::subtract ? 1 : 0)); // the ball goes through
            CHECK(rimStep(made.body, op, parts, 4.0) <= 0.02);
            if (op == BooleanOp::intersect) {
                continue; // the tips are gone
            }
            // The tips of the star are where they were, sharp.
            const TriangleSoup soup = meshes().triangles(made.body);
            for (int tip = 0; tip < 8; ++tip) {
                const double angle = (tip + 0.5) * 3.14159265358979323846 / 4.0;
                double nearest = 1e9;
                for (const double turn : {0.0, 3.14159265358979323846 / 8.0}) {
                    for (const Point3d& p : soup.positions) {
                        nearest = std::min(nearest, std::hypot(p.x - 35.0 * std::cos(angle + turn),
                                                               p.y - 35.0 * std::sin(angle + turn),
                                                               p.z - 6.0));
                    }
                }
                CHECK(nearest < 0.003);
            }
        }
    }
}

TEST_CASE("melt: two boxes, a softness of 0 and bodies far apart", "[geometry][melt][golden]") {
    const auto box = [](const Point3d& corner) {
        return MeltPart{
            meshOfSolid(exact(), meshes(), exact().makeBox(20, 20, 20, corner, 0).solid),
            boxField(20, 20, 20, corner)};
    };
    const std::vector<MeltPart> parts{box({}), box({10, 10, 10})};
    const auto volume = [&](BooleanOp op, double softness) {
        const MeltedBody made = meltTogether(meshes(), parts, {op, {softness}, 0.0});
        const MeshReport report = meshes().report(made.body);
        CHECK(report.manifold);
        return report.volume;
    };
    CHECK(volume(BooleanOp::merge, 0.0) == Approx(15000.0));
    CHECK(volume(BooleanOp::subtract, 0.0) == Approx(7000.0));
    CHECK(volume(BooleanOp::intersect, 0.0) == Approx(1000.0));
    // Softly there is more in the corners of a union, and less of the other two.
    CHECK(volume(BooleanOp::merge, 4.0) > 15100.0);
    CHECK(volume(BooleanOp::subtract, 4.0) < 6950.0);
    CHECK(volume(BooleanOp::intersect, 4.0) < 950.0);

    const MeltedBody apart =
        meltTogether(meshes(), {box({}), box({100, 0, 0})}, {BooleanOp::merge, {4.0}, 0.0});
    CHECK(meshes().report(apart.body).volume == Approx(16000.0));
    CHECK(meshes().topology(apart.body).parts == 2);

    CHECK_THROWS_AS(meltTogether(meshes(), {box({})}, {}), GeometryError);
    CHECK_THROWS_AS(meltTogether(meshes(), parts, {BooleanOp::merge, {-1.0}, 0.0}), GeometryError);
    CHECK(meltTogether(meshes(), parts, {BooleanOp::merge, {4.0}, 0.0}, [] {
              return true;
          }).body.empty());
}

TEST_CASE("melt: grains and tiny hollows go, everything else stays", "[geometry][melt]") {
    const auto box = [](double size, const Point3d& corner) {
        return meshOfSolid(exact(), meshes(), exact().makeBox(size, size, size, corner, 0).solid);
    };
    MeshBody body = meshes().boolean(BooleanOp::merge, box(20, {}), box(0.1, {30, 0, 0}));
    body = meshes().boolean(BooleanOp::merge, body, box(2, {40, 0, 0}));
    body = meshes().boolean(BooleanOp::subtract, body, box(0.1, {5, 5, 5}));
    REQUIRE(meshes().topology(body).parts == 4);
    const MeshBody clean = withoutGrains(meshes(), body, 0.01);
    CHECK(meshes().topology(clean).parts == 2);
    CHECK(meshes().report(clean).manifold);
    CHECK(meshes().report(clean).volume == Approx(8008.0));
    // The largest one stays, however small.
    CHECK(meshes().topology(withoutGrains(meshes(), box(0.1, {}), 1.0)).parts == 1);
}
