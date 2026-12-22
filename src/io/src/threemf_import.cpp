// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// 3MF as free-form bodies: every object that stands on the plate is a body, with its name, its
// colour and its place. lib3mf reads the file; what it says is checked here once more.

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "mesh_readers.h"
#include <lib3mf_implicit.hpp>
#include <minizip-ng/mz.h>
#include <minizip-ng/mz_strm.h>
#include <minizip-ng/mz_zip.h>
#include <minizip-ng/mz_zip_rw.h>

namespace fission::io::detail {

namespace {

using Code = MeshImportError::Code;

constexpr std::int64_t kMostUnpacked = std::int64_t{2} << 30U;
constexpr int kMostEntries = 10'000;
constexpr int kDeepest = 32;         // objects in objects in objects ...
constexpr int kMostObjects = 10'000; // looked at, counting repeats

// Unpacks every file of the package once, a piece at a time, and throws the pieces away: a small
// ZIP can unpack to more than any memory holds, and lib3mf loses memory when it meets a damaged
// one. What comes through here has the size it says and the right checksums.
void checkPackage(const std::vector<std::uint8_t>& bytes, const Progress& progress) {
    struct Reader {
        void* handle = mz_zip_reader_create();
        Reader() = default;
        Reader(const Reader&) = delete;
        Reader& operator=(const Reader&) = delete;
        ~Reader() { mz_zip_reader_delete(&handle); }
    } reader;
    if (bytes.empty() ||
        mz_zip_reader_open_buffer(reader.handle, const_cast<std::uint8_t*>(bytes.data()),
                                  static_cast<std::int32_t>(bytes.size()), 0) != MZ_OK) {
        throw MeshImportError(Code::unreadable);
    }
    std::vector<std::uint8_t> piece(std::size_t{1} << 18U);
    std::int64_t unpacked = 0;
    int entries = 0;
    std::int32_t status = mz_zip_reader_goto_first_entry(reader.handle);
    while (status == MZ_OK) {
        mz_zip_file* info = nullptr;
        if (mz_zip_reader_entry_get_info(reader.handle, &info) != MZ_OK || info == nullptr ||
            info->uncompressed_size < 0) {
            throw MeshImportError(Code::unreadable);
        }
        if (info->uncompressed_size > kMostUnpacked - unpacked || ++entries > kMostEntries) {
            throw MeshImportError(Code::tooLarge);
        }
        unpacked += info->uncompressed_size;
        const std::int64_t promised = info->uncompressed_size;
        if (mz_zip_reader_entry_is_dir(reader.handle) != MZ_OK) {
            if (mz_zip_reader_entry_open(reader.handle) != MZ_OK) {
                throw MeshImportError(Code::unreadable);
            }
            std::int64_t got = 0;
            std::int32_t read = 0;
            do {
                progress.look();
                read = mz_zip_reader_entry_read(reader.handle, piece.data(),
                                                static_cast<std::int32_t>(piece.size()));
                got += std::max(read, 0);
            } while (read > 0 && got <= promised);
            // Closing compares the checksum.
            if (mz_zip_reader_entry_close(reader.handle) != MZ_OK || read < 0 || got != promised) {
                throw MeshImportError(Code::unreadable);
            }
        }
        status = mz_zip_reader_goto_next_entry(reader.handle);
    }
    if (status != MZ_END_OF_LIST || entries == 0) {
        throw MeshImportError(Code::unreadable);
    }
}

double millimetres(Lib3MF::eModelUnit unit) {
    switch (unit) {
    case Lib3MF::eModelUnit::MicroMeter:
        return 0.001;
    case Lib3MF::eModelUnit::MilliMeter:
        return 1.0;
    case Lib3MF::eModelUnit::CentiMeter:
        return 10.0;
    case Lib3MF::eModelUnit::Inch:
        return 25.4;
    case Lib3MF::eModelUnit::Foot:
        return 304.8;
    case Lib3MF::eModelUnit::Meter:
        return 1000.0;
    }
    return 1.0;
}

// A place in space as 3MF writes it: a point is a row, the last row moves.
struct Place {
    double m[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};

