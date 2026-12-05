#include "image_policy.hpp"
#include <iostream>
#include <stdexcept>

using namespace stratum::vkpreview;
void check(bool condition,const char* message){
    if(!condition)throw std::runtime_error(message);
}
int main(){try{
    check(mipLevels(1,1)==1,"single texel has a base level");
    check(mipLevels(517,213)==10,"non-square mip count follows the largest side");
    check(mipSide(517,1)==258&&mipSide(213,1)==106,"each dimension is halved independently");
    check(mipSide(517,8)==2&&mipSide(213,8)==1&&mipSide(517,9)==1,"mips end at 1 x 1");
    check(mipLevels(3,1)==2&&mipSide(1,1)==1,"one-pixel side remains valid");
    std::cout<<"PASS mip extents for rectangular and odd-sized images\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
