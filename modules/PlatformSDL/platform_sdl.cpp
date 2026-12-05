#include <stratum/core/module_sdk.hpp>
#include <stratum/gl_window.h>
#include <stratum/editor_window.h>
#include <stratum/window.h>
#include <SDL3/SDL.h>
#include <Windows.h>

#include <cwchar>
#include "hwnd_preview.hpp"

namespace {
struct Platform {
    const StratumHostApi* host;
    SDL_Window* window{};
    SDL_GLContext context{};
    HWND child{};
    stratum::hwnd_preview::Parent parent{};
    DWORD owner{GetCurrentThreadId()};
    bool sdl_started{};
    bool video{};

    bool on_owner() const noexcept { return GetCurrentThreadId() == owner; }
    bool current() const noexcept {
        return on_owner() && context && SDL_GL_GetCurrentContext() == context;
    }
};

StratumResult sdl_error(const Platform& state) noexcept {
    stratum::sdk::log(state.host, STRATUM_ERROR, SDL_GetError());
    return STRATUM_FAILED;
}
StratumResult get_metrics(const Platform& state, uint32_t kind, StratumWindowEvent& out) noexcept {
    out = {};
    out.kind = kind;
    if (!SDL_GetWindowSize(state.window,&out.width,&out.height) ||
        !SDL_GetWindowSizeInPixels(state.window,&out.pixel_width,&out.pixel_height))
        return sdl_error(state);
    out.scale = SDL_GetWindowDisplayScale(state.window);
    return out.scale > 0 ? STRATUM_OK : sdl_error(state);
}
void teardown(Platform& state) noexcept {
    if (state.context) {
        if (!SDL_GL_DestroyContext(state.context)) sdl_error(state);
        state.context = nullptr;
        stratum::sdk::log(state.host, STRATUM_INFO, "OpenGL context destroyed");
    }
    if (state.window) SDL_DestroyWindow(state.window);
    state.window = nullptr;
    stratum::hwnd_preview::destroy(state.child);
}
void destroy_window(void* instance) noexcept {
    auto& state = *static_cast<Platform*>(instance);
    if (state.on_owner() && !state.context) teardown(state);
}
StratumResult create_window(void* instance, const StratumWindowOptions* opts,
                             StratumWindowEvent* metrics) noexcept {
    auto& state = *static_cast<Platform*>(instance);
    if (!opts || opts->size != sizeof(*opts) || !opts->title || !metrics ||
        opts->min_width <= 0 || opts->min_height <= 0 ||
        opts->width < opts->min_width || opts->height < opts->min_height) return STRATUM_INVALID;
    if (!state.on_owner() || !state.video || state.window) return STRATUM_WRONG_STATE;
    state.window=SDL_CreateWindow(opts->title,opts->width,opts->height,
                                  SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!state.window) return sdl_error(state);
    if (!SDL_SetWindowMinimumSize(state.window,opts->min_width,opts->min_height)) {
        sdl_error(state);
        teardown(state);
        return STRATUM_FAILED;
    }
    const auto status=get_metrics(state,STRATUM_WINDOW_RESIZED,*metrics);
    if (status != STRATUM_OK) teardown(state);
    return status;
}

StratumResult acquire(void* instance, const StratumGlWindowOptions* opts) noexcept {
    auto& state=*static_cast<Platform*>(instance);
    if (!opts || opts->size != sizeof(*opts) || opts->version != STRATUM_GL_WINDOW_VERSION ||
        !opts->title || opts->width < 480 || opts->height < 320 || opts->debug_context > 1)
        return STRATUM_INVALID;
    if (!state.on_owner() || !state.video || state.window) return STRATUM_WRONG_STATE;

    wchar_t system[MAX_PATH]{};
    const auto length=GetSystemDirectoryW(system,MAX_PATH);
    if (!length || length >= MAX_PATH-14 || wcscat_s(system,L"\\opengl32.dll") != 0)
        return STRATUM_FAILED;
    char driver[4*MAX_PATH]{};
    if (!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,system,-1,driver,sizeof(driver),nullptr,nullptr))
        return STRATUM_FAILED;
    if (!SDL_SetHintWithPriority(SDL_HINT_OPENGL_LIBRARY,driver,SDL_HINT_OVERRIDE))
        return sdl_error(state);

