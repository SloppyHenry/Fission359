// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/commands.h"

#include <algorithm>
#include <functional>
#include <map>
#include <utility>

#include "fission/core/sketch_solve.h"

namespace fission::core {

namespace {

// "Set a property of the document to a new value": the pattern behind most commands.
// Two of them with the same key aimed at the same property merge inside a transaction.
template <class T> class SetCommand final : public Command {
public:
    using Read = std::function<std::optional<T>(const Document&)>;
    using Write = std::function<bool(Document&, const T&)>;
    using Label = std::function<CommandDescription(const Document&, const T&)>;

    SetCommand(std::string key, T after, Read read, Write write, Label label)
        : key_(std::move(key)), after_(std::move(after)), read_(std::move(read)),
          write_(std::move(write)), label_(std::move(label)) {}

    ApplyResult apply(Document& document) override {
        if (!known_) {
            const std::optional<T> current = read_(document);
            if (!current) {
                return ApplyResult::refused;
            }
            before_ = *current;
            description_ = label_(document, after_);
            known_ = true;
            if (before_ == after_) {
                return ApplyResult::unchanged;
            }
        }
        return write_(document, after_) ? ApplyResult::applied : ApplyResult::refused;
    }

    void revert(Document& document) override { write_(document, before_); }

    CommandDescription describe() const override { return description_; }

    bool absorb(const Command& next) override {
        const auto* other = dynamic_cast<const SetCommand*>(&next);
        if (other == nullptr || other->key_ != key_) {
            return false;
        }
        after_ = other->after_;
        description_ = other->description_;
        return true;
    }

    bool changesNothing() const override { return known_ && before_ == after_; }

private:
    std::string key_;
    T before_{};
    T after_;
    bool known_ = false;
    Read read_;
    Write write_;
    Label label_;
    CommandDescription description_;
};

CommandDescription featureLabel(const Document& document, const FeatureId& id, std::string key) {
    CommandDescription description{std::move(key), {}};
    if (const Feature* feature = document.findFeature(id)) {
        description.values["type"] = feature->type;
        description.values["number"] = std::to_string(feature->number);
    }
    return description;
}

CommandDescription bodyLabel(const Document& document, const BodyId& id, std::string key) {
    CommandDescription description{std::move(key), {}};
    if (const Body* body = document.findBody(id)) {
        description.values["name"] = body->name;
        if (const Feature* maker = document.findFeature(body->createdBy)) {
            description.values["type"] = maker->type;
            description.values["number"] = std::to_string(maker->number);
        }
    }
    return description;
}

class RestoreVersionCommand final : public Command {
public:
    RestoreVersionCommand(Document version, DocumentSettings current, std::string saved)
        : other_(std::move(version)), current_(std::move(current)), saved_(std::move(saved)) {}

    ApplyResult apply(Document& document) override {
        if (current_) {
            document.setSettings(*current_);
            current_.reset();
        }
        exchange(document);
        return ApplyResult::applied;
    }
    void revert(Document& document) override { exchange(document); }
    CommandDescription describe() const override { return {"restoreVersion", {{"saved", saved_}}}; }

private:
    void exchange(Document& document) {
        const std::uint64_t next = document.revision() + 1;
        std::swap(document, other_);
        document.raiseRevisionTo(next); // results of the other one are never taken for this one's
    }

    Document other_; ///< The state that is not shown: the version, or after `apply` the one before.
    std::optional<DocumentSettings> current_;
    std::string saved_;
};

class RemoveFeatureCommand final : public Command {
public:
    explicit RemoveFeatureCommand(FeatureId id) : id_(std::move(id)) {}

    ApplyResult apply(Document& document) override {
        description_ = featureLabel(document, id_, "removeFeature");
        taken_ = document.takeFeature(id_);
        return taken_ ? ApplyResult::applied : ApplyResult::refused;
    }
    void revert(Document& document) override {
        if (taken_) {
            document.restoreFeature(std::move(*taken_));
            taken_.reset();
        }
    }
    CommandDescription describe() const override { return description_; }

private:
    FeatureId id_;
    std::optional<RemovedFeature> taken_;
    CommandDescription description_;
};

class MoveFeatureCommand final : public Command {
public:
    MoveFeatureCommand(FeatureId id, std::size_t newIndex)
        : id_(std::move(id)), newIndex_(newIndex) {}

    ApplyResult apply(Document& document) override {
        oldIndex_ = document.indexOf(id_);
        description_ = featureLabel(document, id_, "moveFeature");
        return document.moveFeature(id_, newIndex_) ? ApplyResult::applied : ApplyResult::refused;
    }
    void revert(Document& document) override {
        if (oldIndex_) {
            document.moveFeature(id_, *oldIndex_);
        }
    }
    CommandDescription describe() const override { return description_; }

private:
    FeatureId id_;
    std::size_t newIndex_ = 0;
    std::optional<std::size_t> oldIndex_;
    CommandDescription description_;
};

// --- sketches -------------------------------------------------------------------------------

constexpr const char* sketchKindWord(SketchElementKind kind) {
    switch (kind) {
    case SketchElementKind::point:
        return "point";
    case SketchElementKind::line:
        return "line";
    case SketchElementKind::circle:
        return "circle";
    case SketchElementKind::arc:
        return "arc";
    case SketchElementKind::spline:
        return "spline";
    }
    return "line";
}

class RemoveSketchElementCommand final : public Command {
public:
    RemoveSketchElementCommand(FeatureId step, std::string element)
        : step_(std::move(step)), element_(std::move(element)) {}

    ApplyResult apply(Document& document) override {
        description_ = featureLabel(document, step_, "removeSketchElement");
        description_.values["element"] = element_;
        taken_ = document.takeSketchElement(step_, element_);
        return taken_ ? ApplyResult::applied : ApplyResult::refused;
    }
    void revert(Document& document) override {
        if (taken_) {
            document.restoreSketchElement(step_, std::move(*taken_));
            taken_.reset();
        }
    }
    CommandDescription describe() const override { return description_; }

private:
    FeatureId step_;
    std::string element_;
    std::optional<RemovedSketchElement> taken_;
    CommandDescription description_;
};

class MoveSketchPointsCommand final : public Command {
public:
    MoveSketchPointsCommand(FeatureId step, std::vector<SketchPointMove> moves)
        : step_(std::move(step)), after_(std::move(moves)) {}

