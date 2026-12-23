// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/melt.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numeric>
#include <optional>
#include <utility>

#include "fission/geo/error.h"

namespace fission::geo {

namespace {

Bounds grown(const Bounds& box, double by) {
    return {{box.min.x - by, box.min.y - by, box.min.z - by},
            {box.max.x + by, box.max.y + by, box.max.z + by}};
}

Bounds shared(const Bounds& a, const Bounds& b) {
    return {{std::max(a.min.x, b.min.x), std::max(a.min.y, b.min.y), std::max(a.min.z, b.min.z)},
            {std::min(a.max.x, b.max.x), std::min(a.max.y, b.max.y), std::min(a.max.z, b.max.z)}};
}

bool nothingIn(const Bounds& box) {
    return box.min.x >= box.max.x || box.min.y >= box.max.y || box.min.z >= box.max.z;
}

// Subtracting is merging the other way round: what is outside the target grows together with the
// tool. The same goes for intersecting, with both turned inside out. So with x and y as the two
// distances, negated where needed, the blend is always where the soft minimum is below 0. Where the
// two differ by just the softness, the soft surface and the sharp one touch without a step.
class BlendField final : public Field {
public:
    BlendField(BooleanOp op, FieldPtr a, FieldPtr b, double softness)
        : op_(op), a_(std::move(a)), b_(std::move(b)), softness_(softness) {
        // Wherever the blend matters both surfaces are at most this far away.
        const double reach = 1.25 * softness;
        const Bounds boxA = a_->bounds();
        const Bounds boxB = b_->bounds();
        switch (op) {
        case BooleanOp::merge:
            box_ = shared(grown(boxA, reach), grown(boxB, reach));
            break;
        case BooleanOp::subtract:
            box_ = shared(boxA, grown(boxB, reach));
            break;
        case BooleanOp::intersect:
            box_ = shared(boxA, boxB);
            break;
        }
        if (!nothingIn(box_)) {
            box_ = grown(box_, 0.25 * softness);
        }
    }

    std::unique_ptr<FieldProbe> probe() const override {
        return std::make_unique<Probe>(*this, a_->probe(), b_->probe());
    }
    Bounds bounds() const override { return box_; }
    bool steady() const override { return a_->steady() && b_->steady(); }

private:
    class Probe final : public FieldProbe {
    public:
        Probe(const BlendField& field, std::unique_ptr<FieldProbe> a, std::unique_ptr<FieldProbe> b)
            : f_(field), a_(std::move(a)), b_(std::move(b)) {}

        double at(const Point3d& p) override {
            const double k = f_.softness_;
            const Bounds& box = f_.box_;
            const double rim = std::max({box.min.x - p.x, p.x - box.max.x, box.min.y - p.y,
                                         p.y - box.max.y, box.min.z - p.z, p.z - box.max.z});
            if (rim >= k) {
                return rim; // far outside: nobody needs to be asked
            }
            const double x = f_.op_ == BooleanOp::merge ? a_->at(p) : -a_->at(p);
            const double y = f_.op_ == BooleanOp::intersect ? -b_->at(p) : b_->at(p);
            const double low = std::min(x, y);
            const double apart = std::abs(x - y);
            const double more = std::max(k - apart, 0.0);
            const double soft = low - more * more / (4.0 * k);
            // Past the end of the blend its surface dives under that of the body instead of ending
            // in a lip on it: a lip would leave slits and grains between the triangles of the two.
            const double dive = 0.5 * std::max(apart - k, 0.0);
            // The third one: deep inside nothing changes, there it only has to overlap.
            return std::max({soft + dive, -low - 0.5 * k, rim});
        }
        void forget() override {
            a_->forget();
            b_->forget();
        }

    private:
        const BlendField& f_;
        std::unique_ptr<FieldProbe> a_;
        std::unique_ptr<FieldProbe> b_;
    };

