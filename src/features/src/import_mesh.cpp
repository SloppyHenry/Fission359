// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>
#include <memory>

#include "fission/features/builtin.h"
#include "fission/geo/error.h"
#include "fission/geo/mesh_file.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

// A free-form body (a mesh) from a file that is embedded in the project (ADR-0015): the file is
// named in the word `asset` (the project's own mesh file, see geo::encodeMeshFile; the importers
// of later parts convert STL, OBJ and 3MF to it), `unit` says what a length in the file means
// (mm, cm or in), and x, y, z move the body from where the file puts it. The result has no named
// faces and cannot be used by steps that need exact edges.
class ImportMeshType final : public FeatureType {
public:
    std::string_view id() const override { return "importMesh"; }
    int version() const override { return 1; }

    bool acceptsFreeBodies() const override { return true; }

    std::vector<ParamSpec> parameters() const override {
        std::vector<ParamSpec> own;
        for (const char* name : {"x", "y", "z"}) {
            own.push_back({name, QuantityKind::length, "0"});
        }
        return own;
    }

    std::vector<TextFieldSpec> texts() const override { return {{"asset", ""}, {"unit", "mm"}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams&) const override {
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (context.meshKernel == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "importMesh: there is no mesh kernel");
        }
        const std::string name = textOf(input.feature, "asset", "");
        const auto file =
            context.assets != nullptr ? context.assets->find(name) : AssetMap::const_iterator();
        if (context.assets == nullptr || file == context.assets->end()) {
            throw geo::GeometryError(geo::GeometryErrorCode::importUnreadable,
                                     "importMesh: the embedded file " + name + " is missing");
        }
        const std::string unit = textOf(input.feature, "unit", "mm"); // a copy: GCC 13
        double factor = 1.0;
        if (unit == "cm") {
            factor = 10.0;
        } else if (unit == "in") {
            factor = 25.4;
        } else if (unit != "mm") {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "importMesh: unknown unit " + unit);
        }
        geo::TriangleSoup soup = geo::decodeMeshFile(*file->second);
        const geo::Point3d move{valueOf(input.params, "x"), valueOf(input.params, "y"),
                                valueOf(input.params, "z")};
        for (geo::Point3d& point : soup.positions) {
            point = {point.x * factor + move.x, point.y * factor + move.y,
                     point.z * factor + move.z};
        }
        FeatureResult result;
        FeatureOutput output;
        output.body = input.feature.outputs.at(0);
        output.mesh = context.meshKernel->fromTriangles(soup);
        result.outputs.push_back(std::move(output));
        return result;
    }

    Description describe(const ResolvedParams&) const override { return {"importMesh", {}}; }

    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }

    std::vector<std::string> sizeParameters() const override { return {}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeImportMeshType() {
    return std::make_unique<ImportMeshType>();
}
} // namespace detail

} // namespace fission::features
