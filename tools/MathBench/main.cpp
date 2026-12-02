#include <stratum/math/math.hpp>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstring>
#include <functional>
#include <iomanip>
#include <intrin.h>
#include <iostream>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace stratum::math;
using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::duration<double, std::milli>;
constexpr std::size_t batchSize = 1021;
constexpr std::size_t roundCount = 12;
constexpr std::size_t warmups = 2;
constexpr std::size_t iterationLimit = 1000000;
constexpr std::string_view mathVersion = "0.1.0-math.1";
constexpr std::uint64_t stream = 54;

struct Options {
    bool help{}, verify{}, json{};
    std::uint64_t seed{42};
    std::optional<std::size_t> iterations;
};

std::uint64_t Integer(std::string_view text, std::string_view flag) {
    std::uint64_t out{};
    const auto [end, status] = std::from_chars(text.data(), text.data()+text.size(), out);
    if (status != std::errc{} || end != text.data()+text.size())
        throw std::invalid_argument(std::string(flag)+" expects an unsigned decimal integer");
    return out;
}

Options Parse(int argc, char** argv) {
    Options options;
    bool hasSeed = false;
    for (int i=1; i<argc; ++i) {
        const std::string_view flag(argv[i]);
        if (flag == "--help" && !options.help) options.help = true;
        else if (flag == "--verify" && !options.verify) options.verify = true;
        else if (flag == "--json" && !options.json) options.json = true;
        else if (flag == "--seed" && !hasSeed) {
            if (++i == argc) throw std::invalid_argument("missing --seed value");
            options.seed = Integer(argv[i],flag);
            hasSeed = true;
        } else if (flag == "--iterations" && !options.iterations) {
            if (++i == argc) throw std::invalid_argument("missing --iterations value");
            const auto value = Integer(argv[i],flag);
            if (value == 0 || value > iterationLimit) throw std::invalid_argument("--iterations out of range 1..1000000");
            options.iterations = static_cast<std::size_t>(value);
        } else throw std::invalid_argument("unknown or repeated argument: "+std::string(flag));
    }
    if (options.verify && options.iterations) throw std::invalid_argument("--iterations is only for timing");
    return options;
}

void Require(bool passed, std::string_view label) {
    if (!passed) throw std::runtime_error(std::string(label));
}

std::string CpuBrand() {
    int registers[4]{};
    __cpuid(registers, static_cast<int>(0x80000000u));
    if (static_cast<unsigned>(registers[0]) < 0x80000004u) return "unknown";
    char bytes[49]{};
    for (unsigned row=0; row<3; ++row) {
        __cpuid(registers, static_cast<int>(0x80000002u+row));
        std::memcpy(bytes+16*row,registers,16);
    }
    std::string result(bytes);
    const auto begin = result.find_first_not_of(' ');
    if (begin == result.npos) return "unknown";
    return result.substr(begin, result.find_last_not_of(' ')-begin+1);
}
void Quoted(std::string_view text) {
    std::cout << '"';
    for (const char ch : text) {
        if (ch == '"' || ch == '\\') std::cout << '\\';
        std::cout << (static_cast<unsigned char>(ch) < 32 ? '?' : ch);
    }
    std::cout << '"';
}

struct Inputs {
    std::vector<Vec3> vectorA, vectorB;
    std::vector<Vec4> vec4A, vec4B;
    std::vector<Mat4> matrixA, matrixB;
    std::vector<Quaternion> rotations;
    std::vector<Transform> transforms;
    std::vector<Ray> rays;
    std::vector<Aabb> boxes;

