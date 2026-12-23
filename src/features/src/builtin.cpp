// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/features/builtin.h"

#include <memory>

namespace fission::features {

namespace detail {
std::unique_ptr<const core::FeatureType> makeBoxType();
std::unique_ptr<const core::FeatureType> makeCylinderType();
void addShapeTypes(core::FeatureRegistry& registry);
std::unique_ptr<const core::FeatureType> makeTextType();
std::unique_ptr<const core::FeatureType> makeCombineType();
std::unique_ptr<const core::FeatureType> makePatternType();
std::unique_ptr<const core::FeatureType> makeMirrorType();
std::unique_ptr<const core::FeatureType> makeKaleidoscopeType();
std::unique_ptr<const core::FeatureType> makePlaceType();
std::unique_ptr<const core::FeatureType> makeDockType();
std::unique_ptr<const core::FeatureType> makeSplitType();
std::unique_ptr<const core::FeatureType> makeFilletType();
std::unique_ptr<const core::FeatureType> makeChamferType();
std::unique_ptr<const core::FeatureType> makePushFaceType();
std::unique_ptr<const core::FeatureType> makeStretchType();
std::unique_ptr<const core::FeatureType> makeRemoveFacesType();
std::unique_ptr<const core::FeatureType> makeOffsetFacesType();
std::unique_ptr<const core::FeatureType> makeFitType();
std::unique_ptr<const core::FeatureType> makeTiltFaceType();
std::unique_ptr<const core::FeatureType> makeShellType();
std::unique_ptr<const core::FeatureType> makeDraftType();
std::unique_ptr<const core::FeatureType> makeImportType();
std::unique_ptr<const core::FeatureType> makeImportMeshType();
std::unique_ptr<const core::FeatureType> makeHeightmapType();
std::unique_ptr<const core::FeatureType> makeDeformType();
std::unique_ptr<const core::FeatureType> makeSmoothCombineType();
std::unique_ptr<const core::FeatureType> makeSketchType();
std::unique_ptr<const core::FeatureType> makeHelperPlaneType();
std::unique_ptr<const core::FeatureType> makeHelperAxisType();
std::unique_ptr<const core::FeatureType> makeHelperPointType();
std::unique_ptr<const core::FeatureType> makeHoleType();
std::unique_ptr<const core::FeatureType> makeThreadType();
std::unique_ptr<const core::FeatureType> makePerforateType();
std::unique_ptr<const core::FeatureType> makeKnurlType();
std::unique_ptr<const core::FeatureType> makeTextureType();
std::unique_ptr<const core::FeatureType> makeEmbossType();
std::unique_ptr<const core::FeatureType> makeMotifType();
std::unique_ptr<const core::FeatureType> makeExtrudeType();
std::unique_ptr<const core::FeatureType> makeRevolveType();
std::unique_ptr<const core::FeatureType> makeSweepType();
std::unique_ptr<const core::FeatureType> makeLoftType();
std::unique_ptr<const core::FeatureType> makeStarGeneratorType();
std::unique_ptr<const core::FeatureType> makeGearType();
std::unique_ptr<const core::FeatureType> makeBoxWithLidType();
std::unique_ptr<const core::FeatureType> makeVaseType();
std::unique_ptr<const core::FeatureType> makeBaubleType();
std::unique_ptr<const core::FeatureType> makeSnowflakeType();
std::unique_ptr<const core::FeatureType> makeCookieCutterType();
} // namespace detail

void registerBuiltinFeatures(core::FeatureRegistry& registry) {
    registry.add(detail::makeBoxType());
    registry.add(detail::makeCylinderType());
    detail::addShapeTypes(registry);
    registry.add(detail::makeTextType());
    registry.add(detail::makeCombineType());
    registry.add(detail::makePatternType());
    registry.add(detail::makeMirrorType());
    registry.add(detail::makeKaleidoscopeType());
    registry.add(detail::makePlaceType());
    registry.add(detail::makeDockType());
    registry.add(detail::makeSplitType());
    registry.add(detail::makeFilletType());
    registry.add(detail::makeChamferType());
    registry.add(detail::makePushFaceType());
    registry.add(detail::makeStretchType());
    registry.add(detail::makeRemoveFacesType());
    registry.add(detail::makeOffsetFacesType());
    registry.add(detail::makeFitType());
    registry.add(detail::makeTiltFaceType());
    registry.add(detail::makeShellType());
    registry.add(detail::makeDraftType());
    registry.add(detail::makeImportType());
    registry.add(detail::makeImportMeshType());
    registry.add(detail::makeHeightmapType());
    registry.add(detail::makeDeformType());
    registry.add(detail::makeSmoothCombineType());
    registry.add(detail::makeSketchType());
    registry.add(detail::makeHelperPlaneType());
    registry.add(detail::makeHelperAxisType());
    registry.add(detail::makeHelperPointType());
    registry.add(detail::makeHoleType());
    registry.add(detail::makeThreadType());
    registry.add(detail::makePerforateType());
    registry.add(detail::makeKnurlType());
    registry.add(detail::makeTextureType());
    registry.add(detail::makeEmbossType());
    registry.add(detail::makeMotifType());
    registry.add(detail::makeExtrudeType());
    registry.add(detail::makeRevolveType());
    registry.add(detail::makeSweepType());
    registry.add(detail::makeLoftType());
    registry.add(detail::makeStarGeneratorType());
    registry.add(detail::makeGearType());
    registry.add(detail::makeBoxWithLidType());
    registry.add(detail::makeVaseType());
    registry.add(detail::makeBaubleType());
    registry.add(detail::makeSnowflakeType());
    registry.add(detail::makeCookieCutterType());
}

} // namespace fission::features
