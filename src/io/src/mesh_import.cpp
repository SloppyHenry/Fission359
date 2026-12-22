// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/mesh_import.h"

#include <algorithm>
#include <new>
#include <stdexcept>
#include <utility>

#include "fission/geo/error.h"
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
        joinOpenParts(file);
        bool first = true;
        for (MeshPart& part : file.parts) {
            look();
            geo::MeshBody body;
            try {
                body = kernel.fromTriangles(part.soup);
            } catch (const geo::GeometryError&) {
                throw MeshImportError(Code::open, geo::openSides(part.soup));
            }
            part.box = kernel.bounds(body);
            const geo::Bounds& box = part.box;
            if (first) {
                file.box = box;
                first = false;
                continue;
            }
            file.box.min = {std::min(file.box.min.x, box.min.x),
                            std::min(file.box.min.y, box.min.y),
                            std::min(file.box.min.z, box.min.z)};
            file.box.max = {std::max(file.box.max.x, box.max.x),
                            std::max(file.box.max.y, box.max.y),
                            std::max(file.box.max.z, box.max.z)};
        }
        return file;
    } catch (const std::bad_alloc&) {
        throw MeshImportError(Code::tooLarge);
    } catch (const std::length_error&) {
        throw MeshImportError(Code::tooLarge);
    }
}

} // namespace fission::io
