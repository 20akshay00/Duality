// MaterialFields: the keys of a materials/NAME.material.json as the Inspector shows them: in what order,
// under which headings, with what defaults and tooltips. The converter (material_converter.h) reads
// them; a test compares the two, so a key added there must be added here.

#pragma once

#include "editor/project/node_types/type_catalog.h"

#include <string>
#include <vector>

struct MaterialField
{
    CatalogMember member;            // shown as a node's property is (property_editor.h)
    std::vector<std::string> values; // type "enum": its values
};

const std::vector<MaterialField> &materialFields();
