// RemoteInspector: the Inspector while the Scene panel shows the running game (F12b,
// remote_scene.h): the selected node's values as the game last answered them, a few times a
// second, grouped by declaring class as the Inspector groups them. An edit goes to the running
// game at once, through the registry's setter (no undo, nothing saved: it ends with Play).
// Resources and node paths are shown greyed: the game resolves them when a scene loads.
#pragma once
#include "editor/widgets/property_fields/property_editor.h"
#include "editor/project/builds/remote_scene.h"
#include "editor/project/node_types/type_catalog.h"
#include "imgui.h"

class RemoteInspector
{
public:
    void draw(RemoteScene &remote, const TypeCatalog &catalog, const InspectorChoices &choices, ImFont *bold);

private:
    void row(RemoteScene &remote, const CatalogMember &m, const RemoteNodeValues &values, const TypeCatalog &catalog,
             const InspectorChoices &choices, ImFont *bold);
    PropertyEditor editor_;
};
