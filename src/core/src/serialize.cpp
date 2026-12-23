// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/serialize.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <tuple>
#include <utility>

#include <nlohmann/json.hpp>

namespace fission::core {

namespace {

using Json = nlohmann::json;

// --- words for the enums ------------------------------------------------------------------
// Saved as words, never as numbers: reordering an enum must not change what a file means.

template <class E, std::size_t N> using WordTable = std::array<std::pair<E, const char*>, N>;

constexpr WordTable<QuantityKind, 3> quantityWords{{{QuantityKind::length, "length"},
                                                    {QuantityKind::angle, "angle"},
                                                    {QuantityKind::plain, "plain"}}};
constexpr WordTable<BodyKind, 2> bodyKindWords{
    {{BodyKind::precise, "precise"}, {BodyKind::free, "free"}}};
constexpr WordTable<SketchElementKind, sketchElementKindCount> sketchKindWords{
    {{SketchElementKind::point, "point"},
     {SketchElementKind::line, "line"},
     {SketchElementKind::circle, "circle"},
     {SketchElementKind::arc, "arc"},
     {SketchElementKind::spline, "spline"}}};
constexpr WordTable<ElementKind, 2> elementKindWords{
    {{ElementKind::face, "face"}, {ElementKind::edge, "edge"}}};
constexpr WordTable<ElementShape, 10> elementShapeWords{{{ElementShape::unknown, "unknown"},
                                                         {ElementShape::plane, "plane"},
                                                         {ElementShape::cylinder, "cylinder"},
                                                         {ElementShape::cone, "cone"},
                                                         {ElementShape::sphere, "sphere"},
                                                         {ElementShape::torus, "torus"},
                                                         {ElementShape::freeform, "freeform"},
                                                         {ElementShape::line, "line"},
                                                         {ElementShape::circle, "circle"},
                                                         {ElementShape::curve, "curve"}}};

template <class E, std::size_t N> const char* wordOf(const WordTable<E, N>& table, E value) {
    for (const auto& [e, word] : table) {
        if (e == value) {
            return word;
        }
    }
    return table.front().second;
}

// --- writing ------------------------------------------------------------------------------

std::string hexOf(Color color) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string text = "#";
    for (const std::uint8_t channel : {color.red, color.green, color.blue}) {
        text += digits[channel >> 4];
        text += digits[channel & 0xF];
    }
    return text;
}

Json pointJson(const geo::Point3d& point) {
    return Json::array({point.x, point.y, point.z});
}

Json lookJson(const ElementLook& look) {
    Json neighbourLooks = Json::array();
    for (const NeighbourLook& n : look.neighbourLooks) {
        neighbourLooks.push_back({{"name", n.name},
                                  {"shape", wordOf(elementShapeWords, n.shape)},
                                  {"centroid", pointJson(n.centroid)},
                                  {"direction", pointJson(n.direction)},
                                  {"hasDirection", n.hasDirection},
                                  {"directed", n.directed}});
    }
    return {{"kind", wordOf(elementKindWords, look.kind)},
            {"shape", wordOf(elementShapeWords, look.shape)},
            {"centroid", pointJson(look.centroid)},
            {"direction", pointJson(look.direction)},
            {"hasDirection", look.hasDirection},
            {"directed", look.directed},
            {"size", look.size},
            {"radius", look.radius},
            {"neighbours", look.neighbours},
            {"neighbourLooks", std::move(neighbourLooks)}};
}

Json refJson(const PersistentRef& ref) {
    return {{"kind", wordOf(elementKindWords, ref.kind)},
            {"name", ref.name},
            {"look", lookJson(ref.look)}};
}

Json valueJson(const Value& value) {
    return {{"expression", value.expression}, {"kind", wordOf(quantityWords, value.kind)}};
}

Json sketchJson(const SketchData& sketch) {
    Json elements = Json::array();
    for (const SketchElement& element : sketch.elements) {
        Json points = Json::array();
        for (const SketchPoint& point : element.points) {
            points.push_back(Json::array({point.u, point.v}));
        }
        Json item = {{"id", element.id},
                     {"kind", wordOf(sketchKindWords, element.kind)},
                     {"points", std::move(points)},
                     {"construction", element.construction}};
        if (element.link) { // only a taken-over edge has the field (format 4)
            item["link"] = {{"input", element.link->input}, {"ref", element.link->ref}};
        }
        elements.push_back(std::move(item));
    }
    Json lastNumber = Json::object();
    for (const auto& [kind, word] : sketchKindWords) {
        lastNumber[std::string(1, sketchIdLetter(kind))] =
            sketch.lastNumber[static_cast<std::size_t>(kind)];
    }
    Json rules = Json::array();
    for (const SketchRule& rule : sketch.rules) {
        rules.push_back({{"id", rule.id}, {"kind", rule.kind}, {"elements", rule.elements}});
    }
    Json measures = Json::array();
    for (const SketchMeasure& measure : sketch.measures) {
        measures.push_back({{"id", measure.id},
                            {"kind", measure.kind},
                            {"elements", measure.elements},
                            {"expression", measure.value.expression},
                            {"lastValue", measure.lastValue}});
    }
    Json made = {{"elements", std::move(elements)},
                 {"lastNumber", std::move(lastNumber)},
                 {"rules", std::move(rules)},
                 {"measures", std::move(measures)},
                 {"lastRuleNumber", sketch.lastRuleNumber}};
    if (sketch.kaleidoscope) { // only a sketch with the mode on has the field (format 7)
        made["kaleidoscope"] = {{"n", sketch.kaleidoscope->n},
                                {"mirror", sketch.kaleidoscope->mirror},
                                {"centre", Json::array({sketch.kaleidoscope->centre.u,
                                                        sketch.kaleidoscope->centre.v})}};
    }
    return made;
}

Json featureJson(const Feature& feature) {
    Json params = Json::object();
    for (const auto& [name, value] : feature.params) {
        params[name] = valueJson(value);
    }
    Json texts = Json::object();
    for (const auto& [name, text] : feature.texts) {
        texts[name] = text;
    }
    Json refs = Json::object();
    for (const auto& [name, list] : feature.refs) {
        Json array = Json::array();
        for (const PersistentRef& ref : list) {
            array.push_back(refJson(ref));
        }
        refs[name] = std::move(array);
    }
    Json inputs = Json::array();
    for (const BodyId& id : feature.inputs) {
        inputs.push_back(id.value);
    }
    Json outputs = Json::array();
    for (const BodyId& id : feature.outputs) {
        outputs.push_back(id.value);
    }
    Json json = {{"id", feature.id.value},
                 {"number", feature.number},
                 {"type", feature.type},
                 {"typeVersion", feature.typeVersion},
                 {"label", feature.label},
                 {"params", std::move(params)},
                 {"texts", std::move(texts)},
                 {"refs", std::move(refs)},
                 {"inputs", std::move(inputs)},
                 {"outputs", std::move(outputs)},
                 {"suppressed", feature.suppressed}};
    if (feature.sketch) { // only sketch steps have the field (format 3)
        json["sketch"] = sketchJson(*feature.sketch);
    }
    return json;
}

Json kitJson(const KitState& kit) {
    Json roles = Json::array();
    for (const KitRole& role : kit.roles) {
        Json steps = Json::array();
        for (const FeatureId& step : role.steps) {
            steps.push_back(step.value);
        }
        roles.push_back({{"role", role.role},
                         {"what", role.what},
                         {"steps", std::move(steps)},
                         {"made", role.made},
                         {"measures", role.measures}});
    }
    return {{"kit", kit.kit},           {"version", kit.version}, {"seed", kit.seed},
            {"choices", kit.choices},   {"texts", kit.texts},     {"measures", kit.measures},
            {"roles", std::move(roles)}};
}

Json bodyJson(const Body& body) {
    Json exceptions = Json::array();
    for (const BodyId& id : body.cutExceptions) {
        exceptions.push_back(id.value);
    }
    Json json = {{"id", body.id.value},
                 {"name", body.name},
                 {"color", hexOf(body.color)},
                 {"visible", body.visible},
                 {"hole", body.hole},
                 {"kind", wordOf(bodyKindWords, body.kind)},
                 {"createdBy", body.createdBy.value},
                 {"cutExceptions", std::move(exceptions)}};
    if (!body.faceColors.empty()) { // written only when there is one (format 9)
        Json faces = Json::array();
        for (const FaceColor& entry : body.faceColors) {
            faces.push_back({{"face", entry.face}, {"color", hexOf(entry.color)}});
        }
        json["faceColors"] = std::move(faces);
    }
    return json;
}

// --- reading ------------------------------------------------------------------------------

/// A problem that stops the reading.
struct Fatal {
    LoadProblem problem;
};

using Problems = std::vector<LoadProblem>;

std::string childPath(const std::string& path, const std::string& key) {
    // JSON pointer escaping (RFC 6901).
    std::string escaped;
    for (const char c : key) {
        if (c == '~') {
            escaped += "~0";
        } else if (c == '/') {
            escaped += "~1";
        } else {
            escaped += c;
        }
    }
    return path + "/" + escaped;
}

[[noreturn]] void fail(LoadProblemCode code, std::string path) {
    throw Fatal{{code, std::move(path)}};
}

/// Reads the fields of one JSON object; whatever it was not asked for is reported as unknown.
class ObjectReader {
public:
    ObjectReader(const Json& json, std::string path, Problems& problems)
        : json_(json), path_(std::move(path)), problems_(problems) {
        if (!json.is_object()) {
            fail(LoadProblemCode::wrongType, path_);
        }
    }