    explicit Inputs(std::uint64_t seed)
        : vectorA(batchSize), vectorB(batchSize), vec4A(batchSize), vec4B(batchSize),
          matrixA(batchSize), matrixB(batchSize), rotations(batchSize), transforms(batchSize),
          rays(batchSize), boxes(batchSize) {
        Random random(seed, stream);
        const auto real = [&](float lo, float hi) { return random.TryUniformFloat(lo,hi).value(); };
        const auto vec = [&](float lo,float hi) { return Vec3{real(lo,hi),real(lo,hi),real(lo,hi)}; };
        for (std::size_t i=0; i<batchSize; ++i) {
            vectorA[i] = vec(-2,2);
            vectorB[i] = vec(-2,2);
            vec4A[i] = {real(-2,2),real(-2,2),real(-2,2),real(-2,2)};
            vec4B[i] = {real(-2,2),real(-2,2),real(-2,2),real(-2,2)};
            for (std::size_t j=0; j<16; ++j) {
                matrixA[i].data()[j] = real(-2,2);
                matrixB[i].data()[j] = real(-2,2);
            }
            rotations[i] = TryFromEuler({real(-3,3),real(-3,3),real(-3,3)}).value();
            transforms[i] = Transform{vec(-100,100),rotations[i],vec(0.25f,4)};
            const Vec3 center = vec(-10,10);
            const Vec3 extents = vec(1,3);
            boxes[i] = Aabb(center-extents,center+extents);
            rays[i] = Ray{center+Vec3{-5, i%2==0 ? 0.0f : 5.0f, 0}, Forward};
        }
    }
};

struct Comparison { double dotMax{}, matrixMax{}; };

Comparison Verify(const Inputs& input) {
    Random known(42,54);
    Require(known.NextU32() == 0xa15c02b7u && known.NextU32() == 0x7b47f409u, "PCG32 known words");
    Require(Cross(Forward,Left) == Up && Dot(Vec3{1,2,3},Vec3{4,5,6}) == 32, "vector axes and dot");
    const auto yaw = TryAxisAngle(Up,HalfPi<float>).value();
    const auto rotated = RotateUnit(yaw,Forward);
    Require(NearlyEqual(rotated.x,0.0f) && NearlyEqual(rotated.y,1.0f), "known quaternion rotation");
    const auto point = TryTransformPoint(Transform{{10,20,30},yaw,{2,3,4}},Forward);
    Require(point && NearlyEqual(point->x,10.0f) && NearlyEqual(point->y,22.0f) && point->z == 30,
            "known TRS result");
    const auto box = Intersect(Ray{{-3,0,0},Forward},Aabb{{-1,-1,-1},{1,1,1}});
    Require(box.status == QueryStatus::hit && box.t == 2 && box.point == Vec3{-1,0,0}, "known ray AABB");
    const auto proj = TryPerspectiveRH_NO(HalfPi<float>,1,10,1000).value();
    Require(NearlyEqual(TryProjectPoint(proj,{0,0,-10}).value().z,-1.0f), "known near NDC");

    std::vector<float> dotScalar(batchSize), dotSse(batchSize);
    std::vector<Mat4> matrixScalar(batchSize), matrixSse(batchSize);
    Require(Dot4BatchScalar(input.vec4A,input.vec4B,dotScalar) &&
            Dot4BatchSse2(input.vec4A,input.vec4B,dotSse) &&
            Multiply4BatchScalar(input.matrixA,input.matrixB,matrixScalar) &&
            Multiply4BatchSse2(input.matrixA,input.matrixB,matrixSse), "benchmark batch lengths");
    Comparison error;
    for (std::size_t i=0; i<batchSize; ++i) {
        const auto a = input.vec4A[i], b = input.vec4B[i];
        const double expected = static_cast<double>(a.x)*b.x + static_cast<double>(a.y)*b.y +
                                static_cast<double>(a.z)*b.z + static_cast<double>(a.w)*b.w;
        Require(NearlyEqual(static_cast<double>(dotScalar[i]),expected) &&
                NearlyEqual(static_cast<double>(dotSse[i]),expected), "benchmark dot differs from FP64 reference");
        error.dotMax = std::max(error.dotMax,std::abs(static_cast<double>(dotScalar[i])-dotSse[i]));
        for (std::size_t row=0; row<4; ++row) {
            for (std::size_t col=0; col<4; ++col) {
                double ref = 0;
                for (std::size_t k=0; k<4; ++k)
                    ref += static_cast<double>(input.matrixA[i](row,k))*input.matrixB[i](k,col);
                const double scalar = matrixScalar[i](row,col), simd = matrixSse[i](row,col);
                Require(NearlyEqual(scalar,ref) && NearlyEqual(simd,ref), "benchmark matmul differs from FP64 reference");
                error.matrixMax = std::max(error.matrixMax,std::abs(scalar-simd));
            }
        }
    }
    return error;
}

