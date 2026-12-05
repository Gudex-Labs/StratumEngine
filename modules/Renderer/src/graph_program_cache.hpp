#pragma once
#include <stratum/renderer.h>
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
namespace stratum::render {
struct GraphProgramEntry {std::vector<std::string> graphs;std::string source;uint32_t mapping{};StratumRenderHandle handle{};uint64_t last{};};
struct GraphProgramCache {
    static constexpr size_t capacity=64;
    std::vector<GraphProgramEntry> entries;
    uint64_t batch=0,compiled=0,hits=0,evictions=0,draws=0,failures=0;
    void begin() noexcept {++batch;if(batch==0){batch=1;for(auto& e:entries)e.last=0;}}
    GraphProgramEntry* exact(std::string_view graph,uint32_t mapping){for(auto& e:entries)if(e.mapping==mapping&&std::any_of(e.graphs.begin(),e.graphs.end(),[&](const auto& key){return key==graph;}))return &e;return nullptr;}
    void remember(GraphProgramEntry& entry,std::string_view graph){if(entry.graphs.size()==16)entry.graphs.erase(entry.graphs.begin());entry.graphs.emplace_back(graph);}
    GraphProgramEntry* semantic(std::string_view source,uint32_t mapping){for(auto& e:entries)if(e.mapping==mapping&&e.source==source)return &e;return nullptr;}
    GraphProgramEntry* victim(){if(entries.size()<capacity)return nullptr;auto i=std::min_element(entries.begin(),entries.end(),[](const auto& a,const auto& b){return a.last<b.last;});return i->last==batch?nullptr:&*i;}
    StratumRenderHandle touch(GraphProgramEntry& e){e.last=batch;++hits;return e.handle;}
    bool owns(StratumRenderHandle h) const {return std::any_of(entries.begin(),entries.end(),[&](const auto& e){return e.handle==h;});}
};
}