    const Json& field(const std::string& key) {
        seen_.insert(key);
        const auto found = json_.find(key);
        if (found == json_.end()) {
            fail(LoadProblemCode::missingField, childPath(path_, key));
        }
        return *found;
    }

    /// A field that may be absent (null when it is).
    const Json* optionalField(const std::string& key) {
        seen_.insert(key);
        const auto found = json_.find(key);
        return found == json_.end() ? nullptr : &*found;
    }

    std::string path(const std::string& key) const { return childPath(path_, key); }

    std::string text(const std::string& key) {
        const Json& value = field(key);
        if (!value.is_string()) {
            fail(LoadProblemCode::wrongType, path(key));
        }
        return value.get<std::string>();
    }

    bool flag(const std::string& key) {
        const Json& value = field(key);
        if (!value.is_boolean()) {
            fail(LoadProblemCode::wrongType, path(key));
        }
        return value.get<bool>();
    }

    int integer(const std::string& key) {
        const Json& value = field(key);
        if (!value.is_number_integer()) {
            fail(LoadProblemCode::wrongType, path(key));
        }
        const auto number = value.get<std::int64_t>();
        if (number < INT32_MIN || number > INT32_MAX) {
            fail(LoadProblemCode::wrongType, path(key));
        }
        return static_cast<int>(number);
    }

