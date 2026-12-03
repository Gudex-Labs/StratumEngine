#include "assets.hpp"
#include <Windows.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <set>
#include <stdexcept>

namespace stratum::assets {
namespace {
constexpr size_t capacity=6000;
constexpr size_t maxMetadata=1024*1024;
constexpr auto registry_name=L".stratum-assets.json";
constexpr auto trash_name=L".stratum-trash";

void need(bool ok,const char* message) {
    if(!ok)throw std::invalid_argument(message);
}
[[noreturn]] void win_error(const char* message) {
    throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),message);
}
std::string utf8(const fs::path& p) {
    const auto text=p.generic_u8string();
    return {reinterpret_cast<const char*>(text.data()),text.size()};
}
fs::path wide(std::string_view text) {
    need(text.find('\0')==text.npos,"Path includes NUL");
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()),text.size()));
}
std::string lower(std::string text) {
    for(auto& c:text)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
    return text;
}
void valid_name(std::string_view name) {
    need(!name.empty()&&name.size()<=128&&name.front()!='.'&&name.back()!=' '&&name.back()!='.'&&
        name.find_first_of("/\\:*?\"<>|")==name.npos&&
        std::ranges::none_of(name,[](unsigned char c){return c<32||c==127;}),"Invalid asset path component");
    const auto first=lower(std::string(name.substr(0,name.find('.'))));
    need(first!="con"&&first!="prn"&&first!="aux"&&first!="nul"&&first!="conin$"&&first!="conout$"&&
        !((first.starts_with("com")||first.starts_with("lpt"))&&
          ((first.size()==4&&first.back()>='0'&&first.back()<='9')||
           first.substr(3)=="¹"||first.substr(3)=="²"||first.substr(3)=="³")),"Reserved Windows asset name");
}
fs::path relative(std::string_view value) {
    need(value.size()<=512,"Asset path too long");
    if(value.empty())return {};
    fs::path result;
    for(;;) {
        const auto slash=value.find('/');
        const auto part=value.substr(0,slash);
        valid_name(part);
        result/=wide(part);
        if(slash==value.npos)break;
        value.remove_prefix(slash+1);
    }
    return result;
}
DWORD attributes(const fs::path& p) {
    const DWORD attrs=GetFileAttributesW(p.c_str());
    if(attrs!=INVALID_FILE_ATTRIBUTES)need(!(attrs&FILE_ATTRIBUTE_REPARSE_POINT),"Reparse points are outside the asset policy");
    else {
        const auto error=GetLastError();
        if(error!=ERROR_FILE_NOT_FOUND&&error!=ERROR_PATH_NOT_FOUND)win_error("Check asset attributes");
    }
    return attrs;
}
class Guard {
public:
    ~Guard(){for(const auto handle:paths_)CloseHandle(handle);}
    void directory(const fs::path& p) {
        const HANDLE h=CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(h==INVALID_HANDLE_VALUE)win_error("Open asset directory");
        FILE_ATTRIBUTE_TAG_INFO info{};
        if(!GetFileInformationByHandleEx(h,FileAttributeTagInfo,&info,sizeof(info))||
           !(info.FileAttributes&FILE_ATTRIBUTE_DIRECTORY)||(info.FileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)){
            CloseHandle(h);throw std::invalid_argument("Expected regular asset directory");
        }
        try{paths_.push_back(h);}catch(...){CloseHandle(h);throw;}
    }
    void chain(const fs::path& p) {
        auto current=p.root_path();
        need(!current.empty(),"Asset root must be absolute");
        for(const auto& part:p.relative_path()){current/=part;directory(current);}
    }
private:
    std::vector<HANDLE> paths_;
};
Json read_metadata(const fs::path& p,size_t max) {
    const auto attrs=attributes(p);
    need(attrs!=INVALID_FILE_ATTRIBUTES&&!(attrs&FILE_ATTRIBUTE_DIRECTORY),"Expected regular asset metadata");
    const auto size=fs::file_size(p);
    need(size<=max,"Asset metadata exceeds limit");
    std::ifstream file(p,std::ios::binary);
    std::string input(static_cast<size_t>(size),'\0');
    if(!file.read(input.data(),static_cast<std::streamsize>(input.size())))throw std::runtime_error("Cannot read asset metadata");
    return Json::parse(input);
}
std::wstring temporary_name() {
    static uint64_t counter{};
    return L".stratum-"+std::to_wstring(GetCurrentProcessId())+L"-"+
        std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++counter);
}
void write_metadata(const fs::path& target,const Json& data,bool replace) {
    const auto temp=target.parent_path()/temporary_name();
    const auto output=data.dump();
    need(output.size()<=maxMetadata,"Asset registry exceeds limit");
    HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)win_error("Create asset metadata temporary file");
    DWORD count{};
    const bool wrote=WriteFile(file,output.data(),static_cast<DWORD>(output.size()),&count,nullptr)&&
        count==output.size()&&FlushFileBuffers(file);
    DWORD error=wrote?ERROR_SUCCESS:GetLastError();
    CloseHandle(file);
    if(wrote) {
        const auto flags=MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0);
        if(MoveFileExW(temp.c_str(),target.c_str(),flags))return;
        error=GetLastError();
    }
    DeleteFileW(temp.c_str());
    SetLastError(error);
    win_error("Publish asset metadata");
}
bool reserved(const fs::path& name) {
    return utf8(name).starts_with('.');
}
std::string kind(const fs::path& p,bool folder) {
    if(folder)return "folder";
    const auto ext=lower(utf8(p.extension()));
    if(ext==".stratumscene")return "level";
    if(ext==".stratumprimitive")return "primitive";
    if(ext==".stratumbrush")return "brush";
    if(ext==".vert"||ext==".frag")return "shader";
    return "file";
}
std::string shape(const fs::path& p) {
    const auto data=read_metadata(p,4096);
    need(data.at("format")=="StratumPrimitive"&&data.at("version")==1,"Invalid primitive asset format");
    const auto primitive=data.at("primitive").get<std::string>();
    need(primitive=="cube"||primitive=="sphere"||primitive=="plane","Unknown primitive asset shape");
    return primitive;
}
Json brush_asset(const fs::path& p) {
    const auto obj=read_metadata(p,16384);
    need(obj.at("format")=="StratumBrush"&&obj.at("version")==1&&obj.at("brush").is_object(),"Invalid Brush asset");
    return obj.at("brush");
}
Json engine() {
    Json output=Json::array();
    for(const auto* primitive:{"cube","sphere","plane"})
        output.push_back({{"id",std::string("engine:")+primitive},{"root","engine"},{"path",std::string("Primitives/")+primitive},
            {"name",primitive},{"kind","primitive"},{"primitive",primitive},{"stamp","1"}});
    for(const auto* shader:{"scene.vert","scene.frag","present.vert","present.frag"})
        output.push_back({{"id",std::string("engine:")+shader},{"root","engine"},{"path",std::string("Shaders/")+shader},
            {"name",shader},{"kind","shader"},{"stamp","1"}});
    return output;
}
}

