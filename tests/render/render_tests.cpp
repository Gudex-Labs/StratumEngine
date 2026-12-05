#include "primitives.hpp"
#include "validation.hpp"
#include "external_texture_cache.hpp"

#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace stratum::math;
using namespace stratum::render;
using namespace stratum::demo;

void expect(bool ok,std::string_view reason) {
    if(!ok) throw std::runtime_error(std::string(reason));
}

void descriptors() {
    expect(Fits(16,8,8)&&Fits(16,16,0)&&!Fits(16,17,0)&&!Fits(16,UINT64_MAX,2)&&!Fits(16,8,UINT64_MAX),"Ranges");
    uint32_t word{};
    StratumBufferDesc b{sizeof(b),STRATUM_INDEX_BUFFER,0,4,&word};
    expect(ValidBuffer(b),"Index buffer");
    b.bytes=3;
    expect(!ValidBuffer(b),"Partial index");
    b.bytes=UINT64_MAX;
    expect(!ValidBuffer(b),"Buffer maximum");
    b.bytes=4;b.dynamic=2;
    expect(!ValidBuffer(b),"Buffer flags");

    StratumMeshDesc m{sizeof(m),STRATUM_TRIANGLES,3,3,48,0,12,24,32,1,2};
    expect(ValidMesh(m),"Indexed layout");
    auto invalid=m;invalid.stride=31;
    expect(!ValidMesh(invalid),"Truncated layout");
    invalid=m;invalid.normal=4;
    expect(!ValidMesh(invalid),"Overlapping layout");
    invalid=m;invalid.uv=UINT32_MAX-3;
    expect(!ValidMesh(invalid),"Overflowing layout");
    invalid=m;invalid.index_count=2;
    expect(!ValidMesh(invalid),"Incomplete primitive");
    invalid=m;invalid.indices=0;
    expect(!ValidMesh(invalid),"Missing IBO");
    m.indices=0;m.index_count=0;m.color=STRATUM_NO_ATTRIBUTE;m.stride=32;
    expect(ValidMesh(m),"Non-indexed no-color layout");

    uint8_t padded[20]{};
    StratumTextureDesc t{sizeof(t),2,2,12,STRATUM_SRGBA8,0,0,1,sizeof(padded),padded};
    expect(ValidTexture(t,8192),"Padded texture without final-row padding");
    {StratumTextureDescEx ex{t,1,2,0,8};ex.base.size=sizeof(ex);
     expect(ValidTexture(ex.base,8192),"Extended texture sampler descriptor");
     const auto s=texture_sampler(ex.base);expect(s.filter==1&&s.addressU==2&&s.addressV==0&&s.anisotropy==8,"Independent sampler axes");
     ex.address_v=3;expect(!ValidTexture(ex.base,8192),"Invalid sampler address rejected");
     ex.address_v=0;ex.anisotropy=3;expect(!ValidTexture(ex.base,8192),"Invalid anisotropy rejected");
     expect(texture_sampler(t).filter==(t.linear_filter?2u:0u),"Legacy sampler descriptor unchanged");}
    t.bytes=19;
    expect(!ValidTexture(t,8192),"Short final row");
    t.bytes=20;t.stride=UINT32_MAX;
    expect(!ValidTexture(t,8192),"Invalid padded stride");
    expect(!ValidExtent(0,2,8192,4)&&!ValidExtent(8192,8192,8192,8)&&
           ValidExtent(1920,1080,8192,8),"FBO bounds");
    expect(ValidExtent(3840,2160,8192,16)&&!ValidExtent(3840,2160,8192,16+12*4)&&
           ValidExtent(1920,1080,8192,16+12*4),"HDR and multisample storage budget");

    {ExternalTextureCache cache;std::set<std::string> pinned;std::set<StratumRenderHandle> released;
     auto release=[&](StratumRenderHandle h){released.insert(h);return true;};
     for(unsigned i=0;i<12;++i){const auto id=std::to_string(i);pinned.insert(id);expect(cache.admit(1024,pinned,release),"More than eight scene textures");cache.insert(id,i+1,1024);}
     expect(cache.entries.size()==12&&released.empty(),"No global eight-texture limit");
     expect(cache.find("0")->handle==1,"Cache hit");
     pinned={"0"};expect(cache.admit(ExternalTextureCache::budget-1024,pinned,release),"LRU budget eviction");
     expect(cache.entries.size()==1&&cache.bytes==1024&&cache.find("0")&&released.size()==11&&!released.contains(1),"Pinned texture survives eviction");
     expect(!cache.admit(ExternalTextureCache::budget,pinned,release),"Reject budget overflow with pinned resources");
     cache.clear();pinned.clear();
     for(size_t i=0;i<ExternalTextureCache::capacity;++i){const auto id=std::to_string(i);cache.insert(id,0,0);pinned.insert(id);}
     expect(!cache.admit(0,pinned,release),"Bound missing-texture cache");pinned.erase("0");
     expect(cache.admit(0,pinned,release)&&!cache.find("0"),"Evict unused missing entry");}
    Pool<int,STRATUM_MESH> pool;
    const auto h=pool.insert(12);
    expect(pool.get(h)&&*pool.get(h)==12&&pool.count()==1,"Live handle");
    expect(!pool.get(h^(uint64_t{1}<<56))&&!pool.get(h>>32)&&!pool.get(0),"Wrong type and index");
    expect(pool.erase(h)&&!pool.erase(h)&&pool.count()==0,"Double destruction");
    const auto next=pool.insert(14);
    expect(next!=h&&!pool.get(h)&&pool.get(next)&&*pool.get(next)==14,"Slot generation");
    pool.clear();
    expect(pool.count()==0&&!pool.get(next),"Teardown");
}