    double number(const std::string& key) {
        const Json& value = field(key);
        if (!value.is_number()) {
            fail(LoadProblemCode::wrongType, path(key));
        }
        return value.get<double>();
    }

    const Json& array(const std::string& key) {
        const Json& value = field(key);
        if (!value.is_array()) {
            fail(LoadProblemCode::wrongType, path(key));
        }
        return value;
    }

    const Json& object(const std::string& key) {
        const Json& value = field(key);
        if (!value.is_object()) {
            fail(LoadProblemCode::wrongType, path(key));
        }
        return value;
    }

    template <class E, std::size_t N> E word(const std::string& key, const WordTable<E, N>& table) {
        const std::string text = this->text(key);
        for (const auto& [value, name] : table) {
            if (text == name) {
                return value;
            }
        }
        fail(LoadProblemCode::unknownValue, path(key));
    }

    /// Call when every field is read: reports the ones nobody asked for.
    void finish() {
        for (const auto& item : json_.items()) {
            if (!seen_.contains(item.key())) {
                problems_.push_back({LoadProblemCode::unknownField, path(item.key())});
            }
        }
    }

private:
    const Json& json_;
    std::string path_;
    Problems& problems_;
    std::set<std::string> seen_;
};

Color colorFrom(const std::string& text, const std::string& path) {
    const auto digit = [&](char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + 10;
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + 10;
        }
        fail(LoadProblemCode::wrongType, path);
    };
    if (text.size() != 7 || text[0] != '#') {
        fail(LoadProblemCode::wrongType, path);
    }
    const auto channel = [&](std::size_t at) {
        return static_cast<std::uint8_t>(digit(text[at]) * 16 + digit(text[at + 1]));
    };
    return {channel(1), channel(3), channel(5)};
}

geo::Point3d pointFrom(const Json& json, const std::string& path) {
    if (!json.is_array() || json.size() != 3 ||
        !std::all_of(json.begin(), json.end(), [](const Json& n) { return n.is_number(); })) {
        fail(LoadProblemCode::wrongType, path);
    }
    return {json[0].get<double>(), json[1].get<double>(), json[2].get<double>()};
}

std::vector<std::string> stringsFrom(ObjectReader& reader, const std::string& key) {
    std::vector<std::string> list;
    const Json& array = reader.array(key);
    for (std::size_t i = 0; i < array.size(); ++i) {
        if (!array[i].is_string()) {
            fail(LoadProblemCode::wrongType, childPath(reader.path(key), std::to_string(i)));
        }
        list.push_back(array[i].get<std::string>());
    }
    return list;
}

template <class IdT> std::vector<IdT> idsFrom(ObjectReader& reader, const std::string& key) {
    std::vector<IdT> ids;
    for (std::string& text : stringsFrom(reader, key)) {
        ids.push_back(IdT{std::move(text)});
    }
    return ids;
}

std::map<std::string, std::string> wordsFrom(ObjectReader& reader, const std::string& key) {
    const Json& json = reader.field(key);
    if (!json.is_object()) {
        fail(LoadProblemCode::wrongType, reader.path(key));
    }
    std::map<std::string, std::string> words;
    for (const auto& [name, value] : json.items()) {
        if (!value.is_string()) {
            fail(LoadProblemCode::wrongType, childPath(reader.path(key), name));
        }
        words[name] = value.get<std::string>();
    }
    return words;
}

KitState kitFrom(const Json& json, const std::string& path, Problems& problems) {
    ObjectReader reader(json, path, problems);
    KitState kit;
    kit.kit = reader.text("kit");
    kit.version = reader.integer("version");
    const int seed = reader.integer("seed");
    if (seed < 0) {
        fail(LoadProblemCode::wrongType, reader.path("seed"));
    }
    kit.seed = static_cast<std::uint32_t>(seed);
    kit.choices = wordsFrom(reader, "choices");
    kit.texts = wordsFrom(reader, "texts");
    kit.measures = wordsFrom(reader, "measures");
    const Json& roles = reader.array("roles");
    for (std::size_t i = 0; i < roles.size(); ++i) {
        ObjectReader entry(roles[i], childPath(reader.path("roles"), std::to_string(i)), problems);
        KitRole role;
        role.role = entry.text("role");
        role.what = entry.text("what");
        role.steps = idsFrom<FeatureId>(entry, "steps");
        role.made = wordsFrom(entry, "made");
        role.measures = wordsFrom(entry, "measures");
        entry.finish();
        kit.roles.push_back(std::move(role));
    }
    reader.finish();
    return kit;
}

