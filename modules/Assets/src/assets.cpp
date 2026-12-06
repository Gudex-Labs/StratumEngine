#include <stratum/material_asset.hpp>
#include "assets.hpp"
#include "texture_import.hpp"
#include <Windows.h>

#include <algorithm>
#include <array>
#include <memory>
#include <set>
#include <stdexcept>

namespace stratum::assets {
namespace {
constexpr size_t capacity=6000;
constexpr size_t maxMetadata=1024*1024;
constexpr auto registry_name=L".stratum-assets.json";
constexpr auto trash_name=L".stratum-trash";

Json texture_metadata(const TextureInfo& info){
    const auto& s=info.settings;const auto [w,h]=limited_extent(info.width,info.height,s.max_size);
    return {{"width",info.width},{"height",info.height},{"format",info.format},
        {"gpuWidth",w},{"gpuHeight",h},{"mipLevels",mip_count(w,h,s.mipmaps!=0)},
        {"estimatedBytes",texture_storage(w,h,info.format==STRATUM_TEXTURE_LINEAR_RGBA16F?8:4,s.mipmaps!=0)},
        {"settings",{{"mipmaps",s.mipmaps},{"filter",s.filter},{"addressU",s.address_u},{"addressV",s.address_v},{"maxSize",s.max_size},{"flipGreen",s.flip_green},{"anisotropy",s.anisotropy}}}};
}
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
StratumTextureSettings parse_settings(const Json& j){
    need(j.is_object()&&j.size()==7,"Expected seven texture settings");
    const auto read=[&](const char* k){const auto& v=j.at(k);need(v.is_number_unsigned()||v.is_number_integer(),"Expected integer texture setting");const auto n=v.get<int64_t>();need(n>=0&&n<=8192,"Texture setting out of range");return static_cast<uint32_t>(n);};
    const StratumTextureSettings s{read("mipmaps"),read("filter"),read("addressU"),read("addressV"),read("maxSize"),read("flipGreen"),read("anisotropy")};
    need(valid_settings(s),"Invalid texture settings");return s;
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
std::string read_asset_text(const fs::path& p,size_t max) {
    const HANDLE handle=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                   FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(handle==INVALID_HANDLE_VALUE)win_error("Open asset metadata");
    const auto close=[](void* file){CloseHandle(file);};
    const std::unique_ptr<void,decltype(close)> file(handle,close);
    FILE_ATTRIBUTE_TAG_INFO attributes{};
    need(GetFileInformationByHandleEx(file.get(),FileAttributeTagInfo,&attributes,sizeof(attributes))&&
        !(attributes.FileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)),"Expected regular asset metadata");
    LARGE_INTEGER size{};
    if(!GetFileSizeEx(file.get(),&size))win_error("Read asset metadata size");
    need(size.QuadPart>=0&&static_cast<uint64_t>(size.QuadPart)<=max,"Asset metadata exceeds limit");
    std::string input(static_cast<size_t>(size.QuadPart),'\0');
    DWORD read{};
    need(ReadFile(file.get(),input.data(),static_cast<DWORD>(input.size()),&read,nullptr)&&read==input.size(),"Cannot read asset metadata");
    return input;
}
Json read_metadata(const fs::path& p,size_t max) {
    return Json::parse(read_asset_text(p,max));
}
std::wstring temporary_name() {
    static uint64_t counter{};
    return L".stratum-"+std::to_wstring(GetCurrentProcessId())+L"-"+
        std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++counter);
}
void write_asset_text(const fs::path& target,std::string_view output,bool replace) {
    const auto temp=target.parent_path()/temporary_name();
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
void write_metadata(const fs::path& target,const Json& data,bool replace) {
    write_asset_text(target,data.dump(),replace);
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
    if(ext==".stratummaterial")return "material";
    if(ext==".stratumtexture")return "texture";
    if(ext==".mtlx")return "materialx";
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
    for(const auto* shader:{"scene.vert","scene.frag","present.vert","present.frag","grid.vert","grid.frag"})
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
Json Registry::scan(bool refreshTextures,bool refreshMaterials) {
    Guard guard;
    guard.chain(content_);
    guard.directory(maps_);
    Json listing=engine();
    bool changed=false;
    std::set<std::string> present;
    AssetStamps textures,materials;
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
        const auto stamp=fs::last_write_time(p);
        const auto bytes=folder?uintmax_t{}:fs::file_size(p);
        auto obj=Json{{"id",registered->second.id},{"root","project"},{"path",name},{"name",utf8(p.filename())},
                      {"kind",kind(p,folder)},{"stamp",std::to_string(stamp.time_since_epoch().count())}};
        if(!folder)obj["bytes"]=bytes;
        if(obj.at("kind")=="primitive"){
            try{obj["primitive"]=shape(p);}catch(const std::exception& e){obj["error"]=e.what();}
        }
        if(obj.at("kind")=="brush"){
            try{(void)brush_asset(p);}catch(const std::exception& e){obj["error"]=e.what();}
        }
        if(obj.at("kind")=="texture"){
            textures.emplace(registered->second.id,std::pair{stamp,bytes});
            try{
                const auto info=read_texture_info(p);
                obj["texture"]=texture_metadata(info);
            }catch(const std::exception& e){obj["error"]=e.what();}
        }
        if(obj.at("kind")=="materialx"){
            materials.emplace(registered->second.id,std::pair{stamp,bytes});
            if(bytes>materials::mxasset::max_document_bytes)obj["error"]="MaterialX document exceeds authoring size limit";
        }
        if(obj.at("kind")=="material"){
            materials.emplace(registered->second.id,std::pair{stamp,bytes});
            try{const auto data=read_metadata(p,16384);obj["material"]=materials::read_legacy_descriptor(data);if(data.contains("graph"))obj["legacyGraphRetired"]=true;}catch(const std::exception& e){obj["error"]=e.what();}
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
    if(refreshTextures||textureStamps_!=textures){
        ++textureRevision_;
        textureStamps_=std::move(textures);
        textureCache_.clear();
        textureCacheBytes_=0;
    }
    if(refreshMaterials||materialStamps_!=materials){
        ++materialRevision_;
        materialStamps_=std::move(materials);
    }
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
    if(type=="texture"){
        const auto info=read_texture_info(p);
        result["texture"]=texture_metadata(info);
    }
    if(type=="material"){const auto data=read_metadata(p,16384);result["material"]=materials::read_legacy_descriptor(data);if(data.contains("graph"))result["legacyGraphRetired"]=true;}
    return result;
}
Json Registry::operation(std::string_view command,const Json& args) {
    const auto name=args.value("name",std::string{});
    if(command=="updateTextureSettings"){
        const auto current=resolve({{"id",args.at("id")}});need(current.at("kind")=="texture","Expected texture asset");
        const auto target=wide(current.at("absolute").get<std::string>());Guard guard;guard.chain(target.parent_path());
        auto image=read_texture(target);image.info.settings=parse_settings(args.at("settings"));
        if(args.contains("format")){
            const auto& format=args.at("format");need(format.is_number_integer(),"Expected integer format");const auto value=format.get<int64_t>();
            need(value==image.info.format||(image.info.format!=STRATUM_TEXTURE_LINEAR_RGBA16F&&(value==STRATUM_TEXTURE_SRGBA8||value==STRATUM_TEXTURE_LINEAR_RGBA8)),"HDR must remain linear float");
            image.info.format=static_cast<uint32_t>(value);
        }
        const auto header=texture_settings_header(image.info);
        const auto temp=target.parent_path()/temporary_name();
        const HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)win_error("Create texture settings temporary file");
        const auto size=static_cast<DWORD>(image.pixels.size());DWORD n{};
        const bool ok=WriteFile(file,header.data(),static_cast<DWORD>(header.size()),&n,nullptr)&&n==header.size()&&WriteFile(file,image.pixels.data(),size,&n,nullptr)&&n==size&&FlushFileBuffers(file);
        const DWORD error=ok?ERROR_SUCCESS:GetLastError();CloseHandle(file);
        if(!ok){DeleteFileW(temp.c_str());SetLastError(error);win_error("Write texture settings");}
        if(!MoveFileExW(temp.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH|MOVEFILE_REPLACE_EXISTING)){const auto e=GetLastError();DeleteFileW(temp.c_str());SetLastError(e);win_error("Publish texture settings");}
        return scan(true);
    }
    if(command=="importTexture"||command=="reimportTexture"){
        // Source is chosen by the trusted main-process file dialog. Never a scene path.
        const auto source=wide(args.at("source").get<std::string>());
        need(source.is_absolute()&&source.lexically_normal()==source,"Expected absolute texture source");
        Guard guard;guard.chain(source.parent_path());
        const auto a=attributes(source);need(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_DIRECTORY),"Expected image file");
        const bool reimport=command=="reimportTexture";
        bool linear=args.value("linear",false);
        fs::path target;
        auto settings=default_texture_settings;
        if(reimport){
            const auto current=resolve({{"id",args.at("id")}});
            need(current.at("kind")=="texture","Expected texture asset");
            target=wide(current.at("absolute").get<std::string>());
            settings=read_texture_info(target).settings;
            linear=args.value("linear",current.at("texture").at("format")!=STRATUM_TEXTURE_SRGBA8);
        }else{
            const auto stem=utf8(source.stem());valid_name(stem);
            target=content_/relative(args.value("folder",std::string{}))/wide(stem+".stratumtexture");
        }
        guard.chain(target.parent_path());
        auto image=decode_texture(source,linear);
        const bool hdri=!reimport&&args.value("hdri",false);
        if(hdri)need(image.info.format==STRATUM_TEXTURE_LINEAR_RGBA16F&&image.info.width==2u*image.info.height,
                     "Choose a 2:1 latitude-longitude HDR image");
        image.info.settings=settings;
        // Preserve authoring settings on reimport; keep the v2 format for default imports.
        std::vector<uint8_t> header;
        if(settings_words(settings)==settings_words(default_texture_settings)){auto h=texture_header(image.info);header.assign(h.begin(),h.end());}
        else header=texture_settings_header(image.info);
        const auto temp=target.parent_path()/temporary_name();
        const HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)win_error("Create texture temporary file");
        const auto size=static_cast<DWORD>(image.pixels.size());
        DWORD n{};const bool ok=WriteFile(file,header.data(),static_cast<DWORD>(header.size()),&n,nullptr)&&n==header.size()&&
            WriteFile(file,image.pixels.data(),size,&n,nullptr)&&n==size&&FlushFileBuffers(file);
        const DWORD error=ok?ERROR_SUCCESS:GetLastError();CloseHandle(file);
        if(!ok){DeleteFileW(temp.c_str());SetLastError(error);win_error("Write texture");}
        const auto flags=MOVEFILE_WRITE_THROUGH|(reimport?MOVEFILE_REPLACE_EXISTING:0);
        if(!MoveFileExW(temp.c_str(),target.c_str(),flags)){const auto e=GetLastError();DeleteFileW(temp.c_str());SetLastError(e);win_error("Publish texture (asset may already exist)");}
        auto items=scan(true);
        if(!hdri)return items;
        const auto resource=records_.find(utf8(target.lexically_relative(content_)));
        need(resource!=records_.end(),"Imported HDRI was not registered");
        return {{"id",resource->second.id},{"items",std::move(items)}};
    }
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
        if(!folder&&kind(src,false)=="materialx")need(kind(dst,false)=="materialx","MaterialX assets must retain .mtlx extension");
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
    if(!folder&&kind(src,false)=="materialx"&&command!="trash")need(std::ranges::none_of(records_,[&](const auto& entry){return lower(entry.first)==lower(destName);}),"Destination is a reserved asset identity");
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
StratumResult Registry::texture(const char* raw,StratumTextureReply cb,void* user){
    if(!cb)return STRATUM_INVALID;
    struct Reply {StratumTextureReply callback; void* user;} reply{cb,user};
    return image(raw,[](void* context,const StratumTextureImage* image)->StratumResult{
        auto& out=*static_cast<Reply*>(context);
        const auto pixels=legacy_albedo({image->width,image->height,image->format},{image->pixels,image->byte_count});
        return out.callback(out.user,pixels.data(),static_cast<uint32_t>(pixels.size()));
    },&reply);
}
StratumResult Registry::image(const char* raw,StratumTextureImageReply cb,void* user,uint32_t version){
    if(!raw||!cb)return STRATUM_INVALID;
    const std::string id(raw);
    if(!materials::valid_texture_id(id)||id.empty()||!id.starts_with(project_+":"))return STRATUM_NOT_FOUND;
    try{
        const auto send=[&](const TextureImage& image){
            const StratumTextureImage view{image.info.width,image.info.height,image.info.format,
                                           static_cast<uint32_t>(image.pixels.size()),image.pixels.data()};
            return cb(user,&view);
        };
        const auto key=std::pair{id,version};
        auto it=textureCache_.find(key);
        if(it==textureCache_.end()){
            const auto asset=resolve({{"id",id}});if(asset.at("kind")!="texture")return STRATUM_NOT_FOUND;
            const auto file=wide(asset.at("absolute").get<std::string>());Guard guard;guard.chain(file.parent_path());
            const auto a=attributes(file);need(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_DIRECTORY),"Missing texture");
            auto image=read_texture(file);
            if(version==STRATUM_TEXTURE_HDRI_VERSION){
                if(image.info.format!=STRATUM_TEXTURE_LINEAR_RGBA16F)return STRATUM_INVALID;
            }else{
                if(version==STRATUM_TEXTURE_DATA_VERSION&&image.info.format==STRATUM_TEXTURE_SRGBA8)
                    image.info.format=STRATUM_TEXTURE_LINEAR_RGBA8;
                image=prepare_texture(std::move(image));
            }
            constexpr size_t budget=64u*1024*1024;
            const auto bytes=image.pixels.size();
            if(bytes>budget)return send(image);
            while(textureCache_.size()>=32||textureCacheBytes_+bytes>budget){
                textureCacheBytes_-=textureCache_.begin()->second.pixels.size();
                textureCache_.erase(textureCache_.begin());
            }
            it=textureCache_.emplace(key,std::move(image)).first;
            textureCacheBytes_+=bytes;
        }
        return send(it->second);
    }catch(const std::exception&){return STRATUM_NOT_FOUND;}
}
StratumResult Registry::texture_settings(const char* raw,StratumTextureSettings* out){
    if(!raw||!out)return STRATUM_INVALID;
    try{const auto a=resolve({{"id",raw}});if(a.at("kind")!="texture")return STRATUM_NOT_FOUND;
        *out=read_texture_info(wide(a.at("absolute").get<std::string>())).settings;return STRATUM_OK;
    }catch(const std::exception&){return STRATUM_NOT_FOUND;}
}
materials::mxasset::Library& Registry::materialx(){
    if(!materialx_){
        // The library root is the packaged, executable-relative directory, never a project or IPC path.
        std::wstring path(32768,L'\0');
        const DWORD length=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
        need(length&&length<path.size(),"Cannot locate MaterialX runtime directory");
        path.resize(length);
        auto root=fs::path(path).parent_path()/L"materialx";
        materialx_=std::make_unique<materials::mxasset::Library>(root);
    }
    return *materialx_;
}
void Registry::check_materialx_textures(const Json& inspected) const {
    for(const auto& ref:inspected.at("textures")){
        const auto id=ref.get<std::string>();
        need(id.starts_with(project_+":"),"MaterialX texture belongs to another project");
        const auto resource=resolve({{"id",id}});
        need(resource.at("kind")=="texture","MaterialX filename must reference a texture asset");
    }
}
Json Registry::materialx_request(std::string_view command,const Json& args){
    if(command=="materialxCatalog")return materialx().catalog(args.value("offset",0u),args.value("count",16u));
    if(command=="createMaterialX"){
        need(args.contains("folder")&&args.size()==1u+args.contains("baseColorTexture"),
            "Expected MaterialX destination folder and optional base color texture");
        const auto textureId=args.value("baseColorTexture",std::string{});
        if(args.contains("baseColorTexture")){
            need(textureId.starts_with(project_+":"),"Base color texture belongs to another project");
            need(resolve({{"id",textureId}}).at("kind")=="texture","Base color must reference a texture asset");
        }
        auto folder=content_/relative(args.at("folder").get<std::string>());
        Guard guard;guard.chain(folder);
        need(records_.size()<capacity,"Project asset registry capacity reached");
        fs::path target;
        std::string relativeName;
        for(unsigned i=0;i<capacity;++i){
            auto name=std::string("NewMaterial")+(i?"_"+std::to_string(i):std::string{})+".mtlx";
            target=folder/wide(name);relativeName=utf8(target.lexically_relative(content_));
            if(attributes(target)==INVALID_FILE_ATTRIBUTES&&std::ranges::none_of(records_,[&](const auto& r){return lower(r.first)==lower(relativeName);}))break;
            target.clear();
        }
        need(!target.empty(),"No free MaterialX asset name");
        auto xml=materialx().create(textureId);write_asset_text(target,xml,false);
        auto items=scan(false,true);
        const auto record=records_.find(relativeName);need(record!=records_.end(),"Created MaterialX asset was not registered");
        return {{"id",record->second.id},{"items",std::move(items)}};
    }
    const auto asset=resolve({{"id",args.at("id")}});need(asset.at("kind")=="materialx","Expected native MaterialX asset");
    const auto file=wide(asset.at("absolute").get<std::string>());Guard guard;guard.chain(file.parent_path());
    const auto original=read_asset_text(file,materials::mxasset::max_document_bytes);
    if(command=="materialxRead"){
        auto data=materialx().inspect(original);data["id"]=asset.at("id");data["originalXml"]=original;
        // Missing texture IDs remain readable to let the future editor repair them.
        return data;
    }
    if(command=="materialxSave"){
        need(args.size()==3&&args.at("expectedXml").get<std::string>()==original,"MaterialX asset changed on disk; reopen it before saving");
        const auto inspected=materialx().inspect(args.at("xml").get<std::string>());check_materialx_textures(inspected);
        const auto xml=inspected.at("xml").get<std::string>();
        // Validate source and generate both backends before publishing; no broken shader graph replaces a saved asset.
        (void)materialx().generate(xml);
        need(read_asset_text(file,materials::mxasset::max_document_bytes)==original,"MaterialX asset changed during validation");
        write_asset_text(file,xml,true);
        return {{"id",asset.at("id")},{"xml",xml},{"items",scan(false,true)}};
    }
    if(command=="materialxGenerate"){
        need(args.size()==1|| (args.size()==2&&args.contains("xml")),"Expected MaterialX ID and optional draft XML");
        const auto xml=args.value("xml",original);const auto inspected=materialx().inspect(xml);check_materialx_textures(inspected);
        // Bounded one-document cache, only after validating the current resource references.
        if(mxGeneratedXml_!=xml||mxGeneratedReport_.is_null()){
            auto report=materialx().generate(xml);mxGeneratedXml_=xml;mxGeneratedReport_=std::move(report);
        }
        return mxGeneratedReport_;
    }
    throw std::invalid_argument("Unknown MaterialX operation");
}
Json Registry::request(std::string_view command,const Json& args) {
    need(args.is_object(),"Expected asset arguments");
    if(command=="bind") {bind(args);return scan();}
    need(!root_.empty(),"No project asset registry open");
    if(command=="list")return scan();
    if(command=="resolve")return resolve(args);
    if(command=="createMaterialX"||command=="materialxCatalog"||command=="materialxRead"||command=="materialxSave"||command=="materialxGenerate")return materialx_request(command,args);
    if(command=="compileMaterialGraph"||command=="compileShaderGraph"||command=="importMaterialX"||command=="exportMaterialX"||command=="material"||command=="updateMaterial")
        throw std::invalid_argument("Legacy graph authoring retired; MaterialX migration pending");
    if(command=="inspectTexture"){
        const auto a=resolve({{"id",args.at("id")}});need(a.at("kind")=="texture","Expected texture asset");
        const auto file=wide(a.at("absolute").get<std::string>());Guard guard;guard.chain(file.parent_path());
        auto image=read_texture(file);
        if(args.contains("settings"))image.info.settings=parse_settings(args.at("settings"));
        if(args.contains("format")){const auto f=args.at("format").get<int64_t>();need(f==image.info.format||(image.info.format!=STRATUM_TEXTURE_LINEAR_RGBA16F&&(f==1||f==2)),"Invalid preview format");image.info.format=static_cast<uint32_t>(f);}
        const auto preview=inspect_texture(std::move(image),args.value("mip",0u),args.value("channel",0u));
        std::string rgba;rgba.reserve(preview.pixels.size()*2);constexpr char hex[]="0123456789abcdef";
        for(auto v:preview.pixels){rgba+=hex[v>>4];rgba+=hex[v&15];}
        return {{"width",preview.info.width},{"height",preview.info.height},{"rgba",std::move(rgba)}};
    }
    if(command=="textureThumbnail"){
        // Small RGB preview only; the native render service receives full pixels.
        std::string rgb;rgb.reserve(64*64*6);
        const auto cb=[](void* raw,const StratumTextureImage* image)->StratumResult{
            const auto pixels=texture_thumbnail({image->width,image->height,image->format},{image->pixels,image->byte_count});
            auto& out=*static_cast<std::string*>(raw);constexpr char hex[]="0123456789abcdef";
            for(size_t i=0;i<pixels.size();i+=4)for(unsigned c=0;c<3;++c){const auto v=pixels[i+c];out+=hex[v>>4];out+=hex[v&15];}
            return STRATUM_OK;
        };
        const auto id=args.at("id").get<std::string>();
        need(image(id.c_str(),cb,&rgb)==STRATUM_OK,"Texture missing or invalid");return rgb;
    }
    return operation(command,args);
}
}
