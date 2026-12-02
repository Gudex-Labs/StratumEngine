#include "lab.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <thread>
#include <Windows.h>

namespace lab {
using namespace std::chrono_literals;

void tga(const fs::path& path,std::span<const uint8_t> rgba,uint32_t w,uint32_t h) {
    require(w && h && w<=65535 && h<=65535 && rgba.size()==uint64_t{w}*h*4,"TGA dimensions");
    std::array<uint8_t,18> header{};
    header[2]=2;header[12]=static_cast<uint8_t>(w);header[13]=static_cast<uint8_t>(w>>8);
    header[14]=static_cast<uint8_t>(h);header[15]=static_cast<uint8_t>(h>>8);
    header[16]=32;header[17]=0x28; // top-left, 8 alpha bits
    std::ofstream file(path,std::ios::binary);
    file.exceptions(std::ios::failbit|std::ios::badbit);
    file.write(reinterpret_cast<const char*>(header.data()),header.size());
    std::vector<uint8_t> row(static_cast<size_t>(w)*4);
    for(uint32_t y=0;y<h;++y){
        const auto start=static_cast<size_t>(h-1-y)*w*4;
        for(size_t x=0;x<row.size();x+=4){
            row[x]=rgba[start+x+2];row[x+1]=rgba[start+x+1];row[x+2]=rgba[start+x];
            row[x+3]=rgba[start+x+3];
        }
        file.write(reinterpret_cast<const char*>(row.data()),static_cast<std::streamsize>(row.size()));
    }
}

struct Options {
    fs::path out;
    bool help{},benchmark{},capture{},stress{};
    uint32_t cycles{1},width{1280},height{720},mode{STRATUM_LIT},ortho{};
    std::string fault;
};
Options options(std::span<const std::string> args){
    Options o{fs::current_path()/"renderlab"};
    for(size_t i=0;i<args.size();++i) {
        const auto& arg=args[i];
        const auto next=[&]() -> const std::string& {
            if(++i==args.size()) throw std::invalid_argument("Missing value for "+arg);
            return args[i];
        };
        const auto number=[&](uint32_t max){
            const auto& text=next();
            uint32_t n{};
            const auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),n);
            if(ec!=std::errc{} || end!=text.data()+text.size() || !n || n>max)
                throw std::invalid_argument("Out of range "+arg);
            return n;
        };
        if(arg=="--help") o.help=true;
        else if(arg=="--gpu-test") {}
        else if(arg=="--bench") o.benchmark=true;
        else if(arg=="--stress") o.stress=true;
        else if(arg=="--capture") o.capture=true;
        else if(arg=="--ortho") o.ortho=1;
        else if(arg=="--out") o.out=fs::absolute(from_utf8(next()));
        else if(arg=="--width") o.width=number(4096);
        else if(arg=="--height") o.height=number(4096);
        else if(arg=="--cycles") o.cycles=number(200);
        else if(arg=="--fault"){
            o.fault=next();
            if(o.fault!="version" && o.fault!="dispatch" && o.fault!="init" && o.fault!="start")
                throw std::invalid_argument("Invalid --fault");
        } else if(arg=="--mode"){
            const auto& value=next();
            if(value=="lit") o.mode=STRATUM_LIT;
            else if(value=="unlit") o.mode=STRATUM_UNLIT;
            else if(value=="wireframe") o.mode=STRATUM_WIREFRAME;
            else throw std::invalid_argument("Invalid --mode");
        } else throw std::invalid_argument("Unknown argument "+arg);
    }
    return o;
}
void quantiles(std::ostream& out,std::vector<double> data) {
    require(!data.empty(),"Benchmark missing samples");
    std::ranges::sort(data);
    const auto q=[&](size_t percent){return data.at((percent*data.size()+99)/100-1);};
    out<<"{ \"median\": "<<(data[data.size()/2]+data[(data.size()-1)/2])/2
       <<", \"p95\": "<<q(95)<<", \"p99\": "<<q(99)<<" }";
}

