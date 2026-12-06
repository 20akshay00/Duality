// Tests for the inspector's property labels (editor/project/node_types/property_label.h).

#include "editor/project/node_types/property_label.h"
#include "tests/check.h"

TEST(property_labels_are_words_with_capitals)
{
    CHECK(propertyLabel("position") == "Position" && propertyLabel("runSpeed") == "Run Speed");
    CHECK(propertyLabel("zIndex") == "Z Index" && propertyLabel("ySortEnabled") == "Y Sort Enabled");
    CHECK(propertyLabel("floorMaxAngle") == "Floor Max Angle" && propertyLabel("HUDLabel") == "HUD Label");
    CHECK(propertyLabel("air_jumps") == "Air Jumps" && propertyLabel("rgb15") == "Rgb15");
}
