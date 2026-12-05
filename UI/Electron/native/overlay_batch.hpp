#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <string_view>
#include <vector>

namespace stratum::editor {
using ScreenPoint=std::array<float,2>;
using OverlayColor=std::array<float,4>;
// API-neutral CPU geometry. Coordinates are canonical clip XY, Y up;
// input pixel coordinates are top-left, physical pixels.
class OverlayBatch {
protected:
    struct Vertex {ScreenPoint xy; OverlayColor rgba;};
    std::vector<Vertex> vertices_;
    float width_{},height_{},scale_{};
    static constexpr size_t capacity_=131072;
    ScreenPoint normalized(ScreenPoint p) const noexcept {return {2*p[0]/width_-1,1-2*p[1]/height_};}

    static std::array<uint8_t,7> glyph(char c) noexcept {
        switch(c) {
        case '0':return {14,17,19,21,25,17,14}; case '1':return {4,12,4,4,4,4,14};
        case '2':return {14,17,1,2,4,8,31}; case '3':return {30,1,1,14,1,1,30};
        case '4':return {2,6,10,18,31,2,2}; case '5':return {31,16,16,30,1,1,30};
        case '6':return {6,8,16,30,17,17,14}; case '7':return {31,1,2,4,8,8,8};
        case '8':return {14,17,17,14,17,17,14}; case '9':return {14,17,17,15,1,2,12};
        case 'A':return {14,17,17,31,17,17,17}; case 'B':return {30,17,17,30,17,17,30};
        case 'C':return {14,17,16,16,16,17,14}; case 'D':return {30,17,17,17,17,17,30};
        case 'E':return {31,16,16,30,16,16,31}; case 'F':return {31,16,16,30,16,16,16};
        case 'G':return {14,17,16,23,17,17,15}; case 'H':return {17,17,17,31,17,17,17};
        case 'I':return {14,4,4,4,4,4,14}; case 'J':return {7,2,2,2,18,18,12};
        case 'K':return {17,18,20,24,20,18,17}; case 'L':return {16,16,16,16,16,16,31};
        case 'M':return {17,27,21,21,17,17,17}; case 'N':return {17,25,21,19,17,17,17};
        case 'O':return {14,17,17,17,17,17,14}; case 'P':return {30,17,17,30,16,16,16};
        case 'Q':return {14,17,17,17,21,18,13}; case 'R':return {30,17,17,30,20,18,17};
        case 'S':return {15,16,16,14,1,1,30}; case 'T':return {31,4,4,4,4,4,4};
        case 'U':return {17,17,17,17,17,17,14}; case 'V':return {17,17,17,17,17,10,4};
        case 'W':return {17,17,17,21,21,21,10}; case 'X':return {17,17,10,4,10,17,17};
        case 'Y':return {17,17,10,4,4,4,4}; case 'Z':return {31,1,2,4,8,16,31};
        case '%':return {25,26,2,4,8,11,19};
        case '.':return {0,0,0,0,0,0,4}; case '-':return {0,0,0,14,0,0,0};
        default:return {};
        }
    }

public:
    static constexpr std::array<OverlayColor,3> axisColors{{{.90f,.45f,.40f,1},{.58f,.79f,.45f,1},{.43f,.69f,.95f,1}}};
    void begin(uint32_t width,uint32_t height,uint32_t dpi) noexcept {
        vertices_.clear();width_=static_cast<float>(width);height_=static_cast<float>(height);scale_=std::max(1.f,dpi/96.f);
    }
    float scale() const noexcept {return scale_;}
    float width() const noexcept {return width_;}
    float height() const noexcept {return height_;}

    void triangle(ScreenPoint a,ScreenPoint b,ScreenPoint c,OverlayColor color) {
        if(vertices_.size()+3>capacity_)return;
        vertices_.push_back({normalized(a),color});vertices_.push_back({normalized(b),color});vertices_.push_back({normalized(c),color});
    }
    void rect(float x,float y,float w,float h,OverlayColor color) {
        triangle({x,y},{x+w,y},{x+w,y+h},color);triangle({x,y},{x+w,y+h},{x,y+h},color);
    }
    void line(ScreenPoint a,ScreenPoint b,float weight,OverlayColor color) {
        const float dx=b[0]-a[0],dy=b[1]-a[1],length=std::hypot(dx,dy);
        if(!std::isfinite(length)||length<.01f)return;
        const float nx=-dy*weight/(2*length),ny=dx*weight/(2*length);
        const ScreenPoint p{a[0]+nx,a[1]+ny},q{a[0]-nx,a[1]-ny},r{b[0]+nx,b[1]+ny},s{b[0]-nx,b[1]-ny};
        triangle(p,q,r,color);triangle(q,s,r,color);
    }
    void dot(ScreenPoint p,float radius,OverlayColor color) {
        constexpr unsigned segments=12;
        ScreenPoint last{p[0]+radius,p[1]};
        for(unsigned i=1;i<=segments;++i){
            const float angle=6.283185307f*i/segments;
            const ScreenPoint next{p[0]+std::cos(angle)*radius,p[1]+std::sin(angle)*radius};
            triangle(p,last,next,color);last=next;
        }
    }
    void text(ScreenPoint origin,std::string_view label,OverlayColor color) {
        for(char c:label) {
            const auto rows=glyph(c);
            for(size_t y=0;y<rows.size();++y)
                for(unsigned x=0;x<5;++x)
                    if(rows[y]&(16u>>x))rect(origin[0]+x*scale_,origin[1]+static_cast<float>(y)*scale_,scale_,scale_,color);
            origin[0]+=6*scale_;
        }
    }
    size_t triangleCount() const noexcept {return vertices_.size()/3;}
};
}
