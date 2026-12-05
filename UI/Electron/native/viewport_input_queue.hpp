#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <algorithm>

namespace stratum::editor {
enum class InputKind {press,release,move,relative,wheel,keyDown,keyUp,cancel,leave};
enum class MouseButton {none,left,right,middle};
struct ViewportEvent {
    InputKind kind;
    MouseButton button{};
    int x{},y{},value{};
    bool shift{},ctrl{},alt{};
};

// Only adjacent motion events may be merged. Button and keyboard boundaries
// must stay ordered. Overflow is fail-closed: discard the ambiguous batch and
// deliver exactly one cancellation, rather than losing a release event.
class ViewportInputQueue {
    std::array<ViewportEvent,256> events_{};
    std::size_t count_{};
    bool overflow_{};
    std::uint64_t overflows_{};
    static int sum(int a,int b) noexcept {
        return static_cast<int>(std::clamp(static_cast<std::int64_t>(a)+b,
            static_cast<std::int64_t>(std::numeric_limits<int>::min()),
            static_cast<std::int64_t>(std::numeric_limits<int>::max())));
    }
public:
    bool push(ViewportEvent event) noexcept {
        if(overflow_)return false;
        if(count_){
            auto& last=events_[count_-1];
            if(last.kind==event.kind&&last.button==event.button&&last.shift==event.shift&&last.ctrl==event.ctrl&&last.alt==event.alt){
                if(event.kind==InputKind::move){last=event;return true;}
                if(event.kind==InputKind::relative){last.x=sum(last.x,event.x);last.y=sum(last.y,event.y);return true;}
                if(event.kind==InputKind::cancel)return true;
            }
        }
        if(count_==events_.size()){
            count_=1;events_[0]={InputKind::cancel};overflow_=true;++overflows_;return false;
        }
        events_[count_++]=event;return true;
    }
    // Lost focus/capture invalidates pending presses from the old input owner.
    void cancelPending() noexcept {count_=1;events_[0]={InputKind::cancel};overflow_=false;}
    std::span<const ViewportEvent> take() noexcept {
        const auto count=count_;count_=0;overflow_=false;
        return {events_.data(),count};
    }
    std::uint64_t overflows() const noexcept {return overflows_;}
};
}
