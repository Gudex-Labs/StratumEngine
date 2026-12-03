#pragma once

#include <json.hpp>
#include <filesystem>
#include <map>

namespace stratum::assets {
using Json=nlohmann::json;
namespace fs=std::filesystem;
class Registry {
public:
    Json request(std::string_view command,const Json& args);
private:
    struct Record {std::string id;bool folder{};};
    fs::path root_,content_,maps_;
    std::string project_;
    uint32_t next_=1;
    std::map<std::string,Record> records_;
    void bind(const Json&);
    void flush() const;
    Json scan();
    Json resolve(const Json&) const;
    Json operation(std::string_view command,const Json&);
};
}