void winding(const Geometry& g,size_t vertices,size_t indices) {
    expect(g.vertices.size()==vertices&&g.indices.size()==indices,"Primitive counts");
    for(const auto& v:g.vertices) {
        expect(std::abs(Dot(v.normal,v.normal)-1)<0.0001f,"Unit normal");
        expect(v.uv.x>=0&&v.uv.y>=0&&v.color.w==1,"UV and vertex alpha");
    }
    for(size_t offset=0;offset<g.indices.size();offset+=3) {
        const auto& a=g.vertices.at(g.indices[offset]);
        const auto& b=g.vertices.at(g.indices[offset+1]);
        const auto& c=g.vertices.at(g.indices[offset+2]);
        expect(Dot(Cross(b.position-a.position,c.position-a.position),a.normal+b.normal+c.normal)>0,"CCW face");
    }
}

void geometry() {
    winding(cube(),24,36);
    winding(plane(),4,6);
    winding(sphere(),1025,5520);
    const auto mesh=grid();
    expect(mesh.indices.empty()&&mesh.vertices.size()==86,"Grid line count");
    for(size_t i=0;i+2<mesh.vertices.size();++i)
        expect(mesh.vertices[i].position.z==0,"Grid on world XY");
    expect(mesh.vertices.back().position.z==190,"Vertical Z axis");
    const auto v=TryLookAtRH({},Forward,Up);
    const auto persp=TryPerspectiveRH_NO(HalfPi<float>,1,10,1000);
    const auto ortho=TryOrthographicRH_NO(-50,50,-50,50,10,1000);
    for(const auto& p:{*persp,*ortho}) {
        const auto near_point=TryProject({10,0,0},p * *v,{0,0,200,100});
        const auto far_point=TryProject({1000,0,0},p * *v,{0,0,200,100});
        expect(near_point&&far_point&&std::abs(near_point->pixelDepth.z)<1e-5f&&
               std::abs(far_point->pixelDepth.z-1)<1e-5f,"OpenGL near/far depth");
        expect(std::abs(near_point->pixelDepth.x-100)<1e-5f&&
               std::abs(near_point->pixelDepth.y-50)<1e-5f,"Forward maps to viewport center");
    }
}
}

int main(int argc,char** argv) {
    try {
        if(argc!=2) return 2;
        const std::string_view name{argv[1]};
        if(name=="descriptors") descriptors();
        else if(name=="geometry") geometry();
        else return 2;
        std::cout<<"PASS "<<name<<'\n';
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