    ApplyResult apply(Document& document) override {
        if (!known_) {
            const Feature* feature = document.findFeature(step_);
            if (feature == nullptr || !feature->sketch || after_.empty()) {
                return ApplyResult::refused;
            }
            for (const SketchPointMove& move : after_) {
                const SketchElement* element = feature->sketch->find(move.element);
                // an element that follows an edge of a body cannot be moved (AP-2.1f)
                if (element == nullptr || element->link) {
                    return ApplyResult::refused;
                }
                before_.push_back({move.element, element->points});
            }
            description_ = featureLabel(document, step_, "moveSketchPoints");
            description_.values["element"] = after_.front().element;
            description_.values["count"] = std::to_string(after_.size());
            known_ = true;
            if (before_ == after_) {
                return ApplyResult::unchanged;
            }
        }
        if (!write(document, after_)) {
            write(document, before_); // all or nothing
            return ApplyResult::refused;
        }
        return ApplyResult::applied;
    }

    void revert(Document& document) override { write(document, before_); }

    CommandDescription describe() const override { return description_; }

    bool absorb(const Command& next) override {
        const auto* other = dynamic_cast<const MoveSketchPointsCommand*>(&next);
        if (other == nullptr || other->step_ != step_ || other->after_.size() != after_.size()) {
            return false;
        }
        for (std::size_t i = 0; i < after_.size(); ++i) {
            if (other->after_[i].element != after_[i].element) {
                return false;
            }
        }
        after_ = other->after_;
        return true;
    }

    bool changesNothing() const override { return known_ && before_ == after_; }

private:
    bool write(Document& document, const std::vector<SketchPointMove>& moves) const {
        bool all = true;
        for (const SketchPointMove& move : moves) {
            all = document.setSketchPoints(step_, move.element, move.points) && all;
        }
        return all;
    }

    FeatureId step_;
    std::vector<SketchPointMove> before_;
    std::vector<SketchPointMove> after_;
    bool known_ = false;
    CommandDescription description_;
};

/// Changes the rules and measures of a sketch and solves it (AP-2.2b). The first apply computes
/// the sketch after the change once; redo writes that again and undo writes the sketch before,
/// so coordinates come back bit for bit and nothing is solved twice.
class EditSketchConstraintsCommand final : public Command {
public:
    using Change = std::function<bool(SketchData&)>; // false = refused (unknown id, ...)

    EditSketchConstraintsCommand(FeatureId step, Change change, const geo::SketchSolver* solver,
                                 std::string key, std::map<std::string, std::string> values)
        : step_(std::move(step)), change_(std::move(change)), solver_(solver), key_(std::move(key)),
          values_(std::move(values)) {}

    ApplyResult apply(Document& document) override {
        if (!known_) {
            const Feature* feature = document.findFeature(step_);
            if (feature == nullptr || !feature->sketch) {
                return ApplyResult::refused;
            }
            before_ = *feature->sketch;
            after_ = before_;
            if (!change_(after_)) {
                return ApplyResult::refused;
            }
            if (solver_ != nullptr) {
                solveSketch(after_, storedMeasureValues(after_), *solver_);
            }
            description_ = featureLabel(document, step_, key_);
            description_.values.merge(values_);
            known_ = true;
            if (after_ == before_) {
                return ApplyResult::unchanged;
            }
        }
        return document.setSketchData(step_, after_) ? ApplyResult::applied : ApplyResult::refused;
    }

    void revert(Document& document) override { document.setSketchData(step_, before_); }

    CommandDescription describe() const override { return description_; }

private:
    FeatureId step_;
    Change change_;
    const geo::SketchSolver* solver_;
    std::string key_;
    std::map<std::string, std::string> values_;
    bool known_ = false;
    SketchData before_;
    SketchData after_;
    CommandDescription description_;
};

class AddParameterCommand final : public Command {
public:
    explicit AddParameterCommand(Parameter parameter) : parameter_(std::move(parameter)) {}

    ApplyResult apply(Document& document) override {
        index_ = document.parameters().size();
        document.addParameter(parameter_);
        return ApplyResult::applied;
    }
    void revert(Document& document) override { document.removeParameterAt(index_); }
    CommandDescription describe() const override {
        return {"addMeasure", {{"name", parameter_.name}}};
    }

private:
    Parameter parameter_;
    std::size_t index_ = 0;
};

class RemoveParameterCommand final : public Command {
public:
    explicit RemoveParameterCommand(std::string name) : name_(std::move(name)) {}

    ApplyResult apply(Document& document) override {
        const auto index = document.indexOfParameter(name_);
        if (!index) {
            return ApplyResult::refused;
        }
        index_ = *index;
        taken_ = document.parameters()[*index];
        inVariants_ = document.variantExpressionsAt(*index);
        document.removeParameterAt(*index);
        return ApplyResult::applied;
    }
    void revert(Document& document) override {
        document.insertParameter(index_, taken_, inVariants_);
    }
    CommandDescription describe() const override { return {"removeMeasure", {{"name", name_}}}; }

private:
    std::string name_;
    std::size_t index_ = 0;
    Parameter taken_;
    std::vector<std::string> inVariants_;
};

class RenameParameterCommand final : public Command {
public:
    RenameParameterCommand(std::string name, std::string newName)
        : name_(std::move(name)), newName_(std::move(newName)) {}

