#pragma once

#include <Windows.h>
#include <ole2.h>
#include <json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>

namespace stratum::editor {
class ViewportDropTarget final : public IDropTarget {
    static constexpr std::wstring_view prefix_=L"stratum-viewport:";
    using Token=std::array<char,36>;
    using Json=nlohmann::json;
    using Clock=std::chrono::steady_clock;
public:
    struct DroppedAsset {Token token; POINT screen; uint64_t entity{};};
private:
    HWND window_{};
    ULONG references_{1};
    bool ole_{},registered_{},accepting_{};
    uint64_t armed_{},entered_{},matched_{},over_{},left_{},dropped_{};
    std::optional<Token> authorized_,incoming_,completed_;
    std::optional<DroppedAsset> drop_;
    Clock::time_point expires_{},evaluated_{},completedExpires_{};
    Json material_;
    std::function<uint64_t(POINT,const Json&)> preview_;
    std::function<void()> clear_;
    std::optional<POINT> lastPoint_;
    uint64_t hovered_{};

    static std::optional<Token> readToken(IDataObject* object) noexcept {
        if(!object)return std::nullopt;
        FORMATETC fmt{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
        STGMEDIUM medium{};
        if(FAILED(object->GetData(&fmt,&medium)))return std::nullopt;
        std::optional<Token> token;
        constexpr auto size=prefix_.size()+Token{}.size();
        if(medium.tymed==TYMED_HGLOBAL&&GlobalSize(medium.hGlobal)>=(size+1)*sizeof(wchar_t)) {
            if(const auto* text=static_cast<const wchar_t*>(GlobalLock(medium.hGlobal))) {
                if(text[size]==L'\0'&&std::equal(prefix_.begin(),prefix_.end(),text)) {
                    Token next{};bool valid=true;
                    for(size_t i=0;i<next.size();++i){const wchar_t c=text[prefix_.size()+i];
                        if(!((c>=L'0'&&c<=L'9')||(c>=L'a'&&c<=L'f')||c==L'-')){valid=false;break;}
                        next[i]=static_cast<char>(c);
                    }
                    if(valid)token=next;
                }
                GlobalUnlock(medium.hGlobal);
            }
        }
        ReleaseStgMedium(&medium);
        return token;
    }
    void clearPreview() noexcept {
        const bool hadPreview=lastPoint_.has_value()||hovered_!=0;
        lastPoint_.reset();hovered_=0;
        if(hadPreview&&clear_)try{clear_();}catch(...){/* no exception may cross COM */}
    }
    bool matches() const noexcept {return authorized_&&incoming_&&*authorized_==*incoming_&&Clock::now()<expires_;}
    uint64_t evaluate(POINT p,bool force=false) noexcept {
        if(material_.is_null())return 0;
        const auto now=Clock::now();
        if(!force&&lastPoint_&&lastPoint_->x==p.x&&lastPoint_->y==p.y&&now-evaluated_<std::chrono::milliseconds(100))return hovered_;
        lastPoint_=p;evaluated_=now;
        try{hovered_=preview_?preview_(p,material_):0;}catch(...){clearPreview();}
        return hovered_;
    }
    bool accept(DWORD allowed,POINT p,bool force=false) noexcept {
        const bool match=(allowed&DROPEFFECT_COPY)&&matches();
        if(match&&!accepting_)++matched_;
        accepting_=match;
        if(!match){clearPreview();return false;}
        return material_.is_null()||evaluate(p,force)!=0;
    }
public:
    ViewportDropTarget()=default;
    ViewportDropTarget(const ViewportDropTarget&)=delete;
    ViewportDropTarget& operator=(const ViewportDropTarget&)=delete;
    ~ViewportDropTarget(){shutdown();}
    bool initialize(HWND window) noexcept {
        window_=window;
        ole_=SUCCEEDED(OleInitialize(nullptr));
        if(ole_)registered_=SUCCEEDED(RegisterDragDrop(window_,this));
        return registered_;
    }
    void callbacks(std::function<uint64_t(POINT,const Json&)> preview,std::function<void()> clear) {
        preview_=std::move(preview);clear_=std::move(clear);
    }
    void cancel() noexcept {
        clearPreview();authorized_.reset();incoming_.reset();completed_.reset();material_=nullptr;accepting_=false;
    }
    void invalidatePreview() noexcept {clearPreview();}
    void expire() noexcept {
        const auto now=Clock::now();
        if(authorized_&&now>=expires_)cancel();
        if(completed_&&now>=completedExpires_){completed_.reset();clearPreview();}
    }
    // Keep the last preview until the serialized main-process assignment completes.
    // A missing acknowledgment is bounded and never writes scene state.
    void finish(std::string_view token) noexcept {
        if(completed_&&token.size()==completed_->size()&&std::equal(token.begin(),token.end(),completed_->begin())){
            completed_.reset();clearPreview();
        }
    }
    void shutdown() noexcept {
        // Disarm callbacks first, including on exception unwinding.
        preview_=nullptr;clear_=nullptr;cancel();drop_.reset();
        if(registered_){RevokeDragDrop(window_);registered_=false;}
        if(ole_){OleUninitialize();ole_=false;}
    }
    bool supported() const noexcept {return registered_;}
    bool arm(std::string_view token,Json material=nullptr) {
        if(!registered_||token.size()!=Token{}.size())return false;
        clearPreview();completed_.reset();authorized_.emplace();std::ranges::copy(token,authorized_->begin());
        material_=std::move(material);expires_=Clock::now()+std::chrono::seconds(30);accepting_=false;
        // incoming_ may already have arrived before the IPC arm. DragOver rechecks.
        ++armed_;return true;
    }
    Json diagnostics() const {
        return {{"armed",armed_},{"entered",entered_},{"matched",matched_},{"over",over_},{"left",left_},{"dropped",dropped_},{"materialTarget",hovered_}};
    }
    std::optional<DroppedAsset> take() noexcept {return std::exchange(drop_,std::nullopt);}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) noexcept override {
        if(!out)return E_POINTER;
        *out=nullptr;
        if(iid!=IID_IUnknown&&iid!=IID_IDropTarget)return E_NOINTERFACE;
        *out=static_cast<IDropTarget*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override {return ++references_;}
    ULONG STDMETHODCALLTYPE Release() noexcept override {return --references_;}
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* object,DWORD,POINTL point,DWORD* effect) noexcept override {
        if(!effect)return E_POINTER;
        ++entered_;clearPreview();completed_.reset();incoming_=readToken(object);accepting_=false;
        *effect=accept(*effect,{point.x,point.y})?DROPEFFECT_COPY:DROPEFFECT_NONE;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD,POINTL point,DWORD* effect) noexcept override {
        if(!effect)return E_POINTER;
        ++over_;*effect=accept(*effect,{point.x,point.y})?DROPEFFECT_COPY:DROPEFFECT_NONE;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() noexcept override {++left_;accepting_=false;incoming_.reset();clearPreview();return S_OK;}
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* object,DWORD,POINTL point,DWORD* effect) noexcept override {
        if(!effect)return E_POINTER;
        incoming_=readToken(object);
        const bool accepted=!drop_&&accept(*effect,{point.x,point.y},true);
        *effect=accepted?DROPEFFECT_COPY:DROPEFFECT_NONE;
        if(accepted){
            ++dropped_;drop_=DroppedAsset{*authorized_,{point.x,point.y},hovered_};
            if(hovered_){
                completed_=authorized_;completedExpires_=Clock::now()+std::chrono::seconds(2);
                authorized_.reset();incoming_.reset();material_=nullptr;accepting_=false;
                return S_OK;
            }
        }
        cancel();return S_OK;
    }
};
}
