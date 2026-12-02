#include <stratum/core/foundation.hpp>

#include <Windows.h>
#include <ShlObj.h>
#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <system_error>

namespace stratum {
namespace {
[[noreturn]] void windows_error(const char* operation) {
    const auto error = GetLastError();
    throw std::system_error(static_cast<int>(error), std::system_category(), operation);
}
}

std::string utf8(const fs::path& path) {
    const auto& wide = path.native();
    if (wide.empty()) return {};
    if (wide.size() > INT_MAX) throw std::length_error("Windows path is too long");
    const int count = static_cast<int>(wide.size());
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), count,
                                         nullptr, 0, nullptr, nullptr);
    if (!size) windows_error("UTF-16 to UTF-8");
    std::string result(static_cast<size_t>(size), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), count, result.data(), size,
                             nullptr, nullptr)) windows_error("UTF-16 to UTF-8");
    return result;
}

fs::path from_utf8(std::string_view text) {
    if (text.empty()) return {};
    if (text.find('\0') != text.npos || text.size() > INT_MAX) {
        throw std::invalid_argument("Invalid UTF-8 path");
    }
    const int count = static_cast<int>(text.size());
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), count, nullptr, 0);
    if (!size) windows_error("UTF-8 to UTF-16");
    std::wstring result(static_cast<size_t>(size), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), count, result.data(), size)) {
        windows_error("UTF-8 to UTF-16");
    }
    return result;
}

fs::path executable_directory() {
    std::wstring buffer(32768, L'\0');
    const auto size = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (size == 0 || size >= buffer.size()) windows_error("GetModuleFileNameW");
    buffer.resize(size);
    return fs::path(buffer).parent_path();
}

fs::path user_directory() {
    PWSTR raw = nullptr;
    const auto status = SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &raw);
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> path(raw, CoTaskMemFree);
    if (FAILED(status)) throw std::runtime_error("Cannot resolve LocalAppData");
    return fs::path(path.get()) / L"Gudex" / L"Stratum";
}

std::string read_text(const fs::path& path) {
    constexpr uintmax_t max_bytes = 1024 * 1024;
    if (!fs::is_regular_file(path)) throw std::runtime_error("Expected a regular file: " + utf8(path));
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot open file: " + utf8(path));
    std::string result;
    std::array<char, 4096> buffer{};
    while (stream.read(buffer.data(), buffer.size()) || stream.gcount()) {
        result.append(buffer.data(), static_cast<size_t>(stream.gcount()));
        if (result.size() > max_bytes) throw std::runtime_error("File exceeds 1 MiB: " + utf8(path));
    }
    if (stream.bad() || !stream.eof()) throw std::runtime_error("Cannot read file: " + utf8(path));
    return result;
}

void replace_text(const fs::path& path, std::string_view text) {
    static std::atomic_uint64_t sequence{};
    if (!path.is_absolute() || path.filename().empty() || text.size() > 1024 * 1024) {
        throw std::invalid_argument("Expected an absolute file path and at most 1 MiB of text");
    }
    fs::create_directories(path.parent_path());
    fs::path temp;
    HANDLE handle = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 32; ++attempt) {
        temp = path;
        temp += L".tmp-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                std::to_wstring(sequence.fetch_add(1));
        handle = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_FILE_EXISTS) windows_error("Create config temp file");
    }
    if (handle == INVALID_HANDLE_VALUE) windows_error("Create unique config temp file");
    try {
        DWORD written{};
        if (!WriteFile(handle, text.data(), static_cast<DWORD>(text.size()), &written, nullptr)) {
            windows_error("Write config temp file");
        }
        if (written != text.size()) throw std::runtime_error("Short write to config temp file");
        if (!FlushFileBuffers(handle)) windows_error("Flush config temp file");
        const BOOL closed = CloseHandle(handle);
        handle = INVALID_HANDLE_VALUE;
        if (!closed) windows_error("Close config temp file");
        if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            windows_error("Replace config");
        }
    } catch (...) {
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
        DeleteFileW(temp.c_str());
        throw;
    }
}

std::vector<std::string> arguments(int argc, wchar_t** argv) {
    std::vector<std::string> values;
    for (int i = 1; i < argc; ++i) values.push_back(utf8(fs::path(argv[i])));
    return values;
}
}
