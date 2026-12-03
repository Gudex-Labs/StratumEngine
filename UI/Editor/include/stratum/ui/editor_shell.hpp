#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
namespace stratum { class ModuleManager; class Logger; }
namespace stratum::ui {
class EditorShell {
public:
    EditorShell(ModuleManager&, Logger&, const std::filesystem::path& log_dir,
                const std::filesystem::path& asset_dir, const std::filesystem::path& ini_path,
                bool persist);
    ~EditorShell();
    EditorShell(const EditorShell&)=delete;
    EditorShell& operator=(const EditorShell&)=delete;
    bool frame(uint32_t pixel_width,uint32_t pixel_height,float scale,
               uint32_t& mode,uint32_t& ortho,uint64_t tag);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