    BooleanOp op_;
    FieldPtr a_;
    FieldPtr b_;
    double softness_;
    Bounds box_;
};

FieldPtr soft(BooleanOp op, FieldPtr a, FieldPtr b, double softness) {
    std::vector<FieldPtr> both{std::move(a), std::move(b)};
    switch (op) {
    case BooleanOp::subtract:
        return smoothSubtract(std::move(both), softness);
    case BooleanOp::intersect:
        return smoothIntersect(std::move(both), softness);
    case BooleanOp::merge:
        break;
    }
    return smoothUnion(std::move(both), softness);
}

} // namespace

FieldPtr blendField(BooleanOp op, FieldPtr a, FieldPtr b, double softness) {
    if (a == nullptr || b == nullptr || !std::isfinite(softness) || !(softness > 0.0)) {
        throw GeometryError(GeometryErrorCode::invalidInput, "blend: nothing to blend");
    }
    return std::make_shared<const BlendField>(op, std::move(a), std::move(b), softness);
}

MeshBody withoutGrains(const MeshKernel& kernel, const MeshBody& body, double smallest) {
    TriangleSoup soup = kernel.triangles(body);
    std::vector<std::uint32_t> root(soup.positions.size());
    std::iota(root.begin(), root.end(), 0U);
    const auto find = [&root](std::uint32_t i) {
        while (root[i] != i) {
            root[i] = root[root[i]];
            i = root[i];
        }
        return i;
    };
    for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
        root[find(soup.indices[t + 1])] = find(soup.indices[t]);
        root[find(soup.indices[t + 2])] = find(soup.indices[t]);
    }
    std::vector<double> volumes(root.size(), 0.0);
    for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
        const Point3d& a = soup.positions[soup.indices[t]];
        const Point3d& b = soup.positions[soup.indices[t + 1]];
        const Point3d& c = soup.positions[soup.indices[t + 2]];
        volumes[find(soup.indices[t])] +=
            (a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) +
             a.z * (b.x * c.y - b.y * c.x)) /
            6.0;
    }
    double largest = 0.0;
    for (const double volume : volumes) {
        largest = std::max(largest, std::abs(volume));
    }
    std::vector<std::uint32_t> kept;
    kept.reserve(soup.indices.size());
    for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
        const double volume = std::abs(volumes[find(soup.indices[t])]);
        if (volume >= smallest || volume >= largest) {
            for (std::size_t corner = 0; corner < 3; ++corner) {
                kept.push_back(soup.indices[t + corner]);
            }
        }
    }
    if (kept.size() == soup.indices.size()) {
        return body;
    }
    // Only the points that are still in use.
    TriangleSoup out;
    constexpr std::uint32_t kNone = ~0U;
    std::vector<std::uint32_t> moved(soup.positions.size(), kNone);
    for (std::uint32_t& index : kept) {
        if (moved[index] == kNone) {
            moved[index] = static_cast<std::uint32_t>(out.positions.size());
            out.positions.push_back(soup.positions[index]);
        }
        index = moved[index];
    }
    out.indices = std::move(kept);
    return kernel.fromTriangles(out);
}

namespace {

// Part of the softness by which it is changed to see whether a thin place holds.
constexpr double kNudge = 0.05;

// One go with one size of cell; `finer` divides the size that would be taken.
struct Attempt {
    MeltedBody made;
    MeshTopology sharp;
    MeshTopology soft;
    bool sameAs(const MeshTopology& other) const {
        return soft.parts == other.parts && soft.holes == other.holes;
    }
};
MeltedBody meltOnce(const MeshKernel& kernel, const std::vector<MeltPart>& parts,
                    const MeltSpec& spec, double finer, MeshBody& sharp, const StopAsked& stop);

Attempt attempt(const MeshKernel& kernel, const std::vector<MeltPart>& parts, const MeltSpec& spec,
                double finer, const StopAsked& stop) {
    Attempt out;
    MeshBody sharp;
    out.made = meltOnce(kernel, parts, spec, finer, sharp, stop);
    if (out.made.body.empty()) {
        return out;
    }
    out.sharp = kernel.topology(sharp);
    out.soft = kernel.topology(out.made.body);
    if (out.soft.parts > 1 && out.made.cell > 0.0) {
        out.made.body =
            withoutGrains(kernel, out.made.body, out.made.cell * out.made.cell * out.made.cell);
        out.soft = kernel.topology(out.made.body);
    }
    return out;
}

} // namespace

