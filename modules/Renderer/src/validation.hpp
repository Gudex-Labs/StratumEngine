#pragma once
#include <stratum/renderer.h>

#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace stratum::render {
inline constexpr uint64_t maxStorage=256ull*1024*1024;

inline bool Fits(uint64_t length,uint64_t offset,uint64_t count) noexcept {
    return offset<=length && count<=length-offset;
}
inline bool ValidBuffer(const StratumBufferDesc& d) noexcept {
    return d.size==sizeof(d) && d.data && d.dynamic<=1 && d.bytes>0 && d.bytes<=maxStorage &&
           (d.kind==STRATUM_VERTEX_BUFFER || (d.kind==STRATUM_INDEX_BUFFER && d.bytes%4==0));
}
inline bool ValidMesh(const StratumMeshDesc& d) noexcept {
    if(d.size!=sizeof(d) || d.vertex_count==0 || d.vertex_count>INT32_MAX ||
       d.index_count>INT32_MAX || d.stride<32 || d.stride>2048 || d.stride%4 ||
       ((d.index_count!=0)!=(d.indices!=0)) ||
       (d.topology!=STRATUM_TRIANGLES && d.topology!=STRATUM_LINES)) return false;
    const auto count=d.index_count ? d.index_count : d.vertex_count;
    if(count%(d.topology==STRATUM_TRIANGLES ? 3 : 2)) return false;
    const uint32_t offsets[]{d.position,d.normal,d.uv,d.color}, sizes[]{12,12,8,16};
    for(unsigned i=0;i<4;++i) {
        if(i==3 && offsets[i]==STRATUM_NO_ATTRIBUTE) continue;
        if(offsets[i]%4 || !Fits(d.stride,offsets[i],sizes[i])) return false;
        for(unsigned j=0;j<i;++j)
            if(offsets[i]<offsets[j]+sizes[j] && offsets[j]<offsets[i]+sizes[i]) return false;
    }
    return true;
}
inline bool ValidExtent(uint32_t w,uint32_t h,uint32_t limit,uint64_t bytesPerPixel) noexcept {
    return w>0 && h>0 && w<=limit && h<=limit && static_cast<uint64_t>(w)*h<=maxStorage/bytesPerPixel;
}
inline bool ValidTexture(const StratumTextureDesc& d,uint32_t limit) noexcept {
    const uint32_t pixelSize=d.format==STRATUM_RGBA16F ? 8 : 4;
    return d.size==sizeof(d) && ValidExtent(d.width,d.height,limit,pixelSize) && d.rgba &&
           d.stride>=uint64_t(d.width)*pixelSize && d.stride%pixelSize==0 && d.bytes<=maxStorage &&
           static_cast<uint64_t>(d.stride)*(d.height-1)+uint64_t(d.width)*pixelSize<=d.bytes &&
           (d.format==STRATUM_RGBA8 || d.format==STRATUM_SRGBA8 || d.format==STRATUM_RGBA16F) &&
           d.linear_filter<=1 && d.repeat<=1 && d.mipmaps<=1;
}

inline uint32_t Kind(StratumRenderHandle h) noexcept { return static_cast<uint32_t>(h>>56); }

template<class T,uint32_t Type>
class Pool {
public:
    StratumRenderHandle insert(T&& value) {
        for(uint32_t index=0;index<slots_.size();++index)
            if(!slots_[index].value && slots_[index].generation<0xffffffu) return assign(index,std::move(value));
        if(slots_.size()>=UINT32_MAX-1) throw std::length_error("Renderer handle pool exhausted");
        slots_.emplace_back();
        return assign(static_cast<uint32_t>(slots_.size()-1),std::move(value));
    }

    T* get(StratumRenderHandle h) noexcept {
        const uint32_t low=static_cast<uint32_t>(h);
        if(Kind(h)!=Type || low==0 || low>slots_.size()) return nullptr;
        auto& s=slots_[low-1];
        return s.value && s.generation==((h>>32)&0xffffffu) ? &*s.value : nullptr;
    }
    bool erase(StratumRenderHandle h) noexcept {
        if(!get(h)) return false;
        slots_[static_cast<uint32_t>(h)-1].value.reset();
        --count_;
        return true;
    }
    void clear() noexcept { slots_.clear(); count_=0; }
    uint32_t count() const noexcept { return count_; }
    template<class F> void each(F&& visit) const {
        for(const auto& s:slots_) if(s.value) visit(*s.value);
    }

private:
    struct Slot { uint32_t generation{}; std::optional<T> value; };
    StratumRenderHandle assign(uint32_t index,T&& value) {
        auto& slot=slots_[index];
        slot.value.emplace(std::move(value));
        ++count_;
        return (uint64_t{Type}<<56)|(uint64_t{++slot.generation}<<32)|(index+1);
    }
    std::vector<Slot> slots_;
    uint32_t count_{};
};
}