    ApplyResult apply(Document& document) override {
        if (!known_) {
            const auto index = document.indexOfParameter(name_);
            if (!index) {
                return ApplyResult::refused;
            }
            index_ = *index;
            oldName_ = document.parameters()[*index].name;
            known_ = true;
            if (oldName_ == newName_) {
                return ApplyResult::unchanged;
            }
        }
        return document.setParameterNameAt(index_, newName_) ? ApplyResult::applied
                                                             : ApplyResult::refused;
    }
    void revert(Document& document) override { document.setParameterNameAt(index_, oldName_); }
    CommandDescription describe() const override {
        return {"renameMeasure", {{"name", oldName_}, {"value", newName_}}};
    }

private:
    std::string name_;
    std::string newName_;
    std::string oldName_;
    std::size_t index_ = 0;
    bool known_ = false;
};

} // namespace

// --- AddFeatureCommand --------------------------------------------------------------------

AddFeatureCommand::AddFeatureCommand(FeatureDraft draft, std::optional<std::size_t> position)
    : draft_(std::move(draft)), position_(position) {}

ApplyResult AddFeatureCommand::apply(Document& document) {
    if (taken_) { // redo: same ids, same place, same number
        document.restoreFeature(std::move(*taken_));
        taken_.reset();
        document.setLastFeatureNumber(numberAfter_);
        return ApplyResult::applied;
    }
    numberBefore_ = document.lastFeatureNumber();
    const std::string type = draft_.type;
    const auto added = document.addFeature(draft_, position_);
    if (!added) {
        return ApplyResult::refused;
    }
    id_ = added;
    numberAfter_ = document.lastFeatureNumber();
    type_ = type;
    number_ = numberAfter_;
    return ApplyResult::applied;
}

void AddFeatureCommand::revert(Document& document) {
    if (id_) {
        taken_ = document.takeFeature(*id_);
        document.setLastFeatureNumber(numberBefore_);
    }
}

CommandDescription AddFeatureCommand::describe() const {
    return {"addFeature", {{"type", type_}, {"number", std::to_string(number_)}}};
}

namespace {

class ImportFileCommand final : public Command {
public:
    ImportFileCommand(std::string fileName, Bytes bytes, std::vector<ImportedPart> parts)
        : fileName_(std::move(fileName)), content_(std::make_shared<const Bytes>(std::move(bytes))),
          parts_(std::move(parts)) {}

    ApplyResult apply(Document& document) override {
        if (!taken_.empty()) { // redo: same file, same ids, same places
            document.putAsset(assetName_, content_);
            for (RemovedFeature& removed : taken_) {
                document.restoreFeature(std::move(removed));
            }
            taken_.clear();
            document.setLastFeatureNumber(numberAfter_);
            return ApplyResult::applied;
        }
        if (parts_.empty()) {
            return ApplyResult::refused;
        }
        numberBefore_ = document.lastFeatureNumber();
        assetName_ = document.addAsset(fileName_, *content_);
        content_ = document.assets().at(assetName_);
        ids_.clear();
        for (const ImportedPart& part : parts_) {
            FeatureDraft draft = part.draft;
            draft.texts["asset"] = assetName_;
            const auto added = document.addFeature(std::move(draft));
            if (!added) {
                undoPartial(document);
                return ApplyResult::refused;
            }
            ids_.push_back(*added);
            const Feature* feature = document.findFeature(*added);
            if (feature != nullptr && !feature->outputs.empty()) {
                if (!part.bodyName.empty()) {
                    document.setBodyName(feature->outputs.front(), part.bodyName);
                }
                if (part.color) {
                    document.setBodyColor(feature->outputs.front(), *part.color);
                }
            }
        }
        numberAfter_ = document.lastFeatureNumber();
        return ApplyResult::applied;
    }

    void revert(Document& document) override {
        taken_.clear();
        for (auto id = ids_.rbegin(); id != ids_.rend(); ++id) {
            if (auto removed = document.takeFeature(*id)) {
                taken_.insert(taken_.begin(), std::move(*removed));
            }
        }
        document.removeAsset(assetName_);
        document.setLastFeatureNumber(numberBefore_);
    }

    CommandDescription describe() const override {
        return {"importFile", {{"file", fileName_}, {"count", std::to_string(parts_.size())}}};
    }

private:
    void undoPartial(Document& document) {
        for (auto id = ids_.rbegin(); id != ids_.rend(); ++id) {
            document.takeFeature(*id);
        }
        ids_.clear();
        document.removeAsset(assetName_);
        document.setLastFeatureNumber(numberBefore_);
    }

    std::string fileName_;
    std::shared_ptr<const Bytes> content_;
    std::vector<ImportedPart> parts_;
    std::string assetName_;
    std::vector<FeatureId> ids_;
    std::vector<RemovedFeature> taken_; // while undone, in the order of the recipe
    int numberBefore_ = 0;
    int numberAfter_ = 0;
};

class ReplaceFileCommand final : public Command {
public:
    ReplaceFileCommand(FeatureId step, std::string fileName, Bytes bytes)
        : step_(std::move(step)), fileName_(std::move(fileName)),
          content_(std::make_shared<const Bytes>(std::move(bytes))) {}

    ApplyResult apply(Document& document) override {
        const Feature* step = document.findFeature(step_);
        if (step == nullptr) {
            return ApplyResult::refused;
        }
        const auto word = step->texts.find("asset");
        if (word == step->texts.end() || word->second.empty()) {
            return ApplyResult::refused;
        }
        before_ = word->second;
        const auto old = document.assets().find(before_);
        if (old != document.assets().end() && *old->second == *content_) {
            return ApplyResult::unchanged;
        }
        const bool shared = std::ranges::any_of(document.features(), [&](const Feature& other) {
            const auto file = other.texts.find("asset");
            return other.id != step_ && file != other.texts.end() && file->second == before_;
        });
        taken_ = shared || old == document.assets().end() ? nullptr : old->second;
        if (taken_) {
            document.removeAsset(before_);
        }
        if (now_.empty()) {
            now_ = document.addAsset(fileName_, *content_);
            content_ = document.assets().at(now_);
        } else { // redo: the same name
            document.putAsset(now_, content_);
        }
        document.setFeatureText(step_, "asset", now_);
        return ApplyResult::applied;
    }

    void revert(Document& document) override {
        document.removeAsset(now_);
        if (taken_) {
            document.putAsset(before_, taken_);
        }
        document.setFeatureText(step_, "asset", before_);
    }

