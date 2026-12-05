#pragma once
#include <Windows.h>
#include <stratum/gl_window.h>
#include <stdexcept>
#include "native_swapchain.hpp"
namespace stratum::editor {
// OpenGL-specific validation and swap live here, not in the HWND geometry host.
class GlSwapchain final : public NativeSwapchain {
    const StratumGlWindowFunctions* device_{};
    void* context_{};
    HGLRC glContext_{};
    int32_t interval_{};
    bool doubleBuffered_{};
    uint64_t contextChanges_{};
public:
    void initialize(const StratumGlWindowFunctions& api,void* context) {
        device_=&api;context_=context;glContext_=wglGetCurrentContext();
        PIXELFORMATDESCRIPTOR format{};
        const auto dc=wglGetCurrentDC();
        const auto index=dc?GetPixelFormat(dc):0;
        doubleBuffered_=index&&DescribePixelFormat(dc,index,sizeof(format),&format)&&(format.dwFlags&PFD_DOUBLEBUFFER);
        if(!glContext_||!doubleBuffered_)throw std::runtime_error("Native viewport requires a double-buffered WGL context");
        if(device_->swap_interval(context_,1,&interval_)!=STRATUM_OK)
            throw std::runtime_error("Could not enable native viewport VSync");
    }
    void resize(uint32_t,uint32_t) override { /* WGL default framebuffer follows the HWND. */ }
    void swap() override {
        if(!device_||device_->swap(context_)!=STRATUM_OK)throw std::runtime_error("SDL native swap failed");
        if(const auto current=wglGetCurrentContext();current!=glContext_){++contextChanges_;glContext_=current;}
    }
    void setVsync(bool enabled) override {
        const int32_t requested=enabled?1:0;
        if(interval_!=requested&&(!device_||device_->swap_interval(context_,requested,&interval_)!=STRATUM_OK))
            throw std::runtime_error("Could not set native viewport swap interval");
    }
    int32_t interval() const noexcept override {return interval_;}
    bool doubleBuffered() const noexcept override {return doubleBuffered_;}
    uint64_t contextChanges() const noexcept override {return contextChanges_;}
};
}
