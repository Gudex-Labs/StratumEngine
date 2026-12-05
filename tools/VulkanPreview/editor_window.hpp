#pragma once
#include "editor_session.hpp"
#include "viewport_input.hpp"
namespace stratum::vkpreview {
// A diagnostic top-level HWND implements the same input/extent contract as the
// Electron child surface. No WGL context, no shared-texture or CPU pixel transport.
class PreviewSurface {
    HWND window_;stratum::editor::ViewportInput input_;
public:
    explicit PreviewSurface(HWND w):window_(w){input_.initialize(w);}
    uint32_t width()const noexcept{RECT r{};return GetClientRect(window_,&r)?static_cast<uint32_t>(std::max(0L,r.right-r.left)):0;}
    uint32_t height()const noexcept{RECT r{};return GetClientRect(window_,&r)?static_cast<uint32_t>(std::max(0L,r.bottom-r.top)):0;}
    UINT dpi()const noexcept{return std::max(96u,GetDpiForWindow(window_));}
    bool usable()const noexcept{return IsWindowVisible(window_)&&!IsIconic(window_)&&width()>=16&&height()>=16&&width()<=4096&&height()<=4096;}
    stratum::editor::ViewportInput& input()noexcept{return input_;}
};
using EditorSession=BasicEditorSession<PreviewSurface>;
}
