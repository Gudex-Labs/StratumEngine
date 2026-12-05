#include "image_policy.hpp"
#include <iostream>
using namespace stratum::vkpreview;
void check(bool b,const char* text){if(!b)throw std::runtime_error(text);}
int main(){try{
    std::vector<uint8_t> base(2*2*2*4,255);
    for(size_t i=0;i<4;++i)for(size_t c=0;c<3;++c)base[i*4+c]=i<2?0:255;
    for(size_t i=4;i<8;++i){base[i*4]=64;base[i*4+1]=128;base[i*4+2]=192;base[i*4+3]=80;}
    auto m=mipChain(base,2,2);check(m.levels.size()==2&&m.levels[1].offset==32&&m.pixels.size()==40,"mip layout");
    check(m.pixels[32]==188&&m.pixels[33]==188&&m.pixels[34]==188&&m.pixels[35]==255,"sRGB average must be linear, not 128");
    check(m.pixels[36]==64&&m.pixels[37]==128&&m.pixels[38]==192&&m.pixels[39]==80,"layer/alpha isolation");
    auto big=mipChain(std::vector<uint8_t>(256*256*6*4,255),256,6);check(big.levels.size()==9&&big.levels.back().side==1&&big.pixels.size()==6*4*87381,"six-layer complete chain");
    check(std::all_of(big.pixels.begin(),big.pixels.end(),[](auto x){return x==255;}),"constant white");
    check(shoulder(.3f)==.3f&&shoulder(2.f)>shoulder(1.f)&&shoulder(2.f)<1.f,"highlight shoulder");
    bool rejected=false;try{(void)mipChain(base,3,2);}catch(const std::invalid_argument&){rejected=true;}check(rejected,"invalid source rejected");
    std::cout<<"PASS Vulkan image policy: linear-light mips, layer isolation, full chain, highlight shoulder\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