ElementLook lookFrom(const Json& json, const std::string& path, Problems& problems) {
    ObjectReader reader(json, path, problems);
    ElementLook look;
    look.kind = reader.word("kind", elementKindWords);
    look.shape = reader.word("shape", elementShapeWords);
    look.centroid = pointFrom(reader.field("centroid"), reader.path("centroid"));
    look.direction = pointFrom(reader.field("direction"), reader.path("direction"));
    look.hasDirection = reader.flag("hasDirection");
    look.directed = reader.flag("directed");
    look.size = reader.number("size");
    look.radius = reader.number("radius");
    look.neighbours = stringsFrom(reader, "neighbours");
    const Json& looks = reader.array("neighbourLooks");
    for (std::size_t i = 0; i < looks.size(); ++i) {
        const std::string at = childPath(reader.path("neighbourLooks"), std::to_string(i));
        ObjectReader n(looks[i], at, problems);
        NeighbourLook neighbour;
        neighbour.name = n.text("name");
        neighbour.shape = n.word("shape", elementShapeWords);
        neighbour.centroid = pointFrom(n.field("centroid"), n.path("centroid"));
        neighbour.direction = pointFrom(n.field("direction"), n.path("direction"));
        neighbour.hasDirection = n.flag("hasDirection");
        neighbour.directed = n.flag("directed");
        n.finish();
        look.neighbourLooks.push_back(std::move(neighbour));
    }
    reader.finish();
    return look;
}

Value valueFrom(const Json& json, const std::string& path, Problems& problems) {
    ObjectReader reader(json, path, problems);
    Value value;
    value.expression = reader.text("expression");
    value.kind = reader.word("kind", quantityWords);
    reader.finish();
    return value;
}

SketchData sketchFrom(const Json& json, const std::string& path, Problems& problems) {
    ObjectReader reader(json, path, problems);
    SketchData sketch;
    const Json& elements = reader.array("elements");
    for (std::size_t i = 0; i < elements.size(); ++i) {
        ObjectReader item(elements[i], childPath(reader.path("elements"), std::to_string(i)),
                          problems);
        SketchElement element;
        element.id = item.text("id");
        element.kind = item.word("kind", sketchKindWords);
        const Json& points = item.array("points");
        for (std::size_t p = 0; p < points.size(); ++p) {
            const Json& pair = points[p];
            if (!pair.is_array() || pair.size() != 2 || !pair[0].is_number() ||
                !pair[1].is_number()) {
                fail(LoadProblemCode::wrongType, childPath(item.path("points"), std::to_string(p)));
            }
            element.points.push_back({pair[0].get<double>(), pair[1].get<double>()});
        }
        element.construction = item.flag("construction");
        if (const Json* link = item.optionalField("link")) {
            ObjectReader linkReader(*link, item.path("link"), problems);
            SketchLink made;
            const int input = linkReader.integer("input");
            const int ref = linkReader.integer("ref");
            if (input < 0 || ref < 0) {
                fail(LoadProblemCode::wrongType, item.path("link"));
            }
            made.input = static_cast<std::size_t>(input);
            made.ref = static_cast<std::size_t>(ref);
            linkReader.finish();
            element.link = made;
        }
        item.finish();
        sketch.elements.push_back(std::move(element));
    }
    ObjectReader numbers(reader.object("lastNumber"), reader.path("lastNumber"), problems);
    for (const auto& [kind, word] : sketchKindWords) {
        sketch.lastNumber[static_cast<std::size_t>(kind)] =
            numbers.integer(std::string(1, sketchIdLetter(kind)));
    }
    numbers.finish();
    const Json& rules = reader.array("rules");
    for (std::size_t i = 0; i < rules.size(); ++i) {
        ObjectReader item(rules[i], childPath(reader.path("rules"), std::to_string(i)), problems);
        SketchRule rule;
        rule.id = item.text("id");
        rule.kind = item.text("kind");
        rule.elements = stringsFrom(item, "elements");
        item.finish();
        sketch.rules.push_back(std::move(rule));
    }
    const Json& measures = reader.array("measures");
    for (std::size_t i = 0; i < measures.size(); ++i) {
        ObjectReader item(measures[i], childPath(reader.path("measures"), std::to_string(i)),
                          problems);
        SketchMeasure measure;
        measure.id = item.text("id");
        measure.kind = item.text("kind");
        measure.elements = stringsFrom(item, "elements");
        measure.value.expression = item.text("expression");
        measure.lastValue = item.number("lastValue");
        item.finish();
        sketch.measures.push_back(std::move(measure));
    }
    sketch.lastRuleNumber = reader.integer("lastRuleNumber");
    if (const Json* mode = reader.optionalField("kaleidoscope")) {
        ObjectReader item(*mode, reader.path("kaleidoscope"), problems);
        SketchKaleidoscope made;
        made.n = item.integer("n");
        made.mirror = item.flag("mirror");
        const Json& centre = item.array("centre");
        if (centre.size() != 2 || !centre[0].is_number() || !centre[1].is_number()) {
            fail(LoadProblemCode::wrongType, item.path("centre"));
        } else {
            made.centre = {centre[0].get<double>(), centre[1].get<double>()};
        }
        item.finish();
        if (!kaleidoscopeUsable(made)) {
            fail(LoadProblemCode::inconsistent, reader.path("kaleidoscope"));
        }
        sketch.kaleidoscope = made;
    }
    reader.finish();
    if (!sketch.consistent()) { // repeated ids, a counter behind an id, unusable points
        fail(LoadProblemCode::inconsistent, path);
    }
    return sketch;
}

