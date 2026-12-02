#include <stratum/core/foundation.hpp>

#include <iostream>
#include <set>

int wmain(int argc, wchar_t** argv) {
    using namespace stratum;
    try {
        auto profile = Profile::headless;
        auto directory = executable_directory() / "modules";
        bool help{};
        bool version{};
        std::set<std::string> seen;
        const auto args = arguments(argc, argv);
        for (size_t i = 0; i < args.size(); ++i) {
            const auto& flag = args[i];
            if (!seen.insert(flag).second) throw std::invalid_argument("Duplicate argument " + flag);
            if (flag == "--help") help = true;
            else if (flag == "--version") version = true;
            else if (flag == "--module-dir" || flag == "--profile") {
                if (++i == args.size() || args[i].empty() || args[i].starts_with("--")) {
                    throw std::invalid_argument("Missing value for " + flag);
                }
                if (flag == "--module-dir") directory = fs::absolute(from_utf8(args[i]));
                else profile = parse_profile(args[i]);
            } else throw std::invalid_argument("Unknown argument " + flag);
        }
        if (help) print_help("StratumModuleInspector", true);
        else if (version) std::cout << engine_version << " (" << build_config << ")\n";
        else {
            const auto plan = load_plan(directory, profile);
            std::cout << "Load plan (" << name(profile) << "), manifests only\n";
            size_t order{};
            for (const auto& descriptor : plan) {
                std::cout << ++order << ". " << descriptor.id << " " << descriptor.version << " ABI "
                          << descriptor.abi << " [" << utf8(descriptor.library) << "]\n";
                for (const auto& dependency : descriptor.dependencies) {
                    std::cout << "   requires " << dependency.id << " " << dependency.version
                              << (dependency.required ? " (required)\n" : " (optional)\n");
                }
                for (const auto& service : descriptor.provides) {
                    std::cout << "   provides " << service.id << " v" << service.version << "\n";
                }
            }
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "StratumModuleInspector: " << error.what() << '\n';
        return 1;
    }
}
