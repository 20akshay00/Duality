// The PC host's --print NODE:PROPERTY (pc_tools/node_values.h).

#include "duality/nodes/3d/node3d.h"
#include "duality/pc_tools/node_values.h"
#include "tests/check.h"

TEST(a_printed_property_reads_as_a_scene_file_writes_it)
{
    Node3D root, wizard;
    root.setName("Play");
    wizard.setName("Wizard");
    root.addChild(wizard);
    wizard.position = Vector3{fx12(2.5), fx12(1), fx12(-0.25)};
    wizard.rotation.y = 8192; // a quarter turn
    wizard.visible = false;

    CHECK(node_values::describe(root, "Wizard:position") == "Wizard:position = [2.500, 1.000, -0.250]");
    CHECK(node_values::describe(root, "Wizard:rotation") == "Wizard:rotation = [0.0, 90.0, 0.0]");
    CHECK(node_values::describe(root, "Wizard:visible") == "Wizard:visible = false");
    CHECK(node_values::describe(root, ".:position") == ".:position = [0.000, 0.000, 0.000]");
}

TEST(a_printed_property_says_why_it_cant_be_read)
{
    Node3D root;
    root.setName("Play");
    CHECK(node_values::describe(root, "Wizard:position") == "Wizard:position: no node 'Wizard' under Play");
    CHECK(node_values::describe(root, ".:speed") == ".:speed: a Node3D has no property 'speed'");
    CHECK(node_values::describe(root, "Wizard") == "Wizard: not NODE:PROPERTY (Wizard:position)");
}
