// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Distance fields of the basic shapes from their formulas, and what can be done with fields.

#include "fission/geo/field.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include "fission/geo/error.h"

namespace fission::geo {

namespace {

constexpr double kFar = std::numeric_limits<double>::infinity();

void require(bool fine, const char* what) {
    if (!fine) {
        throw GeometryError(GeometryErrorCode::invalidInput, std::string("field: ") + what);
    }
}

void requirePositive(std::initializer_list<double> sizes) {
    for (const double size : sizes) {
        require(std::isfinite(size) && size > 0.0, "a size is not positive");
    }
}

// A field that is one formula.
template <class Formula> class FormulaField final : public Field {
public:
    FormulaField(Formula formula, const Bounds& box) : formula_(std::move(formula)), box_(box) {}

    std::unique_ptr<FieldProbe> probe() const override { return std::make_unique<Probe>(formula_); }
    Bounds bounds() const override { return box_; }

private:
    class Probe final : public FieldProbe {
    public:
        explicit Probe(const Formula& formula) : formula_(formula) {}
        double at(const Point3d& p) override { return formula_(p); }

    private:
        const Formula& formula_;
    };

    Formula formula_;
    Bounds box_;
};

template <class Formula> FieldPtr formulaField(Formula formula, const Bounds& box) {
    return std::make_shared<const FormulaField<Formula>>(std::move(formula), box);
}

struct Flat {
    double x;
    double y;
};

// Distance to a closed outline that does not cross itself.
double outlineDistance(const std::vector<Flat>& outline, double x, double y) {
    double nearest = kFar;
    bool inside = false;
    for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
        const Flat& a = outline[j];
        const Flat& b = outline[i];
        const double ex = b.x - a.x;
        const double ey = b.y - a.y;
        const double wx = x - a.x;
        const double wy = y - a.y;
        const double square = ex * ex + ey * ey;
        const double t = square > 0.0 ? std::clamp((wx * ex + wy * ey) / square, 0.0, 1.0) : 0.0;
        const double dx = wx - ex * t;
        const double dy = wy - ey * t;
        nearest = std::min(nearest, dx * dx + dy * dy);
        if ((a.y > y) != (b.y > y) && x < a.x + ex * (y - a.y) / ey) {
            inside = !inside;
        }
    }
    return inside ? -std::sqrt(nearest) : std::sqrt(nearest);
}

// Two distances square to each other (in the plan and up): the distance to what both allow.
double pulledUp(double across, double up) {
    return std::min(std::max(across, up), 0.0) +
           std::hypot(std::max(across, 0.0), std::max(up, 0.0));
}

FieldPtr outlineField(std::vector<Flat> outline, double height, const Point3d& base) {
    Bounds box{{kFar, kFar, base.z}, {-kFar, -kFar, base.z + height}};
    for (const Flat& p : outline) {
        box.min = {std::min(box.min.x, base.x + p.x), std::min(box.min.y, base.y + p.y), box.min.z};
        box.max = {std::max(box.max.x, base.x + p.x), std::max(box.max.y, base.y + p.y), box.max.z};
    }
    return formulaField(
        [outline = std::move(outline), height, base](const Point3d& p) {
            return pulledUp(outlineDistance(outline, p.x - base.x, p.y - base.y),
                            std::abs(p.z - base.z - height / 2.0) - height / 2.0);
        },
        box);
}

Bounds roundBox(const Point3d& base, double radius, double height) {
    return {{base.x - radius, base.y - radius, base.z},
            {base.x + radius, base.y + radius, base.z + height}};
}

FieldPtr shapeField(const SphereSpec& spec, const Point3d& base) {
    requirePositive({spec.radius});
    return formulaField(
        [r = spec.radius, base](const Point3d& p) {
            return std::hypot(p.x - base.x, p.y - base.y, p.z - base.z - r) - r;
        },
        roundBox(base, spec.radius, 2.0 * spec.radius));
}

FieldPtr shapeField(const HemisphereSpec& spec, const Point3d& base) {
    requirePositive({spec.radius});
    return formulaField(
        [r = spec.radius, base](const Point3d& p) {
            const double across = std::hypot(p.x - base.x, p.y - base.y);
            const double z = p.z - base.z;
            const double ball = std::hypot(across, z) - r;
            if (z >= 0.0) {
                return ball < 0.0 ? std::max(ball, -z) : ball;
            }
            return across <= r ? -z : std::hypot(across - r, z);
        },
        roundBox(base, spec.radius, spec.radius));
}

FieldPtr shapeField(const ConeSpec& spec, const Point3d& base) {
    requirePositive({spec.radius, spec.height});
    require(std::isfinite(spec.topRadius) && spec.topRadius >= 0.0, "a radius is negative");
    // Cut through the axis: seen from there, the outline of the cut is as far away as the body.
    std::vector<Flat> cut{{-spec.radius, 0.0},
                          {spec.radius, 0.0},
                          {spec.topRadius, spec.height},
                          {-spec.topRadius, spec.height}};
    return formulaField(
        [cut = std::move(cut), base](const Point3d& p) {
            return outlineDistance(cut, std::hypot(p.x - base.x, p.y - base.y), p.z - base.z);
        },
        roundBox(base, std::max(spec.radius, spec.topRadius), spec.height));
}

FieldPtr shapeField(const TorusSpec& spec, const Point3d& base) {
    requirePositive({spec.radius, spec.tubeRadius});
    require(spec.tubeRadius < spec.radius, "the tube is thicker than the ring");
    return formulaField(
        [spec, base](const Point3d& p) {
            const double across = std::hypot(p.x - base.x, p.y - base.y) - spec.radius;
            return std::hypot(across, p.z - base.z - spec.tubeRadius) - spec.tubeRadius;
        },
        roundBox(base, spec.radius + spec.tubeRadius, 2.0 * spec.tubeRadius));
}

FieldPtr shapeField(const TubeSpec& spec, const Point3d& base) {
    requirePositive({spec.radius, spec.wall, spec.height});
    require(spec.wall < spec.radius, "the wall is thicker than the tube");
    return formulaField(
        [spec, base](const Point3d& p) {
            const double middle = spec.radius - spec.wall / 2.0;
            const double across = std::hypot(p.x - base.x, p.y - base.y);
            return pulledUp(std::abs(across - middle) - spec.wall / 2.0,
                            std::abs(p.z - base.z - spec.height / 2.0) - spec.height / 2.0);
        },
        roundBox(base, spec.radius, spec.height));
}

FieldPtr shapeField(const PrismSpec& spec, const Point3d& base) {
    requirePositive({spec.radius, spec.height});
    require(spec.sides >= 3, "too few corners");
    std::vector<Flat> outline;
    for (int k = 0; k < spec.sides; ++k) {
        const double angle = std::numbers::pi * (-0.5 - 1.0 / spec.sides + 2.0 * k / spec.sides);
        outline.push_back({spec.radius * std::cos(angle), spec.radius * std::sin(angle)});
    }
    return outlineField(std::move(outline), spec.height, base);
}

FieldPtr shapeField(const StarSpec& spec, const Point3d& base) {
    requirePositive({spec.radius, spec.innerRadius, spec.height});
    require(spec.points >= 3 && spec.innerRadius < spec.radius, "this makes no star");
    std::vector<Flat> outline;
    for (int k = 0; k < 2 * spec.points; ++k) {
        const double angle = std::numbers::pi * (0.5 + static_cast<double>(k) / spec.points);
        const double reach = k % 2 == 0 ? spec.radius : spec.innerRadius;
        outline.push_back({reach * std::cos(angle), reach * std::sin(angle)});
    }
    return outlineField(std::move(outline), spec.height, base);
}

// Few flat faces: the exact distance to its triangles.
FieldPtr shapeField(const PyramidSpec& spec, const Point3d& base) {
    requirePositive({spec.sizeX, spec.sizeY, spec.height});
    const double x = spec.sizeX / 2.0;
    const double y = spec.sizeY / 2.0;
    TriangleSoup soup;
    soup.positions = {{base.x - x, base.y - y, base.z},
                      {base.x + x, base.y - y, base.z},
                      {base.x + x, base.y + y, base.z},
                      {base.x - x, base.y + y, base.z},
                      {base.x, base.y, base.z + spec.height}};
    soup.indices = {0, 2, 1, 0, 3, 2, 0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4};
    return meshField(std::move(soup));
}

FieldPtr shapeField(const WedgeSpec& spec, const Point3d& base) {
    requirePositive({spec.sizeX, spec.sizeY, spec.height});
    // Seen from the side: the triangle runs along x.
    std::vector<Flat> side{
        {-spec.sizeY / 2.0, 0.0}, {spec.sizeY / 2.0, 0.0}, {spec.sizeY / 2.0, spec.height}};
    return formulaField(
        [side = std::move(side), half = spec.sizeX / 2.0, base](const Point3d& p) {
            return pulledUp(outlineDistance(side, p.y - base.y, p.z - base.z),
                            std::abs(p.x - base.x) - half);
        },
        {{base.x - spec.sizeX / 2.0, base.y - spec.sizeY / 2.0, base.z},
         {base.x + spec.sizeX / 2.0, base.y + spec.sizeY / 2.0, base.z + spec.height}});
}

FieldPtr shapeField(const TextSpec& /*spec*/, const Point3d& /*base*/) {
    return nullptr;
}

FieldPtr shapeField(const ProfileSpec& /*spec*/, const Point3d& /*base*/) {
    return nullptr; // any outline: `meshField` is the way
}

FieldPtr shapeField(const VesselSpec& /*spec*/, const Point3d& /*base*/) {
    return nullptr;
}

FieldPtr shapeField(const TurnedSpec& /*spec*/, const Point3d& /*base*/) {
    return nullptr;
}

// --- changing and combining ----------------------------------------------------------------------

class MovedField final : public Field {
public:
    MovedField(FieldPtr field, const Transform3& t) : field_(std::move(field)) {
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                back_.r[i][j] = t.r[j][i];
            }
        }
        const Point3d home = applyToDirection(back_, t.t);
        back_.t = {-home.x, -home.y, -home.z};
        const Bounds box = field_->bounds();
        box_ = {{kFar, kFar, kFar}, {-kFar, -kFar, -kFar}};
        for (int c = 0; c < 8; ++c) {
            const Point3d p = apply(t, {(c & 1) != 0 ? box.max.x : box.min.x,
                                        (c & 2) != 0 ? box.max.y : box.min.y,
                                        (c & 4) != 0 ? box.max.z : box.min.z});
            box_.min = {std::min(box_.min.x, p.x), std::min(box_.min.y, p.y),
                        std::min(box_.min.z, p.z)};
            box_.max = {std::max(box_.max.x, p.x), std::max(box_.max.y, p.y),
                        std::max(box_.max.z, p.z)};
        }
    }

    std::unique_ptr<FieldProbe> probe() const override {
        return std::make_unique<Probe>(field_->probe(), back_);
    }
    Bounds bounds() const override { return box_; }
    bool steady() const override { return field_->steady(); }

