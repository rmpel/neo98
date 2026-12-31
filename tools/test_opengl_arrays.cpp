// SPDX-License-Identifier: GPL-2.0-or-later
// Compare indexed/client-array draws with equivalent immediate-mode draws.
#include "../src/opengl_context.h"
#include "../src/win98_opengl_dispatch.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
using U = unsigned;
using S = Win98OpenGL::Slot;
struct Memory : OpenGL::Guest
{
    std::vector<unsigned char> data = std::vector<unsigned char>(2 * 1024 * 1024);
    bool spans = false;
    unsigned reads = 0, views = 0;
    bool Read(U a, void *p, U n) override
    {
        ++reads;
        if (uint64_t(a) + n > data.size()) { std::memset(p, 0, n); return false; }
        std::memcpy(p, data.data() + a, n); return true;
    }
    bool Write(U a, const void *p, U n) override
    {
        if (uint64_t(a) + n > data.size()) return false;
        std::memcpy(data.data() + a, p, n); return true;
    }
    U String(U) override { return 0; }
    const unsigned char *Span(U a, U n) override
    { ++views; return spans && uint64_t(a) + n <= data.size() ? data.data() + a : nullptr; }
};
struct Backend : Gpu::Backend
{
    using Vertex = std::array<U, 14>;
    std::vector<Vertex> vertices;
    unsigned syncs = 0;
    bool copy = true;
    Gpu::Surface target{};
    const char *Name() const override { return "array test"; }
    bool CompressedTextures() const override { return false; }
    bool TransformAndLight() const override { return false; }
    bool DriverModel8() const override { return false; }
    bool DriverModel9() const override { return false; }
    bool PixelShaders() const override { return false; }
    bool VertexShaders() const override { return false; }
    bool Glide() const override { return false; }
    bool Begin(const Gpu::Surface &s, const Gpu::Surface *) override { target=s; return true; }
    void Clear(U flags, U color, float, U, const int *, U, const Gpu::State &) override
    { if(flags&1)std::fill_n(reinterpret_cast<U *>(target.bits),target.width*target.height,color); }
    bool CopyColor(const Gpu::Surface &from, const Gpu::Surface &to) override
    {
        if(!copy)return false;
        std::memcpy(to.bits,from.bits,from.pitch*from.height);
        return true;
    }
    void SetTexture(U, const Gpu::Surface *) override {}
    void Draw(const Gpu::Draw &d, const Gpu::State &) override
    {
        assert(d.stride == sizeof(Vertex));
        const U corners = d.primitive == Gpu::PointList ? 1 : d.primitive == Gpu::LineList ? 2 : 3;
        const U count = d.indices ? d.index_count : d.primitive_count * corners;
        for (U i = 0; i < count; ++i)
        {
            const U index = d.indices ? d.indices[i] + d.base_vertex : d.first_vertex + i;
            assert(index < d.vertex_count);
            Vertex v; std::memcpy(v.data(), d.vertices + size_t(index) * d.stride, sizeof v);
            vertices.push_back(v);
        }
    }
    void End() override {}
    void Forget(U, U) override {}
    void Sync(const Gpu::Surface &, bool) override { ++syncs; }
    void Release(const unsigned char *, unsigned long) override {}
    void FillDepth(const Gpu::Surface &, const int *, float) override {}
    void SyncDepth(const Gpu::Surface &) override {}
    void DrawGlide(U, const Gpu::GlideVertex *, U, const Gpu::GlideState &) override {}
};
U bits(float f) { U u; std::memcpy(&u, &f, 4); return u; }
struct Input { float xyz[3]; unsigned char color[4]; float uv[2]; };
static const Input inputs[] = {
    {{-0.8f,-0.8f,0},{255,0,0,255},{0,0}}, {{0.8f,-0.8f,0},{0,255,0,255},{1,0}},
    {{0.8f,0.8f,0},{0,0,255,255},{1,1}}, {{-0.8f,0.8f,0},{255,255,0,255},{0,1}}
};
U call(OpenGL::Context &c, Memory &m, U slot, std::initializer_list<U> a = {})
{ std::array<U, 16> words{}; std::copy(a.begin(), a.end(), words.begin()); return c.Call(slot, words.data(), m); }
void immediate(OpenGL::Context &c, Memory &m, const std::vector<U> &indices, float shift)
{
    call(c,m,S::Begin,{4});
    for (U i : indices)
    {
        const auto &v=inputs[i%4];
        call(c,m,S::Color4ub,{v.color[0],v.color[1],v.color[2],v.color[3]});
        call(c,m,S::TexCoord2f,{bits(v.uv[0]),bits(v.uv[1])});
        call(c,m,S::Vertex3f,{bits(v.xyz[0]+shift),bits(v.xyz[1]),bits(v.xyz[2])});
    }
    call(c,m,S::End);
}
void compare(bool spans, U index_type, bool sparse, U shade, bool cull)
{
    Memory m; m.spans=spans;
    Backend backend;
    OpenGL::Context c(backend,1,{}); c.Drawable(64,64);
    const std::vector<U> indices = sparse ? std::vector<U>{0,32769,2,2,3,0} : std::vector<U>{2,3,0,0,1,2,2,1,0};
    call(c,m,S::ShadeModel,{shade});
    if(cull) call(c,m,S::Enable,{0xb44});
    call(c,m,S::VertexPointer,{3,0x1406,sizeof(Input),4096});
    call(c,m,S::ColorPointer,{4,0x1401,sizeof(Input),4096+12});
    call(c,m,S::TexCoordPointer,{2,0x1406,sizeof(Input),4096+16});
    for(U state : {0x8074u,0x8076u,0x8078u}) call(c,m,S::EnableClientState,{state});
    const U size=index_type==0x1401?1:index_type==0x1403?2:4;
    for(size_t i=0;i<indices.size();++i) assert(m.Write(1001+U(i)*size,&indices[i],size));
    for(float shift : {0.0f,0.1f})
    {
        for(U i : indices) { Input v=inputs[i%4]; v.xyz[0]+=shift; assert(m.Write(4096+i*sizeof(Input),&v,sizeof v)); }
        backend.vertices.clear();
        immediate(c,m,indices,shift); c.Flush();
        auto expected=backend.vertices;
        backend.vertices.clear(); m.reads=m.views=0;
        call(c,m,S::DrawElements,{4,U(indices.size()),index_type,1001}); c.Flush();
        assert(backend.vertices==expected);
        assert(!call(c,m,S::GetError));
        if(spans&&!sparse) { assert(m.views>0); assert(m.reads==0); }
    }
    backend.vertices.clear();
    call(c,m,S::DisableClientState,{0x8074});
    call(c,m,S::DrawElements,{4,U(indices.size()),index_type,1001}); c.Flush();
    assert(backend.vertices.empty());
    OpenGL::Picture picture;
    const U syncs=backend.syncs;
    assert(c.Swap(picture,false)); assert(backend.syncs==syncs);
    assert(c.Swap(picture,true)); assert(backend.syncs>syncs);
}
void locks()
{
    Memory m; Backend backend; OpenGL::Context c(backend,1,{}); c.Drawable(64,64);
    call(c,m,OpenGL::LockArraysEntry,{0,0}); assert(call(c,m,S::GetError)==0x501);
    call(c,m,OpenGL::UnlockArraysEntry); assert(call(c,m,S::GetError)==0x502);
    call(c,m,OpenGL::LockArraysEntry,{7,20}); assert(!call(c,m,S::GetError));
    call(c,m,S::GetIntegerv,{0x81a8,32}); call(c,m,S::GetIntegerv,{0x81a9,36});
    U values[2]; m.Read(32,values,sizeof values); assert(values[0]==7&&values[1]==20);
    call(c,m,OpenGL::LockArraysEntry,{7,20}); assert(call(c,m,S::GetError)==0x502);
    call(c,m,OpenGL::UnlockArraysEntry); assert(!call(c,m,S::GetError));
    call(c,m,S::Begin,{4}); call(c,m,OpenGL::LockArraysEntry,{0,4});
    call(c,m,S::End); assert(call(c,m,S::GetError)==0x502);
}
void multitexture()
{
    Memory m; m.spans = true; Backend b; OpenGL::Context c(b, 1, {}); c.Drawable(64,64);
    auto active = [&](U unit) { call(c,m,OpenGL::ActiveTextureEntry,{0x84c0+unit}); };
    auto client = [&](U unit) { call(c,m,OpenGL::ClientActiveTextureEntry,{0x84c0+unit}); };
    auto query = [&](U name) { call(c,m,S::GetIntegerv,{name,32}); U v=0; m.Read(32,&v,4); return v; };
    assert(query(0x84e2)==2);
    active(2); assert(call(c,m,S::GetError)==0x500); assert(query(0x84e0)==0x84c0);
    active(1); call(c,m,S::MatrixMode,{0x1702}); call(c,m,S::Translatef,{bits(.25f),0,0});
    call(c,m,S::BindTexture,{0xde1,29}); call(c,m,S::Enable,{0xde1});
    client(1); assert(query(0x84e0)==0x84c1&&query(0x84e1)==0x84c1);
    call(c,m,S::PushAttrib,{0x42001});
    active(0); call(c,m,S::Disable,{0xde1}); call(c,m,S::BindTexture,{0xde1,31});
    call(c,m,S::TexCoord2f,{bits(.5f),bits(.75f)});
    call(c,m,S::PopAttrib);
    assert(query(0x84e0)==0x84c1&&query(0x8069)==29);
    assert(call(c,m,S::IsEnabled,{0xde1})==1);
    active(0); assert(query(0x8069)==0);
    // Legacy texture coordinates still select unit zero while unit one is active.
    active(1); call(c,m,S::TexCoord2f,{bits(.5f),bits(.75f)});
    call(c,m,OpenGL::MultiTexCoordBase+10,{0x84c1,bits(.125f),bits(.375f)});
    call(c,m,S::GetFloatv,{0xb03,64}); float coord[4]; m.Read(64,coord,16);
    assert(coord[0]==.125f&&coord[1]==.375f);
    active(0); call(c,m,S::GetFloatv,{0xb03,64}); m.Read(64,coord,16);
    assert(coord[0]==.5f&&coord[1]==.75f);
    // Two independent arrays match immediate mode through distinct matrices.
    call(c,m,S::VertexPointer,{3,0x1406,sizeof(Input),4096}); call(c,m,S::EnableClientState,{0x8074});
    for (U unit=0;unit<2;++unit) {
        client(unit); call(c,m,S::TexCoordPointer,{2,0x1406,sizeof(Input),4096+16}); call(c,m,S::EnableClientState,{0x8078});
    }
    for (U i=0;i<4;++i) m.Write(4096+i*sizeof(Input),&inputs[i],sizeof(Input));
    b.vertices.clear(); call(c,m,S::Begin,{4});
    for (U i : {0u,1u,2u}) {
        call(c,m,S::TexCoord2f,{bits(inputs[i].uv[0]),bits(inputs[i].uv[1])});
        call(c,m,OpenGL::MultiTexCoordBase+10,{0x84c1,bits(inputs[i].uv[0]),bits(inputs[i].uv[1])});
        call(c,m,S::Vertex3f,{bits(inputs[i].xyz[0]),bits(inputs[i].xyz[1]),bits(inputs[i].xyz[2])});
    }
    call(c,m,S::End); c.Flush(); auto expected=b.vertices; b.vertices.clear();
    call(c,m,S::DrawArrays,{4,0,3}); c.Flush(); assert(b.vertices==expected);
    assert(expected[0][6]==bits(0)&&expected[0][10]==bits(.25f));
    // Vector data belongs to the compiled list, not to its original pointer.
    float coords[2]={.2f,.4f}; m.Write(96,coords,sizeof coords);
    call(c,m,S::NewList,{1,0x1300}); call(c,m,OpenGL::ActiveTextureEntry,{0x84c1});
    call(c,m,OpenGL::MultiTexCoordBase+11,{0x84c1,96}); call(c,m,S::EndList);
    coords[0]=.9f; m.Write(96,coords,sizeof coords); call(c,m,S::CallList,{1});
    call(c,m,S::GetFloatv,{0xb03,64}); m.Read(64,coord,16); assert(coord[0]==.2f&&coord[1]==.4f);
    // Array expansion into a display list retains both units too.
    call(c,m,S::NewList,{2,0x1300}); call(c,m,S::DrawArrays,{4,0,3}); call(c,m,S::EndList);
    b.vertices.clear(); call(c,m,S::CallList,{2}); c.Flush(); assert(b.vertices==expected);
    assert(!call(c,m,S::GetError));
}
void swap_copy()
{
    for(bool accelerated : {false,true})
    {
        Memory m; Backend b; b.copy=accelerated;
        OpenGL::Context c(b,1,{}); c.Drawable(8,8);
        call(c,m,S::ClearColor,{bits(0),bits(1),bits(0),bits(1)});
        call(c,m,S::Clear,{0x4000});
        OpenGL::Picture picture; assert(c.Swap(picture,false));
        const auto *back=b.target.bits;
        assert(picture.bits!=back);
        auto pixel=[](const unsigned char *p){U value;std::memcpy(&value,p,4);return value&0xffffff;};
        assert(pixel(picture.bits)==0x00ff00 && pixel(back)==0x00ff00);
        call(c,m,S::ClearColor,{bits(1),bits(0),bits(0),bits(1)});
        call(c,m,S::Clear,{0x4000}); c.Flush();
        assert(pixel(picture.bits)==0x00ff00 && pixel(back)==0xff0000);
        assert(c.Swap(picture,true));
        assert(pixel(picture.bits)==0xff0000 && pixel(back)==0xff0000);
        call(c,m,S::DrawBuffer,{0x404});
        call(c,m,S::ClearColor,{bits(0),bits(0),bits(1),bits(1)});
        call(c,m,S::Clear,{0x4000}); call(c,m,S::Flush);
        assert(c.TakePresent());assert(c.Front(picture));
        assert(pixel(picture.bits)==0x0000ff && pixel(back)==0xff0000);
    }
}
// Contexts of one window draw into the same picture and keep their own state
// (3D Pipes: a context for every pipe); a context that leaves gets its own.
void window_buffers()
{
    Memory m; Backend backend;
    auto pixel=[](const OpenGL::Picture &p,int x){U v;std::memcpy(&v,p.bits+x*4,4);return v&0xffffff;};
    OpenGL::Context first(backend,1,{}), second(backend,1,{});
    first.JoinWindow(nullptr); first.Drawable(8,8);
    second.JoinWindow(&first); second.Drawable(8,8);
    auto fill=[&](OpenGL::Context &c,U red,U green) {
        call(c,m,S::ClearColor,{bits(float(red)),bits(float(green)),bits(0),bits(1)}); call(c,m,S::Clear,{0x4000}); c.Flush(); };
    fill(first,1,0); fill(second,0,1);
    OpenGL::Picture a,b;
    assert(first.Swap(a,true)&&pixel(a,0)==0x00ff00);       // what the second drew last
    assert(second.Swap(b,true)&&a.bits==b.bits);
    second.JoinWindow(nullptr); second.Drawable(4,4);       // current to another window
    fill(second,1,0);
    assert(second.Swap(b,true)&&b.width==4&&pixel(b,0)==0xff0000&&a.bits!=b.bits);
    assert(first.Swap(a,true)&&a.width==8&&pixel(a,0)==0x00ff00);
}
// Surfaces and curves from glMap against the same points as plain vertices.
void evaluators()
{
    Memory m; Backend backend; OpenGL::Context c(backend,1,{}); c.Drawable(64,64);
    auto drawn=[&] { c.Flush(); auto v=backend.vertices; backend.vertices.clear(); return v; };
    auto same=[](const std::vector<Backend::Vertex> &x, const std::vector<Backend::Vertex> &y) {
        if(x.empty()||x.size()!=y.size()) return false;
        for(size_t i=0;i<x.size();++i) for(size_t k=0;k<x[i].size();++k)
        {
            if(x[i][k]==y[i][k]) continue;
            float p,q; std::memcpy(&p,&x[i][k],4); std::memcpy(&q,&y[i][k],4);
            if(!(std::fabs(p-q)<1e-5f)) return false;
        }
        return true;
    };
    auto put=[&](U at, const std::vector<float> &v) { assert(m.Write(at,v.data(),U(v.size()*4))); };
    auto get=[&](U slot, U name, int n) { call(c,m,slot,{name,64}); std::vector<float> v(n); m.Read(64,v.data(),n*4); return v; };
    // A flat patch 2 x 3, with gaps between the points, a colour map and a texture map.
    put(4096,{-0.5f,-0.5f,0,9, -0.5f,0,0.5f,9, -0.5f,0.5f,0,9,  0.5f,-0.5f,0,9, 0.5f,0,0.5f,9, 0.5f,0.5f,0,9});
    put(8192,{1,0,0,1, 0,1,0,1});
    put(8256,{0,0, 1,0});
    call(c,m,S::Color4f,{bits(0),bits(0),bits(1),bits(1)});
    call(c,m,S::TexCoord2f,{bits(5),bits(6)});
    auto map=[&] {
        call(c,m,S::Map2f,{0xdb7,bits(0),bits(1),12,2,bits(0),bits(1),4,3,4096});
        call(c,m,S::Map2f,{0xdb0,bits(0),bits(1),4,2,bits(0),bits(1),4,1,8192});
        call(c,m,S::Map2f,{0xdb4,bits(0),bits(1),2,2,bits(0),bits(1),2,1,8256});
    };
    auto mesh=[&] {
        call(c,m,S::MapGrid2f,{2,bits(0),bits(1),4,bits(0),bits(1)});
        call(c,m,S::EvalMesh2,{0x1b02,0,2,0,4});
    };
    map(); mesh(); assert(drawn().empty());   // no map is enabled
    for(U cap : {0xdb7u,0xdb0u,0xdb4u}) { call(c,m,S::Enable,{cap}); assert(call(c,m,S::IsEnabled,{cap})); }
    mesh(); const auto surface=drawn();
    for(int j=0;j<4;++j)
    {
        call(c,m,S::Begin,{8});
        for(int i=0;i<=2;++i) for(int k=0;k<2;++k)
        {
            const float u=i/2.0f, v=(j+k)/4.0f;
            call(c,m,S::Color4f,{bits(1-u),bits(u),bits(0),bits(1)});
            call(c,m,S::TexCoord2f,{bits(u),bits(0)});
            call(c,m,S::Vertex3f,{bits(u-0.5f),bits(v-0.5f),bits(v*(1-v))});
        }
        call(c,m,S::End);
    }
    assert(same(surface,drawn()));
    // The current values are those of before the mesh.
    call(c,m,S::Color4f,{bits(0),bits(0),bits(1),bits(1)}); call(c,m,S::TexCoord2f,{bits(5),bits(6)}); mesh(); drawn();
    assert((get(S::GetFloatv,0xb00,4)==std::vector<float>{0,0,1,1}) && (get(S::GetFloatv,0xb03,4)==std::vector<float>{5,6,0,1}));
    // A list keeps the points of the moment it was made.
    call(c,m,S::NewList,{7,0x1300}); map(); mesh(); call(c,m,S::EndList); assert(drawn().empty());
    put(4096,std::vector<float>(24,0.25f)); put(8192,std::vector<float>(8,0.25f));
    map(); call(c,m,S::CallList,{7}); assert(same(drawn(),surface));
    // Queries, and what glPushAttrib keeps.
    call(c,m,S::GetMapiv,{0xdb7,0xa01,64}); int order[2]; m.Read(64,order,8); assert(order[0]==2&&order[1]==3);
    // The points come back with u running fastest.
    const float want[18]={-0.5f,-0.5f,0, 0.5f,-0.5f,0, -0.5f,0,0.5f, 0.5f,0,0.5f, -0.5f,0.5f,0, 0.5f,0.5f,0};
    call(c,m,S::GetMapfv,{0xdb7,0xa00,64}); float coeff[18]; m.Read(64,coeff,72); assert(!std::memcmp(coeff,want,72));
    assert(!call(c,m,S::GetError));
    call(c,m,S::PushAttrib,{0x10000}); call(c,m,S::Disable,{0xdb7}); call(c,m,S::MapGrid2f,{1,bits(0),bits(1),1,bits(0),bits(1)});
    call(c,m,S::PopAttrib); assert(call(c,m,S::IsEnabled,{0xdb7}));
    assert((get(S::GetFloatv,0xdd3,2)==std::vector<float>{2,4}));
    call(c,m,S::GetError);
    // GL_AUTO_NORMAL on a quarter of a cylinder with weights: the normal is the radius.
    for(U cap : {0xdb0u,0xdb4u}) call(c,m,S::Disable,{cap});
    const float w=std::sqrt(0.5f);
    put(4096,{1,0,0,1, 1,1,0,1,  w,0,w,w, w,w,w,w,  0,0,1,1, 0,1,1,1});
    call(c,m,S::Map2f,{0xdb8,bits(0),bits(1),8,3,bits(1),bits(0),4,2,4096});
    for(U cap : {0xdb8u,0xd80u,0xb50u,0x4000u}) call(c,m,S::Enable,{cap});
    call(c,m,S::MapGrid2f,{4,bits(0),bits(1),1,bits(1),bits(0)});
    call(c,m,S::EvalMesh2,{0x1b02,0,4,0,1}); const auto cylinder=drawn();
    call(c,m,S::Begin,{8});
    for(int i=0;i<=4;++i) for(int k=0;k<2;++k)
    {
        const float t=i/4.0f, q=(1-t)*(1-t)+2*w*t*(1-t)+t*t, x=((1-t)*(1-t)+2*w*t*(1-t))/q, z=(t*t+2*w*t*(1-t))/q;
        // v runs from 1 to 0, so the normal points outwards.
        call(c,m,S::Normal3f,{bits(x),bits(0),bits(z)}); call(c,m,S::Vertex4f,{bits(x*q),bits(k*q),bits(z*q),bits(q)});
    }
    call(c,m,S::End); assert(same(cylinder,drawn()));
    for(U cap : {0xd80u,0xb50u,0x4000u}) call(c,m,S::Disable,{cap});
    // A curve of doubles, point by point and as a mesh.
    const double curve[]={-1,0,0, 0,1,0, 1,0,0}; m.Write(4096,curve,sizeof curve);
    std::array<U,16> a{}; const double ends[]={0,2}; a[0]=0xd97; std::memcpy(&a[1],ends,16); a[5]=3; a[6]=3; a[7]=4096;
    c.Call(S::Map1d,a.data(),m); call(c,m,S::Enable,{0xd97});
    call(c,m,S::MapGrid1f,{4,bits(0),bits(2)}); call(c,m,S::EvalMesh1,{0x1b01,0,4}); const auto line=drawn();
    call(c,m,S::Begin,{3}); for(int i=0;i<=4;++i) call(c,m,S::EvalPoint1,{U(i)}); call(c,m,S::End); assert(same(line,drawn()));
    call(c,m,S::Begin,{3}); for(int i=0;i<=4;++i) call(c,m,S::EvalCoord1f,{bits(i/2.0f)}); call(c,m,S::End); assert(same(line,drawn()));
    call(c,m,S::Begin,{3});
    for(int i=0;i<=4;++i) { const float t=i/4.0f; call(c,m,S::Vertex2f,{bits(2*t-1),bits(2*t*(1-t))}); }
    call(c,m,S::End); assert(same(line,drawn())); assert(!call(c,m,S::GetError));
    // Doubles closer together than floats can tell.
    const double narrow[]={1,1+1e-8}; std::memcpy(&a[1],narrow,16); c.Call(S::Map1d,a.data(),m);
    std::array<U,16> at{}; std::memcpy(at.data(),&narrow[1],8); m.Write(8192,&narrow[1],8);
    call(c,m,S::Begin,{0}); c.Call(S::EvalCoord1d,at.data(),m); call(c,m,S::EvalCoord1dv,{8192}); call(c,m,S::End);
    const auto ends_=drawn(); call(c,m,S::Begin,{0}); for(int i=0;i<2;++i) call(c,m,S::Vertex2f,{bits(1),bits(0)}); call(c,m,S::End);
    assert(same(ends_,drawn()));
    std::memcpy(&a[1],ends,16); c.Call(S::Map1d,a.data(),m);
    // A mesh of points, all of them.
    call(c,m,S::EvalMesh1,{0x1b00,0,4}); const auto dots=drawn();
    call(c,m,S::Begin,{0}); for(int i=0;i<=4;++i) call(c,m,S::EvalPoint1,{U(i)}); call(c,m,S::End); assert(same(dots,drawn()));
    // Wrong arguments change nothing.
    auto fails=[&](U slot, std::initializer_list<U> words, U code) { call(c,m,slot,words); return call(c,m,S::GetError)==code; };
    assert(fails(S::Map1f,{0xd99,bits(0),bits(1),3,3,4096},0x500));
    assert(fails(S::Map1f,{0xd97,bits(1),bits(1),3,3,4096},0x501));
    assert(fails(S::Map1f,{0xd97,bits(0),bits(1),2,3,4096},0x501));
    assert(fails(S::Map1f,{0xd97,bits(0),bits(1),3,31,4096},0x501));
    call(c,m,OpenGL::ActiveTextureEntry,{0x84c1});
    assert(fails(S::Map1f,{0xd97,bits(0),bits(1),3,3,8192},0x502));
    call(c,m,OpenGL::ActiveTextureEntry,{0x84c0});
    assert(fails(S::MapGrid1f,{0,bits(0),bits(1)},0x501));
    assert(fails(S::EvalMesh1,{0x1b02,0,4},0x500));
    assert(fails(S::Enable,{0xda0},0x500));
    call(c,m,S::EvalMesh1,{0x1b01,0,4}); assert(same(line,drawn()));
}
int main()
{
    unsigned cases=0;
    for(bool spans : {false,true}) for(U type : {0x1401u,0x1403u,0x1405u})
        for(U shade : {0x1d00u,0x1d01u}) for(bool cull : {false,true})
        { compare(spans,type,false,shade,cull); ++cases; }
    compare(true,0x1405,true,0x1d01,false); ++cases;
    locks();
    multitexture();
    swap_copy();
    window_buffers();
    evaluators();
    std::printf("OpenGL arrays passed: %u geometry cases, changed client data, array locks, multitexture, display lists, disabled vertices, deferred swap, buffers of a window, evaluators.\n",cases);
}
