#pragma once
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <string>

namespace stratum::ui::chrome {
// Original line icons; no engine assets or icon font dependencies.
enum class Icon { logo, save, reset, folder, log, cube, grid, shader, search, refresh, info, eye, close, list, tiles, cursor, camera, sun, settings, chevron, vertex, fragment, world, chart };
inline ImVec4 color(unsigned v,float a=1.f){return {float((v>>16)&255)/255.f,float((v>>8)&255)/255.f,float(v&255)/255.f,a};}
inline ImU32 ink(unsigned v){return ImGui::GetColorU32(color(v));}
inline void icon(ImDrawList* d,Icon kind,ImVec2 p,float size,ImU32 col){
    auto pt=[&](float x,float y){return ImVec2(p.x+x*size,p.y+y*size);};
    const float t=std::max(1.f,size/11.f);
    auto line=[&](float x,float y,float u,float v){d->AddLine(pt(x,y),pt(u,v),col,t);};
    auto rect=[&](float x,float y,float u,float v){d->AddRect(pt(x,y),pt(u,v),col,size*.06f,0,t);};
    auto circle=[&](float x,float y,float r){d->AddCircle(pt(x,y),r*size,col,16,t);};
    switch(kind){
    case Icon::logo: line(.12f,.78f,.5f,.12f);line(.5f,.12f,.88f,.78f);line(.12f,.78f,.88f,.78f);line(.33f,.62f,.67f,.62f);break;
    case Icon::save: rect(.12f,.12f,.88f,.88f);rect(.3f,.13f,.7f,.39f);rect(.28f,.58f,.72f,.88f);break;
    case Icon::reset: case Icon::refresh: d->PathArcTo(pt(.5f,.5f),size*.34f,.2f,5.45f,20);d->PathStroke(col,0,t);line(.72f,.12f,.77f,.35f);line(.77f,.35f,.53f,.31f);break;
    case Icon::folder: d->AddQuadFilled(pt(.08f,.27f),pt(.37f,.27f),pt(.48f,.39f),pt(.08f,.39f),col);d->AddRectFilled(pt(.08f,.38f),pt(.92f,.83f),col,size*.055f);break;
    case Icon::log: rect(.12f,.15f,.88f,.85f);line(.25f,.35f,.38f,.48f);line(.38f,.48f,.25f,.61f);line(.48f,.64f,.73f,.64f);break;
    case Icon::cube: line(.5f,.08f,.88f,.29f);line(.88f,.29f,.88f,.71f);line(.88f,.71f,.5f,.92f);line(.5f,.92f,.12f,.71f);line(.12f,.71f,.12f,.29f);line(.12f,.29f,.5f,.08f);line(.12f,.29f,.5f,.5f);line(.5f,.5f,.88f,.29f);line(.5f,.5f,.5f,.92f);break;
    case Icon::grid: rect(.12f,.12f,.88f,.88f);line(.12f,.5f,.88f,.5f);line(.5f,.12f,.5f,.88f);break;
    case Icon::shader: rect(.22f,.08f,.78f,.92f);line(.35f,.34f,.25f,.5f);line(.25f,.5f,.35f,.66f);line(.65f,.34f,.75f,.5f);line(.75f,.5f,.65f,.66f);line(.57f,.27f,.43f,.73f);break;
    case Icon::search: circle(.42f,.42f,.26f);line(.62f,.62f,.87f,.87f);break;
    case Icon::info: circle(.5f,.5f,.38f);line(.5f,.46f,.5f,.72f);d->AddCircleFilled(pt(.5f,.31f),t*.65f,col);break;
    case Icon::eye: d->AddBezierCubic(pt(.06f,.5f),pt(.32f,.12f),pt(.68f,.12f),pt(.94f,.5f),col,t);d->AddBezierCubic(pt(.06f,.5f),pt(.32f,.88f),pt(.68f,.88f),pt(.94f,.5f),col,t);circle(.5f,.5f,.13f);break;
    case Icon::close: line(.24f,.24f,.76f,.76f);line(.76f,.24f,.24f,.76f);break;
    case Icon::list: for(int i=0;i<3;++i){float y=.24f+i*.26f;d->AddCircleFilled(pt(.15f,y),t*.7f,col);line(.32f,y,.88f,y);}break;
    case Icon::cursor: d->AddTriangleFilled(pt(.19f,.08f),pt(.82f,.57f),pt(.48f,.59f),col);line(.48f,.59f,.68f,.88f);break;
    case Icon::camera: d->AddRectFilled(pt(.07f,.23f),pt(.68f,.76f),col,size*.055f);d->AddQuadFilled(pt(.68f,.40f),pt(.92f,.22f),pt(.92f,.78f),pt(.68f,.60f),col);break;
    case Icon::sun: circle(.5f,.5f,.22f);for(int i=0;i<8;++i){const float a=static_cast<float>(i)*.7853981634f;line(.5f+.32f*std::cos(a),.5f+.32f*std::sin(a),.5f+.46f*std::cos(a),.5f+.46f*std::sin(a));}break;
    case Icon::settings: circle(.5f,.5f,.30f);circle(.5f,.5f,.12f);for(int i=0;i<8;++i){const float a=static_cast<float>(i)*.7853981634f;line(.5f+.31f*std::cos(a),.5f+.31f*std::sin(a),.5f+.44f*std::cos(a),.5f+.44f*std::sin(a));}break;
    case Icon::chevron: line(.24f,.39f,.50f,.64f);line(.50f,.64f,.76f,.39f);break;
    case Icon::vertex: line(.50f,.13f,.14f,.80f);line(.14f,.80f,.86f,.80f);line(.86f,.80f,.50f,.13f);for(auto q:{pt(.5f,.13f),pt(.14f,.80f),pt(.86f,.80f)})d->AddCircleFilled(q,size*.085f,col);break;
    case Icon::fragment: for(int y=0;y<3;++y)for(int x=0;x<3;++x)if((x+y)%2==0||x==1)d->AddRectFilled(pt(.12f+x*.26f,.12f+y*.26f),pt(.33f+x*.26f,.33f+y*.26f),col,size*.035f);break;
    case Icon::world: circle(.5f,.5f,.40f);d->AddBezierCubic(pt(.5f,.1f),pt(.24f,.28f),pt(.24f,.72f),pt(.5f,.9f),col,t);d->AddBezierCubic(pt(.5f,.1f),pt(.76f,.28f),pt(.76f,.72f),pt(.5f,.9f),col,t);line(.11f,.5f,.89f,.5f);break;
    case Icon::chart: line(.12f,.85f,.12f,.13f);line(.12f,.85f,.90f,.85f);d->AddRectFilled(pt(.24f,.52f),pt(.39f,.80f),col);d->AddRectFilled(pt(.46f,.28f),pt(.61f,.80f),col);d->AddRectFilled(pt(.68f,.39f),pt(.83f,.80f),col);break;
    case Icon::tiles: for(int y=0;y<2;++y)for(int x=0;x<2;++x)rect(.12f+x*.43f,.12f+y*.43f,.45f+x*.43f,.45f+y*.43f);break;
    }
}
inline void tooltip(const char* description){if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s",description);}
// Editor chrome: native-feeling flat controls, shared hit targets and hover states.
inline bool button(const char* id,Icon glyph,const char* label,const char* hint,float dpi,bool selected=false,bool arrow=false){
    ImGui::PushID(id);
    const auto& s=ImGui::GetStyle();const float h=ImGui::GetFrameHeight(), sz=17*dpi;
    const bool named=label&&*label;
    const float w=(named?sz+6*dpi+ImGui::CalcTextSize(label).x+2*s.FramePadding.x:h)+(arrow?13*dpi:0);
    const auto p=ImGui::GetCursorScreenPos();const bool clicked=ImGui::InvisibleButton("##button",{w,h},ImGuiButtonFlags_EnableNav);
    auto* d=ImGui::GetWindowDrawList();const bool hover=ImGui::IsItemHovered(),active=ImGui::IsItemActive();
    if(selected||hover||active||ImGui::IsItemFocused()){
        d->AddRectFilled(p,{p.x+w,p.y+h},ink(selected?0x34495d:active?0x414141:0x353535),3*dpi);
        if(selected)d->AddRect(p,{p.x+w,p.y+h},ink(0x52779c),3*dpi,0,1.f*dpi);
    }
    icon(d,glyph,{p.x+(named?s.FramePadding.x:(h-sz)*.5f),p.y+(h-sz)*.5f},sz,ink(selected?0x8cc5ff:0xc9c9c9));
    if(named)d->AddText({p.x+s.FramePadding.x+sz+6*dpi,p.y+(h-ImGui::GetFontSize())*.5f},ink(0xdededf),label);
    if(arrow)icon(d,Icon::chevron,{p.x+w-15*dpi,p.y+(h-12*dpi)*.5f},12*dpi,ink(0xababab));
    tooltip(hint);ImGui::PopID();return clicked;
}
inline void group_gap(float dpi){
    ImGui::SameLine(0,5*dpi);const auto p=ImGui::GetCursorScreenPos();const auto h=ImGui::GetFrameHeight();
    ImGui::GetWindowDrawList()->AddLine({p.x+3*dpi,p.y+3*dpi},{p.x+3*dpi,p.y+h-3*dpi},ink(0x424242),1.f*dpi);
    ImGui::Dummy({7*dpi,h});ImGui::SameLine(0,5*dpi);
}
inline bool search_box(const char* id,const char* hint,char* text,size_t capacity,float dpi){
    const float avail=ImGui::GetContentRegionAvail().x;
    const float clear_w=text[0]&&avail>112*dpi?ImGui::GetFrameHeight()+3*dpi:0.f;
    ImGui::PushID(id);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,ImGui::GetFrameHeight()*.45f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{avail>70*dpi?26*dpi:5*dpi,3*dpi});
    ImGui::SetNextItemWidth(std::max(1.f,avail-clear_w));
    bool changed=ImGui::InputTextWithHint("##search",hint,text,capacity);
    const auto p=ImGui::GetItemRectMin(),q=ImGui::GetItemRectMax();
    if(avail>70*dpi)icon(ImGui::GetWindowDrawList(),Icon::search,{p.x+8*dpi,p.y+(q.y-p.y-14*dpi)*.5f},14*dpi,ink(0xa1a1a1));
    ImGui::PopStyleVar(2);
    if(clear_w>0){ImGui::SameLine(0,3*dpi);if(button("clear",Icon::close,"","Clear search",dpi)){text[0]='\0';changed=true;}}
    ImGui::PopID();return changed;
}
inline bool segment(const char* text,bool active){
    ImGui::PushStyleColor(ImGuiCol_Button,color(active?0x285b89:0x2c2c2c));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,color(active?0x326da3:0x3b3b3b));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,color(0x386b98));
    const bool hit=ImGui::Button(text);ImGui::PopStyleColor(3);return hit;
}
inline bool tree_row(const char* id,const char* name,Icon glyph,unsigned tint,float dpi,ImGuiTreeNodeFlags flags){
    const auto p=ImGui::GetCursorScreenPos();const float available=ImGui::GetContentRegionAvail().x;
    const float height=ImGui::GetTextLineHeight();const float left=ImGui::GetTreeNodeToLabelSpacing();
    const bool open=ImGui::TreeNodeEx(id,flags|ImGuiTreeNodeFlags_SpanAvailWidth,"%s","");
    auto* d=ImGui::GetWindowDrawList();
    if(available>left+18*dpi){
        d->PushClipRect(p,{p.x+available,p.y+height+ImGui::GetStyle().FramePadding.y*2},true);
        icon(d,glyph,{p.x+left,p.y+std::max(0.f,(height-15*dpi)*.5f)},15*dpi,ink(tint));
        d->AddText({p.x+left+20*dpi,p.y},ink(0xd9d9d9),name);
        d->PopClipRect();
    }
    return open;
}
inline bool matches(std::string_view name,std::string_view query){
    auto lower=[](char c){return c>='A'&&c<='Z'?char(c-'A'+'a'):c;};
    return std::search(name.begin(),name.end(),query.begin(),query.end(),[&](char a,char b){return lower(a)==lower(b);})!=name.end()||query.empty();
}
inline void clipped_text(ImDrawList* d,ImVec2 p,ImVec2 end,ImU32 c,const char* text){if(end.x<=p.x||end.y<=p.y)return;d->PushClipRect(p,end,true);d->AddText(p,c,text);d->PopClipRect();}
}
