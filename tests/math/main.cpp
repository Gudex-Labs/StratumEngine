#include "test.hpp"

namespace {
struct Scenario {
    std::string_view name;
    void (*run)(stratum::math::test::Check&);
};
}

int main(int argc, char** argv) {
    using namespace stratum::math::test;
    constexpr std::array scenarios{
        Scenario{"scalar", Scalar}, Scenario{"vector", Vectors}, Scenario{"matrix", Matrices},
        Scenario{"inverse", Inverses}, Scenario{"quaternion", Quaternions}, Scenario{"euler", Euler},
        Scenario{"interpolation", Interpolation}, Scenario{"trs", Trs}, Scenario{"ray_faces", RayFaces},
        Scenario{"ray_bounds", RayBounds}, Scenario{"bounds", Bounds}, Scenario{"geometry", Geometry},
        Scenario{"projection", Projection}, Scenario{"camera", Camera}, Scenario{"frustum", Frusta},
        Scenario{"basis", Basis}, Scenario{"random", RandomCases}, Scenario{"batch", Batches}};
    try {
        if (argc != 2) throw std::invalid_argument("Expected exactly one test group");
        for (const auto& scenario : scenarios) {
            if (scenario.name != argv[1]) continue;
            Check check{scenario.name, 0, {}};
            scenario.run(check);
            std::cout << "PASS " << scenario.name << '\n';
            return 0;
        }
        throw std::invalid_argument("Unknown test group");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
