// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Every value the panel shows has a name in the words of the person, for every kind of step and
// every choice of it, and the unit fits the name. The names stand in Main.qml (`valueLabel`);
// check_translations.py looks after both languages.

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QVariantMap>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"

namespace core = fission::core;
using fission::ui::DocumentModel;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

// name of a value -> its words, as `valueLabel` in Main.qml gives them
QMap<QString, QString> labels() {
    QFile file(QStringLiteral(FISSION_APP_QML_DIR "/Main.qml"));
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(file.readAll());
    const qsizetype start = text.indexOf(QStringLiteral("function valueLabel(name)"));
    const qsizetype end = text.indexOf(QStringLiteral("default: return name"), start);
    REQUIRE(start > 0);
    REQUIRE(end > start);
    static const QRegularExpression line(
        QStringLiteral("case \"(\\w+)\":[^\"]*?qsTr\\(\"([^\"]+)\"\\)"));
    static const QRegularExpression chosen(QStringLiteral("case \"(\\w+)\":\\s*\\n"));
    const QString body = text.mid(start, end - start);
    QMap<QString, QString> found;
    for (auto it = line.globalMatch(body); it.hasNext();) {
        const auto match = it.next();
        if (!found.contains(match.captured(1))) { // the first case counts, as in the program
            found.insert(match.captured(1), match.captured(2));
        }
    }
    for (auto it = chosen.globalMatch(body); it.hasNext();) { // the words depend on the step
        const QString name = it.next().captured(1);
        if (!found.contains(name)) {
            found.insert(name, QStringLiteral("(depends)"));
        }
    }
    return found;
}

// The choices of a kind of step that decide which values it shows.
std::vector<std::map<std::string, std::string>> choicesOf(const std::string& type) {
    const auto each = [](const char* word, std::vector<std::string> values) {
        std::vector<std::map<std::string, std::string>> all;
        for (std::string& value : values) {
            all.push_back({{word, std::move(value)}});
        }
        return all;
    };
    if (type == "deform") {
        auto all = each(
            "kind", {"twist", "bend", "taper", "waves", "bumps", "sphere", "lowPoly", "distort"});
        all.push_back({{"kind", "twist"}, {"twistBy", "perLength"}});
        return all;
    }
    if (type == "pattern") {
        return each("mode", {"linear", "circular", "grid"});
    }
    if (type == "hole") {
        return each("kind", {"plain", "counterbore", "countersink", "nutTrap"});
    }
    if (type == "split") {
        return each("connector", {"none", "pegs", "pinHoles"});
    }
    if (type == "helperPlane") {
        return each("mode", {"offset", "angle", "tangent", "threePoints", "midPlane"});
    }
    if (type == "helperPoint") {
        return each("mode", {"coordinates", "vertex"});
    }
    if (type == "helperAxis") {
        return each("mode", {"twoPoints", "edge"});
    }
    if (type == "perforate") {
        return {{{"pattern", "voronoi"}, {"cutThrough", "depth"}}, {{"pattern", "honeycomb"}}};
    }
    if (type == "heightmap") {
        return each("shape", {"flat", "cylinder"});
    }
    return {{}};
}

} // namespace

TEST_CASE("every value the panel shows has a name, and its unit fits", "[ui][values]") {
    application();
    const QMap<QString, QString> names = labels();
    REQUIRE(names.size() > 60);
    core::FeatureRegistry registry;
    fission::features::registerBuiltinFeatures(registry);
    DocumentModel model{
        std::shared_ptr<const fission::geo::GeometryKernel>(fission::geo::occt::makeKernel())};

    int shown = 0;
    for (const std::string& type : registry.ids()) {
        for (const auto& choice : choicesOf(type)) {
            core::Document document;
            core::FeatureDraft draft = core::defaultDraft(*registry.find(type));
            for (const auto& [word, value] : choice) {
                REQUIRE(draft.texts.contains(word));
                draft.texts[word] = value;
            }
            REQUIRE(document.addFeature(std::move(draft)));
            model.replaceDocument(std::move(document));
            model.waitForCalculation();
            model.selectStep(0);
            for (const QVariant& entry : model.stepValues()) {
                const QVariantMap value = entry.toMap();
                const QString group = value["group"].toString();
                // A place and a turn have a coloured letter, "through" and "axis" are switches.
                if (group == "hidden" || group == "through" || group == "axis" ||
                    !value["axis"].toString().isEmpty()) {
                    continue;
                }
                const QString name = value["labelName"].toString();
                INFO(type << ": " << name.toStdString());
                CHECK(names.contains(name));
                // Percent and "times" stand in the name; the field then has no unit of its own.
                const QString words = names.value(name);
                if (words.contains("(%)") || words.contains("(times)")) {
                    CHECK(value["kind"].toString() == "plain");
                }
                ++shown;
            }
        }
    }
    CHECK(shown > 100);
}

TEST_CASE("a pulled area shows its distance and the slope of its sides, nothing else",
          "[ui][values]") {
    application();
    core::FeatureRegistry registry;
    fission::features::registerBuiltinFeatures(registry);
    DocumentModel model{
        std::shared_ptr<const fission::geo::GeometryKernel>(fission::geo::occt::makeKernel())};
    core::Document document;
    REQUIRE(document.addFeature(core::defaultDraft(*registry.find("extrude"))));
    model.replaceDocument(std::move(document));
    model.selectStep(0);
    QStringList shown;
    for (const QVariant& entry : model.stepValues()) {
        const QVariantMap value = entry.toMap();
        if (value["group"].toString() != "hidden") {
            shown += value["labelName"].toString() + ":" + value["kind"].toString();
        }
    }
    CHECK(shown == QStringList{"distance:length", "sideAngle:angle"});
}
