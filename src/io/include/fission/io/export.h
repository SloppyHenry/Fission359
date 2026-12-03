// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/geo/mesh.h"
#include "fission/geo/solid.h"

namespace fission::io {

/// How fine the mesh of an export is (docs/03-architektur.md §6). "Normal" keeps a circle within
/// 0.01 mm of the true shape (rule 12).
enum class ExportQuality { coarse, normal, fine };

/// Chord error and angle for a quality: coarse 0.05 mm / 10°, normal 0.01 mm / 5°,
/// fine 0.005 mm / 3°.
geo::TessellationParams exportTessellation(ExportQuality quality) noexcept;

/// Chord error (mm) and angle (degrees) of a custom quality, kept to a range the kernel can mesh:
/// chord 0.001 to 1 mm, angle 1 to 30 degrees. Anything else is brought to the nearest limit.
geo::TessellationParams customTessellation(double chordMm, double angleDegrees) noexcept;

/// Size in bytes of a binary STL with this many triangles: 84 + 50 per triangle (exact).
std::uint64_t stlFileSize(std::uint64_t triangles) noexcept;

/// A rough size in bytes of a 3MF (zipped XML) with this many triangles; it is an estimate, shown
/// with "about".
std::uint64_t estimate3mfSize(std::uint64_t triangles) noexcept;

/// One body ready to be written: its mesh (from `GeometryKernel::tessellate` with
/// `exportTessellation`), the name and the colour the person gave it. Millimetres.
struct MeshForExport {
    std::string name;
    core::Color color;
    geo::TriangleMesh mesh;
};

/// Lays the bodies out for printing (AP-3.7): each one is moved so that its lowest point lies on
/// the bed (z = 0) and the bodies stand side by side in rows on plates of `bedX` x `bedY` mm with
/// `gap` mm between them. A body that does not fit the rest of a plate starts the next plate; the
/// plates lie side by side along x, `gap` + `bedX` apart, so that one 3MF file shows every plate.
/// A body larger than the bed gets a plate of its own. Returns the plate of each body (0-based,
/// in the order of `bodies`), empty when there are no bodies.
std::vector<int> arrangeOnPlates(std::vector<MeshForExport>& bodies, double bedX, double bedY,
                                 double gap = 5.0);

/// Writes all bodies into one binary STL file (little endian, mm). STL has no names and no
/// colours. The file is written atomically. False when it could not be written.
bool exportStl(const std::vector<MeshForExport>& bodies, const std::filesystem::path& path);

/// Writes a 3MF file: one object per body with its name, in millimetres, coloured by a base
/// material. Shared corners are merged, so every object is a closed mesh. Written atomically.
/// False when it could not be written.
bool export3mf(const std::vector<MeshForExport>& bodies, const std::filesystem::path& path);

/// Writes a Wavefront OBJ file (and the colours as `<name>.mtl` next to it): one object per
/// body with its name, in millimetres, shared corners merged, counter-clockwise triangles seen
/// from outside. Both files are written atomically. False when they could not be written.
bool exportObj(const std::vector<MeshForExport>& bodies, const std::filesystem::path& path);

/// Writes STEP text made by `GeometryKernel::exportStep` into a file, atomically.
bool writeTextFile(const std::string& text, const std::filesystem::path& path);

} // namespace fission::io