    CommandDescription describe() const override { return {"replaceFile", {{"file", fileName_}}}; }

private:
    FeatureId step_;
    std::string fileName_;
    std::shared_ptr<const Bytes> content_;
    std::shared_ptr<const Bytes> taken_; // the file it had, when it left the project
    std::string before_;
    std::string now_;
};

} // namespace

std::unique_ptr<Command> makeReplaceFile(FeatureId step, std::string fileName, Bytes bytes) {
    return std::make_unique<ReplaceFileCommand>(std::move(step), std::move(fileName),
                                                std::move(bytes));
}

std::unique_ptr<Command> makeImportFile(std::string fileName, Bytes bytes,
                                        std::vector<ImportedPart> parts) {
    return std::make_unique<ImportFileCommand>(std::move(fileName), std::move(bytes),
                                               std::move(parts));
}

// --- factories ----------------------------------------------------------------------------

std::unique_ptr<Command> makeRemoveFeature(FeatureId id) {
    return std::make_unique<RemoveFeatureCommand>(std::move(id));
}

std::unique_ptr<Command> makeMoveFeature(FeatureId id, std::size_t newIndex) {
    return std::make_unique<MoveFeatureCommand>(std::move(id), newIndex);
}

std::unique_ptr<Command> makeSetFeatureValue(FeatureId id, std::string name,
                                             std::string expression) {
    std::string key = "value/" + id.value + "/" + name;
    return std::make_unique<SetCommand<std::string>>(
        std::move(key), std::move(expression),
        [id, name](const Document& document) -> std::optional<std::string> {
            const Feature* feature = document.findFeature(id);
            if (feature == nullptr) {
                return std::nullopt;
            }
            const auto found = feature->params.find(name);
            if (found == feature->params.end()) {
                return std::nullopt;
            }
            return found->second.expression;
        },
        [id, name](Document& document, const std::string& value) {
            return document.setFeatureValue(id, name, value);
        },
        [id, name](const Document& document, const std::string& value) {
            CommandDescription description = featureLabel(document, id, "setValue");
            description.values["field"] = name;
            description.values["value"] = value;
            return description;
        });
}

std::unique_ptr<Command> makeSetFeatureValueOr(FeatureId id, std::string name,
                                               std::string expression, Value standard) {
    std::string key = "value/" + id.value + "/" + name;
    return std::make_unique<SetCommand<std::string>>(
        std::move(key), std::move(expression),
        [id, name, standard](const Document& document) -> std::optional<std::string> {
            const Feature* feature = document.findFeature(id);
            if (feature == nullptr) {
                return std::nullopt;
            }
            const auto found = feature->params.find(name);
            return found != feature->params.end() ? found->second.expression : standard.expression;
        },
        [id, name, kind = standard.kind](Document& document, const std::string& value) {
            return document.addFeatureValue(id, name, {value, kind});
        },
        [id, name](const Document& document, const std::string& value) {
            CommandDescription description = featureLabel(document, id, "setValue");
            description.values["field"] = name;
            description.values["value"] = value;
            return description;
        });
}

std::unique_ptr<Command> makeSetFeatureText(FeatureId id, std::string name, std::string text) {
    std::string key = "text/" + id.value + "/" + name;
    return std::make_unique<SetCommand<std::string>>(
        std::move(key), std::move(text),
        [id, name](const Document& document) -> std::optional<std::string> {
            const Feature* feature = document.findFeature(id);
            if (feature == nullptr) {
                return std::nullopt;
            }
            const auto found = feature->texts.find(name);
            if (found == feature->texts.end()) {
                return std::nullopt;
            }
            return found->second;
        },
        [id, name](Document& document, const std::string& value) {
            return document.setFeatureText(id, name, value);
        },
        [id, name](const Document& document, const std::string& value) {
            CommandDescription description = featureLabel(document, id, "setText");
            description.values["field"] = name;
            description.values["value"] = value;
            return description;
        });
}

std::unique_ptr<Command> makeSetFeatureTextOr(FeatureId id, std::string name, std::string text,
                                              std::string standard) {
    std::string key = "text/" + id.value + "/" + name;
    return std::make_unique<SetCommand<std::string>>(
        std::move(key), std::move(text),
        [id, name, standard](const Document& document) -> std::optional<std::string> {
            const Feature* feature = document.findFeature(id);
            if (feature == nullptr) {
                return std::nullopt;
            }
            const auto found = feature->texts.find(name);
            return found != feature->texts.end() ? found->second : standard;
        },
        [id, name](Document& document, const std::string& value) {
            return document.addFeatureText(id, name, value);
        },
        [id, name](const Document& document, const std::string& value) {
            CommandDescription description = featureLabel(document, id, "setText");
            description.values["field"] = name;
            description.values["value"] = value;
            return description;
        });
}

std::unique_ptr<Command> makeSetFeatureRefs(FeatureId id, std::string slot,
                                            std::vector<PersistentRef> refs) {
    std::string key = "refs/" + id.value + "/" + slot;
    return std::make_unique<SetCommand<std::vector<PersistentRef>>>(
        std::move(key), std::move(refs),
        [id, slot](const Document& document) -> std::optional<std::vector<PersistentRef>> {
            const Feature* feature = document.findFeature(id);
            if (feature == nullptr) {
                return std::nullopt;
            }
            const auto found = feature->refs.find(slot);
            return found != feature->refs.end() ? found->second : std::vector<PersistentRef>{};
        },
        [id, slot](Document& document, const std::vector<PersistentRef>& value) {
            return document.setFeatureRefs(id, slot, value);
        },
        [id](const Document& document, const std::vector<PersistentRef>&) {
            return featureLabel(document, id, "setRefs");
        });
}

std::unique_ptr<Command> makeSetFeatureInputs(FeatureId id, std::vector<BodyId> inputs) {
    std::string key = "inputs/" + id.value;
    return std::make_unique<SetCommand<std::vector<BodyId>>>(
        std::move(key), std::move(inputs),
        [id](const Document& document) -> std::optional<std::vector<BodyId>> {
            const Feature* feature = document.findFeature(id);
            return feature != nullptr ? std::optional(feature->inputs) : std::nullopt;
        },
        [id](Document& document, const std::vector<BodyId>& value) {
            return document.setFeatureInputs(id, value);
        },
        [id](const Document& document, const std::vector<BodyId>&) {
            return featureLabel(document, id, "setInputs");
        });
}

std::unique_ptr<Command> makeSetFeatureLabel(FeatureId id, std::string label) {
    std::string key = "label/" + id.value;
    return std::make_unique<SetCommand<std::string>>(
        std::move(key), std::move(label),
        [id](const Document& document) -> std::optional<std::string> {
            const Feature* feature = document.findFeature(id);
            return feature != nullptr ? std::optional<std::string>(feature->label) : std::nullopt;
        },
        [id](Document& document, const std::string& value) {
            return document.setFeatureLabel(id, value);
        },
        [id](const Document& document, const std::string& value) {
            CommandDescription description = featureLabel(document, id, "setLabel");
            description.values["name"] = value;
            return description;
        });
}

std::unique_ptr<Command> makeSetFeatureSuppressed(FeatureId id, bool suppressed) {
    std::string key = "suppressed/" + id.value;
    return std::make_unique<SetCommand<bool>>(
        std::move(key), suppressed,
        [id](const Document& document) -> std::optional<bool> {
            const Feature* feature = document.findFeature(id);
            return feature != nullptr ? std::optional<bool>(feature->suppressed) : std::nullopt;
        },
        [id](Document& document, const bool& value) {
            return document.setFeatureSuppressed(id, value);
        },
        [id](const Document& document, const bool& value) {
            return featureLabel(document, id, value ? "suppress" : "unsuppress");
        });
}

std::unique_ptr<Command> makeSetRollback(std::optional<std::size_t> count) {
    return std::make_unique<SetCommand<std::optional<std::size_t>>>(
        "rollback", count,
        [](const Document& document) -> std::optional<std::optional<std::size_t>> {
            return document.rollback();
        },
        [](Document& document, const std::optional<std::size_t>& value) {
            document.setRollback(value);
            return true;
        },
        [](const Document&, const std::optional<std::size_t>& value) {
            CommandDescription description{"setRollback", {}};
            description.values["count"] = value ? std::to_string(*value) : std::string();
            return description;
        });
}

std::unique_ptr<Command> makeSetBodyName(BodyId id, std::string name) {
    std::string key = "bodyName/" + id.value;
    return std::make_unique<SetCommand<std::string>>(
        std::move(key), std::move(name),
        [id](const Document& document) -> std::optional<std::string> {
            const Body* body = document.findBody(id);
            return body != nullptr ? std::optional<std::string>(body->name) : std::nullopt;
        },
        [id](Document& document, const std::string& value) {
            return document.setBodyName(id, value);
        },
        [id](const Document& document, const std::string& value) {
            CommandDescription description = bodyLabel(document, id, "nameBody");
            description.values["value"] = value;
            return description;
        });
}

std::unique_ptr<Command> makeSetBodyColor(BodyId id, Color color) {
    std::string key = "bodyColor/" + id.value;
    return std::make_unique<SetCommand<Color>>(
        std::move(key), color,
        [id](const Document& document) -> std::optional<Color> {
            const Body* body = document.findBody(id);
            return body != nullptr ? std::optional<Color>(body->color) : std::nullopt;
        },
        [id](Document& document, const Color& value) { return document.setBodyColor(id, value); },
        [id](const Document& document, const Color&) {
            return bodyLabel(document, id, "colorBody");
        });
}

std::unique_ptr<Command> makeSetFaceColor(BodyId id, std::string face, std::optional<Color> color) {
    std::string key = "faceColor/" + id.value + "/" + face;
    return std::make_unique<SetCommand<std::optional<Color>>>(
        std::move(key), color,
        [id, face](const Document& document) -> std::optional<std::optional<Color>> {
            const Body* body = document.findBody(id);
            if (body == nullptr) {
                return std::nullopt;
            }
            for (const FaceColor& entry : body->faceColors) {
                if (entry.face == face) {
                    return std::optional<Color>(entry.color);
                }
            }
            return std::optional<Color>();
        },
        [id, face](Document& document, const std::optional<Color>& value) {
            return document.setFaceColor(id, face, value);
        },
        [id](const Document& document, const std::optional<Color>&) {
            return bodyLabel(document, id, "colorFace");
        });
}

std::unique_ptr<Command> makeSetBodyVisible(BodyId id, bool visible) {
    std::string key = "bodyVisible/" + id.value;
    return std::make_unique<SetCommand<bool>>(
        std::move(key), visible,
        [id](const Document& document) -> std::optional<bool> {
            const Body* body = document.findBody(id);
            return body != nullptr ? std::optional<bool>(body->visible) : std::nullopt;
        },
        [id](Document& document, const bool& value) { return document.setBodyVisible(id, value); },
        [id](const Document& document, const bool& value) {
            return bodyLabel(document, id, value ? "showBody" : "hideBody");
        });
}

std::unique_ptr<Command> makeSetBodyHole(BodyId id, bool hole) {
    std::string key = "bodyHole/" + id.value;
    return std::make_unique<SetCommand<bool>>(
        std::move(key), hole,
        [id](const Document& document) -> std::optional<bool> {
            const Body* body = document.findBody(id);
            return body != nullptr ? std::optional<bool>(body->hole) : std::nullopt;
        },
        [id](Document& document, const bool& value) { return document.setBodyHole(id, value); },
        [id](const Document& document, const bool& value) {
            return bodyLabel(document, id, value ? "holeBody" : "solidBody");
        });
}

std::unique_ptr<Command> makeSetBodyCutExceptions(BodyId id, std::vector<BodyId> exceptions) {
    std::string key = "bodyCutExceptions/" + id.value;
    return std::make_unique<SetCommand<std::vector<BodyId>>>(
        std::move(key), std::move(exceptions),
        [id](const Document& document) -> std::optional<std::vector<BodyId>> {
            const Body* body = document.findBody(id);
            return body != nullptr ? std::optional(body->cutExceptions) : std::nullopt;
        },
        [id](Document& document, const std::vector<BodyId>& value) {
            return document.setBodyCutExceptions(id, value);
        },
        [id](const Document& document, const std::vector<BodyId>&) {
            return bodyLabel(document, id, "cutTargets");
        });
}

std::unique_ptr<Command> makeRestoreVersion(Document version, DocumentSettings current,
                                            std::string saved) {
    return std::make_unique<RestoreVersionCommand>(std::move(version), std::move(current),
                                                   std::move(saved));
}

// --- groups of steps ----------------------------------------------------------------------

namespace {

/// Whatever changes the groups: undo puts all of them back. Redo writes the state it made, so that
/// a new group keeps its id.
class GroupsCommand final : public Command {
public:
    using Change = std::function<bool(Document&)>;
    using Describe = std::function<CommandDescription(const Document&)>;