Feature featureFrom(const Json& json, const std::string& path, Problems& problems) {
    ObjectReader reader(json, path, problems);
    Feature feature;
    feature.id = FeatureId{reader.text("id")};
    feature.number = reader.integer("number");
    feature.type = reader.text("type");
    feature.typeVersion = reader.integer("typeVersion");
    feature.label = reader.text("label");
    for (const auto& [name, value] : reader.object("params").items()) {
        feature.params[name] = valueFrom(value, childPath(reader.path("params"), name), problems);
    }
    for (const auto& [name, value] : reader.object("texts").items()) {
        if (!value.is_string()) {
            fail(LoadProblemCode::wrongType, childPath(reader.path("texts"), name));
        }
        feature.texts[name] = value.get<std::string>();
    }
    for (const auto& [name, list] : reader.object("refs").items()) {
        const std::string listPath = childPath(reader.path("refs"), name);
        if (!list.is_array()) {
            fail(LoadProblemCode::wrongType, listPath);
        }
        std::vector<PersistentRef>& refs = feature.refs[name];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const std::string at = childPath(listPath, std::to_string(i));
            ObjectReader ref(list[i], at, problems);
            PersistentRef parsed;
            parsed.kind = ref.word("kind", elementKindWords);
            parsed.name = ref.text("name");
            parsed.look = lookFrom(ref.field("look"), ref.path("look"), problems);
            ref.finish();
            refs.push_back(std::move(parsed));
        }
    }
    feature.inputs = idsFrom<BodyId>(reader, "inputs");
    feature.outputs = idsFrom<BodyId>(reader, "outputs");
    feature.suppressed = reader.flag("suppressed");
    if (const Json* sketch = reader.optionalField("sketch")) {
        feature.sketch = sketchFrom(*sketch, reader.path("sketch"), problems);
    } else if (feature.type == "sketch") {
        feature.sketch = SketchData{}; // a file of format 2 or older: an empty sketch
    }
    reader.finish();
    return feature;
}

Body bodyFrom(const Json& json, const std::string& path, Problems& problems) {
    ObjectReader reader(json, path, problems);
    Body body;
    body.id = BodyId{reader.text("id")};
    body.name = reader.text("name");
    body.color = colorFrom(reader.text("color"), reader.path("color"));
    body.visible = reader.flag("visible");
    body.hole = reader.flag("hole");
    body.kind = reader.word("kind", bodyKindWords);
    body.createdBy = FeatureId{reader.text("createdBy")};
    body.cutExceptions = idsFrom<BodyId>(reader, "cutExceptions");
    if (const Json* faces = reader.optionalField("faceColors")) {
        if (!faces->is_array()) {
            fail(LoadProblemCode::wrongType, reader.path("faceColors"));
        }
        for (std::size_t i = 0; i < faces->size(); ++i) {
            ObjectReader item((*faces)[i], reader.path("faceColors") + "/" + std::to_string(i),
                              problems);
            FaceColor entry;
            entry.face = item.text("face");
            entry.color = colorFrom(item.text("color"), item.path("color"));
            item.finish();
            // One entry per face, sorted by name: a file that repeats a face is damaged.
            if (entry.face.empty() ||
                (!body.faceColors.empty() && !(body.faceColors.back().face < entry.face))) {
                fail(LoadProblemCode::wrongType, item.path("face"));
            }
            body.faceColors.push_back(std::move(entry));
        }
    }
    reader.finish();
    return body;
}

Parameter parameterFrom(const Json& json, const std::string& path, Problems& problems) {
    ObjectReader reader(json, path, problems);
    Parameter parameter;
    parameter.name = reader.text("name");
    parameter.expression = reader.text("expression");
    parameter.kind = reader.word("kind", quantityWords);
    parameter.comment = reader.text("comment");
    const Json& slider = reader.field("slider"); // null: no slider
    if (slider.is_object()) {
        ObjectReader range(slider, reader.path("slider"), problems);
        SliderRange parsed;
        parsed.min = range.number("min");
        parsed.max = range.number("max");
        parsed.step = range.number("step");
        range.finish();
        if (!parsed.valid()) {
            fail(LoadProblemCode::wrongType, reader.path("slider"));
        }
        parameter.slider = parsed;
    } else if (!slider.is_null()) {
        fail(LoadProblemCode::wrongType, reader.path("slider"));
    }
    reader.finish();
    return parameter;
}

DocumentSettings settingsFrom(const Json& json, const std::string& path, Problems& problems) {
    ObjectReader reader(json, path, problems);
    DocumentSettings settings;
    settings.defaultUnitMillimetres = reader.number("defaultUnitMillimetres");
    const Json& palette = reader.array("palette");
    for (std::size_t i = 0; i < palette.size(); ++i) {
        const std::string at = childPath(reader.path("palette"), std::to_string(i));
        ObjectReader entry(palette[i], at, problems);
        PaletteEntry parsed;
        parsed.key = entry.text("key");
        parsed.color = colorFrom(entry.text("color"), entry.path("color"));
        parsed.custom = entry.flag("custom");
        parsed.name = entry.text("name");
        const auto material = materialFromKey(entry.text("material"));
        if (!material) { // never shown or exported as something else (rule 6)
            fail(LoadProblemCode::wrongType, entry.path("material"));
        }
        parsed.material = *material;
        entry.finish();
        settings.palette.push_back(std::move(parsed));
    }
    // Format 6 (AP-3.1): the id of the printer profile; absent in older files.
    if (const Json* printer = reader.optionalField("printerId")) {
        if (!printer->is_string()) {
            fail(LoadProblemCode::wrongType, reader.path("printerId"));
        }
        settings.printerId = printer->get<std::string>();
    }
    reader.finish();
    return settings;
}

