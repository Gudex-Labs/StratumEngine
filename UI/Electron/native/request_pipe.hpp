#pragma once

#include <Windows.h>

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>

namespace stratum::editor {
// Node provides a Windows pipe. Read only available bytes, on the window thread,
// so the same thread can pump messages and render when there are no RPCs.
class RequestPipe {
    HANDLE input_{GetStdHandle(STD_INPUT_HANDLE)};
    std::string buffer_;
    size_t searched_{};
    size_t limit_;
    bool ended_{};

public:
    explicit RequestPipe(size_t limit):limit_(limit) {
        if(GetFileType(input_)!=FILE_TYPE_PIPE)throw std::runtime_error("HWND bridge requires piped stdin");
    }

    bool ended() const noexcept {return ended_;}

    std::optional<std::string> next() {
        std::array<char,16384> chunk;
        const auto findLine=[&]() -> std::optional<std::string> {
            const auto end=buffer_.find('\n',searched_);
            if(end==std::string::npos) {
                if(buffer_.size()>limit_)throw std::runtime_error("Native request exceeds size limit");
                searched_=buffer_.size();
                return std::nullopt;
            }
            if(end>limit_)throw std::runtime_error("Native request exceeds size limit");
            auto result=buffer_.substr(0,end);
            buffer_.erase(0,end+1);
            searched_=0;
            return result;
        };
        if(auto line=findLine())return line;
        DWORD available{};
        if(!PeekNamedPipe(input_,nullptr,0,nullptr,&available,nullptr)) {
            const auto error=GetLastError();
            if(error==ERROR_BROKEN_PIPE||error==ERROR_PIPE_NOT_CONNECTED){ended_=true;return std::nullopt;}
            throw std::runtime_error("Could not check native request pipe");
        }
        if(!available)return std::nullopt;
        DWORD read{};
        if(!ReadFile(input_,chunk.data(),std::min<DWORD>(available,static_cast<DWORD>(chunk.size())),&read,nullptr)) {
            if(GetLastError()==ERROR_BROKEN_PIPE){ended_=true;return std::nullopt;}
            throw std::runtime_error("Could not read native request pipe");
        }
        buffer_.append(chunk.data(),read);
        return findLine();
    }
};
}