private:
    class Probe final : public FieldProbe {
    public:
        Probe(std::unique_ptr<FieldProbe> inner, const Transform3& back)
            : inner_(std::move(inner)), back_(back) {}
        double at(const Point3d& p) override { return inner_->at(apply(back_, p)); }
        void forget() override { inner_->forget(); }

    private:
        std::unique_ptr<FieldProbe> inner_;
        const Transform3& back_;
    };

    FieldPtr field_;
    Transform3 back_;
    Bounds box_;
};

class OffsetField final : public Field {
public:
    OffsetField(FieldPtr field, double by) : field_(std::move(field)), by_(by) {}

    std::unique_ptr<FieldProbe> probe() const override {
        return std::make_unique<Probe>(field_->probe(), by_);
    }
    Bounds bounds() const override {
        const Bounds box = field_->bounds();
        const double more = std::max(by_, 0.0);
        return {{box.min.x - more, box.min.y - more, box.min.z - more},
                {box.max.x + more, box.max.y + more, box.max.z + more}};
    }
    bool steady() const override { return field_->steady(); }

private:
    class Probe final : public FieldProbe {
    public:
        Probe(std::unique_ptr<FieldProbe> inner, double by) : inner_(std::move(inner)), by_(by) {}
        double at(const Point3d& p) override { return inner_->at(p) - by_; }
        void forget() override { inner_->forget(); }

