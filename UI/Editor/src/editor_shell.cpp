#include <stratum/ui/editor_shell.hpp>
#include "editor_chrome.hpp"
#include "editor_commands.hpp"
#include "stratum_third_party.hpp"
#include <stratum/core/module_manager.hpp>
#include <stratum/editor_window.h>
#include <stratum/gl_window.h>
#include <stratum/viewport_texture.h>
#include <stratum/render_demo_inspect.h>
#include <Windows.h>
#include <CommCtrl.h>
#include <shellapi.h>
#include <GL/glcorearb.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_opengl3.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <utility>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
namespace stratum::ui {
namespace {
namespace fs=std::filesystem;
using chrome::Icon;
constexpr UINT_PTR subclass_id=0x53545241;
constexpr const char* viewport_name="Viewport";
constexpr const char* outliner_name="Outliner";
constexpr const char* details_name="Details";
constexpr const char* browser_name="Content Browser";
constexpr const char* output_name="Output Log";
void require(StratumResult status,const char* operation){
    if(status!=STRATUM_OK) throw std::runtime_error(std::string(operation)+" code="+std::to_string(status));
}
template<class T> struct Service { void* ctx{}; const T* api{}; };
template<class T> Service<T> service(ModuleManager& modules,const char* id){
    StratumService s{};s.size=sizeof(s);
    require(modules.query(id,1,s),id);
    if(!s.functions || s.functions_size!=sizeof(T)) throw std::runtime_error(std::string("Wrong service table: ")+id);
    return {s.context,static_cast<const T*>(s.functions)};
}
template<class T> T gl_proc(const Service<StratumGlWindowFunctions>& platform,const char* name){
    const auto p=platform.api->proc(platform.ctx,name);
    if(!p) throw std::runtime_error(std::string("UI GL entry unavailable: ")+name);
    T fn{};static_assert(sizeof(fn)==sizeof(p));std::memcpy(&fn,&p,sizeof(fn));return fn;
}
LRESULT CALLBACK window_hook(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(w,window_hook,id);return DefSubclassProc(w,msg,wp,lp);}
    if(ImGui::GetCurrentContext()){
        const auto handled=ImGui_ImplWin32_WndProcHandler(w,msg,wp,lp);
        if(msg==WM_SETCURSOR && handled) return handled;
    }
    // SDL retains ownership of the event loop, close, resize, and input delivery.
    return DefSubclassProc(w,msg,wp,lp);
}
ImVec4 rgb(unsigned color,float a=1.0f){return {float((color>>16)&255)/255,float((color>>8)&255)/255,float(color&255)/255,a};}
void theme(float scale){
    ImGui::GetStyle()=ImGuiStyle{};
    ImGui::StyleColorsDark();auto& s=ImGui::GetStyle();
    s.WindowPadding={7,6};s.FramePadding={7,3};s.ItemSpacing={5,4};s.ItemInnerSpacing={5,3};
    s.CellPadding={6,2};s.IndentSpacing=18;s.ScrollbarSize=8;s.GrabMinSize=12;
    s.WindowRounding=0;s.ChildRounding=0;s.FrameRounding=3;s.PopupRounding=3;s.TabRounding=2;
    s.ScrollbarRounding=4;s.GrabRounding=3;s.WindowBorderSize=1;s.ChildBorderSize=1;s.FrameBorderSize=1;s.TabBorderSize=0;
    s.DockingSeparatorSize=2;s.WindowMinSize={140,90};s.SeparatorTextBorderSize=1;
    s.TabBarBorderSize=1;s.TabBarOverlineSize=1;
    auto& c=s.Colors;
    c[ImGuiCol_Text]=rgb(0xe2e2e2);c[ImGuiCol_TextDisabled]=rgb(0xababab);
    c[ImGuiCol_WindowBg]=rgb(0x242424);c[ImGuiCol_ChildBg]=rgb(0x1b1b1b);
    c[ImGuiCol_PopupBg]=rgb(0x282828);c[ImGuiCol_Border]=rgb(0x101010);c[ImGuiCol_BorderShadow]=rgb(0x000000,0);
    c[ImGuiCol_MenuBarBg]=rgb(0x151515);c[ImGuiCol_TitleBg]=rgb(0x171717);c[ImGuiCol_TitleBgActive]=rgb(0x242424);c[ImGuiCol_TitleBgCollapsed]=rgb(0x171717);
    c[ImGuiCol_FrameBg]=rgb(0x151515);c[ImGuiCol_FrameBgHovered]=rgb(0x303030);c[ImGuiCol_FrameBgActive]=rgb(0x373737);
    c[ImGuiCol_Button]=rgb(0x303030);c[ImGuiCol_ButtonHovered]=rgb(0x414141);c[ImGuiCol_ButtonActive]=rgb(0x3a6084);
    c[ImGuiCol_Header]=rgb(0x303030);c[ImGuiCol_HeaderHovered]=rgb(0x3b4148);c[ImGuiCol_HeaderActive]=rgb(0x45617b);
    c[ImGuiCol_Tab]=rgb(0x1a1a1a);c[ImGuiCol_TabHovered]=rgb(0x363636);c[ImGuiCol_TabSelected]=rgb(0x292929);
    c[ImGuiCol_TabDimmed]=rgb(0x171717);c[ImGuiCol_TabDimmedSelected]=rgb(0x292929);
    c[ImGuiCol_TabSelectedOverline]=rgb(0x7195b5);c[ImGuiCol_TabDimmedSelectedOverline]=rgb(0x4b4b4b);
    c[ImGuiCol_DockingPreview]=rgb(0x0078e7,.70f);c[ImGuiCol_DockingEmptyBg]=rgb(0x101010);
    c[ImGuiCol_Separator]=rgb(0x101010);c[ImGuiCol_SeparatorHovered]=rgb(0x0068ce);c[ImGuiCol_SeparatorActive]=rgb(0x0078e7);
    c[ImGuiCol_CheckMark]=rgb(0x40a0ff);c[ImGuiCol_SliderGrab]=rgb(0x888888);c[ImGuiCol_SliderGrabActive]=rgb(0x0078e7);
    c[ImGuiCol_ScrollbarBg]=rgb(0x1a1a1a);c[ImGuiCol_ScrollbarGrab]=rgb(0x4c4c4c);
    c[ImGuiCol_ScrollbarGrabHovered]=rgb(0x666666);c[ImGuiCol_ScrollbarGrabActive]=rgb(0x888888);
    c[ImGuiCol_TableHeaderBg]=rgb(0x2e2e2e);c[ImGuiCol_TableRowBg]=rgb(0x252525);c[ImGuiCol_TableRowBgAlt]=rgb(0x292929);
    c[ImGuiCol_TableBorderLight]=rgb(0x1b1b1b);c[ImGuiCol_TableBorderStrong]=rgb(0x151515);
    c[ImGuiCol_ResizeGrip]=rgb(0x555555,.5f);c[ImGuiCol_ResizeGripHovered]=rgb(0x0078e7);c[ImGuiCol_ResizeGripActive]=rgb(0x0078e7);
    c[ImGuiCol_TextSelectedBg]=rgb(0x0068ce,.70f);c[ImGuiCol_NavCursor]=rgb(0x40a0ff);
    s.ScaleAllSizes(scale);
}
const char* mode_name(uint32_t mode){return mode==STRATUM_UNLIT?"Unlit":mode==STRATUM_WIREFRAME?"Wireframe":"Lit";}
}
struct EditorShell::Impl {
    ModuleManager& modules;Logger& log;fs::path log_dir,asset_dir,ini_path;
    Service<StratumGlWindowFunctions> platform;
    Service<StratumRendererFunctions> renderer;
    Service<StratumViewportTextureFunctions> textures;
    Service<StratumRenderDemoFunctions> demo;
    Service<StratumDemoInspectFunctions> inspect;
    HWND hwnd{};bool win_ready{},gl_ready{},hooked{},persist{},exit{},reset_layout{};
    ImGuiContext* context{};float dpi{},ui_scale{1.0f};
    PFNGLBINDFRAMEBUFFERPROC bind_fbo{};PFNGLDISABLEPROC disable{};PFNGLVIEWPORTPROC viewport{};
    PFNGLCLEARBUFFERFVPROC clear{};
    bool show_view{true},show_outliner{true},show_details{true},show_browser{true},show_output{true},show_stats{false};
    bool about{},focus_browser_on_layout{};int selection{-1};char search[128]{},object_search[128]{},log_search[128]{},property_search[128]{};std::string selected_asset;
    bool asset_tiles{true};int detail_filter{};
    bool palette_requested{}, preview_open{}, preview_wrap{};
    char command_search[160]{};
    int command_index{};
    std::string preview_name,preview_source,preview_error;
    float tile_scale{1.0f};
    bool log_autoscroll{true};size_t last_activity_size{};
    std::vector<std::string> activity;
    StratumGpuInfo gpu{};StratumRenderStats stats{};uint64_t gpu_ns{};bool have_gpu{};
    std::vector<std::string> assets;
    Impl(ModuleManager& m,Logger& l,const fs::path& logs,const fs::path& files,const fs::path& ini,bool save)
        :modules(m),log(l),log_dir(logs),asset_dir(files),ini_path(ini),persist(save){
        try{init();}catch(...){shutdown();throw;}
    }
    ~Impl(){shutdown();}
    void note(std::string message){
        log.write(Level::info,"editor.shell",message);
        if(activity.size()>=128) activity.erase(activity.begin());
        activity.push_back(std::move(message));
    }
    void refresh_assets(){
        assets.clear();std::error_code ec;
        for(fs::directory_iterator it(asset_dir,ec),end;!ec&&it!=end;it.increment(ec)){
            std::error_code item_error;
            if(it->is_regular_file(item_error)){
                const auto u=it->path().filename().u8string();
                std::string name(reinterpret_cast<const char*>(u.data()),u.size());
                if(commands::is_shader_name(name)&&!name.starts_with("qa-")) assets.push_back(std::move(name));
            }
        }
        std::sort(assets.begin(),assets.end());
        if(std::find(assets.begin(),assets.end(),selected_asset)==assets.end())selected_asset.clear();
        if(ec) note("Unable to enumerate renderer assets: "+ec.message());
    }
    void fonts(float scale){
        auto& io=ImGui::GetIO();io.Fonts->Clear();io.FontDefault=nullptr;
        const auto pixels=std::round(17.0f*scale);
        std::array<wchar_t,32768> windows{};
        const auto length=GetWindowsDirectoryW(windows.data(),static_cast<UINT>(windows.size()));
        ImFont* font=nullptr;
        if(length&&length<windows.size()){
            std::ifstream in(fs::path(windows.data())/L"Fonts"/L"segoeui.ttf",std::ios::binary|std::ios::ate);
            const auto size=in.tellg();
            if(size>0&&size<32*1024*1024){
                const auto n=static_cast<int>(size);in.seekg(0);void* bytes=IM_ALLOC(n);
                if(bytes&&in.read(static_cast<char*>(bytes),n)){
                    font=io.Fonts->AddFontFromMemoryTTF(bytes,n,pixels,nullptr,io.Fonts->GetGlyphRangesCyrillic());
                }else if(bytes) IM_FREE(bytes);
            }
        }
        if(!font){ImFontConfig cfg;cfg.SizePixels=pixels; font=io.Fonts->AddFontDefault(&cfg);}
        io.FontDefault=font;
    }
    void init(){
        platform=service<StratumGlWindowFunctions>(modules,STRATUM_GL_WINDOW_ID);
        renderer=service<StratumRendererFunctions>(modules,STRATUM_RENDERER_ID);
        textures=service<StratumViewportTextureFunctions>(modules,STRATUM_VIEWPORT_TEXTURE_ID);
        demo=service<StratumRenderDemoFunctions>(modules,STRATUM_RENDER_DEMO_ID);
        inspect=service<StratumDemoInspectFunctions>(modules,STRATUM_DEMO_INSPECT_ID);
        const auto window=service<StratumEditorWindowFunctions>(modules,STRATUM_EDITOR_WINDOW_ID);
        uintptr_t raw{};require(window.api->native_handle(window.ctx,&raw),"Native editor window");
        hwnd=reinterpret_cast<HWND>(raw);if(!IsWindow(hwnd)) throw std::runtime_error("Invalid editor HWND");
        bind_fbo=gl_proc<PFNGLBINDFRAMEBUFFERPROC>(platform,"glBindFramebuffer");
        disable=gl_proc<PFNGLDISABLEPROC>(platform,"glDisable");viewport=gl_proc<PFNGLVIEWPORTPROC>(platform,"glViewport");
        clear=gl_proc<PFNGLCLEARBUFFERFVPROC>(platform,"glClearBufferfv");
        gpu.size=sizeof(gpu);require(renderer.api->info(renderer.ctx,&gpu),"GPU information");
        IMGUI_CHECKVERSION();context=ImGui::CreateContext();
        auto& io=ImGui::GetIO();io.ConfigFlags|=ImGuiConfigFlags_DockingEnable|ImGuiConfigFlags_NavEnableKeyboard;
        io.ConfigDockingWithShift=false;io.IniFilename=nullptr;io.LogFilename=nullptr;
        // The SDL-created HWND and its OpenGL context remain owned by PlatformSDL.
        if(!ImGui_ImplWin32_Init(hwnd)) throw std::runtime_error("ImGui Win32 initialization failed");win_ready=true;
        if(!ImGui_ImplOpenGL3_Init("#version 450 core")) throw std::runtime_error("ImGui GL initialization failed");gl_ready=true;
        if(!SetWindowSubclass(hwnd,window_hook,subclass_id,0)) throw std::runtime_error("Cannot install editor input hook");hooked=true;
        SetWindowTextW(hwnd,L"Sandbox — Stratum Editor | Workspace 5");
        if(persist){
            std::ifstream in(ini_path,std::ios::binary|std::ios::ate);
            const auto n=in.tellg();
            if(n>0&&n<1024*1024){in.seekg(0);std::string ini(static_cast<size_t>(n),'\0');
                if(in.read(ini.data(),static_cast<std::streamsize>(n))) ImGui::LoadIniSettingsFromMemory(ini.data(),ini.size());}
        }
        uint32_t object_count{};require(inspect.api->count(inspect.ctx,&object_count),"Initial object selection");
        if(object_count>2)selection=2;else if(object_count)selection=0;
        refresh_assets();note("Editor shell initialized (workspace revision 5, GPU viewport, read-only demo inspection)");
    }
    void save_layout(){
        if(!persist||!context) return;
        size_t count{};const char* data=ImGui::SaveIniSettingsToMemory(&count);
        std::error_code ec;fs::create_directories(ini_path.parent_path(),ec);if(ec) return;
        auto tmp=ini_path;tmp+=L".pending-"+std::to_wstring(GetCurrentProcessId());
        {std::ofstream out(tmp,std::ios::binary|std::ios::trunc);if(!out.write(data,static_cast<std::streamsize>(count))){out.close();fs::remove(tmp,ec);return;}}
        if(!MoveFileExW(tmp.c_str(),ini_path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))fs::remove(tmp,ec);
        ImGui::GetIO().WantSaveIniSettings=false;
    }
    void shutdown() noexcept{
        if(!context) return;
        try{if(dpi>0)save_layout();}catch(...){}
        if(hooked&&IsWindow(hwnd))RemoveWindowSubclass(hwnd,window_hook,subclass_id);
        if(gl_ready)ImGui_ImplOpenGL3_Shutdown();
        if(win_ready)ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(context);context=nullptr;
    }
    void layout(ImGuiID id,ImVec2 size){
        ImGui::DockBuilderRemoveNode(id);ImGui::DockBuilderAddNode(id,ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(id,size);
        ImGuiID main=id,right{},bottom{},topright{};
        ImGui::DockBuilderSplitNode(main,ImGuiDir_Right,.35f,&right,&main);
        ImGui::DockBuilderSplitNode(main,ImGuiDir_Down,.25f,&bottom,&main);
        ImGui::DockBuilderSplitNode(right,ImGuiDir_Up,.33f,&topright,&right);
        ImGui::DockBuilderDockWindow(viewport_name,main);ImGui::DockBuilderDockWindow(outliner_name,topright);
        ImGui::DockBuilderDockWindow(details_name,right);ImGui::DockBuilderDockWindow(browser_name,bottom);
        ImGui::DockBuilderDockWindow(output_name,bottom);ImGui::DockBuilderFinish(id);
        reset_layout=false;show_view=show_outliner=show_details=show_browser=show_output=true;focus_browser_on_layout=true;
    }
    void set_mode(uint32_t& mode,uint32_t next){if(mode!=next){mode=next;note(std::string("Viewport mode: ")+mode_name(mode));}}
    void modes(uint32_t& mode){
        if(ImGui::MenuItem("Lit","1",mode==STRATUM_LIT))set_mode(mode,STRATUM_LIT);
        if(ImGui::MenuItem("Unlit","2",mode==STRATUM_UNLIT))set_mode(mode,STRATUM_UNLIT);
        if(ImGui::MenuItem("Wireframe","3",mode==STRATUM_WIREFRAME))set_mode(mode,STRATUM_WIREFRAME);
    }
    void projection(uint32_t& ortho){ortho=1-ortho;note(ortho?"Orthographic projection":"Perspective projection");}
    void open_preview(const std::string& name){
        preview_name=name;preview_source.clear();preview_error.clear();preview_open=true;
        if(!commands::is_shader_name(name)){preview_error="Only local vertex and fragment shaders can be previewed.";return;}
        const auto path=asset_dir/fs::path(std::u8string(name.begin(),name.end()));
        const auto attrs=GetFileAttributesW(path.c_str());
        if(attrs==INVALID_FILE_ATTRIBUTES || (attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))){preview_error="Shader unavailable or not a regular file.";return;}
        std::error_code ec;const auto length=fs::file_size(path,ec);
        if(ec||length>256*1024){preview_error="Cannot read shader (maximum preview size: 256 KiB).";return;}
        std::ifstream file(path,std::ios::binary);std::string data(static_cast<size_t>(length),'\0');
        if(!file||!file.read(data.data(),static_cast<std::streamsize>(data.size()))){preview_error="Unable to read shader source.";return;}
        preview_source=commands::normalize_source(data);
    }
    void shader_preview(){
        if(!preview_open)return;
        ImGui::SetNextWindowSize({580*dpi,400*dpi},ImGuiCond_FirstUseEver);
        if(ImGui::Begin("Shader Inspector",&preview_open)){
            ImGui::TextUnformatted(preview_name.c_str());ImGui::SameLine();ImGui::TextDisabled("Read-only");
            if(chrome::button("reload_shader",Icon::refresh,"Reload","Reload source from disk",dpi))open_preview(preview_name);
            ImGui::SameLine();if(ImGui::Button("Copy source")&&preview_error.empty())ImGui::SetClipboardText(preview_source.c_str());
            ImGui::SameLine();ImGui::Checkbox("Wrap",&preview_wrap);ImGui::Separator();
            if(!preview_error.empty())ImGui::TextWrapped("%s",preview_error.c_str());
            else if(ImGui::BeginChild("##source",{0,0},ImGuiChildFlags_Borders,preview_wrap?ImGuiWindowFlags_None:ImGuiWindowFlags_HorizontalScrollbar)){
                if(preview_wrap){ImGui::PushTextWrapPos(0);ImGui::TextUnformatted(preview_source.c_str());ImGui::PopTextWrapPos();}
                else{
                    // Number each real source line; render text literally, never interpret format tokens.
                    size_t start=0;unsigned line=1;
                    while(start<preview_source.size()){
                        auto end=preview_source.find('\n',start);if(end==std::string::npos)end=preview_source.size();
                        ImGui::TextDisabled("%4u",line++);ImGui::SameLine();
                        ImGui::TextUnformatted(preview_source.data()+start,preview_source.data()+end);start=end+1;
                    }
                    if(preview_source.empty())ImGui::TextDisabled("Empty file");
                }
            }
            if(preview_error.empty())ImGui::EndChild();
        }ImGui::End();
    }
    void execute(commands::Id id,uint32_t& mode,uint32_t& ortho){
        using commands::Id;
        switch(id){
        case Id::viewport:show_view=true;ImGui::SetWindowFocus(viewport_name);break;
        case Id::outliner:show_outliner=true;ImGui::SetWindowFocus(outliner_name);break;
        case Id::details:show_details=true;ImGui::SetWindowFocus(details_name);break;
        case Id::browser:show_browser=true;ImGui::SetWindowFocus(browser_name);break;
        case Id::output:show_output=true;ImGui::SetWindowFocus(output_name);break;
        case Id::stats:show_stats=!show_stats;show_view=true;break;
        case Id::lit:set_mode(mode,STRATUM_LIT);break;
        case Id::unlit:set_mode(mode,STRATUM_UNLIT);break;
        case Id::wireframe:set_mode(mode,STRATUM_WIREFRAME);break;
        case Id::perspective:if(ortho)projection(ortho);break;
        case Id::orthographic:if(!ortho)projection(ortho);break;
        case Id::save:if(persist){save_layout();note("Workspace layout saved");}break;
        case Id::reset:reset_layout=true;break;
        case Id::refresh:refresh_assets();note("Shader files refreshed");break;
        case Id::about:about=true;break;
        }
    }
    void command_palette(uint32_t& mode,uint32_t& ortho){
        if(palette_requested){command_search[0]='\0';command_index=0;ImGui::OpenPopup("Command Palette");palette_requested=false;}
        ImGui::SetNextWindowSize({std::min(540*dpi,ImGui::GetMainViewport()->Size.x-24*dpi),0},ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),ImGuiCond_Appearing,{.5f,.30f});
        if(ImGui::BeginPopupModal("Command Palette",nullptr,ImGuiWindowFlags_NoResize)){
            if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(-1);
            if(ImGui::InputTextWithHint("##commands","Search editor commands",command_search,sizeof(command_search)))command_index=0;
            const auto results=commands::filter(command_search);
            const auto count=static_cast<int>(results.size());
            if(count){
                if(ImGui::IsKeyPressed(ImGuiKey_DownArrow,false))command_index=(command_index+1)%count;
                if(ImGui::IsKeyPressed(ImGuiKey_UpArrow,false))command_index=(command_index+count-1)%count;
                command_index=std::clamp(command_index,0,count-1);
            }
            std::optional<commands::Id> chosen;
            if(count&&ImGui::IsKeyPressed(ImGuiKey_Enter,false))chosen=results[command_index]->id;
            if(ImGui::BeginChild("##results",{0,200*dpi},ImGuiChildFlags_Borders)){
                for(int i=0;i<count;++i){const auto& c=*results[i];ImGui::PushID(i);
                    const std::string label=std::string(c.category)+" / "+std::string(c.label)+(c.shortcut.empty()?"":"    ["+std::string(c.shortcut)+"]");
                    if(ImGui::Selectable(label.c_str(),i==command_index))chosen=c.id;
                    if(i==command_index&&(ImGui::IsKeyPressed(ImGuiKey_DownArrow,false)||ImGui::IsKeyPressed(ImGuiKey_UpArrow,false)))ImGui::SetScrollHereY(.5f);
                    ImGui::PopID();}
                if(!count)ImGui::TextDisabled("No matching commands");
            }ImGui::EndChild();
            ImGui::TextDisabled("Up / Down    Enter to run    Esc to close");ImGui::SameLine();
            const bool cancel=ImGui::Button("Close")||ImGui::IsKeyPressed(ImGuiKey_Escape,false);
            if(cancel||chosen){ImGui::CloseCurrentPopup();}
            ImGui::EndPopup();
            if(chosen&&!cancel)execute(*chosen,mode,ortho);
        }
    }
    void menu(uint32_t& mode,uint32_t& ortho){
        if(!ImGui::BeginMenuBar())return;
        if(ImGui::BeginMenu("File")){
            if(ImGui::MenuItem("Save Workspace Layout","Ctrl+Shift+S",false,persist))save_layout();
            ImGui::Separator();if(ImGui::MenuItem("Exit"))exit=true;ImGui::EndMenu();}
        if(ImGui::BeginMenu("View")){
            modes(mode);if(ImGui::MenuItem("Orthographic","O",ortho!=0))projection(ortho);
            ImGui::MenuItem("Viewport statistics",nullptr,&show_stats);
            if(ImGui::BeginMenu("Interface scale")){
                for(const auto value: {0.9f,1.0f,1.15f,1.3f,1.5f}){
                    char label[16]{};std::snprintf(label,sizeof(label),"%.0f%%",double(value)*100.0);
                    if(ImGui::MenuItem(label,nullptr,ui_scale==value))ui_scale=value;
                }ImGui::EndMenu();
            }ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Window")){
            ImGui::MenuItem(viewport_name,nullptr,&show_view);ImGui::MenuItem(outliner_name,nullptr,&show_outliner);
            ImGui::MenuItem(details_name,nullptr,&show_details);ImGui::MenuItem(browser_name,nullptr,&show_browser);
            ImGui::MenuItem(output_name,nullptr,&show_output);ImGui::Separator();
            if(ImGui::MenuItem("Reset Layout"))reset_layout=true;
            if(ImGui::MenuItem("Save Layout",nullptr,false,persist)){save_layout();note("Workspace layout saved");}
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Tools")){if(ImGui::MenuItem("Command Palette","Ctrl+K"))palette_requested=true;ImGui::EndMenu();}
        if(ImGui::BeginMenu("Help")){if(ImGui::MenuItem("About Stratum"))about=true;ImGui::EndMenu();}
        ImGui::EndMenuBar();
    }
    void workspace(uint32_t& mode,uint32_t& ortho){
        const auto* main=ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(main->Pos);ImGui::SetNextWindowSize(main->Size);ImGui::SetNextWindowViewport(main->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0);ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
        constexpr auto flags=ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoCollapse|
            ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoBringToFrontOnFocus|
            ImGuiWindowFlags_NoNavFocus|ImGuiWindowFlags_MenuBar|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse;
        ImGui::Begin("##StratumWorkspace",nullptr,flags);ImGui::PopStyleVar(3);
        menu(mode,ortho);
        // Level tab and distinct application toolbar, outside the dockable panels.
        const float width=ImGui::GetContentRegionAvail().x;
        const float tab_height=28*dpi;
        const auto tab_pos=ImGui::GetCursorScreenPos();auto* draw=ImGui::GetWindowDrawList();
        draw->AddRectFilled(tab_pos,{tab_pos.x+width,tab_pos.y+tab_height},chrome::ink(0x171717));
        draw->AddRectFilled({tab_pos.x+8*dpi,tab_pos.y+2*dpi},{tab_pos.x+190*dpi,tab_pos.y+tab_height},chrome::ink(0x292929),4*dpi);
        chrome::icon(draw,Icon::cube,{tab_pos.x+19*dpi,tab_pos.y+6*dpi},18*dpi,chrome::ink(0xe2b46c));
        draw->AddText({tab_pos.x+46*dpi,tab_pos.y+(tab_height-ImGui::GetFontSize())*.5f},chrome::ink(0xe5e5e5),"Sandbox");
        ImGui::Dummy({width,tab_height});
        const auto toolbar_pos=ImGui::GetCursorScreenPos();
        const float toolbar_h=43*dpi;
        draw->AddRectFilled(toolbar_pos,{toolbar_pos.x+width,toolbar_pos.y+toolbar_h},chrome::ink(0x292929));
        draw->AddLine({toolbar_pos.x,toolbar_pos.y+toolbar_h-1},{toolbar_pos.x+width,toolbar_pos.y+toolbar_h-1},chrome::ink(0x131313));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{9*dpi,5*dpi});
        ImGui::SetCursorScreenPos({toolbar_pos.x+8*dpi,toolbar_pos.y+5*dpi});
        ImGui::BeginDisabled(!persist);
        if(chrome::button("save",Icon::save,"","Save workspace layout",dpi)){save_layout();note("Workspace layout saved");}
        ImGui::EndDisabled();
        ImGui::SameLine();if(chrome::button("content_top",Icon::folder,"","Show content browser",dpi)){show_browser=true;ImGui::SetWindowFocus(browser_name);}
        const bool compact=width<900*dpi;
        chrome::group_gap(dpi);
        if(chrome::button("inspect_mode",Icon::cursor,compact?"":"Inspect Mode","Inspection and resource tools",dpi,true,true))ImGui::OpenPopup("##inspect_mode");
        if(ImGui::BeginPopup("##inspect_mode")){
            if(ImGui::MenuItem("Scene inspector")){show_outliner=show_details=true;ImGui::SetWindowFocus(details_name);}
            if(ImGui::MenuItem("Shader Inspector",nullptr,false,!selected_asset.empty()))open_preview(selected_asset);
            if(ImGui::MenuItem("Browse shader assets")){show_browser=true;ImGui::SetWindowFocus(browser_name);}
            ImGui::EndPopup();
        }
        ImGui::SameLine();ImGui::BeginDisabled(selected_asset.empty());
        if(chrome::button("asset_inspector",Icon::shader,"","Open selected shader",dpi))open_preview(selected_asset);
        ImGui::EndDisabled();
        chrome::group_gap(dpi);
        if(chrome::button("commands",Icon::search,compact?"":"Commands","Command Palette (Ctrl+K)",dpi))palette_requested=true;
        ImGui::SameLine();if(chrome::button("stats_top",Icon::chart,"","Toggle viewport statistics",dpi,show_stats))show_stats=!show_stats;
        if(width>560*dpi){
            chrome::group_gap(dpi);
            if(chrome::button("settings_top",Icon::settings,compact?"":"Settings","Editor settings",dpi,false,true))ImGui::OpenPopup("##editor_settings");
            if(ImGui::BeginPopup("##editor_settings")){
                if(ImGui::MenuItem("Reset layout"))reset_layout=true;
                ImGui::MenuItem("GPU statistics",nullptr,&show_stats);
                if(ImGui::BeginMenu("Interface scale")){
                    for(const auto value:{0.9f,1.0f,1.15f,1.3f,1.5f}){
                        char label[16]{};std::snprintf(label,sizeof(label),"%.0f%%",double(value)*100.0);
                        if(ImGui::MenuItem(label,nullptr,ui_scale==value))ui_scale=value;
                    }ImGui::EndMenu();
                }ImGui::EndPopup();
            }
        }
        ImGui::PopStyleVar();
        ImGui::SetCursorScreenPos({toolbar_pos.x,toolbar_pos.y+toolbar_h});
        ImGui::Separator();
        const auto id=ImGui::GetID("StratumDockspace");auto avail=ImGui::GetContentRegionAvail();
        avail.y=std::max(1.0f,avail.y-ImGui::GetFrameHeight()-12*dpi);
        if(reset_layout||!ImGui::DockBuilderGetNode(id))layout(id,avail);
        ImGui::DockSpace(id,avail);ImGui::Separator();
        ImGui::Dummy({6*dpi,0});ImGui::SameLine();
        if(chrome::button("content",Icon::folder,width<480*dpi?"":"Content Drawer","Show docked content browser (Ctrl+Space)",dpi)){
            show_browser=true;ImGui::SetWindowFocus(browser_name);}
        ImGui::SameLine();if(chrome::button("logs",Icon::log,width<480*dpi?"":"Output Log","Show editor activity",dpi)){show_output=true;ImGui::SetWindowFocus(output_name);}
        if(ImGui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_Space,ImGuiInputFlags_RouteGlobal)){
            show_browser=true;ImGui::SetWindowFocus(browser_name);}
        char status[128]{};std::snprintf(status,sizeof(status),"OpenGL %u.%u   |   %.0f FPS   |   Sandbox",gpu.gl_major,gpu.gl_minor,ImGui::GetIO().Framerate);
        const auto status_w=ImGui::CalcTextSize(status).x+14*dpi;
        if(ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-ImGui::GetItemRectMax().x>status_w+10*dpi){ImGui::SameLine(ImGui::GetWindowWidth()-status_w);ImGui::AlignTextToFramePadding();ImGui::TextDisabled("%s",status);}
        if(ImGui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_K,ImGuiInputFlags_RouteGlobal)&&!ImGui::IsPopupOpen("Command Palette"))palette_requested=true;
        if(ImGui::Shortcut(ImGuiMod_Ctrl|ImGuiMod_Shift|ImGuiKey_S,ImGuiInputFlags_RouteGlobal)&&persist){save_layout();note("Workspace layout saved");}
        command_palette(mode,ortho);
        if(about){ImGui::OpenPopup("About Stratum");about=false;}
        if(ImGui::BeginPopupModal("About Stratum",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
            ImGui::TextUnformatted("Stratum Engine by Gudex Labs");
            ImGui::TextUnformatted(gpu.renderer);
            ImGui::SeparatorText("Third-party software");
            if(ImGui::BeginChild("components", ImVec2(580*dpi, 260*dpi))){
                if(ImGui::BeginTable("licenses",3,ImGuiTableFlags_RowBg)){
                    ImGui::TableSetupColumn("Component");
                    ImGui::TableSetupColumn("Version");
                    ImGui::TableSetupColumn("License");
                    ImGui::TableHeadersRow();
                    for(const auto& component:stratumThirdParty){
                        ImGui::TableNextRow();
                        for(int column=0;column<3;++column){
                            ImGui::TableSetColumnIndex(column);
                            ImGui::PushTextWrapPos();
                            ImGui::TextUnformatted(component[column]);
                            ImGui::PopTextWrapPos();
                        }
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
            ImGui::TextUnformatted("Full notices are in THIRD_PARTY_NOTICES.md.");
            if(ImGui::Button("Close"))ImGui::CloseCurrentPopup();ImGui::EndPopup();
        }
        ImGui::End();
    }
    void viewport_panel(uint32_t& mode,uint32_t& ortho,uint64_t tag){
        if(!show_view)return;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(2*dpi,2*dpi));
        const bool visible=ImGui::Begin(viewport_name,&show_view,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();
        if(visible){
            if(chrome::button("reset_view",Icon::reset,"","Reset projection and shading",dpi)){set_mode(mode,STRATUM_LIT);if(ortho)projection(ortho);}
            ImGui::SameLine();if(chrome::button("stat",Icon::chart,"","Toggle viewport statistics",dpi,show_stats))show_stats=!show_stats;
            const bool narrow=ImGui::GetWindowWidth()<440*dpi;
            const float right=ImGui::GetWindowWidth()-(ortho?365:345)*dpi;
            if(!narrow&&right>ImGui::GetCursorPosX()+70*dpi)ImGui::SameLine(right);else ImGui::SameLine();
            if(chrome::button("projection",Icon::camera,narrow?"":(ortho?"Orthographic":"Perspective"),"Projection",dpi,false,true))ImGui::OpenPopup("##projection_menu");
            if(ImGui::BeginPopup("##projection_menu")){
                if(ImGui::MenuItem("Perspective",nullptr,!ortho)&&ortho)projection(ortho);
                if(ImGui::MenuItem("Orthographic","O",ortho!=0)&&!ortho)projection(ortho);ImGui::EndPopup();
            }
            ImGui::SameLine();if(chrome::button("shading",Icon::sun,narrow?"":mode_name(mode),"Viewport shading",dpi,false,true))ImGui::OpenPopup("##shading_menu");
            if(ImGui::BeginPopup("##shading_menu")){modes(mode);ImGui::EndPopup();}
            ImGui::SameLine();if(chrome::button("view_options",Icon::settings,"","Viewport options",dpi,false,true))ImGui::OpenPopup("##view_options");
            if(ImGui::BeginPopup("##view_options")){
                ImGui::MenuItem("GPU statistics",nullptr,&show_stats);
                if(ImGui::MenuItem("Reset view")){set_mode(mode,STRATUM_LIT);if(ortho)projection(ortho);}
                ImGui::EndPopup();
            }
            ImGui::Separator();auto area=ImGui::GetContentRegionAvail();
            if(area.x>=2&&area.y>=2){
                const float limit=static_cast<float>(std::min(gpu.max_texture,4096u));
                const float factor=std::min({1.0f,limit/area.x,limit/area.y});
                const auto w=std::max(1u,static_cast<uint32_t>(area.x*factor));
                const auto h=std::max(1u,static_cast<uint32_t>(area.y*factor));
                StratumRenderHandle target{};const StratumDemoFrame request{sizeof(request),w,h,0,0,mode,ortho,0,tag};
                require(demo.api->frame(demo.ctx,&request,&target),"Offscreen editor viewport");
                uint32_t texture{};require(textures.api->texture(textures.ctx,target,&texture),"Viewport texture");
                const auto pos=ImGui::GetCursorScreenPos();
                ImGui::Image(static_cast<ImTextureID>(texture),area,ImVec2(0,1),ImVec2(1,0));
                if(ImGui::IsItemHovered()&&!ImGui::GetIO().WantTextInput){
                    if(ImGui::IsKeyPressed(ImGuiKey_1,false))set_mode(mode,STRATUM_LIT);
                    if(ImGui::IsKeyPressed(ImGuiKey_2,false))set_mode(mode,STRATUM_UNLIT);
                    if(ImGui::IsKeyPressed(ImGuiKey_3,false))set_mode(mode,STRATUM_WIREFRAME);
                    if(ImGui::IsKeyPressed(ImGuiKey_O,false))projection(ortho);
                }
                StratumGpuTime sample{};while(renderer.api->gpu_time(renderer.ctx,&sample)==STRATUM_OK){gpu_ns=sample.elapsed_ns;have_gpu=true;}
                if(area.x>110*dpi&&area.y>100*dpi){
                    auto* d=ImGui::GetWindowDrawList();const ImVec2 center{pos.x+35*dpi,pos.y+area.y-32*dpi};
                    d->PushClipRect(pos,{pos.x+area.x,pos.y+area.y},true);
                    // Camera eye=(-420,-540,305), target=(0,0,58), +Z up. Projection of world basis into view plane.
                    const float len=23*dpi;
                    struct Axis {float x,y;unsigned color;const char* name;};
                    const Axis axes[]={{.78935f,-.20849f,0xd96862,"X"},{-.61394f,-.26806f,0x8cc45d,"Y"},{0.f,-.94057f,0x63a4ee,"Z"}};
                    for(const auto& a:axes){const ImVec2 end{center.x+a.x*len,center.y+a.y*len};d->AddLine(center,end,chrome::ink(a.color),2*dpi);d->AddCircleFilled(end,2*dpi,chrome::ink(a.color));d->AddText({end.x+(a.x<0?-10*dpi:3*dpi),end.y-11*dpi},chrome::ink(a.color),a.name);}
                    d->AddCircleFilled(center,2*dpi,chrome::ink(0xd8d8d8));d->PopClipRect();
                }
                if(show_stats){
                    stats.size=sizeof(stats);require(renderer.api->stats(renderer.ctx,&stats),"Viewport statistics");
                    auto* draw=ImGui::GetWindowDrawList();char text[200]{};
                    if(have_gpu)std::snprintf(text,sizeof(text),"%u x %u | %u draws | %u tris | GPU %.2f ms",w,h,stats.draws,stats.triangles,double(gpu_ns)/1e6);
                    else std::snprintf(text,sizeof(text),"%u x %u | %u draws | %u tris | GPU pending",w,h,stats.draws,stats.triangles);
                    const auto sz=ImGui::CalcTextSize(text);const ImVec2 a{pos.x+8*dpi,pos.y+8*dpi};
                    draw->PushClipRect(pos,{pos.x+area.x,pos.y+area.y},true);
                    draw->AddRectFilled(a,{a.x+sz.x+12*dpi,a.y+sz.y+8*dpi},IM_COL32(15,17,20,215),3*dpi);
                    draw->AddText({a.x+6*dpi,a.y+4*dpi},IM_COL32(220,225,231,255),text);draw->PopClipRect();
                }
            }
        }ImGui::End();
    }
    void outliner(){
        if(!show_outliner)return;
        if(ImGui::Begin(outliner_name,&show_outliner,ImGuiWindowFlags_NoScrollbar)){
            uint32_t count{};require(inspect.api->count(inspect.ctx,&count),"Sandbox object count");
            chrome::search_box("objects","Search objects",object_search,sizeof(object_search),dpi);
            const float height=std::max(1.f,ImGui::GetContentRegionAvail().y-ImGui::GetTextLineHeightWithSpacing()-5*dpi);
            if(ImGui::BeginTable("##outliner",2,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_Resizable|ImGuiTableFlags_ScrollY,{0,height})){
                ImGui::TableSetupScrollFreeze(0,1);
                ImGui::TableSetupColumn("Item Label",ImGuiTableColumnFlags_WidthStretch,1.0f);
                ImGui::TableSetupColumn("Type",ImGuiTableColumnFlags_WidthFixed,100*dpi);ImGui::TableHeadersRow();
                ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
                const bool expanded=chrome::tree_row("##sandbox_tree","Sandbox (Editor)",Icon::world,0xa4b9ca,dpi,ImGuiTreeNodeFlags_DefaultOpen);
                ImGui::TableSetColumnIndex(1);ImGui::TextDisabled("World");
                if(expanded){
                    ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
                    const bool scene=chrome::tree_row("##scene_tree","Scene Geometry",Icon::folder,0xb9a174,dpi,ImGuiTreeNodeFlags_DefaultOpen);
                    ImGui::TableSetColumnIndex(1);ImGui::TextDisabled("Folder");
                    if(scene){
                        for(uint32_t i=0;i<count;++i){StratumDemoObjectInfo o{};o.size=sizeof(o);
                            require(inspect.api->object(inspect.ctx,i,&o),"Sandbox object");
                            if(!chrome::matches(o.name,object_search))continue;
                            ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::PushID(static_cast<int>(i));
                            const auto pos=ImGui::GetCursorScreenPos();const float width=ImGui::GetContentRegionAvail().x;
                            const float h=ImGui::GetTextLineHeight()+2*dpi;
                            ImGui::PushStyleColor(ImGuiCol_Header,rgb(0x405b76));ImGui::PushStyleColor(ImGuiCol_HeaderHovered,rgb(0x394653));ImGui::PushStyleColor(ImGuiCol_HeaderActive,rgb(0x4d6b88));
                            if(ImGui::Selectable("##object",selection==static_cast<int>(i),ImGuiSelectableFlags_SpanAllColumns,{0,h}))selection=static_cast<int>(i);
                            ImGui::PopStyleColor(3);
                            auto* draw=ImGui::GetWindowDrawList();chrome::icon(draw,o.grid?Icon::grid:Icon::cube,{pos.x+2*dpi,pos.y+(h-15*dpi)*.5f},15*dpi,chrome::ink(0xc1c1c1));
                            chrome::clipped_text(draw,{pos.x+22*dpi,pos.y+1*dpi},{pos.x+width,pos.y+h},chrome::ink(0xe5e5e5),o.name);
                            chrome::tooltip(o.name);ImGui::TableSetColumnIndex(1);ImGui::TextDisabled("%s",o.grid?"Lines":"Mesh");ImGui::PopID();
                        }
                        ImGui::TableSetColumnIndex(0);ImGui::TreePop();
                    }
                    ImGui::TableSetColumnIndex(0);ImGui::TreePop();
                }
                ImGui::EndTable();
            }
            ImGui::Separator();ImGui::TextDisabled("%u objects%s",count,selection>=0?" (1 selected)":"");
        }ImGui::End();
    }
    void xyz(float x,float y,float z){
        const float values[]{x,y,z};const char* axes[]{"X","Y","Z"};const unsigned colors[]{0xc75252,0x78ae55,0x4f94d5};
        const float available=ImGui::GetContentRegionAvail().x;
        const bool wide=available>=135*dpi;
        for(int i=0;i<3;++i){
            if(wide&&i)ImGui::SameLine(0,3*dpi);
            ImGui::PushID(i);
            const float w=wide?std::max(1.f,(available-6*dpi)/3):std::max(1.f,available);
            char value[48]{};std::snprintf(value,sizeof(value),"%.2f",double(values[i]));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{8*dpi,3*dpi});
            ImGui::SetNextItemWidth(w);ImGui::InputText("##value",value,sizeof(value),ImGuiInputTextFlags_ReadOnly|ImGuiInputTextFlags_AutoSelectAll);
            ImGui::PopStyleVar();
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRectFilled({a.x+2*dpi,a.y+3*dpi},{a.x+4*dpi,b.y-3*dpi},chrome::ink(colors[i]));
            chrome::tooltip(axes[i]);ImGui::PopID();
        }
    }
    void details(){
        if(!show_details)return;
        if(ImGui::Begin(details_name,&show_details)){
            if(selection<0){ImGui::TextDisabled("No object selected");}
            else{StratumDemoObjectInfo o{};o.size=sizeof(o);
                require(inspect.api->object(inspect.ctx,static_cast<uint32_t>(selection),&o),"Selected object");
                const auto pos=ImGui::GetCursorScreenPos();chrome::icon(ImGui::GetWindowDrawList(),o.grid?Icon::grid:Icon::cube,pos,22*dpi,chrome::ink(0xb9c3cc));
                ImGui::Dummy({24*dpi,24*dpi});ImGui::SameLine();ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(o.name);
                ImGui::PushStyleColor(ImGuiCol_ChildBg,rgb(0x263b4e));
                if(ImGui::BeginChild("##selection",{0,ImGui::GetFrameHeight()+6*dpi},ImGuiChildFlags_None,ImGuiWindowFlags_NoScrollbar)){
                    ImGui::SetCursorPos({7*dpi,3*dpi});ImGui::Text("%s (Instance)",o.name);
                }ImGui::EndChild();ImGui::PopStyleColor();
                ImGui::TextDisabled("%s | Read-only",o.grid?"Line geometry":"Static geometry");
                chrome::search_box("properties","Search properties",property_search,sizeof(property_search),dpi);
                const bool compact_filters=ImGui::GetContentRegionAvail().x<250*dpi;
                if(compact_filters){
                    constexpr const char* categories[]={"All","Transform","Rendering"};
                    ImGui::SetNextItemWidth(-1);ImGui::Combo("##property_category",&detail_filter,categories,3);
                }else{
                    if(chrome::segment("All",detail_filter==0))detail_filter=0;
                    ImGui::SameLine(0,3*dpi);if(chrome::segment("Transform",detail_filter==1))detail_filter=1;
                    ImGui::SameLine(0,3*dpi);if(chrome::segment("Rendering",detail_filter==2))detail_filter=2;
                }
                const auto matches=[&](const char* n){return chrome::matches(n,property_search);};
                ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,{5*dpi,3*dpi});
                if(detail_filter!=2&&ImGui::CollapsingHeader("Transform",ImGuiTreeNodeFlags_DefaultOpen)){
                    if(ImGui::BeginTable("##transform",2,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_BordersInnerH)){
                        ImGui::TableSetupColumn("Property",ImGuiTableColumnFlags_WidthFixed,std::clamp(ImGui::GetWindowWidth()*.30f,82*dpi,132*dpi));ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch);
                        if(matches("Location Transform")){ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::AlignTextToFramePadding();ImGui::TextUnformatted("Location (cm)");ImGui::TableSetColumnIndex(1);ImGui::PushID("loc");xyz(o.model[12],o.model[13],o.model[14]);ImGui::PopID();}
                        if(matches("Scale Transform")){ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::AlignTextToFramePadding();ImGui::TextUnformatted("Scale magnitude");ImGui::TableSetColumnIndex(1);ImGui::PushID("scale");xyz(std::hypot(o.model[0],o.model[1],o.model[2]),std::hypot(o.model[4],o.model[5],o.model[6]),std::hypot(o.model[8],o.model[9],o.model[10]));ImGui::PopID();}
                        ImGui::EndTable();
                    }
                    if(matches("Model matrix")&&ImGui::TreeNode("Model matrix")){for(int row=0;row<4;++row)ImGui::Text("%7.2f %7.2f %7.2f %7.2f",o.model[row],o.model[row+4],o.model[row+8],o.model[row+12]);ImGui::TreePop();}
                }
                if(detail_filter!=1&&ImGui::CollapsingHeader("Rendering",ImGuiTreeNodeFlags_DefaultOpen)){
                    if(ImGui::BeginTable("##render_props",2,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_BordersInnerH)){
                        ImGui::TableSetupColumn("Property",ImGuiTableColumnFlags_WidthFixed,std::clamp(ImGui::GetWindowWidth()*.30f,82*dpi,132*dpi));ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch);
                        if(matches("Base tint")){ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::AlignTextToFramePadding();ImGui::TextUnformatted("Base tint");ImGui::TableSetColumnIndex(1);ImGui::ColorButton("##tint",{o.tint[0],o.tint[1],o.tint[2],o.tint[3]},ImGuiColorEditFlags_NoTooltip,{std::max(1.f,ImGui::GetContentRegionAvail().x),ImGui::GetFrameHeight()});}
                        if(matches("Material")){ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::TextUnformatted("Material");ImGui::TableSetColumnIndex(1);ImGui::TextUnformatted(o.textured?"Textured":"Untextured");}
                        if(matches("Topology")){ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::TextUnformatted("Topology");ImGui::TableSetColumnIndex(1);ImGui::TextUnformatted(o.grid?"Lines":"Triangles");}
                        ImGui::EndTable();
                    }
                }
                ImGui::PopStyleVar();ImGui::Spacing();if(ImGui::Button("Copy transform")){
                    std::string text=std::string(o.name)+"\nModel matrix (column-major storage):\n";
                    char line[160]{};for(int row=0;row<4;++row){std::snprintf(line,sizeof(line),"%.6g %.6g %.6g %.6g\n",o.model[row],o.model[row+4],o.model[row+8],o.model[row+12]);text+=line;}
                    ImGui::SetClipboardText(text.c_str());
                }
            }
        }ImGui::End();
    }
    void browser(){
        if(!show_browser)return;
        if(focus_browser_on_layout){ImGui::SetNextWindowFocus();focus_browser_on_layout=false;}
        if(ImGui::Begin(browser_name,&show_browser)){
            if(chrome::button("refresh",Icon::refresh,"","Refresh shader files",dpi))refresh_assets();
            ImGui::SameLine();ImGui::BeginDisabled(selected_asset.empty());
            if(chrome::button("inspect",Icon::shader,"Inspect","Inspect selected shader",dpi))open_preview(selected_asset);
            ImGui::EndDisabled();
            ImGui::SameLine();if(chrome::button("tiles",Icon::tiles,"","Thumbnail view",dpi,asset_tiles))asset_tiles=true;
            ImGui::SameLine();if(chrome::button("list",Icon::list,"","List view",dpi,!asset_tiles))asset_tiles=false;
            if(asset_tiles&&ImGui::GetWindowWidth()>560*dpi){ImGui::SameLine();ImGui::SetNextItemWidth(88*dpi);ImGui::SliderFloat("##tile_size",&tile_scale,.8f,1.5f,"%.1fx");chrome::tooltip("Thumbnail size");}
            ImGui::SameLine();if(ImGui::GetContentRegionAvail().x<130*dpi)ImGui::NewLine();
            chrome::search_box("asset_search","Search shaders",search,sizeof(search),dpi);
            ImGui::Separator();
            const float height=std::max(1.f,ImGui::GetContentRegionAvail().y-ImGui::GetTextLineHeightWithSpacing()-4*dpi);
            const float side=std::clamp(ImGui::GetContentRegionAvail().x*.26f,125*dpi,220*dpi);
            if(ImGui::GetContentRegionAvail().x>300*dpi){
                if(ImGui::BeginChild("##folders",{side,height},ImGuiChildFlags_Borders)){
                    ImGui::TextDisabled("Sources");ImGui::Separator();
                    if(chrome::tree_row("##engine_tree","Engine",Icon::folder,0xb9a174,dpi,ImGuiTreeNodeFlags_DefaultOpen)){
                        if(chrome::tree_row("##renderer_tree","Renderer",Icon::folder,0xb9a174,dpi,ImGuiTreeNodeFlags_DefaultOpen)){
                            chrome::tree_row("##shader_tree","Shaders",Icon::folder,0xd0b37f,dpi,ImGuiTreeNodeFlags_Leaf|ImGuiTreeNodeFlags_NoTreePushOnOpen|ImGuiTreeNodeFlags_Selected);ImGui::TreePop();
                        }ImGui::TreePop();
                    }
                }ImGui::EndChild();ImGui::SameLine();
            }
            size_t shown=0;
            if(ImGui::BeginChild("##asset_files",{0,height},ImGuiChildFlags_Borders)){
                ImGui::TextDisabled("All  >  Engine  >  Renderer  >  Shaders");ImGui::Separator();
                const float tile_w=118*dpi*tile_scale;
                const float tile_h=std::clamp(ImGui::GetContentRegionAvail().y-3*dpi,78*dpi,108*dpi*std::max(1.f,tile_scale));
                const auto cols=std::max(1,static_cast<int>((ImGui::GetContentRegionAvail().x+6*dpi)/(tile_w+6*dpi)));
                for(const auto& name:assets){if(!chrome::matches(name,search))continue;
                    ImGui::PushID(name.c_str());
                    if(asset_tiles){
                        if(shown%static_cast<size_t>(cols)!=0)ImGui::SameLine();
                        const auto p=ImGui::GetCursorScreenPos();
                        const float width=std::min(tile_w,std::max(1.f,ImGui::GetContentRegionAvail().x));
                        if(width<20*dpi){ImGui::PopID();break;}
                        if(ImGui::InvisibleButton("##asset",{width,tile_h},ImGuiButtonFlags_EnableNav))selected_asset=name;
                        const bool selected=selected_asset==name,hover=ImGui::IsItemHovered();auto* d=ImGui::GetWindowDrawList();
                        const bool vertex=name.ends_with(".vert");const unsigned accent=vertex?0x78a9d1:0xaa91c8;
                        d->AddRectFilled(p,{p.x+width,p.y+tile_h},chrome::ink(selected?0x344c63:hover?0x383838:0x2b2b2b),3*dpi);
                        const float picture=tile_h*.63f;
                        d->AddRectFilled({p.x+1,p.y+1},{p.x+width-1,p.y+picture},chrome::ink(0x1b1b1b),3*dpi);
                        const float mark=std::min({31*dpi,picture*.60f,width*.45f});
                        chrome::icon(d,vertex?Icon::vertex:Icon::fragment,{p.x+(width-mark)*.5f,p.y+(picture-mark)*.5f},mark,chrome::ink(accent));
                        d->AddRectFilled({p.x+1,p.y+picture-2*dpi},{p.x+width-1,p.y+picture},chrome::ink(accent));
                        chrome::clipped_text(d,{p.x+5*dpi,p.y+picture+3*dpi},{p.x+width-3*dpi,p.y+tile_h},chrome::ink(0xe2e2e2),name.c_str());
                        const char* type=vertex?"Vertex shader":"Fragment shader";
                        if(picture+ImGui::GetFontSize()*2+5*dpi<tile_h)chrome::clipped_text(d,{p.x+5*dpi,p.y+picture+ImGui::GetFontSize()+4*dpi},{p.x+width-3*dpi,p.y+tile_h},chrome::ink(0xa9a9a9),type);
                        d->AddRect(p,{p.x+width,p.y+tile_h},chrome::ink(selected?0x6c9bc5:0x393939),3*dpi,0,1.f*dpi);
                    }else if(ImGui::Selectable(name.c_str(),selected_asset==name))selected_asset=name;
                    if(ImGui::IsItemHovered()&&ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))open_preview(name);
                    if(ImGui::BeginPopupContextItem("##asset_context")){
                        selected_asset=name;
                        if(ImGui::MenuItem("Inspect source"))open_preview(name);
                        if(ImGui::MenuItem("Copy filename"))ImGui::SetClipboardText(name.c_str());
                        ImGui::EndPopup();
                    }
                    chrome::tooltip(name.c_str());ImGui::PopID();++shown;
                }
                if(!shown)ImGui::TextDisabled("No matching files");
            }ImGui::EndChild();
            if(selected_asset.empty())ImGui::TextDisabled("%zu files",shown);
            else{std::error_code ec;const auto n=fs::file_size(asset_dir/fs::path(std::u8string(selected_asset.begin(),selected_asset.end())),ec);
                if(!ec)ImGui::TextDisabled("%zu files  |  %s  |  %llu bytes",shown,selected_asset.c_str(),static_cast<unsigned long long>(n));
                else ImGui::TextDisabled("%zu files",shown);}
        }ImGui::End();
    }
    void output(){
        if(!show_output)return;
        if(ImGui::Begin(output_name,&show_output,ImGuiWindowFlags_NoFocusOnAppearing)){
            if(chrome::button("clear_log",Icon::close,"Clear","Clear editor activity",dpi))activity.clear();ImGui::SameLine();
            if(chrome::button("open_logs",Icon::folder,"Open logs","Open engine log directory",dpi)){
                const auto result=ShellExecuteW(hwnd,L"open",log_dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                if(reinterpret_cast<INT_PTR>(result)<=32)note("Unable to open engine log directory");
            }
            ImGui::SameLine();if(ImGui::GetContentRegionAvail().x<130*dpi)ImGui::NewLine();chrome::search_box("activity_search","Filter activity",log_search,sizeof(log_search),dpi);
            ImGui::Checkbox("Auto-scroll",&log_autoscroll);ImGui::SameLine();
            if(ImGui::Button("Copy filtered")){std::string text;for(const auto& line:activity)if(chrome::matches(line,log_search)){text+=line;text+='\n';}ImGui::SetClipboardText(text.c_str());}
            ImGui::TextDisabled("Editor activity | complete engine logs on disk");ImGui::Separator();
            if(ImGui::BeginChild("Activity",{0,0},ImGuiChildFlags_None,ImGuiWindowFlags_HorizontalScrollbar)){
                for(const auto& line:activity)if(chrome::matches(line,log_search))ImGui::TextUnformatted(line.c_str());
                if(log_autoscroll&&!activity.empty()&&(last_activity_size!=activity.size()||ImGui::GetScrollY()>=ImGui::GetScrollMaxY()-ImGui::GetTextLineHeight()))ImGui::SetScrollHereY(1.0f);
                last_activity_size=activity.size();
            }ImGui::EndChild();
        }ImGui::End();
    }
    bool frame(uint32_t w,uint32_t h,float scale,uint32_t& mode,uint32_t& ortho,uint64_t tag){
        const float next=std::clamp((std::isfinite(scale)?scale:1.0f)*ui_scale,0.75f,3.0f);
        if(dpi==0||std::abs(next-dpi)>.01f){
            if(dpi>0)ImGui_ImplOpenGL3_DestroyFontsTexture();
            dpi=next;theme(dpi);fonts(dpi);
        }
        ImGui_ImplOpenGL3_NewFrame();ImGui_ImplWin32_NewFrame();ImGui::NewFrame();
        workspace(mode,ortho);viewport_panel(mode,ortho,tag);outliner();details();browser();output();shader_preview();
        ImGui::Render();
        // The demo ended offscreen. UI colors and texture view are display-encoded.
        bind_fbo(GL_FRAMEBUFFER,0);disable(GL_FRAMEBUFFER_SRGB);disable(GL_SCISSOR_TEST);
        viewport(0,0,static_cast<GLsizei>(w),static_cast<GLsizei>(h));
        constexpr GLfloat color[]{.08f,.08f,.09f,1};clear(GL_COLOR,0,color);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if(persist&&ImGui::GetIO().WantSaveIniSettings)save_layout();
        return exit;
    }
};
EditorShell::EditorShell(ModuleManager& m,Logger& l,const fs::path& logs,const fs::path& assets,const fs::path& ini,bool persist)
    :impl_(std::make_unique<Impl>(m,l,logs,assets,ini,persist)){}
EditorShell::~EditorShell()=default;
bool EditorShell::frame(uint32_t w,uint32_t h,float scale,uint32_t& mode,uint32_t& ortho,uint64_t tag){return impl_->frame(w,h,scale,mode,ortho,tag);}
}
