#include <stratum/editor_grid_policy.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <array>
namespace g=stratum::grid;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(){try{
    StratumEditorGridDesc old{sizeof(old),0,50,0};
    check(g::valid(&old)&&g::scale(old)==1.f,"legacy grid descriptor");
    StratumEditorGridDisplayDesc ex{{sizeof(ex),2,5000,1},.5f};
    check(g::valid(&ex.base)&&g::scale(ex.base)==.5f,"extended descriptor");
    ex.base.size=19;check(!g::valid(&ex.base),"invalid size");ex.base.size=sizeof(ex);
    ex.render_scale=std::numeric_limits<float>::quiet_NaN();check(!g::valid(&ex.base),"NaN scale");
    ex.render_scale=.5f;ex.base.base_step=5001;check(!g::valid(&ex.base),"invalid base");
    check(g::renderScale(640,360,1280,720)==.5f&&g::renderScale(960,540,1280,720)==.75f&&g::renderScale(640,360,0,0)==1.f,"output ratio");
    constexpr std::array bases{1.f,5.f,10.f,25.f,50.f,100.f,250.f,500.f,1000.f,2500.f,5000.f};
    for(float base:bases){
        const auto min=g::lod(base,.001f);check(min.fine==base&&min.blend==0.f,"selected minimum is respected");
        float prev=0;
        for(int i=0;i<1000;++i){const float fp=std::pow(10.f,-3.f+i*.007f);const auto l=g::lod(base,fp);
            check(l.fine>=base&&l.coarse>=l.fine&&l.blend>=0&&l.blend<=1,"finite ordered LOD");
            const float effective=std::exp(std::log(l.fine)*(1-l.blend)+std::log(l.coarse)*l.blend);
            check(effective+1e-4f*effective>=prev,"monotonic effective LOD");prev=effective;
            if(fp*24>=base)check(l.fine<=fp*24*1.001f&&l.coarse>=fp*24*.999f,"target interval bracketed");
        }
        for(float boundary:{2.f,5.f,10.f}){const float fp=base*boundary/24;
            auto a=g::lod(base,fp*(1-1e-4f)),b=g::lod(base,fp*(1+1e-4f));
            check(std::abs(a.coarse-b.fine)<.01f*base&&a.blend>.999f&&b.blend<.001f,"continuous boundary");
        }
    }
    // Integrated one-pixel line energy independent of subpixel phase, including render scaling.
    for(float scale:{.5f,.75f,1.f})for(float phase:{0.f,.1f,.25f,.5f,.9f}){float sum=0;for(int i=-3;i<=3;++i)sum+=g::coverage(std::abs(i-phase),scale);check(std::abs(sum-scale)<1e-6f,"pixel coverage energy");}
    std::cout<<"PASS grid policy: ABI, display scale, LOD boundaries, line energy\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
