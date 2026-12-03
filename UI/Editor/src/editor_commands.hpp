#pragma once
#include <array>
#include <algorithm>
#include <string_view>
#include <string>
#include <vector>

namespace stratum::ui::commands {
enum class Id { viewport, outliner, details, browser, output, stats, lit, unlit, wireframe, perspective, orthographic, save, reset, refresh, about };
struct Command { Id id; std::string_view category, label, shortcut; };
inline constexpr std::array catalog{
    Command{Id::viewport,"Window","Show Viewport",""}, Command{Id::outliner,"Window","Show Outliner",""},
    Command{Id::details,"Window","Show Details",""}, Command{Id::browser,"Window","Show Content Browser","Ctrl+Space"},
    Command{Id::output,"Window","Show Output Log",""}, Command{Id::stats,"Viewport","Toggle GPU statistics",""},
    Command{Id::lit,"Viewport","Lit shading","1"}, Command{Id::unlit,"Viewport","Unlit shading","2"},
    Command{Id::wireframe,"Viewport","Wireframe shading","3"}, Command{Id::perspective,"Viewport","Perspective projection",""},
    Command{Id::orthographic,"Viewport","Orthographic projection",""}, Command{Id::save,"Workspace","Save layout","Ctrl+Shift+S"},
    Command{Id::reset,"Workspace","Reset layout",""}, Command{Id::refresh,"Content","Refresh shader files",""},
    Command{Id::about,"Help","About Stratum",""}};
inline char lower(char c){return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;}
inline bool contains(std::string_view text,std::string_view term){
    return term.empty() || std::search(text.begin(),text.end(),term.begin(),term.end(),[](char a,char b){return lower(a)==lower(b);})!=text.end();
}
inline bool matches(const Command& c,std::string_view query){
    while(!query.empty()){
        const auto begin=query.find_first_not_of(" \t"); if(begin==query.npos) return true;
        query.remove_prefix(begin);const auto end=query.find_first_of(" \t");const auto word=query.substr(0,end);
        if(!contains(c.category,word)&&!contains(c.label,word)&&!contains(c.shortcut,word)) return false;
        if(end==query.npos)return true;
        query.remove_prefix(end);
    }return true;
}
inline std::vector<const Command*> filter(std::string_view query){
    std::vector<const Command*> results;for(const auto& c:catalog)if(matches(c,query))results.push_back(&c);return results;
}
inline bool is_shader_name(std::string_view name){
    if(name.empty()||name.size()>255||name.find_first_of("/\\:")!=name.npos||name.find("..")!=name.npos||name.find('\0')!=name.npos)return false;
    return name.ends_with(".vert")||name.ends_with(".frag");
}
inline std::string normalize_source(std::string_view source){
    std::string out;out.reserve(source.size());for(size_t i=0;i<source.size();++i){
        if(source[i]=='\r'){out.push_back('\n');if(i+1<source.size()&&source[i+1]=='\n')++i;}
        else if(source[i]=='\0')out.push_back('?');else out.push_back(source[i]);
    }return out;
}
}
