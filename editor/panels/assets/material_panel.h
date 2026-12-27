// MaterialPanel: the Inspector's editor for a material (materials/NAME.material.json), its fields drawn
// as a node's properties are (property_editor.h), in the file's keys (material_fields.h).
//
// A change shows in the canvas at once (takeChanged: the app puts it in the preview's material) and is
// written to the file when the mouse or the field lets go, so dragging in the colour picker is one write
// and one undo step. Only the changed key's text is touched (material_text.h). A value set back to its
// default leaves the file. The file is the truth: changed outside, it's read again.
//
// Undo / Redo as in the chip sound's panel: every change since the file was selected, with the buttons or
// the keys while the Inspector has the focus.

#pragma once

#include "duality/asset_pipeline/models/material_converter.h"
#include "editor/widgets/property_fields/property_editor.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

class TypeCatalog;

class MaterialPanel
{
public:
    // `name`: the material's, as scenes name it. `bold`: the font of a value the file sets.
    void draw(const std::string &absolutePath, const std::string &name, const TypeCatalog &catalog,
              const InspectorChoices &choices, ImFont *bold);
    // The material as it now is, if it changed since the last call.
    std::optional<ConvertedMaterial> takeChanged()
    {
        std::optional<ConvertedMaterial> out = std::move(changed_);
        changed_.reset();
        return out;
    }
    // The files written since the last call (AssetInspector::takeWrittenFiles).
    std::vector<std::string> takeWritten() { return std::move(written_); }

private:
    void load(const std::string &absolutePath);
    void show(const std::string &text); // text_ and what is read from it
    void write();
    void step(std::vector<std::string> &from, std::vector<std::string> &to); // undo / redo
    void row(const CatalogMember &member, const std::vector<std::string> &values, const TypeCatalog &catalog,
             const InspectorChoices &choices, ImFont *bold);

    std::string path_, name_;
    std::filesystem::file_time_type loadedTime_{};
    std::string text_;                     // as edited
    std::string saved_;                    // as in the file (text_ is ahead while a field is held)
    OrderedJson values_;                   // text_'s
    std::vector<std::string> undo_, redo_; // earlier and undone texts of this file
    std::vector<std::string> problems_;    // the converter's, about text_
    std::string error_;                    // it can't be read: shown, nothing editable
    std::string writeError_;
    PropertyEditor editor_;
    std::optional<ConvertedMaterial> changed_;
    std::vector<std::string> written_;
};
