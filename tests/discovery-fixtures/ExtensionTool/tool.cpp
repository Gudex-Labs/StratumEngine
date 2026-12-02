#include <stratum/core/module_manager.hpp>
#include <probe.h>
#include <iostream>

int wmain(int argc, wchar_t** argv) {
    using namespace stratum;
    try {
        if (argc != 2) throw std::invalid_argument("Expected log directory");
        Logger log(fs::path(argv[1]), Level::info);
        SteadyClock clock;
        ModuleManager session(log, 1, {}, clock);
        session.start(executable_directory() / "modules", Profile::headless);
        session.tick(1, 16666666);
        StratumService service{};
        service.size = sizeof(service);
        if (session.query(STRATUM_PROBE_SERVICE, 1, service) != STRATUM_OK ||
            service.functions_size != sizeof(ProbeFunctions)) throw std::runtime_error("Missing v1 probe service");
        const auto value = static_cast<const ProbeFunctions*>(service.functions)->read(service.context);
        std::cout << "Tool observed extension service value=" << value << '\n';
        session.stop();
        return value == 101 ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