    for (uint32_t debug=opts->debug_context;;debug=0) {
        SDL_GL_ResetAttributes();
        if (!SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,4) ||
            !SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,5) ||
            !SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE) ||
            !SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS,debug ? SDL_GL_CONTEXT_DEBUG_FLAG : 0) ||
            !SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1) ||
            !SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24) ||
            !SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE,8) ||
            !SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE,1)) return sdl_error(state);

        state.window=state.parent.window?stratum::hwnd_preview::create(state.parent,state.child):
            SDL_CreateWindow(opts->title,opts->width,opts->height,
            SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY|SDL_WINDOW_HIDDEN);
        if (state.window) {
            if (!state.child && !SDL_SetWindowMinimumSize(state.window,480,320)) {
                sdl_error(state);
                teardown(state);
                return STRATUM_FAILED;
            }
            state.context=SDL_GL_CreateContext(state.window);
            if (state.context && SDL_GL_MakeCurrent(state.window,state.context)) {
                stratum::sdk::log(state.host,STRATUM_INFO,"OpenGL context current on owner thread");
                return STRATUM_OK;
            }
        }
        sdl_error(state);
        teardown(state);
        if (!debug) return STRATUM_FAILED;
        stratum::sdk::log(state.host,STRATUM_WARN,"Retrying OpenGL 4.5 Core without debug flag");
    }
}
StratumGlProc proc(void* instance,const char* name) noexcept {
    const auto& state=*static_cast<Platform*>(instance);
    return state.current() && name ? SDL_GL_GetProcAddress(name) : nullptr;
}
StratumResult make_current(void* instance) noexcept {
    const auto& state=*static_cast<Platform*>(instance);
    if (!state.on_owner() || !state.context) return STRATUM_WRONG_STATE;
    if (!state.current() && !SDL_GL_MakeCurrent(state.window,state.context)) return sdl_error(state);
    return STRATUM_OK;
}
StratumResult drawable(void* instance,StratumDrawable* out) noexcept {
    const auto& state=*static_cast<Platform*>(instance);
    if (!out || out->size!=sizeof(*out)) return STRATUM_INVALID;
    if (!state.on_owner() || !state.context) return STRATUM_WRONG_STATE;
    StratumWindowEvent metrics{};
    if (get_metrics(state,STRATUM_WINDOW_RESIZED,metrics)!=STRATUM_OK) return STRATUM_FAILED;
    const auto flags=SDL_GetWindowFlags(state.window);
    *out={sizeof(*out),metrics.pixel_width,metrics.pixel_height,metrics.scale,
          (flags&SDL_WINDOW_MINIMIZED)?1u:0u,(flags&SDL_WINDOW_INPUT_FOCUS)?1u:0u};
    return STRATUM_OK;
}
StratumResult swap_interval(void* instance,int32_t requested,int32_t* actual) noexcept {
    const auto& state=*static_cast<Platform*>(instance);
    if (!actual || (requested!=0 && requested!=1)) return STRATUM_INVALID;
    if (!state.current()) return STRATUM_WRONG_STATE;
    const bool set=SDL_GL_SetSwapInterval(requested);
    if (!set) sdl_error(state);
    if (!SDL_GL_GetSwapInterval(actual)) return sdl_error(state);
    return set && *actual==requested ? STRATUM_OK : STRATUM_FAILED;
}
StratumResult swap(void* instance) noexcept {
    const auto& state=*static_cast<Platform*>(instance);
    if (!state.current()) return STRATUM_WRONG_STATE;
    return SDL_GL_SwapWindow(state.window) ? STRATUM_OK : sdl_error(state);
}
StratumResult show(void* instance) noexcept {
    const auto& state=*static_cast<Platform*>(instance);
    if (!state.on_owner() || !state.context) return STRATUM_WRONG_STATE;
    return SDL_ShowWindow(state.window) ? STRATUM_OK : sdl_error(state);
}

StratumResult pump(void* instance) noexcept {
    const auto& state=*static_cast<Platform*>(instance);
    if (!state.on_owner() || !state.window) return STRATUM_WRONG_STATE;
    const auto id=SDL_GetWindowID(state.window);
    SDL_Event event{};
    for (int count=0;count<256 && SDL_PollEvent(&event);++count) {
        if (event.type==SDL_EVENT_KEY_DOWN && event.key.windowID==id && !event.key.repeat) {
            const StratumWindowKey key{event.key.key};
            const StratumEvent msg{sizeof(msg),1,STRATUM_KEY_EVENT_ID,&key,sizeof(key)};
            const auto result=state.host->publish(state.host->context,&msg);
            if (result!=STRATUM_OK) return result;
            continue;
        }
        if (event.type!=SDL_EVENT_QUIT &&
            (event.type<SDL_EVENT_WINDOW_FIRST || event.type>SDL_EVENT_WINDOW_LAST ||
             event.window.windowID!=id)) continue;
        uint32_t kind{};
        switch(event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: kind=STRATUM_WINDOW_CLOSE; break;
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: kind=STRATUM_WINDOW_RESIZED; break;
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: kind=STRATUM_WINDOW_DPI_CHANGED; break;
        case SDL_EVENT_WINDOW_MINIMIZED: kind=STRATUM_WINDOW_MINIMIZED; break;
        case SDL_EVENT_WINDOW_RESTORED: kind=STRATUM_WINDOW_RESTORED; break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            stratum::sdk::log(state.host,STRATUM_INFO,"Window focus gained"); continue;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            stratum::sdk::log(state.host,STRATUM_INFO,"Window focus lost"); continue;
        default: continue;
        }
        StratumWindowEvent metrics{};
        const auto status=get_metrics(state,kind,metrics);
        if (status!=STRATUM_OK && kind!=STRATUM_WINDOW_CLOSE) return status;
        const StratumEvent msg{sizeof(msg),STRATUM_WINDOW_VERSION,STRATUM_WINDOW_EVENT_ID,&metrics,sizeof(metrics)};
        const auto result=state.host->publish(state.host->context,&msg);
        if (result!=STRATUM_OK || kind==STRATUM_WINDOW_CLOSE) return result;
    }
    return STRATUM_OK;
}