/// The checks that make a document safe to work with: ids exist and are not used twice.
void checkConsistency(const DocumentParts& parts) {
    std::set<std::string> featureIds;
    for (std::size_t i = 0; i < parts.features.size(); ++i) {
        const std::string& id = parts.features[i].id.value;
        if (id.empty() || !featureIds.insert(id).second) {
            fail(LoadProblemCode::inconsistent, "/features/" + std::to_string(i) + "/id");
        }
    }
    std::set<std::string> bodyIds;
    for (std::size_t i = 0; i < parts.bodies.size(); ++i) {
        const std::string& id = parts.bodies[i].id.value;
        if (id.empty() || !bodyIds.insert(id).second) {
            fail(LoadProblemCode::inconsistent, "/bodies/" + std::to_string(i) + "/id");
        }
    }
    if (!groupsFit(parts.groups, parts.features)) {
        fail(LoadProblemCode::inconsistent, "/groups");
    }
    if (parts.rollback && *parts.rollback > parts.features.size()) {
        fail(LoadProblemCode::inconsistent, "/rollback");
    }
    if (parts.lastFeatureNumber < 0) {
        fail(LoadProblemCode::inconsistent, "/lastFeatureNumber");
    }
}

/// Format 10 (AP-5.7b). Each formula carries the name of its measure; it must be the one at that
/// place, so that no value ever lands on another measure.
void readVariants(ObjectReader& reader, DocumentParts& parts, Problems& problems) {
    const Json& variants = reader.array("variants");
    for (std::size_t i = 0; i < variants.size(); ++i) {
        ObjectReader entry(variants[i], childPath(reader.path("variants"), std::to_string(i)),
                           problems);
        Variant variant;
        variant.name = entry.text("name");
        const Json& measures = entry.array("measures");
        for (std::size_t k = 0; k < measures.size(); ++k) {
            ObjectReader measure(measures[k], childPath(entry.path("measures"), std::to_string(k)),
                                 problems);
            if (k >= parts.parameters.size() || measure.text("name") != parts.parameters[k].name) {
                fail(LoadProblemCode::inconsistent, measure.path("name"));
            }
            variant.expressions.push_back(measure.text("expression"));
            measure.finish();
        }
        entry.finish();
        parts.variants.push_back(std::move(variant));
    }
    const Json& active = reader.field("activeVariant"); // null: there are no variants
    if (active.is_string()) {
        const auto name = active.get<std::string>();
        for (std::size_t i = 0; i < parts.variants.size(); ++i) {
            if (parts.variants[i].name == name) {
                parts.activeVariant = i;
                break;
            }
        }
        if (!parts.activeVariant) {
            fail(LoadProblemCode::inconsistent, reader.path("activeVariant"));
        }
    } else if (!active.is_null()) {
        fail(LoadProblemCode::wrongType, reader.path("activeVariant"));
    }
    if (!variantsFit(parts.variants, parts.activeVariant, parts.parameters.size())) {
        fail(LoadProblemCode::inconsistent, reader.path("variants"));
    }
}

DocumentParts partsFrom(const Json& root, Problems& problems) {
    ObjectReader reader(root, "", problems);
    reader.integer("formatVersion"); // read (and checked) before; marks it as known
    DocumentParts parts;
    parts.title = reader.text("title");
    parts.settings = settingsFrom(reader.field("settings"), reader.path("settings"), problems);
    const Json& parameters = reader.array("parameters");
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        parts.parameters.push_back(parameterFrom(
            parameters[i], childPath(reader.path("parameters"), std::to_string(i)), problems));
    }
    readVariants(reader, parts, problems);
    const Json& features = reader.array("features");
    for (std::size_t i = 0; i < features.size(); ++i) {
        parts.features.push_back(featureFrom(
            features[i], childPath(reader.path("features"), std::to_string(i)), problems));
    }
    const Json& bodies = reader.array("bodies");
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        parts.bodies.push_back(
            bodyFrom(bodies[i], childPath(reader.path("bodies"), std::to_string(i)), problems));
    }
    const Json& groups = reader.array("groups"); // format 12
    for (std::size_t i = 0; i < groups.size(); ++i) {
        ObjectReader entry(groups[i], childPath(reader.path("groups"), std::to_string(i)),
                           problems);
        StepGroup group;
        group.id = GroupId{entry.text("id")};
        group.name = entry.text("name");
        group.steps = idsFrom<FeatureId>(entry, "steps");
        group.part = entry.text("part");
        group.partVersion = entry.integer("partVersion");
        if (const Json& kit = entry.field("kit"); !kit.is_null()) { // format 13
            group.kit = kitFrom(kit, entry.path("kit"), problems);
        }
        entry.finish();
        parts.groups.push_back(std::move(group));
    }
    parts.lastFeatureNumber = reader.integer("lastFeatureNumber");
    const Json& rollback = reader.field("rollback");
    if (rollback.is_number_integer() && rollback.get<std::int64_t>() >= 0) {
        parts.rollback = static_cast<std::size_t>(rollback.get<std::int64_t>());
    } else if (!rollback.is_null()) {
        fail(LoadProblemCode::wrongType, reader.path("rollback"));
    }
    reader.finish();
    checkConsistency(parts);
    return parts;
}

