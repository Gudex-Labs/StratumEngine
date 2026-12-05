#pragma once
#include <string_view>
#include <cstddef>
namespace stratum::materials {
// Registry IDs only, never filesystem paths. Empty means no imported albedo.
inline bool valid_texture_id(std::string_view id) noexcept {
    if(id.empty())return true;
    if(id.size()<38||id.size()>45||id[36]!=':')return false;
    for(std::size_t i=0;i<36;++i){const auto c=id[i];
        if(i==8||i==13||i==18||i==23){if(c!='-')return false;}
        else if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    }
    if(id[37]<'1'||id[37]>'9')return false;
    for(std::size_t i=38;i<id.size();++i)if(id[i]<'0'||id[i]>'9')return false;
    return true;
}
}
