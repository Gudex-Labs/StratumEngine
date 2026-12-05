#pragma once
#include <Windows.h>
#include "native_swapchain.hpp"
#include <json.hpp>
#include "viewport_input.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <vector>

namespace stratum::editor {
class HwndPresentation {
    struct Messages {
        uint64_t paint{},erase{},size{},position{},show{},dpi{},focus{},blur{},capture{};
    } messages_;
    HWND child_{},parent_{};
    DWORD parentPid_{};
    NativeSwapchain* swapchain_{};
    uint64_t generation_{},presented_{};
    uint32_t width_{},height_{};
    UINT dpi_{};
    RECT rectangle_{};
    bool visible_{};
    WNDPROC previous_{};
    std::vector<RECT> holes_;
    uint64_t geometryRequests_{},positions_{},visibilityChanges_{},regionChanges_{},zOrderRepairs_{};
    ViewportInput input_;

    static constexpr auto property_=L"Stratum.Editor.Presentation";
    static LRESULT CALLBACK observe(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
        auto* self=static_cast<HwndPresentation*>(GetPropW(window,property_));
        if(!self)return DefWindowProcW(window,message,w,l);
        switch(message){
        case WM_PAINT: ++self->messages_.paint; break;
        case WM_ERASEBKGND: ++self->messages_.erase; break;
        case WM_SIZE: ++self->messages_.size; break;
        case WM_WINDOWPOSCHANGED: ++self->messages_.position; break;
        case WM_SHOWWINDOW: ++self->messages_.show; break;
        case WM_DPICHANGED: case WM_DPICHANGED_AFTERPARENT: ++self->messages_.dpi; break;
        case WM_SETFOCUS: ++self->messages_.focus; break;
        case WM_KILLFOCUS: ++self->messages_.blur; break;
        case WM_CAPTURECHANGED: ++self->messages_.capture; break;
        }
        LRESULT result{};
        if(self->input_.handle(message,w,l,result))return result;
        return CallWindowProcW(self->previous_,window,message,w,l);
    }

    void applyClip(std::vector<RECT> holes,bool resized) {
        const auto eq=[](const RECT& a,const RECT& b){return EqualRect(&a,&b)!=FALSE;};
        if((!resized||holes.empty())&&std::equal(holes.begin(),holes.end(),holes_.begin(),holes_.end(),eq))return;
        HRGN region=nullptr;
        if(!holes.empty()) {
            region=CreateRectRgn(0,0,static_cast<int>(width_),static_cast<int>(height_));
            if(!region)throw std::runtime_error("Could not allocate viewport clip region");
            for(const auto& hole:holes) {
                const auto cut=CreateRectRgnIndirect(&hole);
                const auto result=cut?CombineRgn(region,region,cut,RGN_DIFF):ERROR;
                if(cut)DeleteObject(cut);
                if(result==ERROR){DeleteObject(region);throw std::runtime_error("Could not subtract editor popup");}
            }
        }
        if(!SetWindowRgn(child_,region,TRUE)){
            if(region)DeleteObject(region);
            throw std::runtime_error("Could not apply viewport clip region");
        }
        holes_=std::move(holes);
        ++regionChanges_;
    }

public:
    bool attached() const noexcept {
        DWORD owner{};
        return child_&&IsWindow(child_)&&IsWindow(parent_)&&GetParent(child_)==parent_&&
               GetWindowThreadProcessId(parent_,&owner)&&owner==parentPid_;
    }