    GroupsCommand(Change change, Describe describe)
        : change_(std::move(change)), describe_(std::move(describe)) {}

    ApplyResult apply(Document& document) override {
        if (after_) {
            return document.setGroups(*after_) ? ApplyResult::applied : ApplyResult::refused;
        }
        description_ = describe_(document);
        before_ = document.groups();
        if (!change_(document)) {
            return ApplyResult::refused;
        }
        if (document.groups() == before_) {
            return ApplyResult::unchanged;
        }
        after_ = document.groups();
        return ApplyResult::applied;
    }
    void revert(Document& document) override { document.setGroups(before_); }
    CommandDescription describe() const override { return description_; }

private:
    Change change_;
    Describe describe_;
    std::vector<StepGroup> before_;
    std::optional<std::vector<StepGroup>> after_;
    CommandDescription description_;
};

std::string groupName(const Document& document, const GroupId& id) {
    const StepGroup* group = document.findGroup(id);
    return group != nullptr ? group->name : std::string();
}

class AddAssetCommand final : public Command {
public:
    AddAssetCommand(std::string name, std::shared_ptr<const Bytes> content)
        : name_(std::move(name)), content_(std::move(content)) {}

    ApplyResult apply(Document& document) override {
        if (document.assets().contains(name_)) {
            return ApplyResult::refused;
        }
        return document.putAsset(name_, content_) ? ApplyResult::applied : ApplyResult::refused;
    }
    void revert(Document& document) override { document.removeAsset(name_); }
    CommandDescription describe() const override { return {"addAsset", {{"file", name_}}}; }

private:
    std::string name_;
    std::shared_ptr<const Bytes> content_;
};

} // namespace

std::unique_ptr<Command> makeAddGroup(std::string name, std::vector<FeatureId> steps,
                                      std::string part, int partVersion) {
    return std::make_unique<GroupsCommand>(
        [name, steps = std::move(steps), part = std::move(part), partVersion](Document& document) {
            return document.addGroup(name, steps, part, partVersion).has_value();
        },
        [name](const Document&) { return CommandDescription{"addGroup", {{"name", name}}}; });
}

std::unique_ptr<Command> makeRemoveGroup(GroupId id) {
    return std::make_unique<GroupsCommand>(
        [id](Document& document) {
            std::vector<StepGroup> groups = document.groups();
            return std::erase_if(groups, [&](const StepGroup& g) { return g.id == id; }) > 0 &&
                   document.setGroups(std::move(groups));
        },
        [id](const Document& document) {
            return CommandDescription{"removeGroup", {{"name", groupName(document, id)}}};
        });
}

std::unique_ptr<Command> makeSetGroupName(GroupId id, std::string name) {
    return std::make_unique<GroupsCommand>(
        [id, name](Document& document) { return document.setGroupName(id, name); },
        [id, name](const Document& document) {
            return CommandDescription{"nameGroup",
                                      {{"name", groupName(document, id)}, {"value", name}}};
        });
}

std::unique_ptr<Command> makeSetGroup(StepGroup group) {
    const std::string name = group.name;
    return std::make_unique<GroupsCommand>(
        [group = std::move(group)](Document& document) {
            std::vector<StepGroup> groups = document.groups();
            const auto old = std::ranges::find(groups, group.id, &StepGroup::id);
            if (old == groups.end()) {
                groups.push_back(group);
            } else {
                *old = group;
            }
            return document.setGroups(std::move(groups));
        },
        [name](const Document&) { return CommandDescription{"setGroup", {{"name", name}}}; });
}

std::unique_ptr<Command> makeAddAsset(std::string name, std::shared_ptr<const Bytes> content) {
    return std::make_unique<AddAssetCommand>(std::move(name), std::move(content));
}

std::unique_ptr<Command> makeAddParameter(Parameter parameter) {
    return std::make_unique<AddParameterCommand>(std::move(parameter));
}

std::unique_ptr<Command> makeRemoveParameter(std::string name) {
    return std::make_unique<RemoveParameterCommand>(std::move(name));
}

std::unique_ptr<Command> makeSetParameterExpression(std::string name, std::string expression) {
    std::string key = "measure/" + name;
    return std::make_unique<SetCommand<std::string>>(
        std::move(key), std::move(expression),
        [name](const Document& document) -> std::optional<std::string> {
            const Parameter* parameter = document.findParameter(name);
            return parameter != nullptr ? std::optional<std::string>(parameter->expression)
                                        : std::nullopt;
        },
        [name](Document& document, const std::string& value) {
            return document.setParameterExpression(name, value);
        },
        [name](const Document&, const std::string& value) {
            return CommandDescription{"setMeasure", {{"name", name}, {"value", value}}};
        });
}

namespace {

class RenameMeasureEverywhereCommand final : public Command {
public:
    RenameMeasureEverywhereCommand(std::string name, std::string newName)
        : name_(std::move(name)), newName_(std::move(newName)) {}

