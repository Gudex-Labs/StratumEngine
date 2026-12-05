#include "editor_session.hpp"
using namespace stratum::vkpreview;
using namespace stratum::editor;
void check(bool value,const char* what){if(!value)throw std::runtime_error(what);}
struct TestInput {
    ViewportInputQueue queue;
    void relative(bool)noexcept{}
    void cancel(){queue.push({InputKind::cancel});}
    auto take(){return queue.take();}
};
struct TestSurface {
    TestInput events;
    uint32_t width()const{return 944;}
    uint32_t height()const{return 601;}
    uint32_t dpi()const{return 96;}
    bool usable()const{return true;}
    TestInput& input(){return events;}
};
int main(int argc,char** argv){try{
    check(argc==2,"gallery path required");Gallery gallery;check(gallery.load(argv[1])==53,"gallery entities");const auto original=gallery.render(944,601);
    BasicEditorSession<TestSurface> editor(gallery);uint64_t serial=0;auto render=[&](float dt=.016f){editor.tick(dt,53,60);editor.presented(++serial);};
    render();const auto camera=editor.cameraState().at("frame");auto f=editor.demoFrame(serial);auto v=editor.demoViewport();auto submitted=gallery.submit(f,v);
    check(submitted.vp==editorVp(f.width,f.height,{v.camera.eye[0],v.camera.eye[1],v.camera.eye[2]},{v.camera.target[0],v.camera.target[1],v.camera.target[2]},{v.up[0],v.up[1],v.up[2]},v.camera.ortho_half_height,v.fov_degrees,false),"RenderDemo and shared camera projection agree");
    for(size_t i=1;i<CameraViews::names.size();++i){editor.projection(i);render();check(editor.cameraState().at("projection")==std::string(CameraViews::names[i])&&editor.demoFrame(serial).orthographic==1,"ortho mode");}
    editor.projection(0);render();check(editor.cameraState().at("frame")==camera,"perspective restore");
    uint64_t selected=0;int px=0,py=0;
    for(unsigned y=1;y<19&&!selected;++y)for(unsigned x=1;x<23&&!selected;++x){const int sx=int(editor.surface().width()*x/23),sy=int(editor.surface().height()*y/19);const auto id=editor.pick(float(sx),float(sy));if(!id)continue;const auto b=editor.bounds(id);if(b.is_null())continue;const auto lo=b.at("min").get<EditorCamera::Vec>(),hi=b.at("max").get<EditorCamera::Vec>();if(std::max({hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]})>350.f)continue;selected=id;px=sx;py=sy;}
    check(selected!=0,"visible small Gallery entity");auto& q=editor.surface().events.queue;q.push({InputKind::press,MouseButton::left,px,py});q.push({InputKind::release,MouseButton::left,px,py});render();check(editor.selection()==Json::array({selected}),"selection event");
    editor.focus();for(int i=0;i<20;++i)render();check(!editor.cameraState().at("focusing").get<bool>(),"focus complete");const auto bounds=editor.bounds(selected);auto lo=bounds.at("min").get<EditorCamera::Vec>(),hi=bounds.at("max").get<EditorCamera::Vec>(),t=editor.cameraState().at("frame").at("target").get<EditorCamera::Vec>();for(size_t i=0;i<3;++i)check(std::abs(t[i]-(lo[i]+hi[i])*.5f)<.05f,"focus bounds center");
    editor.tool("translate");render();check(editor.overlay().triangleCount()>0,"shared overlay");const auto before=editor.transform(selected);auto axes=editor.axes(selected);bool dragged=false;
    for(const auto& a:axes){const auto from=a.at("from").get<ScreenPoint>(),to=a.at("to").get<ScreenPoint>();const float dx=to[0]-from[0],dy=to[1]-from[1],len=std::hypot(dx,dy);if(len<20)continue;const int x=int(std::lround(to[0])),y=int(std::lround(to[1])),nx=int(std::lround(to[0]+30*dx/len)),ny=int(std::lround(to[1]+30*dy/len));if(x<5||y<5||nx<5||ny<5||x>=int(editor.surface().width())-5||nx>=int(editor.surface().width())-5||y>=int(editor.surface().height())-5||ny>=int(editor.surface().height())-5)continue;q.push({InputKind::press,MouseButton::left,x,y});q.push({InputKind::move,MouseButton::none,nx,ny});q.push({InputKind::release,MouseButton::left,nx,ny});dragged=true;break;}
    check(dragged,"visible gizmo axis");render();check(editor.transform(selected)!=before&&editor.takeGeometryDirty(),"gizmo committed native transform and invalidated geometry");const auto moved=gallery.submit(editor.demoFrame(serial),editor.demoViewport());check(moved.textures==original.textures&&moved.indices==original.indices,"unchanged material/index inventory");bool changed=false;for(size_t i=0;i<moved.vertices.size();++i)if(moved.vertices[i].v.position!=original.vertices[i].v.position){changed=true;break;}check(changed,"World transform reached RenderDemo provider geometry");
    editor.undo();render();check(editor.transform(selected)==before&&editor.takeGeometryDirty(),"undo restored entity and invalidated geometry");const auto restored=gallery.submit(editor.demoFrame(serial),editor.demoViewport());for(size_t i=0;i<restored.vertices.size();++i)check(restored.vertices[i].v.position==original.vertices[i].v.position,"undo restored provider geometry");
    // Drive the actual controller's planar handle, not direct transform RPC.
    editor.projection(2);render();editor.focus();for(int i=0;i<20;++i)render();
    check(editor.cameraState().at("projection")=="top","Top view for planar handle");
    const auto planeGeometry=gallery.request("gizmo",{{"id",selected},{"view",editor.frame()},{"tool","translate"},{"space","world"}});
    check(planeGeometry.at("planes").size()==1&&planeGeometry.at("planes")[0].at("axis")==3,"Top XY plane visible");
    ScreenPoint center{};for(const auto& p:planeGeometry.at("planes")[0].at("points")){const auto xy=p.get<ScreenPoint>();center[0]+=xy[0]*.25f;center[1]+=xy[1]*.25f;}
    const int cx=int(std::lround(center[0])),cy=int(std::lround(center[1]));
    const auto planeBefore=editor.transform(selected);q.push({InputKind::press,MouseButton::left,cx,cy});q.push({InputKind::move,MouseButton::none,cx+21,cy+17});q.push({InputKind::release,MouseButton::left,cx+21,cy+17});render();
    const auto planeAfter=editor.transform(selected);check(planeAfter!=planeBefore,"Planar native input moved World");
    check(planeAfter.at("position")[2]==planeBefore.at("position")[2]&&planeAfter.at("rotation")==planeBefore.at("rotation")&&planeAfter.at("scale")==planeBefore.at("scale"),"Planar drag preserves orthogonal position, rotation and scale");
    editor.undo();render();check(editor.transform(selected)==planeBefore,"Planar Undo restores exact transform");
    editor.tool("rotate");render();const auto rotationBefore=editor.transform(selected);
    const auto rotationGeometry=gallery.request("gizmo",{{"id",selected},{"view",editor.frame()},{"tool","rotate"},{"space","world"}});
    check(rotationGeometry.at("axes").size()==1&&rotationGeometry.at("axes")[0].at("axis")==2,"Top view Z rotation ring");
    const auto ring=rotationGeometry.at("axes")[0].at("ring");const auto p=ring[0].get<ScreenPoint>(),n=ring[24].get<ScreenPoint>();
    const int rx=int(std::lround(p[0])),ry=int(std::lround(p[1])),nx=int(std::lround(n[0])),ny=int(std::lround(n[1]));
    q.push({InputKind::press,MouseButton::left,rx,ry});q.push({InputKind::move,MouseButton::none,nx,ny});render();
    const auto rotating=editor.transform(selected);check(rotating.at("rotation")!=rotationBefore.at("rotation")&&rotating.at("position")==rotationBefore.at("position")&&rotating.at("scale")==rotationBefore.at("scale"),"Native ring rotates actual World without altering position and scale");
    const auto rotatedGeometry=gallery.submit(editor.demoFrame(serial),editor.demoViewport());bool rotationChanged=false;
    for(size_t i=0;i<rotatedGeometry.vertices.size();++i)if(rotatedGeometry.vertices[i].v.position!=restored.vertices[i].v.position){rotationChanged=true;break;}
    check(rotationChanged,"Rotation updates real RenderDemo geometry");q.push({InputKind::release,MouseButton::left,nx,ny});render();editor.undo();render();check(editor.transform(selected)==rotationBefore,"Rotation undo restores exact transform");
    // Use real World entities and the center handle through the shared native controller.
    const auto second=(gallery.request("create",{{"name","Group Scale QA"},{"primitive","cube"}})).at("affected").get<uint64_t>();
    gallery.request("transform",{{"id",second},{"position",{30,60,80}},{"scale",{-1,2,1}}});
    editor.selectMany({second,selected});editor.tool("scale");render();
    const auto scaleBefore=editor.transform(selected),otherBefore=editor.transform(second);
    const auto scaleGeometry=gallery.request("gizmo",{{"id",selected},{"view",editor.frame()},{"tool","scale"},{"space","local"}});
    const auto uniform=scaleGeometry.at("uniform").get<ScreenPoint>();const int ux=int(std::lround(uniform[0])),uy=int(std::lround(uniform[1]));
    q.push({InputKind::press,MouseButton::left,ux,uy});q.push({InputKind::move,MouseButton::none,ux+33,uy});render();
    const auto primaryScaled=editor.transform(selected),otherScaled=editor.transform(second);
    for(size_t i=0;i<3;++i){check(std::abs(primaryScaled.at("scale")[i].get<float>()-1.5f*scaleBefore.at("scale")[i].get<float>())<.01f,"Uniform center drag scales primary");check(std::abs(otherScaled.at("scale")[i].get<float>()-1.5f*otherBefore.at("scale")[i].get<float>())<.01f,"Uniform center drag scales other selected entity");}
    check(otherScaled.at("position")!=otherBefore.at("position"),"Group member orbits shared scale pivot");
    const auto groupGeometry=gallery.submit(editor.demoFrame(serial),editor.demoViewport());check(!groupGeometry.vertices.empty(),"Group scale reaches RenderDemo");
    q.push({InputKind::release,MouseButton::left,ux+33,uy});render();editor.undo();render();
    check(editor.transform(selected)==scaleBefore&&editor.transform(second)==otherBefore,"One native Undo restores whole group");
    editor.showOverlay(false);render();check(editor.overlay().data().empty(),"overlay toggle clears geometry");editor.showOverlay(true);render();check(!editor.overlay().data().empty(),"overlay restored");
    std::cout<<"PASS shared EditorSession -> NativeViewport -> actual Gallery World -> RenderDemo: eight views, picking, focus, translate, rotate, Undo, overlay\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
