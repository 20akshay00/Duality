// PackedCommandWriter: packs geometry commands into words at compile time, by the same rules as
// GeometryList (platform/three_d/geometry_list.h: up to four command codes per word, then their
// parameters; a group ending on a command without parameters gets one zero word). What it makes
// is a self-contained block: a mesh's command list (render/3d/mesh.h), built into the ROM and sent
// from there as one segment of the frame's list (GeometryList::callPacked()).
//
// Capacity is a template parameter so the writer can live in a constexpr function. Make it once
// with a generous capacity to learn the size, then again with the exact one (render/
// primitive_meshes.cpp shows the pattern). Overflow is a compile error (see packedCommandWriterError),
// not a panic.

#pragma once

#include "duality/core/math/linalg/vector3.h"
#include "duality/platform/three_d/gx_command.h"

#include <array>
#include <cstdint>
#include <initializer_list>

// Not constexpr: reaching it while the compiler evaluates a writer stops the build there, with this
// call and its message in the error. (A throw would do the same, but the DS builds without exceptions.)
inline void packedCommandWriterError(const char *) {}

template <int Capacity>
struct PackedCommandWriter
{
    std::array<uint32_t, Capacity> words{};
    int count = 0;
    int polygons = 0, vertices = 0; // as GeometryList counts them

    constexpr void add(GxCommand command, std::initializer_list<uint32_t> parameters = {})
    {
        if (command == GxCommand::Begin)
            closePrimitive();
        else if (command == GxCommand::End)
            closePrimitive();
        else if (isGxVertex(command))
        {
            primitiveVertices_++;
            vertices++;
        }
        if (slot_ == 4)
        {
            if (!lastHasParameters_)
                push(0);
            header_ = count;
            push(0);
            slot_ = 0;
        }
        words[header_] |= uint32_t(command) << (8 * slot_);
        slot_++;
        for (uint32_t p : parameters)
            push(p);
        lastHasParameters_ = parameters.size() > 0;
    }

    constexpr void begin(GxPrimitive primitive)
    {
        add(GxCommand::Begin, {uint32_t(primitive)});
        primitive_ = primitive;
        primitiveVertices_ = 0;
        inPrimitive_ = true;
    }
    constexpr void end()
    {
        add(GxCommand::End);
        inPrimitive_ = false;
    }
    constexpr void normal(const Vector3 &n) { add(GxCommand::Normal, {gxNormal(n.x.raw(), n.y.raw(), n.z.raw())}); }
    // Raw 1.11.4 words; meshes store Godot's 0..1 as u x 4096 (the texture matrix scales them).
    constexpr void texCoord(int32_t s, int32_t t) { add(GxCommand::TexCoord, {gxTexCoord(s, t)}); }
    constexpr void vertex(const Vector3 &v)
    {
        if (!gxVertex16Fits(v.x.raw()) || !gxVertex16Fits(v.y.raw()) || !gxVertex16Fits(v.z.raw()))
            packedCommandWriterError("a vertex outside -8 .. 8");
        add(GxCommand::Vertex16, {gxVertex16XY(v.x.raw(), v.y.raw()), gxVertex16Z(v.z.raw())});
    }

    // Ends the block: a dummy parameter if its last command has none, so the block can be followed
    // by any group.
    constexpr void close()
    {
        if (inPrimitive_)
            packedCommandWriterError("a primitive left open");
        if (!lastHasParameters_)
            push(0);
        lastHasParameters_ = true;
        slot_ = 4;
    }

private:
    constexpr void push(uint32_t word)
    {
        if (count >= Capacity)
            packedCommandWriterError("PackedCommandWriter: capacity too small");
        words[count++] = word;
    }
    constexpr void closePrimitive()
    {
        if (!inPrimitive_)
            return;
        if (!gxPrimitiveComplete(primitive_, primitiveVertices_))
            packedCommandWriterError("a primitive with a vertex count that doesn't close it");
        polygons += gxPolygons(primitive_, primitiveVertices_);
        primitiveVertices_ = 0;
    }

    int header_ = -1;
    int slot_ = 4;
    bool lastHasParameters_ = true;
    bool inPrimitive_ = false;
    GxPrimitive primitive_ = GxPrimitive::Triangles;
    int primitiveVertices_ = 0;
};