template <class T> double Checksum(std::span<const T> values) noexcept {
    double sum = 0;
    for (const auto& value : values) {
        if constexpr (std::is_same_v<T,float> || std::is_same_v<T,double>) {
            sum += value;
        } else if constexpr (std::is_same_v<T,Mat4>) {
            for (std::size_t i=0; i<16; ++i) sum += static_cast<double>(value.data()[i]) * (1.0 + static_cast<double>(i));
        } else {
            for (std::size_t i=0; i<T::Size; ++i) sum += static_cast<double>(value[i]) * (1.0 + static_cast<double>(i));
        }
    }
    return sum;
}

struct Kernel {
    std::string_view name;
    std::string_view backend;
    std::function<void()> sweep;
    std::function<double()> checksum;
};

struct Result {
    std::string_view name, backend;
    std::size_t iterations{}, operations{};
    double checksum{}, medianMs{}, p95Ms{}, minMs{}, maxMs{};
    std::vector<double> samples;
};

double Time(const Kernel& kernel, std::size_t iterations) {
    const auto start = Clock::now();
    for (std::size_t i=0; i<iterations; ++i) {
        kernel.sweep();
        std::atomic_signal_fence(std::memory_order_seq_cst);
    }
    return Milliseconds(Clock::now()-start).count();
}

double Pilot(const Kernel& kernel) {
    std::size_t count = 16;
    double ms;
    do {
        ms = Time(kernel,count);
        if (ms >= 3 || count >= 8192) return ms / static_cast<double>(count);
        count *= 2;
    } while (true);
}

std::size_t Iterations(const Options& options, const Kernel& scalar, const Kernel* optimized) {
    if (options.iterations) return *options.iterations;
    const auto estimate = Pilot(scalar);
    const auto balanced = optimized ? std::sqrt(estimate * Pilot(*optimized)) : estimate;
    return static_cast<std::size_t>(std::clamp(45 / std::max(balanced, 1e-6), 1.0,
                                               static_cast<double>(iterationLimit)));
}

void MeasureRound(const Kernel& kernel, Result& result, bool timed) {
    const auto elapsed = Time(kernel,result.iterations);
    const auto checksum = kernel.checksum();
    Require(std::isfinite(checksum) && NearlyEqual(checksum,result.checksum,1e-8,1e-8),
            "checksum changed between rounds");
    if (timed) result.samples.push_back(elapsed);
}

Result Prepare(const Kernel& kernel, std::size_t iterations) {
    kernel.sweep();
    const auto checksum = kernel.checksum();
    Require(std::isfinite(checksum), "invalid checksum");
    Result output{kernel.name,kernel.backend,iterations,iterations*batchSize,checksum,0,0,0,0,{}};
    output.samples.reserve(roundCount);
    return output;
}
void Finish(Result& result) {
    auto sorted = result.samples;
    std::ranges::sort(sorted);
    result.minMs = sorted.front();
    result.maxMs = sorted.back();
    result.medianMs = (sorted[roundCount/2-1]+sorted[roundCount/2])*0.5;
    result.p95Ms = sorted[(95*roundCount+99)/100-1];
}