    static Place of(const Lib3MF::sTransform& transform) {
        Place out;
        for (int row = 0; row < 4; ++row) {
            for (int column = 0; column < 3; ++column) {
                out.m[row][column] = transform.m_Fields[row][column];
            }
        }
        return out;
    }
    geo::Point3d operator()(const geo::Point3d& p) const {
        const auto at = [&](int c) {
            return p.x * m[0][c] + p.y * m[1][c] + p.z * m[2][c] + m[3][c];
        };
        return {at(0), at(1), at(2)};
    }
    // First this one, then `outer`.
    Place in(const Place& outer) const {
        Place out;
        for (int row = 0; row < 4; ++row) {
            for (int column = 0; column < 3; ++column) {
                out.m[row][column] = row == 3 ? outer.m[3][column] : 0.0;
                for (int k = 0; k < 3; ++k) {
                    out.m[row][column] += m[row][k] * outer.m[k][column];
                }
            }
        }
        return out;
    }
    bool mirrors() const {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
                   m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                   m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]) <
               0.0;
    }
};

class Walker {
public:
    Walker(Lib3MF::PModel model, MeshFile& file, Progress& progress)
        : model_(std::move(model)), file_(file), progress_(progress),
          unit_(millimetres(model_->GetUnit())) {}

    void visit(const Lib3MF::PObject& object, const Place& place, const std::string& outerName,
               int depth) {
        progress_.look();
        if (depth > kDeepest || ++looked_ > kMostObjects) {
            throw MeshImportError(Code::tooLarge);
        }
        const std::string own = object->GetName();
        const std::string& name = own.empty() ? outerName : own;
        const Lib3MF::eObjectType type = object->GetType();
        if (type != Lib3MF::eObjectType::Model && type != Lib3MF::eObjectType::Other) {
            ++file_.skipped; // supports and loose surfaces are nothing to work on
            return;
        }
        if (object->IsComponentsObject()) {
            const auto group = model_->GetComponentsObjectByID(object->GetUniqueResourceID());
            for (Lib3MF_uint32 i = 0; i < group->GetComponentCount(); ++i) {
                const auto component = group->GetComponent(i);
                const Place inner =
                    component->HasTransform() ? Place::of(component->GetTransform()) : Place();
                visit(component->GetObjectResource(), inner.in(place), name, depth + 1);
            }
        } else if (object->IsMeshObject()) {
            add(model_->GetMeshObjectByID(object->GetUniqueResourceID()), place, name);
        } else {
            ++file_.skipped;
        }
    }

private:
    void add(const Lib3MF::PMeshObject& mesh, const Place& place, const std::string& name) {
        std::vector<Lib3MF::sTriangle> triangles;
        mesh->GetTriangleIndices(triangles);
        progress_.count(triangles.size());
        std::vector<Lib3MF::sPosition> vertices;
        mesh->GetVertices(vertices);
        if (vertices.size() > kMaxMeshTriangles * 3) {
            throw MeshImportError(Code::tooLarge);
        }
        if (triangles.empty()) {
            ++file_.skipped;
            return;
        }
        MeshPart part;
        part.name = name;
        part.soup.positions.reserve(vertices.size());
        for (const Lib3MF::sPosition& vertex : vertices) {
            geo::Point3d p =
                place({vertex.m_Coordinates[0], vertex.m_Coordinates[1], vertex.m_Coordinates[2]});
            p = {p.x * unit_, p.y * unit_, p.z * unit_};
            for (const double value : {p.x, p.y, p.z}) {
                if (!std::isfinite(value) || std::abs(value) > kLargestCoordinate) {
                    throw MeshImportError(Code::unreadable);
                }
            }
            part.soup.positions.push_back(p);
        }
        const bool mirrored = place.mirrors();
        part.soup.indices.reserve(triangles.size() * 3);
        for (const Lib3MF::sTriangle& triangle : triangles) {
            for (const Lib3MF_uint32 index : triangle.m_Indices) {
                if (index >= vertices.size()) {
                    throw MeshImportError(Code::unreadable);
                }
            }
            part.soup.indices.push_back(triangle.m_Indices[0]);
            part.soup.indices.push_back(triangle.m_Indices[mirrored ? 2 : 1]);
            part.soup.indices.push_back(triangle.m_Indices[mirrored ? 1 : 2]);
        }
        part.color = colorOf(mesh);
        file_.parts.push_back(std::move(part));
    }

