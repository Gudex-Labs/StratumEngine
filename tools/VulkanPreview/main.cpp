#include "preview_device.hpp"
namespace {
using namespace stratum::vkpreview;
using namespace stratum::vkpreview::gpu;
EditorSession* editorInput=nullptr;
bool isolatedTest=false;
bool closing=false,labView=false,textureView=true;unsigned aaView=0,shadowView=0;bool skyView=false,gridView=false;float exposureView=0;
LRESULT CALLBACK wndProc(HWND w,UINT m,WPARAM wp,LPARAM lp){if(m==WM_CLOSE){closing=true;return 0;}
if(isolatedTest&&((m>=WM_KEYFIRST&&m<=WM_KEYLAST)||(m>=WM_MOUSEFIRST&&m<=WM_MOUSELAST)||
    m==WM_MOUSELEAVE||m==WM_KILLFOCUS||m==WM_CANCELMODE))
    return DefWindowProcW(w,m,wp,lp);
if(editorInput){
    if(m==WM_KEYDOWN&&!(lp&(1ll<<30))){
        if(wp>=VK_F1&&wp<=VK_F8){editorInput->projection(static_cast<size_t>(wp-VK_F1));return 0;}
        if(wp=='1'||wp=='2'){editorInput->preset(wp=='2');return 0;}
        if(wp==VK_F9){aaView=aaView==0?1:aaView==1?2:aaView==2?4:0;return 0;}
        if(wp=='B'){shadowView=shadowView==0?1024:shadowView==1024?2048:0;return 0;}
        if(wp=='G'){gridView=!gridView;return 0;}if(wp=='K'&&!(GetKeyState(VK_CONTROL)&0x8000)){skyView=!skyView;return 0;}
        if(wp=='T'){textureView=!textureView;return 0;}
        if(wp==VK_OEM_PLUS||wp==VK_ADD){exposureView=std::min(4.f,exposureView+.5f);return 0;}if(wp==VK_OEM_MINUS||wp==VK_SUBTRACT){exposureView=std::max(-4.f,exposureView-.5f);return 0;}if(wp=='0'){exposureView=0;return 0;}
    }
    LRESULT handled{};if(editorInput->surface().input().handle(m,wp,lp,handled))return handled;
    if(m==WM_ERASEBKGND)return 1;return DefWindowProcW(w,m,wp,lp);
}if(m==WM_KEYDOWN&&wp==VK_ESCAPE){closing=true;return 0;}if(m==WM_KEYDOWN&&!(lp&(1ll<<30))){if(wp=='1')labView=false;if(wp=='2')labView=true;if(wp=='T')textureView=!textureView;if(wp=='S')shadowView=shadowView==0?1024:shadowView==1024?2048:0;if(wp=='K')skyView=!skyView;if(wp=='G')gridView=!gridView;if(wp=='A')aaView=aaView==0?1:aaView==1?2:aaView==2?4:0;if(wp==VK_OEM_PLUS||wp==VK_ADD)exposureView=std::min(4.f,exposureView+.5f);if(wp==VK_OEM_MINUS||wp==VK_SUBTRACT)exposureView=std::max(-4.f,exposureView-.5f);if(wp=='0')exposureView=0;}if(m==WM_ERASEBKGND)return 1;return DefWindowProcW(w,m,wp,lp);}
struct Window {
    HWND handle{}; HINSTANCE instance{GetModuleHandleW(nullptr)};
    Window(){WNDCLASSW wc{};wc.lpfnWndProc=wndProc;wc.hInstance=instance;wc.lpszClassName=L"StratumVulkanPreview";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);require(RegisterClassW(&wc)!=0,"RegisterClassW failed");handle=CreateWindowExW(0,wc.lpszClassName,L"Stratum Vulkan Preview - experimental (Esc to close)",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,960,640,nullptr,nullptr,instance,nullptr);require(handle!=nullptr,"CreateWindowExW failed");ShowWindow(handle,SW_SHOW);}
    ~Window(){if(handle)DestroyWindow(handle);UnregisterClassW(L"StratumVulkanPreview",instance);}
 };