void Run(const Options& options, std::vector<Result>& results, const Kernel& scalar) {
    auto data = Prepare(scalar,Iterations(options,scalar,nullptr));
    for (std::size_t round=0; round<warmups+roundCount; ++round)
        MeasureRound(scalar,data,round>=warmups);
    Finish(data);
    results.push_back(std::move(data));
}

void RunPair(const Options& options, std::vector<Result>& results, const Kernel& scalar, const Kernel& packed) {
    const auto count = Iterations(options,scalar,&packed);
    auto a = Prepare(scalar,count), b = Prepare(packed,count);
    Require(NearlyEqual(a.checksum,b.checksum,1e-6,1e-6),"batch checksums differ");
    for (std::size_t round=0; round<warmups+roundCount; ++round) {
        const bool timed = round>=warmups;
        if (round%2 == 0) {
            MeasureRound(scalar,a,timed);
            MeasureRound(packed,b,timed);
        } else {
            MeasureRound(packed,b,timed);
            MeasureRound(scalar,a,timed);
        }
    }
    Finish(a);
    Finish(b);
    results.push_back(std::move(a));
    results.push_back(std::move(b));
}

std::vector<Result> Benchmark(const Options& options, const Inputs& input) {
    std::vector<Result> results;
    std::vector<Vec4> dotCross(batchSize);
    std::vector<Vec3> rotated(batchSize);
    std::vector<float> scalarDot(batchSize), packedDot(batchSize);
    std::vector<Mat4> scalarMul(batchSize), packedMul(batchSize), trs(batchSize);
    std::vector<double> hitDistance(batchSize);
    const auto packedName = HasSse2Batch() ? "sse2" : "fallback";
    Run(options,results,{"vec3_dot_cross","scalar",[&] {
        for (std::size_t i=0; i<batchSize; ++i) {
            const auto cross = Cross(input.vectorA[i],input.vectorB[i]);
            dotCross[i] = {cross.x,cross.y,cross.z,Dot(input.vectorA[i],input.vectorB[i])};
        }
    },[&] { return Checksum<Vec4>(dotCross); }});
    RunPair(options,results,{"vec4_dot","scalar",[&] {
        (void)Dot4BatchScalar(input.vec4A,input.vec4B,scalarDot);
    },[&] { return Checksum<float>(scalarDot); }},
    {"vec4_dot",packedName,[&] {
        (void)Dot4BatchSse2(input.vec4A,input.vec4B,packedDot);
    },[&] { return Checksum<float>(packedDot); }});
    RunPair(options,results,{"mat4_multiply","scalar",[&] {
        (void)Multiply4BatchScalar(input.matrixA,input.matrixB,scalarMul);
    },[&] { return Checksum<Mat4>(scalarMul); }},
    {"mat4_multiply",packedName,[&] {
        (void)Multiply4BatchSse2(input.matrixA,input.matrixB,packedMul);
    },[&] { return Checksum<Mat4>(packedMul); }});
    Run(options,results,{"quaternion_rotate","scalar",[&] {
        for (std::size_t i=0; i<batchSize; ++i)
            rotated[i] = RotateUnit(input.rotations[i],input.vectorA[i]);
    },[&] { return Checksum<Vec3>(rotated); }});
    Run(options,results,{"trs_matrix","checked_scalar",[&] {
        for (std::size_t i=0; i<batchSize; ++i) trs[i] = TryToMatrix(input.transforms[i]).value();
    },[&] { return Checksum<Mat4>(trs); }});
    Run(options,results,{"ray_aabb","checked_scalar",[&] {
        for (std::size_t i=0; i<batchSize; ++i) {
            const auto hit = Intersect(input.rays[i],input.boxes[i]);
            hitDistance[i] = hit.status == QueryStatus::hit ? hit.t : 0;
        }
    },[&] { return Checksum<double>(hitDistance); }});
    return results;
}

