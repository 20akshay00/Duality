// The binary scene format: what the converter writes and the loader reads.
// Walkthrough with a live example: docs/learning/scenes.html, section 3.
//
//   header (48 bytes)
//     char[4] magic        "DLSC"
//     u16     version      VERSION
//     u16     nodeCount
//     u32     stringBytes
//     u8      layout       SceneLayout: 0 Dual, 1 Single (version 3)
//     u8      screen       a Single scene's default screen: 0 Top, 1 Bottom
//     u16     reserved     0
//     u8[4]   roles        the screen plan (version 5; platform/screen_plan.h): LayerRole of BG0..BG3
//     u32[4]  names        core::hashName of BG0..BG3's names (0: none)
//     u8[9]   recipe       the VRAM recipe (version 6; platform/vram_recipe.h): banks A..I, each
//                          BankUse | offset << 4 (its own, or the project's)
//     u8[3]   reserved     0
//   strings (stringBytes)  node names, NodeRef paths and String values, each NUL-terminated
//   nodeCount node records, every parent before its children:
//     u32  typeId          core::hashName(type name)
//     i16  parent          index of the parent record; -1 for the root (record 0 only)
//     u16  name            offset into the strings
//     u8   propCount
//     propCount x { u32 propId; u8 size; value[size] }
//   u16 connectionCount (version 2)
//   connectionCount x {
//     u16  from            index of the node record with the signal
//     u32  signalId        core::hashName(signal name)
//     u16  to              index of the node record with the method
//     u32  methodId        core::hashName(method name) }
//   u16 groupCount (version 9)
//   groupCount x {
//     u16  node            index of the node record
//     u32  groupId         core::hashName(group name) }
//
// All integers are little-endian. Fields are packed (no padding), so they are
// read with memcpy: on the ARM9 a 32-bit load through a pointer from an address
// that isn't a multiple of 4 doesn't fault, it silently returns rotated bytes.
// Instances (docs/learning/scenes.html, section 8) don't appear here: the converter has
// copied their nodes in.
//
// Values, by property type:
//   Int, Angle, Enum   4 bytes  int32
//   Bool               1 byte   0 or 1
//   Fx12               4 bytes  raw fx12 (value x 4096)
//   Vector2               8 bytes  raw fx12 x, then y
//   Texture            4 bytes  core::hashName(texture name)
//   NodePath           2 bytes  offset of the path in the strings
//   Scene              4 bytes  core::hashName(scene name)
//   String             2 bytes  offset of the text in the strings
//   Color              3 bytes  rgb15, then alpha (0..255) (version 4); 5 bytes when overbright: bit 15 of
//                               the rgb15 set, and the boost (rgb15, the part above 1) after the alpha
//   Font               4 bytes  core::hashName(font name)
//   Sound, TileMap     4 bytes  core::hashName(the name)
//   PointList          1 + 8n   u8 n (at most MAX_PROPERTY_POINTS), then n x (raw fx12 x, y)
//   Vector3           12 bytes  raw fx12 x, y, z (version 7)
//   EulerAngles        6 bytes  int16 x, y, z in binary radians (0..32767) (version 7)
//   Mesh               4 bytes  core::hashName(mesh name) (version 7)
//   Material           4 bytes  core::hashName(material name) (version 8)
//   Point3List         1 + 12n  u8 n (at most MAX_PROPERTY_POINTS_3D), then n x (raw fx12 x, y, z)

#pragma once

#include "duality/nodes/object/registry.h"

#include <cstdint>

namespace scene_format {

constexpr char MAGIC[4] = {'D', 'L', 'S', 'C'};
// 2: connections; 3: layout and screen; 4: Color has an alpha; 5: screen plan; 6: VRAM recipe;
// 7: 3D properties (Vector3, EulerAngles, Mesh); 8: Material; 9: groups
constexpr uint16_t VERSION = 9;
constexpr int HEADER_SIZE = 48;
constexpr int LAYOUT_OFFSET = 12, SCREEN_OFFSET = 13, PLAN_OFFSET = 16, RECIPE_OFFSET = 36; // in the header

constexpr int valueSize(PropType type)
{
    switch (type)
    {
    case PropType::Bool:     return 1;
    case PropType::NodePath:
    case PropType::String:   return 2;
    case PropType::Color:    return 3;
    case PropType::EulerAngles: return 6;
    case PropType::Vector3:  return 12;
    case PropType::Vector2:     return 8;
    case PropType::Int:
    case PropType::Angle:
    case PropType::Enum:
    case PropType::Fx12:
    case PropType::Texture:
    case PropType::Scene:
    case PropType::Font:
    case PropType::Sound:
    case PropType::TileMap:
    case PropType::Mesh:
    case PropType::Material:
    case PropType::CollisionMesh: return 4; // core::hashName of the name
    case PropType::PointList:
    case PropType::Point3List: return -1; // variable: see sizeFits
    }
    return 0;
}

// Is `size` (a property record's size byte) right for the type? For a PointList or Point3List the
// count byte decides (checked by the loader once it has read it).
constexpr bool sizeFits(PropType type, int size)
{
    if (type == PropType::PointList)
        return size >= 1 && (size - 1) % 8 == 0 && (size - 1) / 8 <= MAX_PROPERTY_POINTS;
    if (type == PropType::Point3List)
        return size >= 1 && (size - 1) % 12 == 0 && (size - 1) / 12 <= MAX_PROPERTY_POINTS_3D;
    if (type == PropType::Color)
        return size == 3 || size == 5; // 5: overbright, the boost after the alpha
    return size == valueSize(type);
}

} // namespace scene_format
