// InspectorPanel: the selected node's properties (docs/editor-plan.md, section 5.5).
// Step 3b's version shows them as written in the file, one JSON value each: an
// edit commits on Enter or when the field loses focus (Esc restores the value),
// through a SetPropertyCommand, so it is undoable. Typed fields from the registry
// (numbers, vectors, pickers, defaults) come in step 3d.

#pragma once

#include "editor/app/output_log.h"
#include "editor/document/scene_document.h"

#include <string>

class InspectorPanel
{
public:
    void draw(SceneDocument *doc, OutputLog &log);

private:
    void drawInner(SceneDocument &doc); // a node inside an instance: its overrides
    // The property whose field is being edited, and its text: kept while the field
    // is active (the shown text is rebuilt from the data every frame otherwise).
    const SceneDocument *editingIn_ = nullptr;
    int editingNode_ = -1;
    std::string editingKey_, editText_;
    std::string problem_; // why the last edit wasn't taken (not JSON)
    std::string newKey_, newValue_;
};