void Registry::bind(const Json& args) {
    auto path=wide(args.at("root").get<std::string>());
    need(path.is_absolute()&&path.lexically_normal()==path,"Expected canonical project root");
    Guard guard;
    guard.chain(path);
    const auto identity=args.at("project").get<std::string>();
    need(identity.size()==36&&std::ranges::all_of(identity,[](char c){return c=='-'||(c>='0'&&c<='9')||(c>='a'&&c<='f');}),"Invalid project ID");
    need(root_.empty()||(root_==path&&project_==identity),"Bridge is bound to another project");
    auto content=path/L"Content";
    auto maps=path/L"Maps";
    fs::create_directory(content);
    fs::create_directory(maps);
    guard.directory(content);
    guard.directory(maps);
    std::map<std::string,Record> records;
    uint32_t next=1;
    const auto file=content/registry_name;
    if(attributes(file)!=INVALID_FILE_ATTRIBUTES) {
        const auto data=read_metadata(file,maxMetadata);
        need(data.at("version")==1&&data.at("project")==identity,"Unsupported or foreign asset registry");
        next=data.at("next").get<uint32_t>();
        need(next&&next<=100000000,"Invalid asset sequence");
        const auto& items=data.at("entries");
        need(items.is_object()&&items.size()<=capacity,"Registry capacity exceeded");
        std::set<std::string> ids;
        for(const auto& [name,item]:items.items()) {
            need(!name.empty(),"Empty registered asset path");
            (void)relative(name);
            const auto id=item.at("id").get<std::string>();
            need(id.starts_with(identity+":")&&id.size()<=48&&ids.insert(id).second,"Invalid or duplicate asset ID");
            records.emplace(name,Record{id,item.at("folder").get<bool>()});
        }
    }
    root_=std::move(path);
    content_=std::move(content);
    maps_=std::move(maps);
    project_=identity;
    next_=next;
    records_=std::move(records);
}
void Registry::flush() const {
    Json data=Json::object();
    for(const auto& [name,record]:records_) data[name]={{"id",record.id},{"folder",record.folder}};
    Guard guard;
    guard.chain(content_);
    const auto p=content_/registry_name;
    (void)attributes(p);
    write_metadata(p,{{"version",1},{"project",project_},{"next",next_},{"entries",std::move(data)}},true);
}
Json Registry::scan() {
    Guard guard;
    guard.chain(content_);
    guard.directory(maps_);
    Json listing=engine();
    bool changed=false;
    std::set<std::string> present;
    for(auto it=fs::recursive_directory_iterator(content_);it!=fs::recursive_directory_iterator();++it) {
        const auto& p=it->path();
        const auto attrs=GetFileAttributesW(p.c_str());
        if(reserved(p.filename())||attrs==INVALID_FILE_ATTRIBUTES||(attrs&FILE_ATTRIBUTE_REPARSE_POINT)) {
            it.disable_recursion_pending();
            continue;
        }
        const auto name=utf8(p.lexically_relative(content_));
        try{(void)relative(name);}catch(const std::invalid_argument&){it.disable_recursion_pending();continue;}
        const bool folder=(attrs&FILE_ATTRIBUTE_DIRECTORY)!=0;
        present.insert(name);
        auto registered=records_.find(name);
        if(registered==records_.end()) {
            need(records_.size()<capacity&&next_<100000000,"Project asset registry capacity reached");
            registered=records_.emplace(name,Record{project_+":"+std::to_string(next_++),folder}).first;
            changed=true;
        }
        if(registered->second.folder!=folder){registered->second.folder=folder;changed=true;}
        auto obj=Json{{"id",registered->second.id},{"root","project"},{"path",name},{"name",utf8(p.filename())},
                      {"kind",kind(p,folder)},{"stamp",std::to_string(fs::last_write_time(p).time_since_epoch().count())}};
        if(!folder)obj["bytes"]=fs::file_size(p);
        if(obj.at("kind")=="primitive"){
            try{obj["primitive"]=shape(p);}catch(const std::exception& e){obj["error"]=e.what();}
        }
        if(obj.at("kind")=="brush"){
            try{(void)brush_asset(p);}catch(const std::exception& e){obj["error"]=e.what();}
        }
        listing.push_back(std::move(obj));
    }
    for(const auto& [name,r]:records_)if(!present.contains(name)){
        listing.push_back({{"id",r.id},{"root","project"},{"path",name},{"name",utf8(relative(name).filename())},
                          {"kind",kind(relative(name),r.folder)},{"missing",true}});
    }
    for(const auto& entry:fs::directory_iterator(maps_)) {
        const auto p=entry.path();
        const auto attrs=GetFileAttributesW(p.c_str());
        if(attrs==INVALID_FILE_ATTRIBUTES||(attrs&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))||
           kind(p,false)!="level"||reserved(p.filename()))continue;
        need(listing.size()<capacity+100,"Asset list capacity reached");
        const auto file=utf8(p.filename());
        listing.push_back({{"id","level:"+file},{"root","maps"},{"path",file},{"name",file},{"kind","level"}});
    }
    if(changed)flush();
    return listing;
}
Json Registry::resolve(const Json& args) const {
    const auto id=args.at("id").get<std::string>();
    const auto builtin=engine();
    for(const auto& item:builtin)if(item.at("id")==id)return item;
    if(id.starts_with("level:")) {
        const auto file=relative(std::string_view(id).substr(6));
        need(file==file.filename()&&kind(file,false)=="level","Invalid level asset ID");
        Guard guard;
        guard.chain(maps_);
        const auto p=maps_/file;
        const auto attrs=attributes(p);
        need(attrs!=INVALID_FILE_ATTRIBUTES&&!(attrs&FILE_ATTRIBUTE_DIRECTORY),"Level asset missing");
        return {{"id",id},{"kind","level"},{"absolute",utf8(p)}};
    }
    const auto found=std::ranges::find_if(records_,[&](const auto& pair){return pair.second.id==id;});
    need(found!=records_.end(),"Unknown asset ID");
    const auto p=content_/relative(found->first);
    Guard guard;
    guard.chain(p.parent_path());
    const auto attrs=attributes(p);
    need(attrs!=INVALID_FILE_ATTRIBUTES,"Asset missing");
    const auto type=kind(p,(attrs&FILE_ATTRIBUTE_DIRECTORY)!=0);
    auto result=Json{{"id",id},{"kind",type},{"absolute",utf8(p)}};
    if(type=="primitive")result["primitive"]=shape(p);
    if(type=="brush")result["brush"]=brush_asset(p);
    return result;
}
Json Registry::operation(std::string_view command,const Json& args) {
    const auto name=args.value("name",std::string{});
    if(command=="mkdir"||command=="primitive"||command=="brush") {
        valid_name(name);
        auto folder=content_/relative(args.value("folder",std::string{}));
        Guard guard;
        guard.chain(folder);
        if(command=="mkdir")need(fs::create_directory(folder/wide(name)),"Folder already exists");
        else if(command=="brush"){
            const auto p=folder/wide(name+".stratumbrush");
            const auto shape=args.at("primitive").get<std::string>();
            need(shape=="box"||shape=="wedge"||shape=="sphere"||shape=="cone"||shape=="cylinder"||shape=="staircase",
                 "Unknown Brush asset primitive");
            const Json brush={{"primitive",shape},{"size",{100,100,100}},{"segments",12},{"operation","add"},{"order",0},
                              {"group","Geometry"},{"edits",Json::array()}};
            write_metadata(p,{{"format","StratumBrush"},{"version",1},{"brush",brush}},false);
        }
        else {
            const auto p=folder/wide(name+".stratumprimitive");
            const auto shape=args.at("primitive").get<std::string>();
            need(shape=="cube"||shape=="sphere"||shape=="plane","Unknown built-in primitive");
            write_metadata(p,{{"format","StratumPrimitive"},{"version",1},{"primitive",shape}},false);
        }
        return scan();
    }
    const auto sourceName=args.at("path").get<std::string>();
    need(!sourceName.empty(),"Cannot modify Content root");
    const auto src=content_/relative(sourceName);
    Guard guard;
    guard.chain(src.parent_path());
    const auto attrs=attributes(src);
    need(attrs!=INVALID_FILE_ATTRIBUTES,"Asset missing");
    const bool folder=(attrs&FILE_ATTRIBUTE_DIRECTORY)!=0;
    fs::path dst;
    if(command=="rename") {
        valid_name(name);
        dst=src.parent_path()/wide(name);
    }else if(command=="move"||command=="copy") {
        dst=content_/relative(args.at("folder").get<std::string>())/src.filename();
    }else if(command=="trash"){
        const auto trash=content_/trash_name;
        fs::create_directory(trash);
        dst=trash/temporary_name();
    }else throw std::invalid_argument("Unknown asset operation");
    const auto destName=utf8(dst.lexically_relative(content_));
    need(lower(destName)!=lower(sourceName)&&!lower(destName).starts_with(lower(sourceName)+"/"),"The destination is inside the source");
    guard.chain(dst.parent_path());
    need(attributes(dst)==INVALID_FILE_ATTRIBUTES,"Destination already exists");
    if(command=="copy") {
        if(folder) {
            const auto staged=dst.parent_path()/temporary_name();
            fs::create_directory(staged);
            try {
                Guard sourceGuard;sourceGuard.chain(src);
                size_t count=0;
                for(const auto& entry:fs::recursive_directory_iterator(src)) {
                    need(++count<=capacity,"Folder copy exceeds capacity");
                    const auto p=entry.path();
                    if(reserved(p.filename()))throw std::invalid_argument("Hidden source entry blocks folder copy");
                    const auto state=attributes(p);
                    need(state!=INVALID_FILE_ATTRIBUTES,"Source changed during copy");
                    const auto to=staged/p.lexically_relative(src);
                    if(state&FILE_ATTRIBUTE_DIRECTORY) fs::create_directory(to);
                    else if(!CopyFileW(p.c_str(),to.c_str(),TRUE))win_error("Copy asset");
                }
                if(!MoveFileExW(staged.c_str(),dst.c_str(),MOVEFILE_WRITE_THROUGH))win_error("Publish copied folder");
            }catch(...) {std::error_code ignored;fs::remove_all(staged,ignored);throw;}
        }else if(!CopyFileW(src.c_str(),dst.c_str(),TRUE))win_error("Copy asset");
        return scan();
    }
    if(!MoveFileExW(src.c_str(),dst.c_str(),MOVEFILE_WRITE_THROUGH))win_error("Move asset");
    if(command!="trash") {
        const auto previous=records_;
        try {
            for(const auto& [file,record]:previous)if(file==sourceName||file.starts_with(sourceName+"/")) {
                records_.erase(file);
                records_.insert_or_assign(destName+file.substr(sourceName.size()),record);
            }
            flush();
        }catch(...) {
            records_=previous;
            MoveFileExW(dst.c_str(),src.c_str(),MOVEFILE_WRITE_THROUGH);
            throw;
        }
    }
    return scan();
}
Json Registry::request(std::string_view command,const Json& args) {
    need(args.is_object(),"Expected asset arguments");
    if(command=="bind") {bind(args);return scan();}
    need(!root_.empty(),"No project asset registry open");
    if(command=="list")return scan();
    if(command=="resolve")return resolve(args);
    return operation(command,args);
}
}