    private:
        std::unique_ptr<FieldProbe> inner_;
        double by_;
    };

    FieldPtr field_;
    double by_;
};

// The smaller of the two, with a parabola over the place where they are about equal. It never
// changes faster than a and b do.
double softMin(double a, double b, double softness) {
    const double lower = std::min(a, b);
    if (!(softness > 0.0)) {
        return lower;
    }
    const double near = std::max(softness - std::abs(a - b), 0.0);
    return lower - near * near / (4.0 * softness);
}

// How far p is from a box at least; 0 inside.
double distanceToBox(const Point3d& p, const Bounds& box) {
    return std::hypot(std::max({box.min.x - p.x, p.x - box.max.x, 0.0}),
                      std::max({box.min.y - p.y, p.y - box.max.y, 0.0}),
                      std::max({box.min.z - p.z, p.z - box.max.z, 0.0}));
}

class CombinedField final : public Field {
public:
    CombinedField(BooleanOp op, std::vector<FieldPtr> parts, double softness)
        : op_(op), parts_(std::move(parts)), softness_(softness), box_(parts_.front()->bounds()) {
        // What fills the corner between bodies can stand out of the box round them.
        const double more = std::min(0.25 * static_cast<double>(parts_.size() - 1), 1.0) * softness;
        for (std::size_t i = 1; i < parts_.size() && op_ != BooleanOp::subtract; ++i) {
            const Bounds b = parts_[i]->bounds();
            if (op_ == BooleanOp::merge) {
                box_.min = {std::min(box_.min.x, b.min.x), std::min(box_.min.y, b.min.y),
                            std::min(box_.min.z, b.min.z)};
                box_.max = {std::max(box_.max.x, b.max.x), std::max(box_.max.y, b.max.y),
                            std::max(box_.max.z, b.max.z)};
            } else {
                box_.min = {std::max(box_.min.x, b.min.x), std::max(box_.min.y, b.min.y),
                            std::max(box_.min.z, b.min.z)};
                box_.max = {std::min(box_.max.x, b.max.x), std::min(box_.max.y, b.max.y),
                            std::min(box_.max.z, b.max.z)};
            }
        }
        if (op_ == BooleanOp::merge) {
            box_.min = {box_.min.x - more, box_.min.y - more, box_.min.z - more};
            box_.max = {box_.max.x + more, box_.max.y + more, box_.max.z + more};
        }
    }