LoadResult read(std::string_view text, const MigrationTable& migrations, int targetVersion) {
    LoadResult result;
    try {
        Json root = Json::parse(text.begin(), text.end(), nullptr, /*allow_exceptions=*/false);
        if (root.is_discarded()) {
            fail(LoadProblemCode::notJson, "");
        }
        if (!root.is_object()) {
            fail(LoadProblemCode::wrongType, "");
        }
        const auto versionField = root.find("formatVersion");
        if (versionField == root.end()) {
            fail(LoadProblemCode::missingField, "/formatVersion");
        }
        if (!versionField->is_number_integer()) {
            fail(LoadProblemCode::wrongType, "/formatVersion");
        }
        const std::int64_t version = versionField->get<std::int64_t>();
        if (version > targetVersion) {
            // A file from a newer program: read what we know and say so.
            result.problems.push_back({LoadProblemCode::newerFormat, "/formatVersion"});
        } else {
            for (std::int64_t v = version; v < targetVersion; ++v) {
                const auto step = migrations.find(static_cast<int>(v));
                if (step == migrations.end()) {
                    fail(LoadProblemCode::unsupportedFormat, "/formatVersion");
                }
                step->second(root);
                root["formatVersion"] = v + 1;
            }
        }
        result.document = Document::fromParts(partsFrom(root, result.problems));
    } catch (const Fatal& fatal) {
        result.document.reset();
        result.problems.push_back(fatal.problem);
    } catch (const Json::exception&) {
        // Whatever a migration or a reader did not foresee: a damaged file, not a crash.
        result.document.reset();
        result.problems.push_back({LoadProblemCode::wrongType, ""});
    }
    return result;
}

} // namespace

bool LoadResult::hasFatalProblem() const {
    return std::any_of(problems.begin(), problems.end(), [](const LoadProblem& problem) {
        return problem.code != LoadProblemCode::unknownField &&
               problem.code != LoadProblemCode::newerFormat;
    });
}

std::string toJson(const Document& document) {
    Json parameters = Json::array();
    for (const Parameter& parameter : document.parameters()) {
        parameters.push_back({{"name", parameter.name},
                              {"expression", parameter.expression},
                              {"kind", wordOf(quantityWords, parameter.kind)},
                              {"comment", parameter.comment},
                              {"slider", parameter.slider ? Json({{"min", parameter.slider->min},
                                                                  {"max", parameter.slider->max},
                                                                  {"step", parameter.slider->step}})
                                                          : Json(nullptr)}});
    }
    // The active variant is written without formulas: they are those in `parameters`.
    Json variants = Json::array();
    for (const Variant& variant : document.variants()) {
        Json measures = Json::array();
        for (std::size_t i = 0; i < variant.expressions.size(); ++i) {
            measures.push_back(
                {{"name", document.parameters()[i].name}, {"expression", variant.expressions[i]}});
        }
        variants.push_back({{"name", variant.name}, {"measures", std::move(measures)}});
    }
    Json features = Json::array();
    for (const Feature& feature : document.features()) {
        features.push_back(featureJson(feature));
    }
    Json bodies = Json::array();
    for (const Body& body : document.bodies()) {
        bodies.push_back(bodyJson(body));
    }
    Json groups = Json::array();
    for (const StepGroup& group : document.groups()) {
        Json steps = Json::array();
        for (const FeatureId& step : group.steps) {
            steps.push_back(step.value);
        }
        groups.push_back({{"id", group.id.value},
                          {"name", group.name},
                          {"steps", std::move(steps)},
                          {"part", group.part},
                          {"partVersion", group.partVersion},
                          {"kit", group.kit ? kitJson(*group.kit) : Json(nullptr)}});
    }
    Json palette = Json::array();
    for (const PaletteEntry& entry : document.settings().palette) {
        palette.push_back({{"key", entry.key},
                           {"color", hexOf(entry.color)},
                           {"custom", entry.custom},
                           {"name", entry.name},
                           {"material", materialKey(entry.material)}});
    }
    Json settings = {{"defaultUnitMillimetres", document.settings().defaultUnitMillimetres},
                     {"palette", std::move(palette)}};
    if (!document.settings().printerId.empty()) {
        settings["printerId"] = document.settings().printerId;
    }
    Json root = {{"formatVersion", currentFormatVersion},
                 {"title", document.title},
                 {"settings", std::move(settings)},
                 {"parameters", std::move(parameters)},
                 {"variants", std::move(variants)},
                 {"activeVariant", document.activeVariant()
                                       ? Json(document.variants()[*document.activeVariant()].name)
                                       : Json(nullptr)},
                 {"features", std::move(features)},
                 {"bodies", std::move(bodies)},
                 {"groups", std::move(groups)},
                 {"lastFeatureNumber", document.lastFeatureNumber()},
                 {"rollback", document.rollback() ? Json(*document.rollback()) : Json(nullptr)}};
    return root.dump(2);
}

