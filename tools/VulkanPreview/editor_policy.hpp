#pragma once
#include "scene.hpp"
#include "editor_camera.hpp"
#include "overlay_batch.hpp"
namespace stratum::vkpreview {
using stratum::editor::EditorCamera;
using stratum::editor::CameraViews;
inline Vec3 vec3(EditorCamera::Vec a){return {a[0],a[1],a[2]};}
inline EditorCamera galleryCamera(bool lab=false){
    EditorCamera c;const Vec3 p=lab?Vec3{600,-700,420}:Vec3{-1750,-1700,1200};const Vec3 t=lab?Vec3{900,50,140}:Vec3{-200,0,100};const auto d=p-t;
    c.position={p.x,p.y,p.z};c.distance=Length(d);c.yaw=std::atan2(d.y,d.x);c.pitch=std::atan2(d.z,std::hypot(d.x,d.y));c.orthoHalfHeight=std::clamp(c.distance*std::tan(62*Pi<float>/360),5.f,5000.f);return c;
}
inline Mat4 editorProjection(uint32_t w,uint32_t h,float half,float fov,bool ortho){
    if(!w||!h)throw std::invalid_argument("Zero editor extent");float aspect=float(w)/float(h);
    return ortho?TryOrthographicRH_NO(-half*aspect,half*aspect,-half,half,5,7000).value():TryPerspectiveRH_NO(DegreesToRadians(fov),aspect,5,8500).value();
}
inline Mat4 editorVp(uint32_t w,uint32_t h,Vec3 eye,Vec3 target,Vec3 up,float half,float fov,bool ortho){return editorProjection(w,h,half,fov,ortho)*TryLookAtRH(eye,target,up).value();}
inline unsigned gridPlane(std::string_view projection){return projection=="front"||projection=="back"?2u:projection=="left"||projection=="right"?1u:0u;}
class PreviewOverlay : public stratum::editor::OverlayBatch {
public:
    using OverlayBatch::Vertex;
    static constexpr size_t maxVertices=capacity_;
    const std::vector<Vertex>& data()const noexcept{return vertices_;}
};
static_assert(sizeof(PreviewOverlay::Vertex)==24);
}
