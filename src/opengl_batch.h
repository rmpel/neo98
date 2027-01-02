// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "opengl_extensions.h"
#include "win98_opengl_batch.h"
namespace OpenGLBatch
{
constexpr unsigned FlushEntry = 514, Capacity = 512, HeaderBytes = 16;
constexpr unsigned ExtraSlots[] = {OpenGL::LockArraysEntry, OpenGL::UnlockArraysEntry,
                                   OpenGL::ActiveTextureEntry, OpenGL::ClientActiveTextureEntry,
                                   OpenGL::MultiTexCoordBase + 2, OpenGL::MultiTexCoordBase + 10,
                                   OpenGL::MultiTexCoordBase + 18};
constexpr unsigned Extras = sizeof ExtraSlots / sizeof *ExtraSlots;
constexpr unsigned Slots = Win98OpenGL::DispatchCount + Extras;
// A saved state of 0.2.45 or earlier brings code for this many; the header of
// its queue does not name a number (HeaderSlots).
constexpr unsigned FirstSlots = Win98OpenGL::DispatchCount + 4, HeaderSlots = 2;
constexpr Win98OpenGL::DispatchEntry ExtraEntries[Extras] = {
    {"glLockArraysEXT", 8}, {"glUnlockArraysEXT", 0},
    {"glActiveTextureARB", 4}, {"glClientActiveTextureARB", 4},
    {"glMultiTexCoord1fARB", 8}, {"glMultiTexCoord2fARB", 12}, {"glMultiTexCoord3fARB", 16}
};
constexpr unsigned Slot(unsigned index)
{
    return index < Win98OpenGL::DispatchCount ? index : ExtraSlots[index - Win98OpenGL::DispatchCount];
}
constexpr unsigned Index(unsigned slot)
{
    if (slot < Win98OpenGL::DispatchCount) return slot;
    for (unsigned i = 0; i < Extras; ++i)
        if (ExtraSlots[i] == slot) return Win98OpenGL::DispatchCount + i;
    return ~0u;
}
constexpr const Win98OpenGL::DispatchEntry *Entry(unsigned slot)
{
    const unsigned index = Index(slot);
    return index < Win98OpenGL::DispatchCount ? &Win98OpenGL::Dispatch[index]
         : index < Slots ? &ExtraEntries[index - Win98OpenGL::DispatchCount] : nullptr;
}
struct Command { unsigned slot, args[4]; };
static_assert(sizeof(Command) == 20);
// The function that takes the values `slot` has a pointer to, when they are
// whole words and fit into a record: the record then holds the values of now.
constexpr unsigned ByValue(unsigned slot)
{
    using S = Win98OpenGL::Slot;
    switch (slot)
    {
    case S::Vertex2fv: return S::Vertex2f; case S::Vertex3fv: return S::Vertex3f; case S::Vertex4fv: return S::Vertex4f;
    case S::Vertex2iv: return S::Vertex2i; case S::Vertex3iv: return S::Vertex3i; case S::Vertex4iv: return S::Vertex4i;
    case S::Vertex2dv: return S::Vertex2d; case S::Normal3fv: return S::Normal3f; case S::Normal3iv: return S::Normal3i;
    case S::TexCoord1fv: return S::TexCoord1f; case S::TexCoord2fv: return S::TexCoord2f;
    case S::TexCoord3fv: return S::TexCoord3f; case S::TexCoord4fv: return S::TexCoord4f;
    case S::TexCoord1iv: return S::TexCoord1i; case S::TexCoord2iv: return S::TexCoord2i;
    case S::TexCoord1dv: return S::TexCoord1d; case S::TexCoord2dv: return S::TexCoord2d;
    case S::Color3fv: return S::Color3f; case S::Color4fv: return S::Color4f;
    case S::Color3iv: return S::Color3i; case S::Color4iv: return S::Color4i;
    case S::Color3uiv: return S::Color3ui; case S::Color4uiv: return S::Color4ui;
    default: return ~0u;
    }
}
// Its record holds the four bytes the pointer names in one word.
constexpr bool FourBytes(unsigned slot) { return slot == Win98OpenGL::Slot::Color4ubv; }
constexpr bool Eligible(unsigned slot)
{
    using S = Win98OpenGL::Slot;
    switch (slot)
    {
    case OpenGL::ActiveTextureEntry: case OpenGL::ClientActiveTextureEntry:
    case OpenGL::LockArraysEntry: case OpenGL::UnlockArraysEntry:
    case S::Enable: case S::Disable: case S::EnableClientState: case S::DisableClientState:
    case S::BindTexture: case S::VertexPointer: case S::ColorPointer: case S::TexCoordPointer:
    case S::NormalPointer: case S::EdgeFlagPointer: case S::IndexPointer:
    case S::AlphaFunc: case S::BlendFunc: case S::DepthFunc: case S::DepthMask:
    case S::DepthRange: case S::ColorMask: case S::CullFace: case S::FrontFace:
    case S::ShadeModel: case S::PolygonMode: case S::PolygonOffset: case S::Viewport:
    case S::Scissor: case S::MatrixMode: case S::LoadIdentity: case S::Translatef:
    case S::Rotatef: case S::Scalef: case S::Color3ub: case S::Color4ub:
    case S::Color3f: case S::Color4f: case S::TexEnvf: case S::TexEnvi:
    case S::TexParameterf: case S::TexParameteri: case S::DrawBuffer: case S::ReadBuffer:
    case S::ClearColor: case S::ClearDepth: case S::ClearStencil:
    case S::StencilFunc: case S::StencilMask: case S::StencilOp:
    // What games call for every corner of a surface.
    case S::Begin: case S::End: case S::CallList:
    case OpenGL::MultiTexCoordBase + 2: case OpenGL::MultiTexCoordBase + 10: case OpenGL::MultiTexCoordBase + 18:
    case S::Vertex2d: case S::Vertex2f: case S::Vertex2i: case S::Vertex2s:
    case S::Vertex3f: case S::Vertex3i: case S::Vertex3s:
    case S::Vertex4f: case S::Vertex4i: case S::Vertex4s:
    case S::Normal3b: case S::Normal3f: case S::Normal3i: case S::Normal3s:
    case S::TexCoord1d: case S::TexCoord1f: case S::TexCoord1i: case S::TexCoord1s:
    case S::TexCoord2d: case S::TexCoord2f: case S::TexCoord2i: case S::TexCoord2s:
    case S::TexCoord3f: case S::TexCoord3i: case S::TexCoord3s:
    case S::TexCoord4f: case S::TexCoord4i: case S::TexCoord4s:
    case S::Color3b: case S::Color3i: case S::Color3s: case S::Color3ui: case S::Color3us:
    case S::Color4b: case S::Color4i: case S::Color4s: case S::Color4ui: case S::Color4us:
    case S::PushMatrix: case S::PopMatrix: case S::PushAttrib: case S::PopAttrib:
    case S::Fogf: case S::Fogi: case S::Hint: case S::LineWidth: case S::PointSize:
    case S::TexGenf: case S::TexGeni: case S::Materialf: case S::Materiali:
    case S::Lightf: case S::Lighti: case S::LightModelf: case S::LightModeli:
        return true;
    default: return FourBytes(slot) || ByValue(slot) != ~0u;
    }
}
constexpr bool ArgumentsFit()
{
    for (unsigned i = 0; i < Slots; ++i)
    {
        const unsigned slot = Slot(i), value = ByValue(slot);
        if (Index(slot) != i || (Eligible(slot) && Entry(slot)->argument_bytes > 16)) return false;
        if (value != ~0u && (!Eligible(value) || ByValue(value) != ~0u || Entry(slot)->argument_bytes != 4)) return false;
    }
    return true;
}
static_assert(ArgumentsFit(), "Batch records hold four argument words");
}