    ApplyResult apply(Document& document) override {
        const auto index = document.indexOfParameter(name_);
        if (!index || !isValidMeasureName(newName_)) {
            return ApplyResult::refused;
        }
        index_ = *index;
        oldName_ = document.parameters()[index_].name;
        if (oldName_ == newName_) {
            return ApplyResult::unchanged;
        }
        // Another measure with this name (case and umlauts do not matter) would be mixed up
        // with it; the measure itself may change its spelling.
        const auto other = document.indexOfParameter(newName_);
        if (other && *other != index_) {
            return ApplyResult::refused;
        }
        edits_ = document.renameInFormulas(oldName_, newName_);
        document.setParameterNameAt(index_, newName_);
        return ApplyResult::applied;
    }
    void revert(Document& document) override {
        document.setParameterNameAt(index_, oldName_);
        document.restoreFormulas(edits_);
    }
    CommandDescription describe() const override {
        return {"renameMeasure", {{"name", oldName_}, {"value", newName_}}};
    }

private:
    std::string name_;
    std::string newName_;
    std::string oldName_;
    std::size_t index_ = 0;
    std::vector<Document::FormulaEdit> edits_;
};

class SetParameterSliderCommand final : public Command {
public:
    SetParameterSliderCommand(std::string name, std::optional<SliderRange> slider)
        : name_(std::move(name)), slider_(slider) {}