    // The colour most triangles have (a body has one colour here).
    std::optional<core::Color> colorOf(const Lib3MF::PMeshObject& mesh) {
        std::vector<Lib3MF::sTriangleProperties> properties;
        mesh->GetAllTriangleProperties(properties);
        std::map<std::pair<Lib3MF_uint32, Lib3MF_uint32>, std::size_t> uses;
        for (const Lib3MF::sTriangleProperties& property : properties) {
            if (property.m_ResourceID != 0) {
                ++uses[{property.m_ResourceID, property.m_PropertyIDs[0]}];
            }
        }
        Lib3MF_uint32 group = 0;
        Lib3MF_uint32 index = 0;
        if (mesh->GetObjectLevelProperty(group, index) && group != 0) {
            std::size_t given = 0;
            for (const auto& [key, count] : uses) {
                given += count;
            }
            // Triangles that say nothing have the colour of the object.
            uses[{group, index}] += std::max(properties.size(), std::size_t{1}) - given;
        }
        std::optional<core::Color> best;
        std::size_t most = 0;
        std::optional<core::Color> seen;
        for (const auto& [key, count] : uses) {
            const std::optional<core::Color> color = lookUp(key.first, key.second);
            if (!color || count == 0) {
                continue;
            }
            file_.colorsReduced = file_.colorsReduced || (seen && !(*seen == *color));
            seen = color;
            if (count > most) {
                most = count;
                best = color;
            }
        }
        return best;
    }

    std::optional<core::Color> lookUp(Lib3MF_uint32 group, Lib3MF_uint32 index) {
        const auto known = colors_.find({group, index});
        if (known != colors_.end()) {
            return known->second;
        }
        std::optional<core::Color> out;
        try {
            const Lib3MF::ePropertyType type = model_->GetPropertyTypeByID(group);
            if (type == Lib3MF::ePropertyType::BaseMaterial) {
                out = colorFrom(model_->GetBaseMaterialGroupByID(group)->GetDisplayColor(index));
            } else if (type == Lib3MF::ePropertyType::Colors) {
                out = colorFrom(model_->GetColorGroupByID(group)->GetColor(index));
            }
        } catch (const Lib3MF::ELib3MFException&) {
            // A colour that is not there: the body gets the usual one.
        }
        colors_[{group, index}] = out;
        return out;
    }

    static core::Color colorFrom(const Lib3MF::sColor& color) {
        core::Color out;
        out.red = color.m_Red;
        out.green = color.m_Green;
        out.blue = color.m_Blue;
        return out;
    }

    Lib3MF::PModel model_;
    MeshFile& file_;
    Progress& progress_;
    double unit_;
    int looked_ = 0;
    std::map<std::pair<Lib3MF_uint32, Lib3MF_uint32>, std::optional<core::Color>> colors_;
};

void stopWhenCancelled(bool* abort, Lib3MF_double /*progress*/,
                       Lib3MF::eProgressIdentifier /*step*/, Lib3MF_pvoid cancel) {
    if (abort != nullptr) {
        *abort = static_cast<const core::CancelToken*>(cancel)->stop_requested();
    }
}

} // namespace

MeshFile readThreeMf(const std::vector<std::uint8_t>& bytes, const core::CancelToken& cancel) {
    Progress progress(cancel);
    checkPackage(bytes, progress);
    MeshFile file;
    file.unitKnown = true;
    try {
        const auto wrapper = Lib3MF::CWrapper::loadLibrary();
        const auto model = wrapper->CreateModel();
        const auto reader = model->QueryReader("3mf");
        reader->SetStrictModeActive(false);
        core::CancelToken token = cancel;
        reader->SetProgressCallback(&stopWhenCancelled, &token);
        reader->ReadFromBuffer(bytes);
        Walker walker(model, file, progress);
        const auto items = model->GetBuildItems();
        while (items->MoveNext()) {
            const auto item = items->GetCurrent();
            walker.visit(item->GetObjectResource(),
                         item->HasObjectTransform() ? Place::of(item->GetObjectTransform())
                                                    : Place(),
                         {}, 0);
        }
    } catch (const Lib3MF::ELib3MFException&) {
        progress.look(); // cancelled looks like an error to the library
        throw MeshImportError(Code::unreadable);
    }
    return file;
}

} // namespace fission::io::detail