MeltedBody meltTogether(const MeshKernel& kernel, const std::vector<MeltPart>& parts,
                        const MeltSpec& spec, const StopAsked& stop) {
    if (spec.detail.draft) {
        MeshBody sharp;
        return meltOnce(kernel, parts, spec, 1.0, sharp, stop);
    }
    Attempt first = attempt(kernel, parts, spec, 1.0, stop);
    if (first.made.body.empty() || first.sameAs(first.sharp)) {
        return std::move(first.made);
    }
    // More or fewer pieces or ways through than the sharp combination: a soft cut may well take a
    // thin part away. The shape is really like that when half the size of the cells finds the same,
    // and a slightly smaller and a slightly larger softness too: where only a skin thinner than the
    // cells is left, two sizes of cells may agree by chance.
    Attempt second = attempt(kernel, parts, spec, 2.0, stop);
    if (second.made.body.empty()) {
        return std::move(second.made); // asked to stop
    }
    second.made.unsure = !second.sameAs(first.soft);
    for (const double factor : {1.0 - kNudge, 1.0 + kNudge}) {
        if (second.made.unsure) {
            break;
        }
        MeltSpec nudged = spec;
        nudged.detail.softness *= factor;
        try {
            const Attempt other = attempt(kernel, parts, nudged, 1.0, stop);
            if (other.made.body.empty()) {
                return {}; // asked to stop
            }
            second.made.unsure = !second.sameAs(other.soft);
        } catch (const GeometryError& error) {
            if (error.code() != GeometryErrorCode::emptyResult) {
                throw;
            }
            second.made.unsure = true; // a little more softness and nothing is left
        }
    }
    return std::move(second.made);
}

namespace {

MeltedBody meltOnce(const MeshKernel& kernel, const std::vector<MeltPart>& parts,
                    const MeltSpec& spec, double finer, MeshBody& sharp, const StopAsked& stop) {
    const double softness = spec.detail.softness;
    if (parts.size() < 2 || !std::isfinite(softness) || softness < 0.0) {
        throw GeometryError(GeometryErrorCode::invalidInput,
                            "melt: needs two bodies and a softness");
    }
    // Small enough not to be seen, and it takes most of the triangles away.
    constexpr double kSimplify = 0.002;
    MeltedBody out;
    MeshBody body = parts.front().body;
    FieldPtr field = parts.front().field;
    for (std::size_t i = 1; i < parts.size(); ++i) {
        if (stop && stop()) {
            return out;
        }
        const MeltPart& part = parts[i];
        body = kernel.boolean(spec.op, body, part.body);
        sharp = i == 1 ? body : kernel.boolean(spec.op, sharp, part.body);
        if (softness <= 0.0) {
            continue;
        }
        const FieldPtr blend = blendField(spec.op, field, part.field, softness);
        field = soft(spec.op, field, part.field, softness);
        const Bounds box = blend->bounds();
        if (nothingIn(box)) {
            continue; // too far apart
        }
        FieldDetail detail = spec.detail;
        if (!detail.draft && detail.fineness > 1.0) {
            // Coarser for the nozzle, but never too coarse for the blend itself: it would fray.
            detail.nozzle *= detail.fineness;
            detail.fineness = 1.0;
        }
        const double cell = (spec.cell > 0.0 ? spec.cell : fieldCell(box, detail)) / finer;
        FieldBody made;
        try {
            made = kernel.fromField(*blend, cell, stop);
        } catch (const GeometryError& error) {
            if (error.code() != GeometryErrorCode::emptyResult) {
                throw;
            }
            continue; // the surfaces never come close
        }
        if (made.body.empty()) {
            return out; // asked to stop
        }
        out.cell = std::max(out.cell, made.cell);
        out.coarser = out.coarser || made.coarser;
        body = kernel.boolean(spec.op == BooleanOp::merge ? BooleanOp::merge : BooleanOp::subtract,
                              body, made.body);
    }
    if (stop && stop()) {
        return out;
    }
    out.body = softness > 0.0 ? kernel.simplified(body, kSimplify) : body;
    return out;
}

} // namespace

} // namespace fission::geo