    HwndPresentation()=default;
    HwndPresentation(const HwndPresentation&)=delete;
    HwndPresentation& operator=(const HwndPresentation&)=delete;
    ~HwndPresentation(){shutdown();}
    void initialize(HWND child,NativeSwapchain& swapchain) {
        child_=child;
        parent_=GetParent(child_);
        GetWindowThreadProcessId(parent_,&parentPid_);
        DWORD owner{};
        GetWindowThreadProcessId(child_,&owner);
        const auto style=GetWindowLongPtrW(child_,GWL_STYLE);
        if(!attached()||owner!=GetCurrentProcessId()||!(style&WS_CHILD)||(style&WS_POPUP))
            throw std::runtime_error("Native window is not the expected child surface");
        swapchain_=&swapchain;
        if(!SetPropW(child_,property_,this))throw std::runtime_error("Could not register window instrumentation");
        input_.initialize(child_);
        previous_=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(child_,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(observe)));
        if(!previous_){RemovePropW(child_,property_);throw std::runtime_error("Could not observe child window messages");}
    }
    void setVisible(bool value) noexcept {
        if(child_&&(visible_!=value||((GetWindowLongPtrW(child_,GWL_STYLE)&WS_VISIBLE)!=0)!=value)){++visibilityChanges_;ShowWindow(child_,value?SW_SHOWNOACTIVATE:SW_HIDE);}
        visible_=value;
    }
    void suspend() noexcept {if(visible_)input_.cancel();setVisible(false);}
    bool maintainOrder() noexcept {
        if(!visible_||!usable())return false;
        bool changed=false;
        if(!(GetWindowLongPtrW(child_,GWL_STYLE)&WS_VISIBLE)){setVisible(true);changed=true;}
        // Chromium may reorder its child when a panel is focused or the parent is restored.
        // Repair only if another visible sibling is above us; preserve popup clipping,
        // geometry and keyboard focus. Never activate the child here.
        RECT childRect{};
        if(!GetWindowRect(child_,&childRect))return changed;
        unsigned inspected=0;
        for(auto above=GetWindow(child_,GW_HWNDPREV);above&&inspected++<128;above=GetWindow(above,GW_HWNDPREV)) {
            RECT sibling{},overlap{};
            if(!IsWindowVisible(above)||!GetWindowRect(above,&sibling)||!IntersectRect(&overlap,&childRect,&sibling))continue;
            if(SetWindowPos(child_,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER)){++zOrderRepairs_;changed=true;}
            break;
        }
        return changed;
    }
    void resume() noexcept {setVisible(true);(void)maintainOrder();}
    void shutdown() noexcept {
        suspend();
        if(child_&&previous_&&IsWindow(child_)) {
            SetWindowLongPtrW(child_,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(previous_));
            RemovePropW(child_,property_);
        }
        child_=nullptr;swapchain_=nullptr;
    }
    bool resize(const nlohmann::json& geometry) {
        ++geometryRequests_;
        if(!attached()){suspend();throw std::runtime_error("Native parent window is gone");}
        const auto generation=geometry.at("generation").get<uint64_t>();
        if(generation<=generation_)throw std::invalid_argument("Stale surface generation");
        generation_=generation;
        if(!geometry.at("visible").get<bool>()||IsIconic(parent_)||!IsWindowVisible(parent_)){
            suspend();
            return false;
        }
        const auto dpiContext=GetWindowDpiAwarenessContext(parent_);
        struct DpiScope {
            DPI_AWARENESS_CONTEXT previous;
            ~DpiScope(){if(previous)SetThreadDpiAwarenessContext(previous);}
        } dpiScope{SetThreadDpiAwarenessContext(dpiContext)};
        if(!dpiScope.previous)throw std::runtime_error("Could not match parent DPI awareness");
        const auto dpi=GetDpiForWindow(parent_);
        if(!dpi)throw std::runtime_error("Could not query parent DPI");
        const auto coord=[&](const char* name){
            const auto v=geometry.at(name).get<double>();
            if(!std::isfinite(v)||v<0||v>8192)throw std::invalid_argument("Invalid surface coordinate");
            return static_cast<LONG>(std::lround(v*dpi/96.0));
        };
        RECT next{coord("left"),coord("top"),coord("right"),coord("bottom")};
        RECT bounds{};
        if(!GetClientRect(parent_,&bounds)||next.right>bounds.right||next.bottom>bounds.bottom||
           next.right<=next.left||next.bottom<=next.top){
            suspend();
            return false;
        }
        const bool resized=next.right-next.left!=rectangle_.right-rectangle_.left||
                           next.bottom-next.top!=rectangle_.bottom-rectangle_.top;
        if(!EqualRect(&next,&rectangle_)) {
            const auto order=positions_?SWP_NOZORDER:SWP_NOOWNERZORDER;
            if(!SetWindowPos(child_,HWND_TOP,next.left,next.top,next.right-next.left,next.bottom-next.top,
                             SWP_NOACTIVATE|order)){
                suspend();
                throw std::runtime_error("Could not position native child surface");
            }
            ++positions_;
            rectangle_=next;
        }
        dpi_=dpi;
        RECT actual{};
        if(!GetClientRect(child_,&actual)||actual.right<1||actual.bottom<1||
           actual.right>4096||actual.bottom>4096){
            suspend();
            return false;
        }
        const auto newWidth=static_cast<uint32_t>(actual.right),newHeight=static_cast<uint32_t>(actual.bottom);
        if(newWidth!=width_||newHeight!=height_) {
            if(!swapchain_)throw std::runtime_error("No native swapchain");
            swapchain_->resize(newWidth,newHeight);
            width_=newWidth;height_=newHeight;
        }
        std::vector<RECT> holes;
        if(const auto it=geometry.find("occlusions");it!=geometry.end()) {
            if(!it->is_array()||it->size()>16)throw std::invalid_argument("Invalid viewport occlusions");
            for(const auto& cut:*it) {
                const auto edge=[&](const char* key,LONG lo,LONG hi){
                    const auto value=cut.at(key).get<double>();
                    if(!std::isfinite(value)||value<0||value>8192)throw std::invalid_argument("Invalid occlusion edge");
                    return std::clamp(static_cast<LONG>(std::lround(value*dpi/96.0)),lo,hi)-lo;
                };
                RECT hole{edge("left",next.left,next.right),edge("top",next.top,next.bottom),
                          edge("right",next.left,next.right),edge("bottom",next.top,next.bottom)};
                if(hole.right>hole.left&&hole.bottom>hole.top)holes.push_back(hole);
            }
        }
        applyClip(std::move(holes),resized);
        return true;
    }
    double present() {
        const auto t=std::chrono::steady_clock::now();
        if(!swapchain_)throw std::runtime_error("No native swapchain");
        try{swapchain_->swap();}catch(...){suspend();throw;}
        resume();
        ++presented_;
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
    }
    uint32_t width() const noexcept {return width_;}
    uint32_t height() const noexcept {return height_;}
    UINT dpi() const noexcept {return dpi_;}
    ViewportInput& input() noexcept {return input_;}
    std::optional<POINT> clientPoint(POINT screen) const noexcept {
        const auto previous=SetThreadDpiAwarenessContext(GetWindowDpiAwarenessContext(child_));
        if(!previous)return std::nullopt;
        SetLastError(ERROR_SUCCESS);
        const auto result=MapWindowPoints(HWND_DESKTOP,child_,&screen,1);
        const auto mapped=result||GetLastError()==ERROR_SUCCESS;
        SetThreadDpiAwarenessContext(previous);
        if(!mapped||screen.x<0||screen.y<0||screen.x>=static_cast<LONG>(width_)||screen.y>=static_cast<LONG>(height_))
            return std::nullopt;
        for(const auto& hole:holes_)if(PtInRect(&hole,screen))return std::nullopt;
        return screen;
    }
    bool usable() const noexcept {return attached()&&!IsIconic(parent_)&&IsWindowVisible(parent_);}
    void setVsync(bool enabled) {
        if(!swapchain_)throw std::runtime_error("No native swapchain");
        swapchain_->setVsync(enabled);
    }
    nlohmann::json diagnostics() const {
        return {{"geometryRequests",geometryRequests_},{"setWindowPos",positions_},{"showWindow",visibilityChanges_},
                {"inputOverflows",input_.overflows()},{"zOrderRepairs",zOrderRepairs_},{"clipUpdates",regionChanges_},{"contextChanges",swapchain_?swapchain_->contextChanges():0},{"doubleBuffered",swapchain_&&swapchain_->doubleBuffered()},
                {"paint",messages_.paint},{"erase",messages_.erase},{"size",messages_.size},
                {"position",messages_.position},{"show",messages_.show},{"dpiChanged",messages_.dpi},
                {"focus",messages_.focus},{"blur",messages_.blur},{"captureChanged",messages_.capture}};
    }
    nlohmann::json stats() const {
        return {{"backend","hwnd"},{"presented",presented_},{"dpi",dpi_},{"vsync",swapchain_?swapchain_->interval():0},
                {"drawableWidth",width_},{"drawableHeight",height_},{"framebufferReadBytes",0}};
    }
};
}
