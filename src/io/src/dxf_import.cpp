// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/dxf_import.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <string>
#include <utility>

namespace fission::io {

namespace {

using core::SketchElement;
using core::SketchElementKind;
using core::SketchPoint;

constexpr double kPi = std::numbers::pi;

struct Pair {
    int code = 0;
    std::string value;
};

std::string trimmed(std::string text) {
    while (!text.empty() && (text.back() == '\r' || text.back() == ' ' || text.back() == '\t')) {
        text.pop_back();
    }
    std::size_t start = 0;
    while (start < text.size() && (text[start] == ' ' || text[start] == '\t')) {
        ++start;
    }
    return text.substr(start);
}

std::vector<Pair> readPairs(const std::vector<std::uint8_t>& bytes) {
    std::vector<Pair> pairs;
    std::string text(bytes.begin(), bytes.end());
    std::size_t at = 0;
    const auto line = [&](std::string& into) {
        if (at >= text.size()) {
            return false;
        }
        const std::size_t end = text.find('\n', at);
        into = trimmed(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
        at = end == std::string::npos ? text.size() : end + 1;
        return true;
    };
    std::string code;
    std::string value;
    while (line(code) && line(value)) {
        char* stop = nullptr;
        const long number = std::strtol(code.c_str(), &stop, 10);
        if (stop == code.c_str()) {
            return {}; // not a DXF
        }
        pairs.push_back({static_cast<int>(number), value});
    }
    return pairs;
}

double number(const std::string& text) {
    return std::strtod(text.c_str(), nullptr);
}

double unitFactor(int unit) {
    switch (unit) {
    case 1:
        return 25.4; // inches
    case 2:
        return 304.8; // feet
    case 5:
        return 10.0; // centimetres
    case 6:
        return 1000.0; // metres
    case 8:
        return 25.4e-6; // microinches
    case 9:
        return 0.0254; // mils
    case 10:
        return 914.4; // yards
    case 14:
        return 100.0; // decimetres
    default:
        return 1.0; // millimetres and "unitless"
    }
}

// The values of one entity, by group code (repeated codes keep every value).
struct Entity {
    std::string type;
    std::vector<Pair> items;

    double first(int code, double fallback = 0.0) const {
        for (const Pair& item : items) {
            if (item.code == code) {
                return number(item.value);
            }
        }
        return fallback;
    }
    std::vector<double> all(int code) const {
        std::vector<double> values;
        for (const Pair& item : items) {
            if (item.code == code) {
                values.push_back(number(item.value));
            }
        }
        return values;
    }
};

SketchPoint mid(const SketchPoint& a, const SketchPoint& b) {
    return {(a.u + b.u) / 2.0, (a.v + b.v) / 2.0};
}

// A point on a B-spline of `degree` at parameter t (de Boor).
SketchPoint deBoor(int degree, const std::vector<double>& knots,
                   const std::vector<SketchPoint>& control, double t) {
    const int n = static_cast<int>(control.size());
    int k = degree;
    while (k < n - 1 && t >= knots[static_cast<std::size_t>(k) + 1]) {
        ++k;
    }
    std::vector<SketchPoint> d(static_cast<std::size_t>(degree) + 1);
    for (int j = 0; j <= degree; ++j) {
        d[static_cast<std::size_t>(j)] = control[static_cast<std::size_t>(j + k - degree)];
    }
    for (int r = 1; r <= degree; ++r) {
        for (int j = degree; j >= r; --j) {
            const std::size_t lo = static_cast<std::size_t>(j + k - degree);
            const double denom = knots[lo + static_cast<std::size_t>(degree - r) + 1] - knots[lo];
            const double alpha = denom > 1e-12 ? (t - knots[lo]) / denom : 0.0;
            auto& a = d[static_cast<std::size_t>(j)];
            const auto& b = d[static_cast<std::size_t>(j) - 1];
            a = {(1.0 - alpha) * b.u + alpha * a.u, (1.0 - alpha) * b.v + alpha * a.v};
        }
    }
    return d[static_cast<std::size_t>(degree)];
}

void addElement(core::SketchData& data, SketchElementKind kind, std::vector<SketchPoint> points) {
    data.elements.emplace_back(data.allocateId(kind), kind, std::move(points));
}

// An arc from `a` to `b` with a bulge (tan of a quarter of the angle, positive =
// counter-clockwise).
void addBulge(core::SketchData& data, const SketchPoint& a, const SketchPoint& b, double bulge) {
    const double cu = b.u - a.u;
    const double cv = b.v - a.v;
    const double chord = std::hypot(cu, cv);
    if (chord < 1e-9) {
        return;
    }
    if (std::abs(bulge) < 1e-9) {
        addElement(data, SketchElementKind::line, {a, b});
        return;
    }
    const double d = chord / 2.0;
    const double offset = d * (1.0 - bulge * bulge) / (2.0 * bulge);
    const SketchPoint m = mid(a, b);
    const SketchPoint centre{m.u + (-cv / chord) * offset, m.v + (cu / chord) * offset};
    if (bulge > 0.0) {
        addElement(data, SketchElementKind::arc, {centre, a, b});
    } else {
        addElement(data, SketchElementKind::arc, {centre, b, a});
    }
}

// Samples for the box of the drawing: the points of every element, arcs and circles by angle.
void sample(const SketchElement& e, std::vector<SketchPoint>& out) {
    if (e.kind == SketchElementKind::circle || e.kind == SketchElementKind::arc) {
        const SketchPoint& c = e.points[0];
        const double r = std::hypot(e.points[1].u - c.u, e.points[1].v - c.v);
        double a0 = 0.0;
        double sweep = 2.0 * kPi;
        if (e.kind == SketchElementKind::arc) {
            a0 = std::atan2(e.points[1].v - c.v, e.points[1].u - c.u);
            sweep = std::atan2(e.points[2].v - c.v, e.points[2].u - c.u) - a0;
            while (sweep <= 0.0) {
                sweep += 2.0 * kPi;
            }
        }
        for (int s = 0; s <= 64; ++s) {
            const double a = a0 + sweep * s / 64.0;
            out.push_back({c.u + r * std::cos(a), c.v + r * std::sin(a)});
        }
    } else {
        out.insert(out.end(), e.points.begin(), e.points.end());
    }
}

} // namespace

bool importDxf(const std::vector<std::uint8_t>& bytes, double widthMm, SvgSketch& out) {
    out = {};
    const std::vector<Pair> pairs = readPairs(bytes);
    if (pairs.empty()) {
        return false;
    }
    // Header unit and the entities of section ENTITIES.
    int unit = 0;
    std::vector<Entity> entities;
    bool inEntities = false;
    bool sawSection = false;
    for (std::size_t i = 0; i < pairs.size(); ++i) {
        const Pair& pair = pairs[i];
        if (pair.code == 9 && pair.value == "$INSUNITS" && i + 1 < pairs.size()) {
            unit = static_cast<int>(number(pairs[i + 1].value));
        } else if (pair.code == 0 && pair.value == "SECTION" && i + 1 < pairs.size()) {
            sawSection = true;
            inEntities = pairs[i + 1].code == 2 && pairs[i + 1].value == "ENTITIES";
        } else if (pair.code == 0 && pair.value == "ENDSEC") {
            inEntities = false;
        } else if (inEntities && pair.code == 0) {
            entities.push_back({pair.value, {}});
        } else if (inEntities && !entities.empty()) {
            entities.back().items.push_back(pair);
        }
    }
    if (!sawSection) {
        return false;
    }
    const double factor = unitFactor(unit);

    core::SketchData& data = out.sketch;
    for (const Entity& e : entities) {
        if (e.type == "LINE") {
            addElement(data, SketchElementKind::line,
                       {{e.first(10), e.first(20)}, {e.first(11), e.first(21)}});
        } else if (e.type == "CIRCLE") {
            const double r = e.first(40);
            if (r > 0.0) {
                addElement(data, SketchElementKind::circle,
                           {{e.first(10), e.first(20)}, {e.first(10) + r, e.first(20)}});
            }
        } else if (e.type == "ARC") {
            const double r = e.first(40);
            const double cx = e.first(10);
            const double cy = e.first(20);
            const double a0 = e.first(50) * kPi / 180.0;
            const double a1 = e.first(51) * kPi / 180.0;
            if (r > 0.0) {
                addElement(data, SketchElementKind::arc,
                           {{cx, cy},
                            {cx + r * std::cos(a0), cy + r * std::sin(a0)},
                            {cx + r * std::cos(a1), cy + r * std::sin(a1)}});
            }
        } else if (e.type == "LWPOLYLINE") {
            const std::vector<double> xs = e.all(10);
            const std::vector<double> ys = e.all(20);
            // Bulges belong to the vertex before them: walk the items in order.
            std::vector<SketchPoint> vertices;
            std::vector<double> bulges;
            for (const Pair& item : e.items) {
                if (item.code == 10) {
                    vertices.push_back({number(item.value), 0.0});
                    bulges.push_back(0.0);
                } else if (item.code == 20 && !vertices.empty()) {
                    vertices.back().v = number(item.value);
                } else if (item.code == 42 && !bulges.empty()) {
                    bulges.back() = number(item.value);
                }
            }
            const bool closed = (static_cast<int>(e.first(70)) & 1) != 0;
            const std::size_t count = std::min({vertices.size(), xs.size(), ys.size()});
            for (std::size_t k = 0; k + 1 < count; ++k) {
                addBulge(data, vertices[k], vertices[k + 1], bulges[k]);
            }
            if (closed && count > 2) {
                addBulge(data, vertices[count - 1], vertices[0], bulges[count - 1]);
            }
        } else if (e.type == "SPLINE") {
            std::vector<SketchPoint> through;
            // Fit points (11/21) are on the curve: use them as they are.
            const std::vector<double> fx = e.all(11);
            const std::vector<double> fy = e.all(21);
            for (std::size_t k = 0; k < std::min(fx.size(), fy.size()); ++k) {
                through.push_back({fx[k], fy[k]});
            }
            if (through.size() < 2) {
                through.clear();
                const std::vector<double> cx = e.all(10);
                const std::vector<double> cy = e.all(20);
                const std::vector<double> knots = e.all(40);
                const int degree = static_cast<int>(e.first(71, 3));
                std::vector<SketchPoint> control;
                for (std::size_t k = 0; k < std::min(cx.size(), cy.size()); ++k) {
                    control.push_back({cx[k], cy[k]});
                }
                if (degree >= 1 && control.size() > static_cast<std::size_t>(degree) &&
                    knots.size() == control.size() + static_cast<std::size_t>(degree) + 1) {
                    const double t0 = knots[static_cast<std::size_t>(degree)];
                    const double t1 = knots[control.size()];
                    const int samples = static_cast<int>(control.size()) * 4;
                    for (int s = 0; s <= samples && t1 > t0; ++s) {
                        const double t = s == samples ? t1 - 1e-9 : t0 + (t1 - t0) * s / samples;
                        through.push_back(deBoor(degree, knots, control, t));
                    }
                    if (!through.empty()) {
                        through.back() = control.back(); // the curve ends on its last point
                    }
                }
            }
            if (through.size() >= 2) {
                addElement(data, SketchElementKind::spline, std::move(through));
            } else {
                ++out.skippedPaths;
            }
        } else {
            ++out.skippedPaths;
        }
        if (data.elements.size() > kSvgMaxElements) {
            data.elements.resize(kSvgMaxElements);
            ++out.skippedPaths;
            break;
        }
    }
    if (data.elements.empty()) {
        return false;
    }

    // Size, scale and centre (uniform: the shape is never stretched).
    std::vector<SketchPoint> cloud;
    for (const SketchElement& e : data.elements) {
        sample(e, cloud);
    }
    double minU = 1e300, maxU = -1e300, minV = 1e300, maxV = -1e300;
    for (const SketchPoint& p : cloud) {
        minU = std::min(minU, p.u);
        maxU = std::max(maxU, p.u);
        minV = std::min(minV, p.v);
        maxV = std::max(maxV, p.v);
    }
    out.naturalWidthMm = (maxU - minU) * factor;
    out.naturalHeightMm = (maxV - minV) * factor;
    double scale = factor;
    if (widthMm > 0.0 && maxU - minU > 1e-9) {
        scale = widthMm / (maxU - minU);
    }
    const double cu = (minU + maxU) / 2.0;
    const double cv = (minV + maxV) / 2.0;
    for (SketchElement& e : data.elements) {
        for (SketchPoint& p : e.points) {
            p = {(p.u - cu) * scale, (p.v - cv) * scale};
        }
    }
    out.widthMm = (maxU - minU) * scale;
    out.heightMm = (maxV - minV) * scale;
    return true;
}

} // namespace fission::io