void Print(const Options& options, const Comparison& comparison, const std::vector<Result>& results) {
    std::cout.imbue(std::locale::classic());
    std::cout << std::setprecision(17);
    if (options.json) {
        std::cout << "{\n  \"version\": \"" << mathVersion << "\", \"mode\": \""
                  << (options.verify ? "verify" : "benchmark") << "\", \"verified\": true,\n"
                  << "  \"build\": \"" << STRATUM_BUILD_CONFIG << "\", \"os\": \"Windows x64\", \"cpu\": ";
        Quoted(CpuBrand());
        std::cout << ", \"msvc_full_ver\": " << _MSC_FULL_VER
                  << ", \"fp\": \"precise\", \"isa\": \"" << (HasSse2Batch() ? "SSE2" : "scalar fallback")
                  << "\",\n  \"seed\": " << options.seed << ", \"stream\": " << stream
                  << ", \"batch_size\": " << batchSize
                  << ", \"timed_rounds\": " << (options.verify ? 0 : roundCount)
                  << ", \"warmup_rounds\": " << (options.verify ? 0 : warmups)
                  << ", \"p95_method\": \"nearest_rank\",\n  \"dot_path_max_abs\": " << comparison.dotMax
                  << ", \"matrix_path_max_abs\": " << comparison.matrixMax << ",\n  \"results\": [";
    } else {
        std::cout << "Verified analytic fixtures and " << batchSize << " dot/matrix pairs. seed=" << options.seed
                  << " build=" << STRATUM_BUILD_CONFIG << " backend=" << (HasSse2Batch() ? "SSE2" : "scalar fallback")
                  << " max_abs(dot,matrix)=" << comparison.dotMax << ',' << comparison.matrixMax << '\n';
    }
    const Result* previous = nullptr;
    for (const Result& result : results) {
        const auto ns = result.medianMs * 1e6 / static_cast<double>(result.operations);
        const auto throughput = static_cast<double>(result.operations) * 1000 / result.medianMs;
        const double ratio = previous && previous->name == result.name ? previous->medianMs/result.medianMs : 0;
        if (options.json) {
            if (previous) std::cout << ',';
            std::cout << "\n    {\"workload\": \"" << result.name << "\", \"backend\": \"" << result.backend
                      << "\", \"iterations\": " << result.iterations << ", \"operations\": " << result.operations
                      << ", \"checksum\": " << result.checksum << ", \"median_ms\": " << result.medianMs
                      << ", \"p95_ms\": " << result.p95Ms << ", \"min_ms\": " << result.minMs
                      << ", \"max_ms\": " << result.maxMs << ", \"ns_per_operation\": " << ns
                      << ", \"operations_per_second\": " << throughput;
            if (ratio > 0) std::cout << ", \"speedup_vs_scalar\": " << ratio;
            std::cout << ", \"raw_ms\": [";
            for (std::size_t k=0; k<result.samples.size(); ++k) {
                if (k != 0) std::cout << ',';
                std::cout << result.samples[k];
            }
            std::cout << "]}";
        } else {
            std::cout << result.name << ' ' << result.backend << " iterations=" << result.iterations
                      << " median_ms=" << result.medianMs << " p95_ms=" << result.p95Ms
                      << " ns/op=" << ns << " checksum=" << result.checksum;
            if (ratio > 0) std::cout << " speedup=" << ratio;
            std::cout << '\n';
        }
        previous = &result;
    }
    if (options.json) std::cout << "\n  ]\n}\n";
}
}

int main(int argc, char** argv) {
    try {
        const auto options = Parse(argc,argv);
        if (options.help) {
            std::cout << "StratumMathBench [--help] [--verify] [--seed UINT64] [--json] [--iterations SWEEPS]\n"
                         "Default: calibrate sweep counts per workload. --verify only checks results.\n";
            return 0;
        }
        const Inputs input(options.seed);
        const auto comparison = Verify(input);
        Print(options,comparison,options.verify ? std::vector<Result>{} : Benchmark(options,input));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "StratumMathBench: " << error.what() << '\n';
        return 2;
    }
}
