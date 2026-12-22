// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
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

/// One body ready to be written: its mesh (from `GeometryKernel::faceTriangles` with
/// `exportTessellation`), the name and the colour the person gave it. Millimetres.
struct MeshForExport {
    std::string name;
    core::Color color;
    geo::TriangleMesh mesh;
    /// Faces that have a colour of their own (AP-3.4a): number of the face in the mesh
    /// (`mesh.faceIds`) -> colour. Only 3MF takes them; STL has no colours, OBJ keeps one per body.
    std::map<std::uint32_t, core::Color> faceColors{};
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

/// A change of filament at a height, for a printer with one nozzle (AP-3.4d): "from `heightMm`
/// print with the filament of the colour `color`".
struct ColorChange {
    double heightMm = 0.0;
    core::Color color;
};

/// The filaments a set of bodies needs: every different colour is one filament, in the order the
/// colours first appear: the colour of a body, then the colours of its faces (AP-3.4b). Names are
/// "Filament 1", "Filament 2", …, or the name the person gave the filament of exactly that colour
/// (`known`), which then also brings its type.
/// `maxSlots` > 0 (the number of colours of the printer, e.g. 4 with an AMS) limits the palette:
/// the first `maxSlots` colours are filaments, every further colour is printed with the filament
/// whose colour is nearest (`slotOf`). 0 = no limit.
struct FilamentSlot {
    std::string name;
    core::Color color;
    std::string type{}; ///< the plastic as slicers call it ("PLA", "PETG"); empty = not known
};
std::vector<FilamentSlot> filamentPalette(const std::vector<MeshForExport>& bodies,
                                          std::size_t maxSlots = 0,
                                          const std::vector<FilamentSlot>& known = {});

/// The plastic of a material, as slicers call it: "PETG", or "PLA" for all kinds of PLA.
const char* plasticOf(core::FilamentMaterial material) noexcept;

/// The filament (counted from 1) that prints `color`: the one of exactly that colour, else the
/// nearest one by the distance of the red, green and blue values. 1 for an empty palette.
int slotOf(const std::vector<FilamentSlot>& palette, const core::Color& color);

/// "#RRGGBB" in capitals.
std::string hexColor(const core::Color& color);

/// The text of `Metadata/model_settings.config` (Bambu Studio and OrcaSlicer): the filament of
/// every object, by the number of the object in the 3MF. `objectIds` follow `bodies`.
std::string slicerObjectSettings(const std::vector<MeshForExport>& bodies,
                                 const std::vector<std::uint32_t>& objectIds,
                                 std::size_t maxSlots = 0);

/// The text of `Metadata/project_settings.config` (a JSON object holding only the filament
/// colours, so the slicer knows how many filaments there are, and their plastic when every one is
/// known). There is no place for the names in it: they are the names of the base materials.
std::string slicerProjectSettings(const std::vector<FilamentSlot>& palette);

/// The text of `Metadata/Prusa_Slicer_custom_gcode_per_print_z.xml`: a colour change at each
/// height.
std::string prusaColorChanges(const std::vector<ColorChange>& changes,
                              const std::vector<FilamentSlot>& palette);

/// Writes a 3MF file: one object per body with its name, in millimetres, coloured by a base
/// material. Shared corners are merged, so every object is a closed mesh. With more than one colour
/// the file also carries the filament of each object and the filament colours (Bambu Studio,
/// OrcaSlicer), and `colorChanges` the changes at heights (PrusaSlicer). Written atomically.
/// False when it could not be written.
///
/// A face with a colour of its own (`MeshForExport::faceColors`) is written as the property of its
/// triangles (a base material per colour), so a slicer that reads them paints those faces; one
/// that does not shows the whole object in the colour of the body. `maxFilaments` limits the
/// filaments as `filamentPalette` does. `known` are the filaments of the project: a colour of
/// theirs is written as a base material with that name ("Red PLA").
bool export3mf(const std::vector<MeshForExport>& bodies, const std::filesystem::path& path,
               const std::vector<ColorChange>& colorChanges = {}, std::size_t maxFilaments = 0,
               const std::vector<FilamentSlot>& known = {});

/// Writes a Wavefront OBJ file (and the colours as `<name>.mtl` next to it): one object per
/// body with its name, in millimetres, shared corners merged, counter-clockwise triangles seen
/// from outside. Both files are written atomically. False when they could not be written.
bool exportObj(const std::vector<MeshForExport>& bodies, const std::filesystem::path& path);

/// Writes STEP text made by `GeometryKernel::exportStep` into a file, atomically.
bool writeTextFile(const std::string& text, const std::filesystem::path& path);

} // namespace fission::io