// Strict integration test: uses the same controller and World commands as the
// production editor, and actual swapchain pixels. Test mutations remain in RAM.
int runEditorPreview(Window& window,Preview& preview,bool test){
    auto& editor=*editorInput;unsigned stage=0;uint64_t base=0,selected=0,beforeMoveHash=0;Json originalCamera,originalTransform;VkExtent2D originalExtent{};
    if(test)editor.showOverlay(false);
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(70);
    auto mouse=[&](UINT msg,WPARAM flags,int x,int y){
        LRESULT result{};
        editor.surface().input().handle(msg,flags,MAKELPARAM(x,y),result);
    };
    bool complete=false;unsigned projectionIndex=1;
    while(!closing&&!complete){
        MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){if(message.message==WM_QUIT)closing=true;TranslateMessage(&message);DispatchMessageW(&message);}if(closing)break;
        if(test&&std::chrono::steady_clock::now()>deadline)throw std::runtime_error("Vulkan editor integration timeout");
        preview.textures(textureView);preview.settings(aaView,exposureView);preview.lightingSettings(shadowView,skyView,gridView);
        if(!preview.frame()){Sleep(10);continue;}if(!test){if(preview.frames()%120==0&&preview.timerSupported())std::cout<<"GPU rendering (CSM through overlay): "<<preview.gpuTime()<<" ms\n";continue;}
        const auto& state=editor.cameraState();
        switch(stage){
        case 0:base=preview.pixelHash();originalCamera=state.at("frame");editor.showOverlay(true);++stage;break;
        case 1:require(preview.pixelHash()!=base&&editor.overlay().triangleCount()>0,"Vulkan overlay absent from presented pixels");editor.showOverlay(false);++stage;break;
        case 2:require(preview.pixelHash()==base,"Vulkan overlay off did not restore exact scene pixels");editor.projection(projectionIndex);++stage;break;
        case 3:
            require(state.at("projection")==std::string(CameraViews::names[projectionIndex]),"Vulkan projection not presented");
            require(editor.orthographic()&&preview.pixelHash()!=base,"Orthographic camera did not change pixels");
            if(++projectionIndex<CameraViews::names.size())editor.projection(projectionIndex);else{editor.projection(0);++stage;}break;
        case 4:{
            require(state.at("frame")==originalCamera&&preview.pixelHash()==base,"Perspective restoration changed camera or pixels");
            // Search only visible pixels; reject giant ground/walls so focus and
            // gizmo drag are tested on a reasonably sized, actually picked object.
            int px=0,py=0;const auto e=preview.extent();
            for(unsigned y=1;y<19&&!selected;++y)for(unsigned x=1;x<23&&!selected;++x){const int sx=int(e.width*x/23),sy=int(e.height*y/19);const auto id=editor.pick(float(sx),float(sy));if(!id)continue;const auto bounds=editor.bounds(id);if(bounds.is_null())continue;const auto lo=bounds.at("min").get<EditorCamera::Vec>(),hi=bounds.at("max").get<EditorCamera::Vec>();if(std::max({hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]})>350.f)continue;selected=id;px=sx;py=sy;}
            require(selected!=0,"No visible small Gallery object for picking test");editor.showOverlay(true);mouse(WM_LBUTTONDOWN,MK_LBUTTON,px,py);mouse(WM_LBUTTONUP,0,px,py);++stage;break;}
        case 5:
            require(editor.selection()==Json::array({selected}),"Shared NativeViewport picking did not select expected object");editor.focus();++stage;break;
        case 6:
            if(state.at("focusing").get<bool>())break;
            {const auto b=editor.bounds(selected);const auto lo=b.at("min").get<EditorCamera::Vec>(),hi=b.at("max").get<EditorCamera::Vec>(),t=state.at("frame").at("target").get<EditorCamera::Vec>();for(size_t i=0;i<3;++i)require(std::abs(t[i]-(lo[i]+hi[i])*.5f)<.05f,"Focus did not frame selected bounds");}
            editor.tool("translate");++stage;break;
        case 7:{
            require(editor.overlay().triangleCount()>0,"Selection/gizmo overlay geometry missing");originalTransform=editor.transform(selected);beforeMoveHash=preview.pixelHash();
            const auto axes=editor.axes(selected);bool dragged=false;const auto extent=preview.extent();
            for(const auto& a:axes){const auto from=a.at("from").get<std::array<float,2>>(),to=a.at("to").get<std::array<float,2>>();const float dx=to[0]-from[0],dy=to[1]-from[1],len=std::hypot(dx,dy);if(len<20)continue;const int x=int(std::lround(to[0])),y=int(std::lround(to[1])),nx=int(std::lround(to[0]+30*dx/len)),ny=int(std::lround(to[1]+30*dy/len));if(x<5||y<5||nx<5||ny<5||x>=int(extent.width)-5||nx>=int(extent.width)-5||y>=int(extent.height)-5||ny>=int(extent.height)-5)continue;mouse(WM_LBUTTONDOWN,MK_LBUTTON,x,y);mouse(WM_MOUSEMOVE,MK_LBUTTON,nx,ny);mouse(WM_LBUTTONUP,0,nx,ny);dragged=true;break;}
            require(dragged,"No visible translation gizmo axis for integration test");++stage;break;}
        case 8:
            require(editor.transform(selected)!=originalTransform,"Gizmo drag did not change World transform");
            require(preview.pixelHash()!=beforeMoveHash,"Gizmo drag did not change rendered pixels");editor.undo();++stage;break;
        case 9:
            require(editor.transform(selected)==originalTransform&&preview.pixelHash()==beforeMoveHash,"Undo did not restore the World and rendered scene");originalExtent=preview.extent();require(SetWindowPos(window.handle,nullptr,0,0,800,520,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)!=0,"Editor resize failed");++stage;break;
        case 10:if(preview.extent().width!=originalExtent.width||preview.extent().height!=originalExtent.height)complete=true;break;
        }
    }
    editorInput=nullptr;preview.shutdown();require(preview.errors()==0,"Vulkan editor validation reported errors");
    if(test){require(complete,"Editor test interrupted");std::cout<<"PASS Vulkan editor: overlay pixels, eight views, restored perspective, picking, focus, translate, undo, resize, validation errors=0\n";}return 0;
}
}
int main(int argc,char** argv){try{
    bool test=false,validation=false,editorMode=false;std::filesystem::path galleryPath;for(int i=1;i<argc;++i){std::string_view arg=argv[i];if(arg=="--test")test=true;else if(arg=="--editor")editorMode=true;else if(arg=="--validation")validation=true;else if(arg=="--gallery"&&i+1<argc)galleryPath=argv[++i];else if(arg=="--version"){std::cout<<"0.1.0-vulkan-preview.3c2\n";return 0;}else throw std::runtime_error("Usage: StratumVulkanPreview [--test] [--validation] [--gallery <directory>] [--editor]");}
    isolatedTest=test;SetProcessDPIAware();Window window;Preview preview(window.handle,test,validation);struct InputScope{~InputScope(){editorInput=nullptr;}} inputScope;preview.init(galleryPath);if(editorMode){editorInput=&preview.enableEditor();SetWindowTextW(window.handle,L"Stratum Vulkan Editor Preview - F1-F8 Views / QWER Tools / F Focus");}if(!galleryPath.empty()&&!test){shadowView=1024;skyView=true;}if(!galleryPath.empty()&&!editorMode)SetWindowTextW(window.handle,L"Stratum Vulkan Gallery - 1 Yard / 2 Lab / T Textures / A AA / S Shadows / K Sky / G Grid / +/- EV / Esc");
    if(editorMode){return runEditorPreview(window,preview,test);}
    bool resized=false,verifiedResize=false;VkExtent2D initial{};uint32_t beforeResize=0;uint64_t texturedHash=0,yardHash=0;bool textureVerified=false,labRequested=false,labVerified=false;uint32_t postStage=0;uint64_t baseline=0;bool postVerified=false,hdrVerified=false,lightingVerified=false;uint32_t lightingStage=0;uint64_t lightingHash=0;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);
    while(!closing){MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){if(message.message==WM_QUIT)closing=true;TranslateMessage(&message);DispatchMessageW(&message);}if(closing)break;
        preview.view(labView);preview.textures(textureView);preview.settings(aaView,exposureView);preview.lightingSettings(shadowView,skyView,gridView);const bool presented=preview.frame();if(!presented)Sleep(10);if(!test&&presented&&preview.frames()%120==0&&preview.timerSupported())std::cout<<"GPU rendering: "<<preview.gpuTime()<<" ms (CSM through post)\n";
        if(test&&presented&&galleryPath.empty()&&preview.frames()==1){require(preview.centerGreen()>=250,"Bright HDR depth probe not saturated at EV0");exposureView=-3;}
        if(test&&presented&&galleryPath.empty()&&preview.frames()==2){std::cout<<"HDR probe at -3 EV, expected sRGB 188: "<<preview.centerGreen()<<'\n';require(preview.centerGreen()>=185&&preview.centerGreen()<=191,"HDR headroom lost before exposure (expected linear 4 * 2^-3 = 0.5)");hdrVerified=true;exposureView=0;}
        if(test&&presented&&!galleryPath.empty()&&preview.frames()==1){texturedHash=preview.pixelHash();std::cout<<"Gallery textures ON hash: "<<texturedHash<<'\n';textureView=false;}
        if(test&&presented&&!galleryPath.empty()&&preview.frames()==2){std::cout<<"Gallery textures OFF hash: "<<preview.pixelHash()<<'\n';require(preview.pixelHash()!=texturedHash,"Gallery texture sampling did not change rendered pixels");textureView=true;}
        if(test&&presented&&!galleryPath.empty()&&preview.frames()==3){std::cout<<"Gallery textures restored hash: "<<preview.pixelHash()<<'\n';require(preview.pixelHash()==texturedHash,"Gallery texture restoration did not reproduce the first frame");textureVerified=true;}
        if(test&&presented&&preview.frames()>=4&&!resized){initial=preview.extent();beforeResize=preview.generations();require(SetWindowPos(window.handle,nullptr,0,0,800,520,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)!=0,"Resize window failed");resized=true;}
        if(test&&resized&&presented&&preview.generations()>beforeResize&&(preview.extent().width!=initial.width||preview.extent().height!=initial.height))verifiedResize=true;
        if(test&&presented&&verifiedResize&&!galleryPath.empty()&&!labRequested){yardHash=preview.pixelHash();labView=true;labRequested=true;}
        else if(test&&presented&&labRequested&&!labVerified){require(preview.pixelHash()!=yardHash,"Gallery camera change did not change rendered pixels");labVerified=true;}
        if(test&&presented&&verifiedResize&&preview.frames()>=12&&(galleryPath.empty()||labVerified)){
            if(!galleryPath.empty()&&!postVerified){
                switch(postStage++){
                case 0: baseline=preview.pixelHash();exposureView=-1;break;
                case 1: require(preview.pixelHash()!=baseline,"Exposure failed to change GPU pixels");exposureView=0;break;
                case 2: require(preview.pixelHash()==baseline,"Exposure reset failed");aaView=1;break;
                case 3: require(preview.effectiveFxaa()&&preview.pixelHash()!=baseline,"FXAA failed to change GPU pixels");aaView=2;break;
                case 4: require(preview.effectiveSamples()==2||preview.effectiveFxaa(),"MSAA2 fallback invalid");require(preview.pixelHash()!=baseline,"MSAA2 or FXAA fallback failed to change GPU pixels");aaView=4;break;
                case 5: require(preview.effectiveSamples()==4||preview.effectiveFxaa(),"MSAA4 fallback invalid");require(preview.pixelHash()!=baseline,"MSAA4 or FXAA fallback failed to change GPU pixels");aaView=0;break;
                case 6: require(preview.pixelHash()==baseline,"AA reset failed");postVerified=true;break;
                }
            }else if(galleryPath.empty())postVerified=true;
            if(postVerified&&!galleryPath.empty()){
                // Yard has visible exterior surfaces and open sky; keep each toggle isolated.
                switch(lightingStage++){
                case 0: labView=false;break;
                case 1: lightingHash=preview.pixelHash();preview.captureLightingBaseline();shadowView=1024;break;
                case 2: std::cout<<"CSM 1024 darkened pixels: "<<preview.darkenedPixels()<<", GPU ms: "<<preview.gpuTime()<<'\n';require(preview.shadowDraws()==3&&preview.darkenedPixels()>20,"CSM 1024 did not affect gallery pixels");shadowView=2048;break;
                case 3: std::cout<<"CSM 2048 darkened pixels: "<<preview.darkenedPixels()<<", GPU ms: "<<preview.gpuTime()<<'\n';require(preview.shadowDraws()==3&&preview.darkenedPixels()>20,"CSM 2048 did not affect gallery pixels");shadowView=0;break;
                case 4: require(preview.shadowDraws()==0&&preview.pixelHash()==lightingHash,"CSM off did not restore baseline");skyView=true;break;
                case 5: require(preview.pixelHash()!=lightingHash,"Procedural sky did not affect pixels");skyView=false;break;
                case 6: require(preview.pixelHash()==lightingHash,"Sky off did not restore baseline");if(preview.timerSupported())require(preview.gpuTime()>0,"GPU timestamps did not produce elapsed time");lightingVerified=true;break;
                }
            }
            if(postVerified&&galleryPath.empty()){
                switch(lightingStage++){
                case 0: lightingHash=preview.pixelHash();preview.captureLightingBaseline();gridView=true;break;
                case 1: require(preview.pixelHash()!=lightingHash&&preview.centerMatchesBaseline(),"Grid absent or grid depth occlusion failed");gridView=false;break;
                case 2: require(preview.pixelHash()==lightingHash,"Grid off did not restore baseline");lightingVerified=true;break;
                }
            }
            if(postVerified&&lightingVerified)break;
        }
        if(test&&std::chrono::steady_clock::now()>deadline)throw std::runtime_error("Vulkan preview timeout waiting for frames/resize");
    }
    const auto frames=preview.frames();std::cout<<"GPU rendering (shadows through post, no present/readback): "<<preview.gpuTime()<<" ms; timestamp support="<<preview.timerSupported()<<'\n';preview.shutdown();require(preview.errors()==0,"Vulkan validation reported errors");
    if(test){require(verifiedResize&&frames>=12,"Test interrupted before successful resize and presentation");if(galleryPath.empty())require(hdrVerified&&lightingVerified,"HDR/grid GPU test incomplete");if(!galleryPath.empty())require(textureVerified&&labVerified&&postVerified&&lightingVerified,"Gallery texture/camera/HDR/AA GPU test incomplete");std::cout<<"PASS Vulkan HWND: "<<frames<<" presented frames, GPU pixel checks, resize, validation errors=0\n";}return 0;
}catch(const std::exception& e){std::cerr<<"FAIL Vulkan Preview: "<<e.what()<<'\n';return 1;}}
