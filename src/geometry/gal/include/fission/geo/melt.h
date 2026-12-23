// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include "fission/geo/field.h"
#include "fission/geo/mesh_body.h"

namespace fission::geo {

/// A body and its distance field. Both describe the same shape.
struct MeltPart {
    MeshBody body;
    FieldPtr field;
};

struct MeltSpec {
    BooleanOp op = BooleanOp::merge;
    FieldDetail detail; ///< With the softness (mm); 0 combines sharply.
    double cell = 0.0;  ///< Size of a cell (mm); 0: `fieldCell` decides for each blend.
};

struct MeltedBody {
    MeshBody body;        ///< Empty when the calculation was asked to stop.
    double cell = 0.0;    ///< The largest size of a cell that was used; 0 without a blend.
    bool coarser = false; ///< A blend needed too much memory for the size asked for.
    bool unsure =
        false; ///< At a thin place the number of pieces or ways through depends on the cells.
};

/// Takes out every separate piece (or closed hollow) smaller than `smallest` (mm3). The largest one
/// always stays. The body itself when there is none.
MeshBody withoutGrains(const MeshKernel& kernel, const MeshBody& body, double smallest);

/// The first body and the others flow into each other (AP-4.2, ADR-0016). They are combined
/// sharply, and only what the softness adds or takes away is made from the distance fields: away
/// from the blend every edge stays sharp and thin parts stay whole. Throws like
/// `MeshKernel::boolean` and `MeshKernel::fromField`.
MeltedBody meltTogether(const MeshKernel& kernel, const std::vector<MeltPart>& parts,
                        const MeltSpec& spec, const StopAsked& stop = {});

/// What soft combining adds to the sharp result (merging) or takes away from it (the other two),
/// reaching a little into the bodies so that no seam is left. Its box is only as large as the
/// blend.
FieldPtr blendField(BooleanOp op, FieldPtr a, FieldPtr b, double softness);

} // namespace fission::geo