    ApplyResult apply(Document& document) override {
        const auto index = document.indexOfParameter(name_);
        if (!index || (slider_ && !slider_->valid())) {
            return ApplyResult::refused;
        }
        index_ = *index;
        old_ = document.parameters()[index_].slider;
        if (old_ == slider_) {
            return ApplyResult::unchanged;
        }
        return document.setParameterSliderAt(index_, slider_) ? ApplyResult::applied
                                                              : ApplyResult::refused;
    }
    void revert(Document& document) override { document.setParameterSliderAt(index_, old_); }
    CommandDescription describe() const override { return {"setMeasureSlider", {{"name", name_}}}; }

private:
    std::string name_;
    std::optional<SliderRange> slider_;
    std::optional<SliderRange> old_;
    std::size_t index_ = 0;
};

} // namespace

std::unique_ptr<Command> makeRenameMeasureEverywhere(std::string name, std::string newName) {
    return std::make_unique<RenameMeasureEverywhereCommand>(std::move(name), std::move(newName));
}

std::unique_ptr<Command> makeSetParameterComment(std::string name, std::string comment) {
    std::string key = "measureComment/" + name;
    return std::make_unique<SetCommand<std::string>>(
        std::move(key), std::move(comment),
        [name](const Document& document) -> std::optional<std::string> {
            const Parameter* parameter = document.findParameter(name);
            return parameter != nullptr ? std::optional<std::string>(parameter->comment)
                                        : std::nullopt;
        },
        [name](Document& document, const std::string& value) {
            const auto index = document.indexOfParameter(name);
            return index && document.setParameterCommentAt(*index, value);
        },
        [name](const Document&, const std::string&) {
            return CommandDescription{"setMeasureComment", {{"name", name}}};
        });
}

std::unique_ptr<Command> makeSetParameterSlider(std::string name,
                                                std::optional<SliderRange> slider) {
    return std::make_unique<SetParameterSliderCommand>(std::move(name), slider);
}

std::unique_ptr<Command> makeRenameParameter(std::string name, std::string newName) {
    return std::make_unique<RenameParameterCommand>(std::move(name), std::move(newName));
}

// --- variants -------------------------------------------------------------------------------

namespace {

/// Whatever changes the variants: undo puts all of them and the values of the measures back.
class VariantCommand final : public Command {
public:
    using Change = std::function<bool(Document&)>;
    using Describe = std::function<CommandDescription(const Document&)>;

    VariantCommand(Change change, Describe describe)
        : change_(std::move(change)), describe_(std::move(describe)) {}

