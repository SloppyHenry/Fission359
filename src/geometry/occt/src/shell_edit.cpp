// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "shell_edit.h"

#include "occt_build.h"
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>

namespace fission::geo::occt {

std::optional<NamedSolid> withSkinEdit(const NamedSolid& solid, const SkinEdit& edit,
                                       const char* what) {
    const auto* data = dynamic_cast<const OcctSolidData*>(solid.solid.data());
    if (data == nullptr) {
        return std::nullopt;
    }
    const TopoDS_Shape& shape = data->shape();
    ShapeMap faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    std::map<int, std::string> roleOf;
    for (const NamedFace& face : solid.faces) {
        roleOf[static_cast<int>(face.faceId)] = face.role;
    }
    const auto touched = [&](int number) {
        return edit.replaced.contains(number) || edit.divided.contains(number);
    };

    BRep_Builder builder;
    std::vector<TopoDS_Solid> bodies;
    std::vector<std::pair<std::string, TopoDS_Shape>> roles;
    ElementHistory history;
    int edited = 0;
    for (TopExp_Explorer body(shape, TopAbs_SOLID); body.More(); body.Next()) {
        TopoDS_Solid made;
        builder.MakeSolid(made);
        // The shells the edit touches become one: an opening may join the outside and a hollow.
        TopoDS_Shell skin;
        builder.MakeShell(skin);
        bool here = false;
        for (TopExp_Explorer shell(body.Current(), TopAbs_SHELL); shell.More(); shell.Next()) {
            bool hit = false;
            for (TopExp_Explorer it(shell.Current(), TopAbs_FACE); it.More(); it.Next()) {
                hit = hit || touched(faces.FindIndex(it.Current()));
            }
            if (!hit) {
                builder.Add(made, shell.Current());
            }
            here = here || hit;
            for (TopExp_Explorer it(shell.Current(), TopAbs_FACE); it.More(); it.Next()) {
                const int number = faces.FindIndex(it.Current());
                const std::string& role = roleOf[number];
                if (const auto other = edit.replaced.find(number); other != edit.replaced.end()) {
                    builder.Add(skin, other->second);
                    roles.emplace_back(role, other->second);
                } else if (const auto parts = edit.divided.find(number);
                           parts != edit.divided.end()) {
                    std::vector<std::string> became;
                    for (const TopoDS_Face& piece : parts->second) {
                        builder.Add(skin, piece);
                        became.push_back(role + "#" + std::to_string(became.size() + 1));
                        roles.emplace_back(became.back(), piece);
                    }
                    history.modified.emplace_back(role, std::move(became));
                } else {
                    if (hit) {
                        builder.Add(skin, it.Current());
                    }
                    roles.emplace_back(role, it.Current());
                }
            }
        }
        if (here) {
            ++edited;
            for (const auto& [role, face] : edit.added) {
                builder.Add(skin, face);
                roles.emplace_back(role, face);
            }
            skin.Closed(BRep_Tool::IsClosed(skin));
            builder.Add(made, skin);
        }
        bodies.push_back(made);
    }
    if (edited != 1) {
        return std::nullopt;
    }
    TopoDS_Shape result = bodies.front();
    if (bodies.size() > 1) {
        TopoDS_Compound all;
        builder.MakeCompound(all);
        for (const TopoDS_Solid& body : bodies) {
            builder.Add(all, body);
        }
        result = all;
    }
    NamedSolid named;
    named.solid = validated(result, what);
    ShapeMap made;
    TopExp::MapShapes(result, TopAbs_FACE, made);
    if (static_cast<std::size_t>(made.Extent()) != roles.size()) {
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            std::string(what) + ": not every face got a role");
    }
    for (const auto& [role, face] : roles) {
        named.faces.push_back({static_cast<std::uint32_t>(made.FindIndex(face)), role});
    }
    named.history = std::move(history);
    return named;
}

} // namespace fission::geo::occt
