#pragma once

#include <Windows.h>
#include <windowsx.h>

#include "viewport_input_queue.hpp"

namespace stratum::editor {
class ViewportInput {
    ViewportInputQueue queue_;
    unsigned buttons_{};
    bool tracking_{},raw_{},relative_{};
    HWND window_{};
    POINT cursorOrigin_{};
    bool cursorSaved_{};

    void add(InputKind kind,MouseButton button={},int x=0,int y=0,int value=0) noexcept {
        if(!queue_.push({kind,button,x,y,value,(GetKeyState(VK_SHIFT)&0x8000)!=0,
                         (GetKeyState(VK_CONTROL)&0x8000)!=0,(GetKeyState(VK_MENU)&0x8000)!=0})) {
            buttons_=0;relative(false,false);
            if(window_&&GetCapture()==window_)ReleaseCapture();
        }
    }
    void down(MouseButton button,LPARAM coords) noexcept {
        SetFocus(window_);
        if(!buttons_)SetCapture(window_);
        buttons_|=1u<<static_cast<unsigned>(button);
        add(InputKind::press,button,GET_X_LPARAM(coords),GET_Y_LPARAM(coords));
    }
    void up(MouseButton button,LPARAM coords) noexcept {
        buttons_&=~(1u<<static_cast<unsigned>(button));
        add(InputKind::release,button,GET_X_LPARAM(coords),GET_Y_LPARAM(coords));
        if(!buttons_&&GetCapture()==window_)ReleaseCapture();
    }

public:
    void initialize(HWND window) noexcept {
        window_=window;
        RAWINPUTDEVICE mouse{0x01,0x02,0,nullptr};
        raw_=RegisterRawInputDevices(&mouse,1,sizeof(mouse))!=FALSE;
    }
    void cancel() noexcept {
        buttons_=0;tracking_=false;relative(false,false);
        if(window_&&GetCapture()==window_)ReleaseCapture();
        queue_.cancelPending();
    }
    void relative(bool enable,bool restore=true) noexcept {
        const bool next=enable&&raw_&&GetCapture()==window_;
        if(next==relative_)return;
        relative_=next;
        if(next){cursorSaved_=GetCursorPos(&cursorOrigin_)!=FALSE;SetCursor(nullptr);}
        else {
            if(restore&&cursorSaved_&&GetFocus()==window_)SetCursorPos(cursorOrigin_.x,cursorOrigin_.y);
            cursorSaved_=false;SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));
        }
    }
    bool usesRaw() const noexcept {return relative_;}
    std::span<const ViewportEvent> take() noexcept {return queue_.take();}
    std::uint64_t overflows() const noexcept {return queue_.overflows();}
    bool handle(UINT msg,WPARAM w,LPARAM l,LRESULT& result) noexcept {
        result=0;
        switch(msg) {
        case WM_SETCURSOR:if(relative_&&GetCapture()==window_){SetCursor(nullptr);result=TRUE;return true;}return false;
        case WM_MOUSEACTIVATE: result=MA_ACTIVATE;return true;
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:down(MouseButton::left,l);return true;
        case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK:down(MouseButton::right,l);return true;
        case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK:down(MouseButton::middle,l);return true;
        case WM_LBUTTONUP:up(MouseButton::left,l);return true;
        case WM_RBUTTONUP:up(MouseButton::right,l);return true;
        case WM_MBUTTONUP:up(MouseButton::middle,l);return true;
        case WM_MOUSEMOVE:
            if(!tracking_){TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window_,0};tracking_=TrackMouseEvent(&track)!=FALSE;}
            // In Raw Input mode, WM_MOUSEMOVE duplicates motion and would split
            // the coalescing of relative samples. Button events retain their positions.
            if(!relative_)add(InputKind::move,MouseButton::none,GET_X_LPARAM(l),GET_Y_LPARAM(l));
            return true;
        case WM_MOUSELEAVE:tracking_=false;add(InputKind::leave);return true;
        case WM_MOUSEWHEEL: {
            POINT pos{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            ScreenToClient(window_,&pos);
            add(InputKind::wheel,MouseButton::none,pos.x,pos.y,GET_WHEEL_DELTA_WPARAM(w));return true;
        }
        case WM_INPUT: {
            if(relative_&&GetCapture()==window_) {
                RAWINPUT input{};UINT size=sizeof(input);
                if(GetRawInputData(reinterpret_cast<HRAWINPUT>(l),RID_INPUT,&input,&size,sizeof(RAWINPUTHEADER))==sizeof(input)&&
                   input.header.dwType==RIM_TYPEMOUSE&&!(input.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE))
                    add(InputKind::relative,MouseButton::none,input.data.mouse.lLastX,input.data.mouse.lLastY);
            }
            // Foreground raw input requires default processing to release the Win32 record.
            result=DefWindowProcW(window_,msg,w,l);return true;
        }
        case WM_KEYDOWN: case WM_KEYUP:
            if(w<=255&&!(msg==WM_KEYDOWN&&(l&(1l<<30))))
                add(msg==WM_KEYDOWN?InputKind::keyDown:InputKind::keyUp,MouseButton::none,0,0,static_cast<int>(w));
            return true;
        case WM_CAPTURECHANGED:
            if(buttons_)cancel();
            return false;
        case WM_KILLFOCUS:case WM_CANCELMODE:cancel();return false;
        default:return false;
        }
    }
};
}