LoadResult fromJson(std::string_view text) {
    // Version 1 -> 2 (AP-2.9): every measure gets the field `slider`, empty.
    // Version 2 -> 3 (AP-2.1): sketch steps carry the field `sketch`; every other step has none.
    // Nothing to rewrite: a sketch step without the field is an empty sketch on the ground plane.
    // Version 3 -> 4 (AP-2.1f): a sketch element may have the field `link` (a taken-over edge); a
    // missing field means not linked, so there is nothing to rewrite either.
    // Version 4 -> 5 (AP-2.2): a sketch carries `measures` next to `rules`; a sketch that has
    // `rules` but no `measures` gets an empty list.
    // Version 5 -> 6 (AP-3.1): the settings may carry `printerId`; a missing field means none.
    // Version 6 -> 7 (AP-4.9a): a sketch may carry `kaleidoscope` ({n, mirror, centre}); a
    // missing field means the mode is off, so there is nothing to rewrite.
    static const MigrationTable builtIn = {
        {1,
         [](Json& root) {
             const auto found = root.find("parameters");
             if (found == root.end() || !found->is_array()) {
                 return;
             }
             for (Json& parameter : *found) {
                 if (parameter.is_object() && !parameter.contains("slider")) {
                     parameter["slider"] = nullptr;
                 }
             }
         }},
        {2, [](Json&) {}},
        {3, [](Json&) {}},
        {4,
         [](Json& root) {
             const auto features = root.find("features");
             if (features == root.end() || !features->is_array()) {
                 return;
             }
             for (Json& feature : *features) {
                 if (!feature.is_object()) {
                     continue;
                 }
                 const auto sketch = feature.find("sketch");
                 if (sketch == feature.end() || !sketch->is_object()) {
                     continue;
                 }
                 if (sketch->contains("rules") && !sketch->contains("measures")) {
                     (*sketch)["measures"] = Json::array();
                 }
             }
         }},
        {5, [](Json&) {}},
        {6, [](Json&) {}},
        // Version 8 only adds the step type `importMesh` (free-form bodies, AP-4.1b1); nothing to
        // rewrite in older files.
        {7, [](Json&) {}},
        // Version 9: bodies may carry `faceColors` (a missing list = none).
        {8, [](Json&) {}},
        // Version 10: sets of values for the named measures (AP-5.7b); older files have none.
        {9,
         [](Json& root) {
             if (!root.contains("variants")) {
                 root["variants"] = Json::array();
             }
             if (!root.contains("activeVariant")) {
                 root["activeVariant"] = nullptr;
             }
         }},
        // Version 11 (AP-5.5): every filament of the palette has a name and a material. The ones of
        // older files have no name and look as before (matte PLA).
        {10,
         [](Json& root) {
             const auto settings = root.find("settings");
             if (settings == root.end() || !settings->is_object()) {
                 return;
             }
             const auto palette = settings->find("palette");
             if (palette == settings->end() || !palette->is_array()) {
                 return;
             }
             for (Json& entry : *palette) {
                 if (entry.is_object() && !entry.contains("name")) {
                     entry["name"] = "";
                 }
                 if (entry.is_object() && !entry.contains("material")) {
                     entry["material"] = "plaMatte";
                 }
             }
         }},
        // Version 12 (AP-5.3): steps can be put together in groups; older files have none.
        {11,
         [](Json& root) {
             if (!root.contains("groups")) {
                 root["groups"] = Json::array();
             }
         }},
        // Version 13 (AP-5.8): a group can be the work of a kit; older groups are not.
        {12,
         [](Json& root) {
             const auto groups = root.find("groups");
             if (groups == root.end() || !groups->is_array()) {
                 return;
             }
             for (Json& group : *groups) {
                 if (group.is_object() && !group.contains("kit")) {
                     group["kit"] = nullptr;
                 }
             }
         }},
        // Version 14 (AP-5.11): a vase says where its belly and its neck are, how thick its floor
        // is, and what its top and its rim look like. Older ones get what they were made with.
        {13, [](Json& root) {
             const auto features = root.find("features");
             if (features == root.end() || !features->is_array()) {
                 return;
             }
             for (Json& feature : *features) {
                 if (!feature.is_object() || feature.value("type", Json{}) != "vase") {
                     continue;
                 }
                 const auto params = feature.find("params");
                 if (params == feature.end() || !params->is_object()) {
                     continue;
                 }
                 for (const auto& [name, value, kind] :
                      {std::tuple{"bellyHeight", "40", "plain"},
                       std::tuple{"neckHeight", "78", "plain"}, std::tuple{"topOwn", "0", "plain"},
                       std::tuple{"topCorners", "0", "plain"},
                       std::tuple{"topFluting", "0", "plain"}, std::tuple{"floorOwn", "0", "plain"},
                       std::tuple{"floor", "1.6", "length"}, std::tuple{"waves", "0", "plain"},
                       std::tuple{"lip", "0", "length"}}) {
                     if (!params->contains(name)) {
                         (*params)[name] = {{"expression", value}, {"kind", kind}};
                     }
                 }
             }
         }}};
    return read(text, builtIn, currentFormatVersion);
}

LoadResult fromJsonWithMigrations(std::string_view text, const MigrationTable& migrations,
                                  int targetVersion) {
    return read(text, migrations, targetVersion);
}

} // namespace fission::core