    std::unique_ptr<FieldProbe> probe() const override {
        std::vector<std::unique_ptr<FieldProbe>> probes;
        for (const FieldPtr& part : parts_) {
            probes.push_back(part->probe());
        }
        std::vector<Bounds> boxes;
        for (const FieldPtr& part : parts_) {
            boxes.push_back(part->bounds());
        }
        return std::make_unique<Probe>(op_, std::move(probes), std::move(boxes), softness_);
    }
    Bounds bounds() const override { return box_; }
    bool steady() const override {
        return std::ranges::all_of(parts_, [](const FieldPtr& part) { return part->steady(); });
    }

private:
    class Probe final : public FieldProbe {
    public:
        Probe(BooleanOp op, std::vector<std::unique_ptr<FieldProbe>> parts,
              std::vector<Bounds> boxes, double softness)
            : op_(op), parts_(std::move(parts)), boxes_(std::move(boxes)), softness_(softness) {}

        double at(const Point3d& p) override {
            double value = parts_.front()->at(p);
            for (std::size_t i = 1; i < parts_.size(); ++i) {
                // A part that is further away than this changes nothing: no need to ask it.
                if (op_ != BooleanOp::intersect &&
                    distanceToBox(p, boxes_[i]) >=
                        (op_ == BooleanOp::merge ? value : -value) + softness_ + 1e-9) {
                    continue;
                }
                const double other = parts_[i]->at(p);
                switch (op_) {
                case BooleanOp::merge:
                    value = softMin(value, other, softness_);
                    break;
                case BooleanOp::subtract:
                    value = -softMin(-value, other, softness_);
                    break;
                case BooleanOp::intersect:
                    value = -softMin(-value, -other, softness_);
                    break;
                }
            }
            return value;
        }
        void forget() override {
            for (const auto& part : parts_) {
                part->forget();
            }
        }

