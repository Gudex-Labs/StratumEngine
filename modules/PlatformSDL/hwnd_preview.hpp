#pragma once
#include <SDL3/SDL.h>
#include <Windows.h>

#include <charconv>
#include <stdexcept>
#include <string_view>

namespace stratum::hwnd_preview {
struct Parent { HWND window{}; DWORD process{}; };

inline bool valid(Parent parent) noexcept {
    DWORD process{};
    return parent.window && IsWindow(parent.window) &&
           GetWindowThreadProcessId(parent.window,&process) && process==parent.process &&
           GetAncestor(parent.window,GA_ROOT)==parent.window;
}
inline Parent requested_parent() {
    char text[64]{};
    const auto size=GetEnvironmentVariableA("STRATUM_HWND_PARENT",text,sizeof(text));
    if(!size)return {};
    const std::string_view descriptor(text,size<sizeof(text)?size:0);
    const auto separator=descriptor.find(':');
    if(separator!=16||descriptor.size()<=17)throw std::invalid_argument("Invalid HWND descriptor");
    uintptr_t address{};
    DWORD process{};
    const auto [addressEnd,addressError]=std::from_chars(text,text+separator,address,16);
    const auto [pidEnd,pidError]=std::from_chars(text+separator+1,text+descriptor.size(),process);
    const Parent parent{reinterpret_cast<HWND>(address),process};
    if(addressError!=std::errc{}||addressEnd!=text+separator||pidError!=std::errc{}||
       pidEnd!=text+descriptor.size()||!process||!valid(parent))
        throw std::invalid_argument("HWND is not an owned top-level window of the expected process");
    return parent;
}

inline LRESULT CALLBACK window_proc(HWND window,UINT msg,WPARAM w,LPARAM l) noexcept {
    if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(msg==WM_ERASEBKGND)return 1;
    return DefWindowProcW(window,msg,w,l);
}

inline SDL_Window* create(Parent parent,HWND& child) noexcept {
    if(!valid(parent))return nullptr;
    // Match the parent before creation. Avoid reparenting a window that already has a pixel format.
    const auto context=GetWindowDpiAwarenessContext(parent.window);
    const auto previous=context?SetThreadDpiAwarenessContext(context):nullptr;
    if(!previous)return nullptr;
    HINSTANCE owner{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&window_proc),&owner)){
        SetThreadDpiAwarenessContext(previous);
        return nullptr;
    }
    constexpr auto name=L"Stratum.NativeViewport.Preview";
    WNDCLASSW cls{};
    cls.style=CS_OWNDC;
    cls.lpfnWndProc=window_proc;
    cls.hInstance=owner;
    cls.lpszClassName=name;
    if(RegisterClassW(&cls)||GetLastError()==ERROR_CLASS_ALREADY_EXISTS) {
        child=CreateWindowExW(WS_EX_NOPARENTNOTIFY,name,L"Stratum Native Viewport",
            WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN,0,0,1,1,parent.window,nullptr,owner,nullptr);
    }
    SetThreadDpiAwarenessContext(previous);
    if(!child)return nullptr;
    auto properties=SDL_CreateProperties();
    if(!properties)return nullptr;
    const bool configured=SDL_SetPointerProperty(properties,SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER,child)&&
        SDL_SetBooleanProperty(properties,SDL_PROP_WINDOW_CREATE_OPENGL_BOOLEAN,true)&&
        SDL_SetBooleanProperty(properties,SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN,true);
    auto* window=configured?SDL_CreateWindowWithProperties(properties):nullptr;
    SDL_DestroyProperties(properties);
    return window;
}

inline void destroy(HWND& child) noexcept {
    if(!child)return;
    const auto owner=reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(child,GWLP_HINSTANCE));
    DestroyWindow(child);
    if(owner)UnregisterClassW(L"Stratum.NativeViewport.Preview",owner);
    child=nullptr;
}
}
