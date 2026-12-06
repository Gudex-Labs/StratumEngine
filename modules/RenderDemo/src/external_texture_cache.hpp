#pragma once
#include <stratum/renderer.h>
#include <map>
#include <set>
#include <string>
#include <cstdint>
namespace stratum::demo {
// Protect every resource referenced by the next submission, even before begin().
struct ExternalTextureCache {
    struct Entry {StratumRenderHandle handle{};uint64_t bytes{},lastUse{};uint32_t mipCount{};};
    static constexpr size_t capacity=128;
    static constexpr uint64_t budget=512ull*1024*1024;
    std::map<std::string,Entry> entries;
    uint64_t bytes{},clock{};
    Entry* find(const std::string& id){auto it=entries.find(id);if(it==entries.end())return nullptr;it->second.lastUse=++clock;return &it->second;}
    template<class Release> bool admit(uint64_t amount,const std::set<std::string>& pinned,Release release) noexcept {
        if(amount>budget)return false;
        while(entries.size()>=capacity||bytes>budget-amount){
            auto victim=entries.end();
            for(auto it=entries.begin();it!=entries.end();++it){
                if(!pinned.contains(it->first)&&(victim==entries.end()||it->second.lastUse<victim->second.lastUse))victim=it;
            }
            if(victim==entries.end()||(victim->second.handle&&!release(victim->second.handle)))return false;
            bytes-=victim->second.bytes;entries.erase(victim);
        }
        return true;
    }
    void insert(const std::string& id,StratumRenderHandle handle,uint64_t amount,uint32_t mipCount=0){
        if(entries.emplace(id,Entry{handle,amount,++clock,mipCount}).second)bytes+=amount;
    }
    void clear(){entries.clear();bytes=clock=0;}
};
}