    private:
        BooleanOp op_;
        std::vector<std::unique_ptr<FieldProbe>> parts_;
        std::vector<Bounds> boxes_;
        double softness_;
    };

    BooleanOp op_;
    std::vector<FieldPtr> parts_;
    double softness_;
    Bounds box_;
};

FieldPtr combined(BooleanOp op, std::vector<FieldPtr> parts, double softness) {
    require(!parts.empty() &&
                std::ranges::none_of(parts, [](const FieldPtr& part) { return part == nullptr; }),
            "nothing to combine");
    require(std::isfinite(softness) && softness >= 0.0, "the softness is negative");
    if (parts.size() == 1) {
        return parts.front();
    }
    return std::make_shared<const CombinedField>(op, std::move(parts), softness);
}

} // namespace

FieldPtr boxField(double sizeX, double sizeY, double sizeZ, const Point3d& corner,
                  double cornerRadius) {
    requirePositive({sizeX, sizeY, sizeZ});
    require(cornerRadius >= 0.0 && 2.0 * cornerRadius <= std::min(sizeX, sizeY) + 1e-9,
            "the rounding is too large");
    const Point3d half{sizeX / 2.0, sizeY / 2.0, sizeZ / 2.0};
    const Point3d middle{corner.x + half.x, corner.y + half.y, corner.z + half.z};
    return formulaField(
        [half, middle, r = cornerRadius](const Point3d& p) {
            const double x = std::abs(p.x - middle.x) - half.x + r;
            const double y = std::abs(p.y - middle.y) - half.y + r;
            return pulledUp(pulledUp(x, y) - r, std::abs(p.z - middle.z) - half.z);
        },
        {corner, {corner.x + sizeX, corner.y + sizeY, corner.z + sizeZ}});
}

FieldPtr cylinderField(double radius, double height, const Point3d& base) {
    requirePositive({radius, height});
    return formulaField(
        [radius, height, base](const Point3d& p) {
            return pulledUp(std::hypot(p.x - base.x, p.y - base.y) - radius,
                            std::abs(p.z - base.z - height / 2.0) - height / 2.0);
        },
        roundBox(base, radius, height));
}

FieldPtr primitiveField(const PrimitiveSpec& spec, const Point3d& base) {
    return std::visit([&](const auto& shape) { return shapeField(shape, base); }, spec);
}

FieldPtr movedField(FieldPtr field, const Transform3& transform) {
    require(field != nullptr, "nothing to move");
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            double product = 0.0;
            for (int k = 0; k < 3; ++k) {
                product += transform.r[k][i] * transform.r[k][j];
            }
            require(std::abs(product - (i == j ? 1.0 : 0.0)) < 1e-9, "the move changes sizes");
        }
    }
    require(std::isfinite(transform.t.x + transform.t.y + transform.t.z), "not a place");
    return std::make_shared<const MovedField>(std::move(field), transform);
}

FieldPtr smoothUnion(std::vector<FieldPtr> fields, double softness) {
    return combined(BooleanOp::merge, std::move(fields), softness);
}
FieldPtr smoothSubtract(std::vector<FieldPtr> targetAndTools, double softness) {
    return combined(BooleanOp::subtract, std::move(targetAndTools), softness);
}
FieldPtr smoothIntersect(std::vector<FieldPtr> fields, double softness) {
    return combined(BooleanOp::intersect, std::move(fields), softness);
}

FieldPtr offsetField(FieldPtr field, double by) {
    require(field != nullptr && std::isfinite(by), "nothing to offset");
    return std::make_shared<const OffsetField>(std::move(field), by);
}

} // namespace fission::geo
