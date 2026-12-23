// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "fission/core/part.h"
#include "fission/core/recompute.h"

namespace fission::core {

/// Making a part of the library out of a body of a document (AP-5.3d): exactly the steps the body
/// comes from, with the measures the person wants to be able to change, standing on the side that
/// comes to lie on another body. A body that needs anything else of its document is refused with a
/// reason; there are no half parts.

enum class PartProblem {
    none,
    notABody,      ///< There is no such body.
    broken,        ///< A step of it is not calculated without a problem.
    helperPlane,   ///< A step lies on a helper plane, axis or point.
    onOtherBody,   ///< It was put on another body, which is not part of it.
    sketchOnOther, ///< A sketch lies on another body or takes edges over from it.
    severalBodies, ///< One of its steps makes other bodies as well.
    sideNotFlat,   ///< The side it is to stand on is not a flat face of the body.
    notTheSame,    ///< On its own the body would not come out as it is.
    cancelled,
};

/// A size of the body the person may release: a named measure, or a value of a step.
struct PartSize {
    std::string measure; ///< The named measure; empty for the value of a step.
    FeatureId step;
    std::string value; ///< The value of that step ("width").
    QuantityKind kind = QuantityKind::length;
    double now = 0.0;
    SliderRange range; ///< Suggested: of its slider, or half to double the value.
};

/// What can be said about a body before a part is made of it.
struct PartOutlook {
    PartProblem problem = PartProblem::none;
    FeatureId step;              ///< The step that is in the way.
    std::vector<PartSize> sizes; ///< Named measures first, then the steps in their order.
    bool hole = false;
    bool free = false;
    /// The name of the one flat face the body stands on; empty when there is none or several:
    /// then the middle under the body is meant.
    std::string underside;
};

/// `result` is the calculation of `document` as it is.
PartOutlook partOutlook(const Document& document, const FeatureRegistry& registry,
                        const geo::GeometryKernel& kernel, const RecomputeResult& result,
                        const BodyId& body);

/// The range suggested for a value: half to double, on steps a person would choose.
SliderRange suggestedRange(double value, QuantityKind kind);

/// The name of face `number` of a body when a part can stand on it (a flat one); else nullopt.
std::optional<std::string> flatSide(const geo::GeometryKernel& kernel, const BodyResult& body,
                                    std::uint32_t number);

struct PartWish {
    BodyId body;
    std::string side; ///< The name of a flat face; empty = the middle under the body.
    PartInfo info;    ///< Key, name, use, author; `measures` and `docks` are filled in.
    struct Release {
        PartSize size;
        std::string name; ///< What it is called in the part.
    };
    std::vector<Release> release;
    std::string language; ///< Of the names.
};

struct PartMaking {
    PartProblem problem = PartProblem::none;
    FeatureId step;
    std::optional<Part> part;          ///< Without its picture.
    std::optional<BodyResult> body;    ///< What it looks like, for the picture.
    std::vector<std::string> narrowed; ///< Measures whose range had to be made smaller.
    /// Measures that could not be released: no other value works.
    std::vector<std::string> dropped;
};

/// Everything the calculation needs. The mesh kernel and the solver may be null.
struct PartTools {
    const FeatureRegistry& registry;
    const geo::GeometryKernel& kernel;
    const geo::SketchSolver* solver = nullptr;
    const geo::MeshKernel* meshes = nullptr;
};

/// Makes the part and calculates it at both ends of every range; an end that does not work is
/// moved towards the value of now. Slow: for a background thread.
PartMaking makePart(const Document& document, const PartTools& tools, const PartWish& wish,
                    CancelToken cancel = {});

} // namespace fission::core
