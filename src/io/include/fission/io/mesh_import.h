// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Mesh files as free-form bodies (AP-4.1c): STL (binary and text), OBJ and 3MF. The bytes come from
// anywhere (downloads): every number in them is checked before it is used, and a file that is cut
// off or damaged is refused with a code the message catalogue knows.

#pragma once

#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/cancel.h"
#include "fission/core/document.h"
#include "fission/geo/mesh.h"
#include "fission/geo/mesh_body.h"

namespace fission::io {

enum class MeshFormat { stl, obj, threeMf };

/// Larger files and meshes are refused (`tooLarge`): they would only bring the program to a stop.
inline constexpr std::size_t kMaxMeshFileBytes = std::size_t{1} << 30U;
inline constexpr std::size_t kMaxMeshTriangles = 10'000'000;
/// A file with more bodies than this is read as one body.
inline constexpr std::size_t kMaxMeshBodies = 200;

/// Why a mesh file cannot be used.
class MeshImportError : public std::exception {
public:
    enum class Code {
        unreadable, ///< Not such a file, damaged or cut off.
        empty,      ///< Nothing in it that is a surface.
        tooLarge,   ///< More than the limits above, or more than fits into memory.
        open,       ///< The surface has gaps that are too large to close; `count` says how many.
        tangled,    ///< At `count` edges it is not clear what is inside.
        cancelled,  ///< The person did not want to wait.
    };

    explicit MeshImportError(Code code, std::size_t count = 0) : code_(code), count_(count) {}

    Code code() const noexcept { return code_; }
    std::size_t count() const noexcept { return count_; }
    const char* what() const noexcept override { return "a mesh file cannot be used"; }

private:
    Code code_;
    std::size_t count_;
};

/// One body of a mesh file.
struct MeshPart {
    std::string name;                 ///< As in the file; empty when it has none.
    std::optional<core::Color> color; ///< The colour in the file, if any.
    geo::TriangleSoup soup;           ///< Welded, in the unit of the file.
    geo::Bounds box;                  ///< Round the part.
};

/// What was repaired, for all parts together (`geo::MeshHealing` says what each one means).
struct MeshRepairs {
    std::size_t closedGaps = 0;
    std::size_t turned = 0;
    std::size_t removed = 0;
    std::size_t joinedPoints = 0;
    std::size_t merged = 0; ///< Parts whose pieces ran through each other and are one skin now.
};

struct MeshFile {
    std::vector<MeshPart> parts;
    geo::Bounds box;        ///< Round all parts.
    bool unitKnown = false; ///< The file says its unit; the lengths are millimetres then.
    MeshRepairs repairs;
    std::size_t skipped = 0;    ///< Things that are no bodies (supports, empty objects).
    std::size_t leftOut = 0;    ///< Bodies that cannot be used, while others can.
    bool colorsReduced = false; ///< A body had several colours; it has the most used one now.
};

/// Reads a mesh file, repairs what can be repaired and makes sure that every part is a closed body
/// `kernel` can calculate with.
/// Parts that only close up together (an OBJ whose groups are the faces of one body) become one.
/// Throws `MeshImportError`.
MeshFile importMeshFile(const std::vector<std::uint8_t>& bytes, MeshFormat format,
                        const geo::MeshKernel& kernel, const core::CancelToken& cancel = {});

} // namespace fission::io