    ApplyResult apply(Document& document) override {
        description_ = describe_(document);
        before_ = document.variantSet();
        if (!change_(document)) {
            return ApplyResult::refused;
        }
        return document.variantSet() == before_ ? ApplyResult::unchanged : ApplyResult::applied;
    }
    void revert(Document& document) override { document.setVariantSet(before_); }
    CommandDescription describe() const override { return description_; }

private:
    Change change_;
    Describe describe_;
    VariantSet before_;
    CommandDescription description_;
};

std::string variantName(const Document& document, std::size_t index) {
    return index < document.variants().size() ? document.variants()[index].name : std::string();
}

} // namespace

std::unique_ptr<Command> makeAddVariant(std::string name, std::string firstName) {
    return std::make_unique<VariantCommand>(
        [name, firstName](Document& document) { return document.addVariant(name, firstName); },
        [name](const Document&) { return CommandDescription{"addVariant", {{"name", name}}}; });
}

std::unique_ptr<Command> makeRenameVariant(std::size_t index, std::string name) {
    return std::make_unique<VariantCommand>(
        [index, name](Document& document) { return document.renameVariant(index, name); },
        [index, name](const Document& document) {
            return CommandDescription{"renameVariant",
                                      {{"name", variantName(document, index)}, {"value", name}}};
        });
}

std::unique_ptr<Command> makeRemoveVariant(std::size_t index) {
    return std::make_unique<VariantCommand>(
        [index](Document& document) { return document.removeVariant(index); },
        [index](const Document& document) {
            return CommandDescription{"removeVariant", {{"name", variantName(document, index)}}};
        });
}

std::unique_ptr<Command> makeActivateVariant(std::size_t index) {
    return std::make_unique<VariantCommand>(
        [index](Document& document) { return document.activateVariant(index); },
        [index](const Document& document) {
            return CommandDescription{"activateVariant", {{"name", variantName(document, index)}}};
        });
}

// --- sketches -------------------------------------------------------------------------------

AddSketchElementCommand::AddSketchElementCommand(FeatureId step, SketchElementKind kind,
                                                 std::vector<SketchPoint> points, bool construction,
                                                 std::optional<SketchLink> link)
    : step_(std::move(step)), kind_(kind), points_(std::move(points)), construction_(construction),
      link_(link) {}

ApplyResult AddSketchElementCommand::apply(Document& document) {
    const Feature* feature = document.findFeature(step_);
    if (feature == nullptr || !feature->sketch) {
        return ApplyResult::refused;
    }
    numberBefore_ = feature->sketch->lastNumber[static_cast<std::size_t>(kind_)];
    element_ = document.addSketchElement(step_, kind_, points_, construction_, link_);
    if (!element_) {
        return ApplyResult::refused;
    }
    description_ = featureLabel(document, step_, "addSketchElement");
    description_.values["kind"] = sketchKindWord(kind_);
    description_.values["element"] = *element_;
    return ApplyResult::applied;
}

void AddSketchElementCommand::revert(Document& document) {
    if (element_) {
        document.takeSketchElement(step_, *element_);
        document.setSketchLastNumber(step_, kind_, numberBefore_);
    }
}

CommandDescription AddSketchElementCommand::describe() const {
    return description_;
}

std::unique_ptr<Command> makeRemoveSketchElement(FeatureId step, std::string element) {
    return std::make_unique<RemoveSketchElementCommand>(std::move(step), std::move(element));
}

std::unique_ptr<Command> makeMoveSketchPoints(FeatureId step, std::vector<SketchPointMove> moves) {
    return std::make_unique<MoveSketchPointsCommand>(std::move(step), std::move(moves));
}

std::unique_ptr<Command> makeSetSketchConstruction(FeatureId step, std::string element,
                                                   bool construction) {
    std::string key = "sketchConstruction/" + step.value + "/" + element;
    return std::make_unique<SetCommand<bool>>(
        std::move(key), construction,
        [step, element](const Document& document) -> std::optional<bool> {
            const Feature* feature = document.findFeature(step);
            const SketchElement* found =
                feature != nullptr && feature->sketch ? feature->sketch->find(element) : nullptr;
            return found != nullptr ? std::optional<bool>(found->construction) : std::nullopt;
        },
        [step, element](Document& document, const bool& value) {
            return document.setSketchConstruction(step, element, value);
        },
        [step, element](const Document& document, const bool& value) {
            CommandDescription description = featureLabel(
                document, step, value ? "sketchConstructionOn" : "sketchConstructionOff");
            description.values["element"] = element;
            return description;
        });
}

std::unique_ptr<Command> makeSetSketchLink(FeatureId step, std::string element,
                                           std::optional<SketchLink> link) {
    std::string key = "sketchLink/" + step.value + "/" + element;
    return std::make_unique<SetCommand<std::optional<SketchLink>>>(
        std::move(key), link,
        [step, element](const Document& document) -> std::optional<std::optional<SketchLink>> {
            const Feature* feature = document.findFeature(step);
            const SketchElement* found =
                feature != nullptr && feature->sketch ? feature->sketch->find(element) : nullptr;
            if (found == nullptr) {
                return std::nullopt;
            }
            return std::optional<std::optional<SketchLink>>(found->link);
        },
        [step, element](Document& document, const std::optional<SketchLink>& value) {
            return document.setSketchLink(step, element, value);
        },
        [step, element](const Document& document, const std::optional<SketchLink>& value) {
            CommandDescription description =
                featureLabel(document, step, value ? "linkSketchElement" : "unlinkSketchElement");
            description.values["element"] = element;
            return description;
        });
}

std::unique_ptr<Command> makeSetSketchKaleidoscope(FeatureId step,
                                                   std::optional<SketchKaleidoscope> mode) {
    std::map<std::string, std::string> values{{"n", std::to_string(mode ? mode->n : 0)},
                                              {"mirror", mode && mode->mirror ? "true" : "false"}};
    return std::make_unique<EditSketchConstraintsCommand>(
        std::move(step),
        [mode](SketchData& sketch) {
            if (mode && !kaleidoscopeUsable(*mode)) {
                return false;
            }
            sketch.kaleidoscope = mode;
            return true;
        },
        nullptr, "setSketchKaleidoscope", std::move(values));
}

std::unique_ptr<Command> makeAddSketchRule(FeatureId step, std::string kind,
                                           std::vector<std::string> elements,
                                           const geo::SketchSolver& solver) {
    std::map<std::string, std::string> values{{"rule", kind}};
    return std::make_unique<EditSketchConstraintsCommand>(
        std::move(step),
        [kind, elements](SketchData& sketch) {
            if (!sketchRuleKindFromWord(kind)) {
                return false;
            }
            for (const std::string& element : elements) {
                if (!sketchReferenceExists(sketch, element)) {
                    return false;
                }
            }
            sketch.rules.push_back(SketchRule{sketch.allocateRuleId(), kind, elements});
            return true;
        },
        &solver, "addSketchRule", std::move(values));
}

std::unique_ptr<Command> makeAddSketchMeasure(FeatureId step, std::string kind,
                                              std::vector<std::string> elements,
                                              std::string expression, double evaluated,
                                              const geo::SketchSolver& solver) {
    std::map<std::string, std::string> values{{"measure", kind}, {"value", expression}};
    return std::make_unique<EditSketchConstraintsCommand>(
        std::move(step),
        [kind, elements, expression, evaluated](SketchData& sketch) {
            if (!sketchMeasureKindFromWord(kind)) {
                return false;
            }
            for (const std::string& element : elements) {
                if (!sketchReferenceExists(sketch, element)) {
                    return false;
                }
            }
            sketch.measures.push_back(
                SketchMeasure{sketch.allocateRuleId(), kind, elements, {expression}, evaluated});
            return true;
        },
        &solver, "addSketchMeasure", std::move(values));
}

std::unique_ptr<Command> makeSetSketchMeasure(FeatureId step, std::string measureId,
                                              std::string expression, double evaluated,
                                              const geo::SketchSolver& solver) {
    std::map<std::string, std::string> values{{"id", measureId}, {"value", expression}};
    return std::make_unique<EditSketchConstraintsCommand>(
        std::move(step),
        [measureId, expression, evaluated](SketchData& sketch) {
            for (SketchMeasure& measure : sketch.measures) {
                if (measure.id == measureId) {
                    measure.value.expression = expression;
                    measure.lastValue = evaluated;
                    return true;
                }
            }
            return false;
        },
        &solver, "setSketchMeasure", std::move(values));
}

std::unique_ptr<Command> makeRemoveSketchConstraint(FeatureId step, std::string id) {
    std::map<std::string, std::string> values{{"id", id}};
    return std::make_unique<EditSketchConstraintsCommand>(
        std::move(step),
        [id](SketchData& sketch) {
            for (auto it = sketch.rules.begin(); it != sketch.rules.end(); ++it) {
                if (it->id == id) {
                    sketch.rules.erase(it);
                    return true;
                }
            }
            for (auto it = sketch.measures.begin(); it != sketch.measures.end(); ++it) {
                if (it->id == id) {
                    sketch.measures.erase(it);
                    return true;
                }
            }
            return false;
        },
        nullptr, "removeSketchConstraint", std::move(values));
}

} // namespace fission::core