void bench(Session& session,const Options& o) {
    constexpr uint64_t warm=120,runs=600;
    auto window=session.window();
    int32_t actual{};
    const auto set=window.api.swap_interval(window.context,0,&actual);
    const auto r=session.renderer();
    std::vector<double> cpu(runs),interval(runs),gpu(runs);
    std::map<uint64_t,uint64_t> completed;
    const auto drain=[&] {
        StratumGpuTime time{};
        while(r.api.gpu_time(r.context,&time)==STRATUM_OK) completed.emplace(time.tag,time.elapsed_ns);
    };
    using Clock=std::chrono::steady_clock;
    const auto millis=[](auto t){return std::chrono::duration<double,std::milli>(t).count();};
    auto previous=Clock::now(), measured=previous;
    for(uint64_t i=1;i<=warm+runs;++i){
        session.pump();
        const auto outstanding=[&]{return i-1-completed.size();};
        const auto wait=Clock::now();
        drain();
        while(outstanding()>=16){
            require(Clock::now()-wait<8s,"GPU availability timeout");
            std::this_thread::sleep_for(200us);
            drain();
        }
        const auto t=Clock::now();
        if(i==warm+1) measured=t;
        scene(session,o.width,o.height,o.mode,o.ortho,o.stress,i);
        const auto end=Clock::now();
        if(i>warm){
            cpu[i-warm-1]=millis(end-t);
            interval[i-warm-1]=millis(t-previous);
        }
        previous=t;
    }
    const auto wait=Clock::now();
    while(completed.size()<warm+runs && Clock::now()-wait<8s){
        drain();
        if(completed.size()<warm+runs) std::this_thread::sleep_for(200us);
    }
    require(completed.size()==warm+runs,"GPU timing samples missing");
    const auto duration=millis(Clock::now()-measured);
    for(uint64_t i=0;i<runs;++i) gpu[i]=static_cast<double>(completed.at(i+1+warm))*1e-6;
    healthy(r);
    const auto counters=stats(r);
    StratumGpuInfo info{};info.size=sizeof(info);
    checked(r.api.info(r.context,&info),"Read GPU info");
    require(counters.gpu_dropped==0,"Timer ring dropped measurements");
    std::ofstream csv(o.out/"frames.csv");
    csv.exceptions(std::ios::badbit|std::ios::failbit);
    csv<<std::setprecision(10)<<"frame,cpu_ms,gpu_ms,interval_ms\n";
    for(size_t i=0;i<runs;++i) csv<<i+1<<','<<cpu[i]<<','<<gpu[i]<<','<<interval[i]<<'\n';
    std::ofstream json(o.out/"benchmark.json");
    json.exceptions(std::ios::badbit|std::ios::failbit);
    json<<std::setprecision(10)<<"{\n  \"scene\": \""<<(o.stress?"stress":"base")<<"\", \"width\": "<<o.width
        <<", \"height\": "<<o.height<<", \"offscreen\": true, \"build\": \""<<build_config
        <<"\",\n  \"gl\": "<<std::quoted(info.version)<<", \"gpu\": "<<std::quoted(info.renderer)
        <<", \"vsync_requested\": 0, \"vsync_actual\": "<<actual<<", \"vsync_setting_ok\": "
        <<(set==STRATUM_OK?"true":"false")<<",\n  \"warmup\": "<<warm<<", \"frames\": "<<runs
        <<", \"draws\": "<<counters.draws<<", \"triangles\": "<<counters.triangles
        <<", \"lines\": "<<counters.lines<<", \"storage_bytes\": "<<counters.storage_bytes
        <<",\n  \"duration_ms\": "<<duration<<", \"throughput_fps\": "<<runs*1000.0/duration
        <<",\n  \"cpu_ms\": ";
    quantiles(json,cpu);json<<",\n  \"gpu_ms\": ";quantiles(json,gpu);
    json<<",\n  \"interval_ms\": ";quantiles(json,interval);json<<"\n}\n";
    std::cout<<"BENCH PASS frames="<<runs<<" time_ms="<<duration<<" draws="<<counters.draws
             <<" triangles="<<counters.triangles<<" GL_QUERY samples="<<gpu.size()<<'\n';
}

int run(const Options& o) {
    if(o.help){
        std::cout<<"StratumRenderLab [--gpu-test | --bench | --capture] [--out DIR]\n"
                    "  [--width N --height N] [--stress] [--mode lit|unlit|wireframe] [--ortho]\n"
                    "  [--cycles N] [--fault version|dispatch|init|start]\n";
        return 0;
    }
    fs::create_directories(o.out);
    Logger log(o.out,Level::info);
    if(!o.fault.empty()) require(SetEnvironmentVariableA("STRATUM_RENDER_QA_FAULT",o.fault.c_str())!=0,
                                  "Set process-local QA fault");
    for(uint32_t i=0;i<o.cycles;++i) {
        Session session(log);
        if(!o.fault.empty()) throw std::runtime_error("Expected injected module initialization rejection");
        if(o.benchmark){bench(session,o);break;}
        if(o.capture){
            const auto target=scene(session,o.width,o.height,o.mode,o.ortho,o.stress,1);
            const auto r=session.renderer();
            tga(o.out/"scene.tga",pixels(r,target,o.width,o.height),o.width,o.height);
            healthy(r);break;
        }
        if(o.cycles==1) verify(session,o.out);
        else {
            scene(session,320,192,STRATUM_LIT,0,0,1);
            healthy(session.renderer());
            std::cout<<"Cycle "<<(i+1)<<" completed on real GPU\n";
        }
    }
    return 0;
}
}
int wmain(int argc,wchar_t** argv) {
    try {return lab::run(lab::options(stratum::arguments(argc,argv)));}
    catch(const std::exception& e){std::cerr<<"StratumRenderLab: "<<e.what()<<'\n';return 1;}
}
