// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/mesh_import.h"

#include <algorithm>
#include <new>
#include <stdexcept>
#include <utility>

#include "fission/geo/error.h"
#include "fission/geo/mesh_healing.h"
#include "fission/geo/mesh_repair.h"

#include "mesh_readers.h"

namespace fission::io {

namespace {

using Code = MeshImportError::Code;

MeshFile readParts(const std::vector<std::uint8_t>& bytes, MeshFormat format,
                   const core::CancelToken& cancel) {
    switch (format) {
    case MeshFormat::stl:
        return detail::readStl(bytes, cancel);
    case MeshFormat::obj:
        return detail::readObj(bytes, cancel);
    case MeshFormat::threeMf:
        return detail::readThreeMf(bytes, cancel);
    }
    throw MeshImportError(Code::unreadable);
}

geo::TriangleSoup joined(const std::vector<MeshPart>& parts) {
    geo::TriangleSoup all;
    for (const MeshPart& part : parts) {
        const auto first = static_cast<std::uint32_t>(all.positions.size());
        all.positions.insert(all.positions.end(), part.soup.positions.begin(),
                             part.soup.positions.end());
        for (const std::uint32_t index : part.soup.indices) {
            all.indices.push_back(first + index);
        }
    }
    return geo::weldedMesh(all);
}

// Names in a file often name the faces of one body: when the parts only close up together, they
// are one.
void joinOpenParts(MeshFile& file) {
    if (file.parts.size() < 2) {
        return;
    }
    std::size_t apart = 0;
    for (const MeshPart& part : file.parts) {
        apart += geo::openSides(part.soup);
    }
    if (apart == 0 && file.parts.size() <= kMaxMeshBodies) {
        return;
    }
    geo::TriangleSoup all = joined(file.parts);
    if (file.parts.size() > kMaxMeshBodies || geo::openSides(all) < apart) {
        file.parts.clear();
        file.parts.push_back({{}, std::nullopt, std::move(all), {}});
    }
}

// Pieces that run through each other become one skin; the surface inside goes away. Nothing is
// changed when they only stand near each other.
bool mergePieces(geo::MeshHealing& healed, const geo::MeshKernel& kernel,
                 const core::CancelToken& cancel) {
    if (healed.pieces < 2 || !healed.mayOverlap) {
        return false;
    }
    std::vector<geo::TriangleSoup> soups(healed.pieces);
    for (std::size_t t = 0; t < healed.pieceOf.size(); ++t) {
        std::vector<std::uint32_t>& indices = soups[healed.pieceOf[t]].indices;
        indices.insert(indices.end(), {healed.soup.indices[t * 3], healed.soup.indices[t * 3 + 1],
                                       healed.soup.indices[t * 3 + 2]});
    }
    std::vector<std::uint32_t> number(healed.soup.positions.size(), 0);
    std::vector<geo::MeshBody> bodies;
    double apart = 0.0;
    for (geo::TriangleSoup& soup : soups) {
        // Each piece gets its own points, in the order they come up.
        std::vector<std::uint32_t> used = soup.indices;
        std::sort(used.begin(), used.end());
        used.erase(std::unique(used.begin(), used.end()), used.end());
        for (const std::uint32_t point : used) {
            number[point] = static_cast<std::uint32_t>(soup.positions.size());
            soup.positions.push_back(healed.soup.positions[point]);
        }
        for (std::uint32_t& index : soup.indices) {
            index = number[index];
        }
        bodies.push_back(kernel.fromTriangles(soup));
        apart += kernel.report(bodies.back()).volume;
    }
    // Two and two, so that a large one does not take part in every step.
    while (bodies.size() > 1) {
        std::vector<geo::MeshBody> next;
        for (std::size_t i = 0; i < bodies.size(); i += 2) {
            if (cancel.stop_requested()) {
                throw MeshImportError(Code::cancelled);
            }
            next.push_back(i + 1 < bodies.size()
                               ? kernel.boolean(geo::BooleanOp::merge, bodies[i], bodies[i + 1])
                               : bodies[i]);
        }
        bodies = std::move(next);
    }
    if (kernel.report(bodies.front()).volume > apart * (1.0 - 1e-9)) {
        return false;
    }
    healed.soup = kernel.triangles(bodies.front());
    return true;
}

// Repairs one part. Throws when it stays no body.
void repair(MeshPart& part, MeshRepairs& repairs, const geo::MeshKernel& kernel,
            const core::CancelToken& cancel) {
    geo::MeshHealing healed =
        geo::healMesh(part.soup, [&cancel] { return cancel.stop_requested(); });
    if (cancel.stop_requested()) {
        throw MeshImportError(Code::cancelled);
    }
    if (!healed.closed()) {
        throw healed.openGaps > 0 ? MeshImportError(Code::open, healed.openGaps)
        : healed.badEdges > 0     ? MeshImportError(Code::tangled, healed.badEdges)
                                  : MeshImportError(Code::empty);
    }
    try {
        const bool merged = mergePieces(healed, kernel, cancel);
        part.box = kernel.bounds(kernel.fromTriangles(healed.soup));
        repairs.merged += merged ? 1 : 0;
    } catch (const geo::GeometryError&) {
        throw MeshImportError(Code::tangled, 1);
    }
    part.soup = std::move(healed.soup);
    repairs.closedGaps += healed.closedGaps;
    repairs.turned += healed.turned;
    repairs.removed += healed.removed;
    repairs.joinedPoints += healed.joinedPoints;
}

} // namespace

MeshFile importMeshFile(const std::vector<std::uint8_t>& bytes, MeshFormat format,
                        const geo::MeshKernel& kernel, const core::CancelToken& cancel) {
    if (bytes.size() > kMaxMeshFileBytes) {
        throw MeshImportError(Code::tooLarge);
    }
    const auto look = [&cancel] {
        if (cancel.stop_requested()) {
            throw MeshImportError(Code::cancelled);
        }
    };
    try {
        MeshFile file = readParts(bytes, format, cancel);
        for (MeshPart& part : file.parts) {
            look();
            part.soup = geo::weldedMesh(part.soup);
        }
        std::erase_if(file.parts, [](const MeshPart& part) { return part.soup.indices.empty(); });
        if (file.parts.empty()) {
            throw MeshImportError(Code::empty);
        }
        if (format != MeshFormat::threeMf || file.parts.size() > kMaxMeshBodies) {
            joinOpenParts(file); // in a 3MF an object is an object
        }
        std::vector<MeshPart> good;
        std::optional<MeshImportError> problem;
        for (MeshPart& part : file.parts) {
            look();
            try {
                repair(part, file.repairs, kernel, cancel);
            } catch (const MeshImportError& error) {
                if (error.code() == Code::cancelled) {
                    throw;
                }
                ++file.leftOut;
                problem = problem ? problem : error;
                continue;
            }
            good.push_back(std::move(part));
        }
        if (good.empty()) {
            throw MeshImportError(problem->code(), problem->count());
        }
        file.parts = std::move(good);
        file.box = file.parts.front().box;
        for (const MeshPart& part : file.parts) {
            file.box.min = {std::min(file.box.min.x, part.box.min.x),
                            std::min(file.box.min.y, part.box.min.y),
                            std::min(file.box.min.z, part.box.min.z)};
            file.box.max = {std::max(file.box.max.x, part.box.max.x),
                            std::max(file.box.max.y, part.box.max.y),
                            std::max(file.box.max.z, part.box.max.z)};
        }
        return file;
    } catch (const std::bad_alloc&) {
        throw MeshImportError(Code::tooLarge);
    } catch (const std::length_error&) {
        throw MeshImportError(Code::tooLarge);
    }
}

} // namespace fission::io
