#pragma once
#include <cstdint>
namespace stratum::editor {
// Borrowed by the HWND host, owned by the bridge; all calls are on render thread.
// Graphics backend owns resources/context; the host owns placement and input only.
class NativeSwapchain {
public:
    virtual ~NativeSwapchain()=default;
    // Called after actual physical client extent changes; backend may defer recreation until swap.
    virtual void resize(uint32_t width,uint32_t height)=0;
    virtual void setVsync(bool enabled)=0;
    virtual void swap()=0;
    virtual int32_t interval() const noexcept=0;
    virtual bool doubleBuffered() const noexcept=0;
    virtual uint64_t contextChanges() const noexcept=0;
};
}
