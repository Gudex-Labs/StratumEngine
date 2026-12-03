#include "editor_commands.hpp"
#include <iostream>
#include <set>
using namespace stratum::ui::commands;
int main(){
    unsigned fails=0;
    auto check=[&](bool ok,const char* name){if(!ok){std::cerr<<"FAIL "<<name<<'\n';++fails;}};
    check(filter("").size()==catalog.size(),"all commands");
    check(filter("  \t ").size()==catalog.size(),"blank query");
    const auto filtered=filter("VIEWPORT wireFRAME");
    check(filtered.size()==1&&filtered[0]->id==Id::wireframe,"multiword case-insensitive");
    check(filter("zzzzzz").empty(),"no result");
    check(filter("Ctrl+Space").size()==1,"shortcut search");
    std::set<Id> ids;for(const auto& c:catalog)ids.insert(c.id);
    check(ids.size()==catalog.size(),"unique command IDs");
    check(is_shader_name("scene.vert")&&is_shader_name("scene.frag"),"supported extensions");
    check(!is_shader_name("../scene.vert")&&!is_shader_name("C:\\scene.frag")&&!is_shader_name("a:stream.frag")&&!is_shader_name("folder/scene.vert"),"reject external paths");
    check(!is_shader_name("scene.exe")&&!is_shader_name(std::string_view("x\0.frag",7)),"reject invalid names");
    check(normalize_source("a\r\nb\rc\n")=="a\nb\nc\n","source newline normalization");
    check(normalize_source(std::string_view("a\0b",3))=="a?b","source embedded NUL");
    if(!fails)std::cout<<"PASS editor command and shader-preview model\n";
    return fails?1:0;
}
