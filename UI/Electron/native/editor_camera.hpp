#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string_view>

namespace stratum::editor {
// Position is authoritative. The orbit pivot is derived from the eye, direction
// and distance, never used as the origin of a free-look rotation.
struct EditorCamera {
    using Vec=std::array<float,3>;
    static constexpr float pi=std::numbers::pi_v<float>;
    static constexpr float maxPitch=89.5f*pi/180.f;
    Vec position{-420,-540,305};
    float yaw=std::atan2(-540.f,-420.f),pitch=std::atan2(247.f,std::hypot(420.f,540.f));
    float distance=std::hypot(420.f,540.f,247.f),orthoHalfHeight=305;
    static Vec add(Vec a,Vec b,float k=1) noexcept {
        for(std::size_t i=0;i<3;++i)a[i]+=b[i]*k;
        return a;
    }
    // Cardinal angles use exact values, including the two poles. No tiny
    // horizontal component is introduced into an axial view by float trig.
    static float sinAngle(float a) noexcept {
        if(a==0||a==pi||a==-pi)return 0;
        if(a==pi/2)return 1;
        if(a==-pi/2)return -1;
        return std::sin(a);
    }
    static float cosAngle(float a) noexcept {
        if(a==pi/2||a==-pi/2)return 0;
        if(a==pi||a==-pi)return -1;
        if(a==0)return 1;
        return std::cos(a);
    }
    static float dot(Vec a,Vec b) noexcept {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
    static bool inRange(Vec a,float limit=80000.f) noexcept {
        return std::ranges::all_of(a,[&](float x){return std::isfinite(x)&&std::abs(x)<=limit;});
    }
    Vec outward() const noexcept {return {cosAngle(pitch)*cosAngle(yaw),cosAngle(pitch)*sinAngle(yaw),sinAngle(pitch)};}
    Vec right() const noexcept {return {-sinAngle(yaw),cosAngle(yaw),0};}
    Vec up() const noexcept {return {-sinAngle(pitch)*cosAngle(yaw),-sinAngle(pitch)*sinAngle(yaw),cosAngle(pitch)};}
    Vec target() const noexcept {return add(position,outward(),-distance);}
    void setTarget(Vec p) noexcept {position=add(p,outward(),distance);}
    void axis(float y,float p) noexcept {const auto pivot=target();yaw=y;pitch=p;setTarget(pivot);}
    void move(Vec delta) noexcept {
        position=add(position,delta);
        for(auto& p:position)p=std::clamp(p,-80000.f,80000.f);
    }
    void rotate(float dx,float dy,bool orbit) noexcept {
        const auto pivot=target();
        yaw=std::remainder(yaw-dx*.007f,2*pi);
        pitch=std::clamp(pitch+dy*.007f,-maxPitch,maxPitch);
        if(orbit)setTarget(pivot);
    }
    void pan(float dx,float dy,float height,bool ortho,float fov) noexcept {
        const auto half=ortho?orthoHalfHeight:distance*std::tan(fov*pi/360.f);
        move(add({},add(add({},right(),-dx),up(),dy),2*half/std::max(1.f,height)));
    }
    void dolly(float delta,bool ortho) noexcept {
        const auto k=std::exp(std::clamp(delta,-1000.f,1000.f)*.0015f);
        if(ortho){orthoHalfHeight=std::clamp(orthoHalfHeight*k,5.f,5000.f);return;}
        const auto pivot=target();distance=std::clamp(distance*k,20.f,6000.f);setTarget(pivot);
    }
    // NDC is relative to the displayed surface: X right, Y up. Aspect is
    // the actual rendered target's aspect, independent of DPI/render scale.
    bool zoomAt(float wheelDelta,float ndcX,float ndcY,float aspect) noexcept {
        if(!std::isfinite(wheelDelta)||!std::isfinite(ndcX)||!std::isfinite(ndcY)||!std::isfinite(aspect)||aspect<=0)return false;
        const auto next=std::clamp(orthoHalfHeight*std::exp(std::clamp(-wheelDelta,-1000.f,1000.f)*.0015f),5.f,5000.f);
        const auto delta=orthoHalfHeight-next;
        const auto eye=add(add(position,right(),ndcX*aspect*delta),up(),ndcY*delta);
        if(!inRange(eye)||!inRange(add(eye,outward(),-distance),100000.f))return false;
        position=eye;orthoHalfHeight=next;return true;
    }
    // Frame a conservative world AABB without changing orientation. Respect
    // the existing shared renderer/picking clip range and reject impossible fits.
    std::optional<EditorCamera> framed(Vec lo,Vec hi,float aspect,float fov,bool ortho) const noexcept {
        if(!inRange(lo,100000.f)||!inRange(hi,100000.f)||!std::isfinite(aspect)||aspect<=0||
           !std::isfinite(fov)||fov<25||fov>100)return std::nullopt;
        Vec center{},half{};
        for(size_t i=0;i<3;++i){if(lo[i]>hi[i])return std::nullopt;center[i]=lo[i]+(hi[i]-lo[i])*.5f;half[i]=(hi[i]-lo[i])*.5f;}
        const float tanV=std::tan(fov*pi/360.f),tanH=tanV*aspect;
        float required=20,depthMax=0,screenHalf=5;
        constexpr float padding=1.2f;
        for(unsigned i=0;i<8;++i){
            const Vec v{i&1?half[0]:-half[0],i&2?half[1]:-half[1],i&4?half[2]:-half[2]};
            const auto z=dot(v,outward()),x=std::abs(dot(v,right())),y=std::abs(dot(v,up()));
            depthMax=std::max(depthMax,std::abs(z));
            required=std::max(required,z+std::max(10.f,padding*std::max(x/tanH,y/tanV)));
            screenHalf=std::max(screenHalf,padding*std::max(x/aspect,y));
        }
        const float maxDistance=std::min(6000.f,(ortho?7000.f:8500.f)-depthMax-5.f);
        const float minDistance=ortho?std::max(20.f,depthMax+10.f):required;
        if(minDistance>maxDistance||(ortho&&screenHalf>5000.f))return std::nullopt;
        auto next=*this;
        next.distance=ortho?std::clamp(distance,minDistance,maxDistance):minDistance;
        if(ortho)next.orthoHalfHeight=screenHalf;
        next.setTarget(center);
        if(!inRange(next.position)||!inRange(next.target(),100000.f))return std::nullopt;
        return next;
    }
    // A wheel notch in perspective translates the eye rather than changing FOV.
    void wheel(float delta,float speed,bool ortho) noexcept {
        if(ortho)dolly(-delta,true);
        else move(add({},outward(),-delta/120.f*75.f*speed));
    }
    bool fly(float forward,float lateral,float vertical,float dt,float speed,bool axial) noexcept {
        auto direction=add({},right(),lateral);
        direction=axial?add(direction,up(),forward):add(add(direction,outward(),-forward),{0,0,1},vertical);
        const auto len=std::hypot(direction[0],direction[1],direction[2]);
        if(len==0||dt<=0)return false;
        move(add({},direction,std::clamp(dt,0.f,.1f)*speed/len));
        return true;
    }
};

// Each projection has its own camera. First entry inherits the current
// pivot and apparent height; returning restores the exact previous state.
struct CameraViews {
    static constexpr std::array<std::string_view,8> names{"perspective","ortho","top","bottom","front","back","left","right"};
    std::array<std::optional<EditorCamera>,8> saved{};
    static size_t index(std::string_view name) noexcept {
        return static_cast<size_t>(std::ranges::find(names,name)-names.begin());
    }
    static void align(EditorCamera& camera,std::string_view name) noexcept {
        constexpr float pi=EditorCamera::pi;
        if(name=="top")camera.axis(pi,pi/2);
        else if(name=="bottom")camera.axis(0,-pi/2);
        else if(name=="front")camera.axis(pi,0);
        else if(name=="back")camera.axis(0,0);
        else if(name=="left")camera.axis(pi/2,0);
        else if(name=="right")camera.axis(-pi/2,0);
    }
    void change(EditorCamera& camera,std::string_view from,std::string_view to,float fov) noexcept {
        const auto a=index(from),b=index(to);
        if(a>=names.size()||b>=names.size()||a==b)return;
        saved[a]=camera;
        if(saved[b]){camera=*saved[b];return;}
        if(a==0)camera.orthoHalfHeight=std::clamp(camera.distance*std::tan(fov*EditorCamera::pi/360.f),5.f,5000.f);
        if(b==1&&a>=2){const auto p=saved[0].value_or(EditorCamera{});camera.axis(p.yaw,p.pitch);}
        align(camera,to);
    }
};
struct CameraFocus {
    EditorCamera from{},to{};
    float elapsed{};
    bool active{};
    void cancel() noexcept {active=false;}
    void begin(const EditorCamera& camera,const EditorCamera& destination) noexcept {from=camera;to=destination;elapsed=0;active=true;}
    bool tick(EditorCamera& camera,float dt) noexcept {
        if(!active)return false;
        elapsed+=std::clamp(dt,0.f,.1f);
        const auto t=std::clamp(elapsed/.20f,0.f,1.f),s=t*t*(3-2*t);
        camera=from;
        for(size_t i=0;i<3;++i)camera.position[i]=std::lerp(from.position[i],to.position[i],s);
        camera.distance=std::lerp(from.distance,to.distance,s);
        camera.orthoHalfHeight=std::lerp(from.orthoHalfHeight,to.orthoHalfHeight,s);
        if(t>=1){camera=to;active=false;}
        return true;
    }
};
}