StratumResult native_handle(void* instance,uintptr_t* out) noexcept {
    const auto& state=*static_cast<Platform*>(instance);
    if(!out) return STRATUM_INVALID;
    if(!state.on_owner()||!state.window||!state.context) return STRATUM_WRONG_STATE;
    const auto props=SDL_GetWindowProperties(state.window);
    auto* hwnd=SDL_GetPointerProperty(props,SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr);
    if(!hwnd) return STRATUM_FAILED;
    *out=reinterpret_cast<uintptr_t>(hwnd);return STRATUM_OK;
}
constexpr StratumEditorWindowFunctions editor_window_api{native_handle};
constexpr StratumWindowFunctions window_api{create_window,pump,destroy_window};
constexpr StratumGlWindowFunctions gl_api{acquire,proc,make_current,drawable,swap_interval,swap,show};

StratumResult init(void* instance) noexcept {
    auto& state=*static_cast<Platform*>(instance);
    if (GetEnvironmentVariableW(L"SDL3_DYNAMIC_API",nullptr,0)) {
        stratum::sdk::log(state.host,STRATUM_ERROR,"SDL3_DYNAMIC_API is incompatible with the pinned window backend");
        return STRATUM_INVALID;
    }
    try {state.parent=stratum::hwnd_preview::requested_parent();}
    catch(const std::exception& error) {stratum::sdk::log(state.host,STRATUM_ERROR,error.what());return STRATUM_INVALID;}
    state.sdl_started=true;
    if (!SDL_SetHintWithPriority(SDL_HINT_WINDOWS_GAMEINPUT,"0",SDL_HINT_OVERRIDE) ||
        !SDL_InitSubSystem(SDL_INIT_VIDEO)) return sdl_error(state);
    if(state.parent.window) {
        SDL_SetEventEnabled(SDL_EVENT_DROP_FILE,false);
        SDL_SetEventEnabled(SDL_EVENT_DROP_TEXT,false);
    }
    state.video=true;
    StratumToken token{};
    const StratumService window{sizeof(window),STRATUM_WINDOW_VERSION,&window_api,&state,sizeof(window_api)};
    const auto result=state.host->register_service(state.host->context,STRATUM_WINDOW_ID,&window,&token);
    if (result!=STRATUM_OK) return result;
    const StratumService gl{sizeof(gl),STRATUM_GL_WINDOW_VERSION,&gl_api,&state,sizeof(gl_api)};
    const auto gl_result=state.host->register_service(state.host->context,STRATUM_GL_WINDOW_ID,&gl,&token);
    if(gl_result!=STRATUM_OK) return gl_result;
    const StratumService native{sizeof(native),1,&editor_window_api,&state,sizeof(editor_window_api)};
    return state.host->register_service(state.host->context,STRATUM_EDITOR_WINDOW_ID,&native,&token);
}
StratumResult start(void*) noexcept { return STRATUM_OK; }
void stop(void* instance) noexcept { teardown(*static_cast<Platform*>(instance)); }
void shutdown(void* instance) noexcept {
    auto& state=*static_cast<Platform*>(instance);
    teardown(state);
    if (state.video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    state.video=false;
    if (state.sdl_started) SDL_Quit();
    state.sdl_started=false;
}
}

extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL
StratumQueryModule(uint32_t abi,StratumModuleApi* out) noexcept {
    if (abi!=STRATUM_ABI_VERSION || !out || out->size!=sizeof(*out)) return STRATUM_INVALID;
    *out={sizeof(*out),STRATUM_ABI_VERSION,"stratum.platform.sdl","0.1.0",STRATUM_BUILD_CONFIG,
          stratum::sdk::create<Platform>,init,start,nullptr,stop,shutdown,stratum::sdk::destroy<Platform>};
    return STRATUM_OK;
}
