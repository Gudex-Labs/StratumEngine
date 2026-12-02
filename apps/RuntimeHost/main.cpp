#include <stratum/core/foundation.hpp>

int wmain(int argc, wchar_t** argv) {
    return stratum::run_host(argc, argv, stratum::Profile::headless, "StratumRuntime");
}
